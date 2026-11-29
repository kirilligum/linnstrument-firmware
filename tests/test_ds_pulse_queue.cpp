/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_pulse_queue_preserves_tempo_intervals_and_backpressure) {
  linn::reset();
  DsPulseTimeInterval slots[2] = {};
  DsPulseQueue q = {};
  CHECK(dsPulseQueueInit(q, slots, 2, 0xffff0000u));
  CHECK_EQ(dsPulseQueuePush(q, 0xffff0000u, 0xffff0000u + 100000u, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  CHECK_EQ(dsPulseQueuePush(q, 0xffff0000u + 100000u, 0xffff0000u + 200000u, 36000000u, 0, 240, 100), DS_PULSE_QUEUE_READY);
  CHECK_EQ(dsPulseQueuePush(q, 0xffff0000u + 200000u, 0xffff0000u + 200001u, 0, 0, 120, 100), DS_PULSE_QUEUE_FULL);
  CHECK_EQ(q.lastEnd, (uint32_t)(0xffff0000u + 200000u));
  bool available = false;
  uint32_t timestamp = 0, repeated = 0;
  uint64_t token = 0, again = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
  CHECK(available); CHECK_EQ(timestamp, (uint32_t)(0xffff0000u + 10417u));
  CHECK_EQ(dsPulseQueuePeek(q, available, repeated, again), DS_PULSE_QUEUE_READY);
  CHECK_EQ(repeated, timestamp); CHECK_EQ(again, token);
  CHECK(!dsPulseQueueCommit(q, token + 1));
  CHECK(dsPulseQueueCommit(q, token));
  CHECK(!dsPulseQueueCommit(q, token));
  uint32_t count = 1, last = timestamp;
  for (;;) {
    CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
    if (!available) break;
    CHECK((uint32_t)(timestamp - last) < 0x80000000u);
    last = timestamp; ++count;
    CHECK(dsPulseQueueCommit(q, token));
  }
  CHECK_EQ(count, 28u);
  CHECK_EQ(q.count, 0u);
  CHECK_EQ(dsPulseQueuePush(q, 0xffff0000u + 200000u, 0xffff0000u + 200001u, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  CHECK_EQ(q.count, 0u);
  CHECK(dsPulseQueueClose(q));
  CHECK(dsPulseQueueInit(q, slots, 2, 0));
  CHECK_EQ(dsPulseQueuePush(q, 0, 100000, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  uint64_t newToken = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, newToken), DS_PULSE_QUEUE_READY);
  CHECK(available);
  CHECK(!dsPulseQueueCommit(q, token));
  CHECK(dsPulseQueueClose(q));
  CHECK(dsPulseQueueInit(q, slots, 2, 0));
  CHECK_EQ(dsPulseQueuePush(q, 0, 100000, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  uint64_t newestToken = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, newestToken), DS_PULSE_QUEUE_READY);
  CHECK(available);
  CHECK(!dsPulseQueueCommit(q, newToken));
  CHECK(dsPulseQueueCommit(q, newestToken));
  CHECK(dsPulseQueueClose(q));
}

TEST(ds_pulse_queue_rejects_aliases_and_faults_on_corrupt_interval) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsPulseQueue q = {};
  CHECK(!dsPulseQueueInit(q, (DsPulseTimeInterval*)&q, 1, 0));
  CHECK(dsPulseQueueInit(q, slots, 1, 0));
  CHECK_EQ(dsPulseQueuePush(q, 1, 100000, 0, 0, 120, 100), DS_PULSE_QUEUE_INVALID);
  CHECK_EQ(dsPulseQueuePush(q, 0, 100000, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, q.pending, token), DS_PULSE_QUEUE_INVALID);
  CHECK_EQ(dsPulseQueuePeek(q, available, slots[0].initialPhase, token), DS_PULSE_QUEUE_INVALID);
  slots[0].next = slots[0].count + 1;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_FAULT);
  CHECK(q.fault); CHECK(!available);
  CHECK(dsPulseQueueClose(q));
}

TEST(ds_pulse_queue_stops_before_token_wrap) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsPulseQueue q = {};
  q.serial = UINT64_MAX - 1u;
  CHECK(dsPulseQueueInit(q, slots, 1, 0));
  CHECK_EQ(dsPulseQueuePush(q, 0, 100000, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
  CHECK(available); CHECK(dsPulseQueueCommit(q, token));
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
  CHECK(available); CHECK_EQ(token, UINT64_MAX);
  CHECK(!dsPulseQueueCommit(q, token)); CHECK(q.fault);
  CHECK(dsPulseQueueClose(q));
  CHECK(!dsPulseQueueInit(q, slots, 1, 0));
}

TEST(ds_pulse_queue_rejects_ambiguous_live_timestamp_span) {
  linn::reset();
  DsPulseTimeInterval slots[2] = {};
  DsPulseQueue q = {};
  CHECK(dsPulseQueueInit(q, slots, 2, 0));
  CHECK_EQ(dsPulseQueuePush(q, 0, 10417, 0, 0, 120, 100), DS_PULSE_QUEUE_READY);
  CHECK_EQ(q.count, 1u);
  CHECK_EQ(dsPulseQueuePush(q, 10417, 0x80000000u, 0, 0, 1, UINT32_MAX), DS_PULSE_QUEUE_FULL);
  CHECK_EQ(q.lastEnd, 10417u); CHECK_EQ(q.count, 1u);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
  CHECK(available); CHECK(dsPulseQueueCommit(q, token));
  CHECK_EQ(dsPulseQueuePeek(q, available, timestamp, token), DS_PULSE_QUEUE_READY);
  CHECK(!available);
  CHECK_EQ(dsPulseQueuePush(q, 10417, 0x80000000u, 0, 0, 1, UINT32_MAX), DS_PULSE_QUEUE_READY);
  CHECK(dsPulseQueueClose(q));
}
