/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_timed_clock_preserves_pulses_and_defers_tempo_changes) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 100));
  CHECK_EQ(dsTimedClockAccumulate(owner, 100000), DS_TIMED_CLOCK_READY);
  CHECK_EQ(owner.pending, 9);
  CHECK_EQ(dsTimedClockAccumulate(owner, 200000), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(owner.clock->lastMicros, 100000u);
  CHECK_EQ(dsTimedClockSetTempo(owner, 100000, 240), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(dsTimedClockAccumulate(owner, 200000), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempo(owner, 100001, 240), DS_TIMED_CLOCK_INVALID);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0, stale = 0;
  for (uint32_t i = 1; i <= 9; ++i) {
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available);
    CHECK_EQ(timestamp, (uint32_t)(((uint64_t)i * 60000000u + 5759u) / 5760u));
    if (i == 1) {
      stale = token;
      CHECK_EQ(dsTimedClockCommit(owner, token + 1u), DS_TIMED_CLOCK_INVALID);
      CHECK(!owner.fault);
    }
    CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
    CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_INVALID);
  }
  CHECK_EQ(owner.pending, 0);
  CHECK_EQ(dsTimedClockSetTempo(owner, 100000, 240), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockAccumulate(owner, 200000), DS_TIMED_CLOCK_READY);
  CHECK_EQ(owner.pending, 19);
  CHECK_EQ(dsTimedClockCommit(owner, stale), DS_TIMED_CLOCK_INVALID);
  for (unsigned i = 0; i < 19; ++i) {
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(!available); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_faults_safely_and_rejects_aliases) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(!dsTimedClockInit(owner, clock, (DsPulseTimeInterval*)&owner, 1, 0, 120, 100));
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0xfffffff0u, 120, 2));
  CHECK_EQ(dsTimedClockAccumulate(owner, 0xfffffff0u + 100000u), DS_TIMED_CLOCK_FAULT);
  CHECK(owner.fault); CHECK(dsTimedClockAbort(owner));
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 100));
  CHECK_EQ(dsTimedClockAccumulate(owner, 100000), DS_TIMED_CLOCK_READY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, owner.tempoTime, token), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockPeek(owner, available, slots[0].initialPhase, token), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, owner.tempoPending), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, slots[0].active), DS_TIMED_CLOCK_INVALID);
  CHECK(!dsTimedClockClose(owner));
  owner.pending = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_FAULT);
  CHECK(owner.fault); CHECK(dsTimedClockAbort(owner));
}

TEST(ds_timed_clock_retries_a_captured_tempo_when_storage_is_full) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 100));
  CHECK_EQ(dsTimedClockAccumulate(owner, 100000), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempo(owner, 200000, 240), DS_TIMED_CLOCK_BUSY);
  CHECK(owner.tempoPending); CHECK_EQ(owner.clock->lastMicros, 100000u);
  CHECK_EQ(dsTimedClockSetTempo(owner, 200000, 241), DS_TIMED_CLOCK_INVALID);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  for (unsigned i = 0; i < 9; ++i) {
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK_EQ(dsTimedClockSetTempo(owner, 200000, 240), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(owner.clock->lastMicros, 200000u); CHECK_EQ(owner.pending, 10);
  for (unsigned i = 0; i < 10; ++i) {
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK_EQ(dsTimedClockSetTempo(owner, 200000, 240), DS_TIMED_CLOCK_READY);
  CHECK(!owner.tempoPending); CHECK(owner.clock->tempo == 240.0);
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_matches_constant_tempo_under_backpressure_and_wrap) {
  linn::reset();
  DsPulseTimeInterval slots[3] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  uint32_t start = 0xffff0000u, now = start, seed = 8971, emitted = 0;
  CHECK(dsTimedClockInit(owner, clock, slots, 3, start, 120, 100));
  for (unsigned i = 0; i < 200; ++i) {
    seed = seed * 1664525u + 1013904223u;
    now += 1000u + ((seed >> 8) % 10000u);
    DsTimedClockResult result = dsTimedClockAccumulate(owner, now);
    while (result == DS_TIMED_CLOCK_BUSY) {
      bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
      CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
      CHECK(available); ++emitted;
      CHECK_EQ(timestamp, (uint32_t)(start + ((uint64_t)emitted * 60000000u + 5759u) / 5760u));
      CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
      result = dsTimedClockAccumulate(owner, now);
    }
    CHECK_EQ(result, DS_TIMED_CLOCK_READY);
    if ((seed & 1u) && owner.pending) {
      bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
      CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
      CHECK(available); ++emitted;
      CHECK_EQ(timestamp, (uint32_t)(start + ((uint64_t)emitted * 60000000u + 5759u) / 5760u));
      CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
    }
  }
  while (owner.pending) {
    bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); ++emitted;
    CHECK_EQ(timestamp, (uint32_t)(start + ((uint64_t)emitted * 60000000u + 5759u) / 5760u));
    CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK_EQ(emitted, (uint32_t)((uint64_t)(now - start) * 5760u / 60000000u));
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_drains_recoverable_backlog_before_retry) {
  linn::reset();
  DsPulseTimeInterval slots[2] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 2, 0, 120, 10));
  CHECK_EQ(dsTimedClockAccumulate(owner, 100000), DS_TIMED_CLOCK_READY);
  CHECK_EQ(owner.pending, 9);
  CHECK_EQ(dsTimedClockAccumulate(owner, 200000), DS_TIMED_CLOCK_BUSY);
  CHECK(!owner.fault); CHECK_EQ(owner.clock->lastMicros, 100000u);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  for (unsigned i = 0; i < 9; ++i) {
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK_EQ(dsTimedClockAccumulate(owner, 200000), DS_TIMED_CLOCK_READY);
  CHECK_EQ(owner.pending, 10);
  CHECK(dsTimedClockAbort(owner));
}

TEST(ds_timed_clock_matches_fractional_tempo_across_intervals) {
  linn::reset();
  DsPulseTimeInterval slots[4] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  const double tempo = 123.456;
  uint32_t now = 0, emitted = 0;
  CHECK(dsTimedClockInit(owner, clock, slots, 4, 0, tempo, 100));
  for (unsigned i = 0; i < 200; ++i) {
    now += 7311u;
    DsTimedClockResult result = dsTimedClockAccumulate(owner, now);
    while (result == DS_TIMED_CLOCK_BUSY) {
      bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
      CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
      CHECK(available); ++emitted;
      uint64_t threshold = (uint64_t)emitted * 60000000u;
      CHECK((uint64_t)((double)timestamp * tempo * 48.0) >= threshold);
      CHECK(timestamp && (uint64_t)((double)(timestamp - 1u) * tempo * 48.0) < threshold);
      CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
      result = dsTimedClockAccumulate(owner, now);
    }
    CHECK_EQ(result, DS_TIMED_CLOCK_READY);
  }
  while (owner.pending) {
    bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
    CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
    CHECK(available); ++emitted;
    uint64_t threshold = (uint64_t)emitted * 60000000u;
    CHECK((uint64_t)((double)timestamp * tempo * 48.0) >= threshold);
    CHECK(timestamp && (uint64_t)((double)(timestamp - 1u) * tempo * 48.0) < threshold);
    CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  }
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_advances_one_pulse_before_tempo_automation) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 1000, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(owner.pending, 0); CHECK_EQ(owner.clock->lastMicros, 1000u);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK(!reached); CHECK_EQ(owner.pending, 1); CHECK_EQ(owner.clock->lastMicros, 10417u);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(dsTimedClockSetTempo(owner, 10417, 240), DS_TIMED_CLOCK_BUSY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 10417u);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempo(owner, 10417, 240), DS_TIMED_CLOCK_READY);
  uint32_t emitted = 1, second = 0;
  unsigned iterations = 0;
  do {
    DsTimedClockResult result = dsTimedClockAdvanceBoundary(owner, 100000, reached);
    CHECK_EQ(result, DS_TIMED_CLOCK_READY);
    if (result != DS_TIMED_CLOCK_READY) break;
    if (owner.pending) {
      CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
      CHECK(available); ++emitted;
      if (emitted == 2) second = timestamp;
      CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
    }
  } while (!reached && ++iterations < 100u);
  CHECK(reached);
  CHECK_EQ(second, 15626u);
  CHECK_EQ(emitted, 18u);
  CHECK_EQ(owner.clock->lastMicros, 100000u);
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_reports_a_pulse_exactly_at_the_horizon) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsTimedClock owner = {};
  DsInternalClock clock = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(owner.pending, 1);
  CHECK_EQ(dsTimedClockSetTempo(owner, 10417, 240), DS_TIMED_CLOCK_BUSY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 10417u);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempo(owner, 10417, 240), DS_TIMED_CLOCK_READY);
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_borrows_a_quiescent_clock_without_copying_phase) {
  linn::reset();
  DsPulseTimeInterval slots[2] = {};
  DsInternalClock clock = {};
  DsTimedClock owner = {};
  CHECK(dsInternalClockStart(clock, 100, 120));
  ++clock.beatMicros;
  CHECK(!dsTimedClockAttach(owner, clock, slots, 2, 100));
  --clock.beatMicros;
  CHECK(!dsTimedClockInit(owner, clock, slots, 2, 100, 120, 100));
  CHECK(!dsTimedClockAttach(owner, clock, (DsPulseTimeInterval*)&clock, 1, 100));
  CHECK(dsInternalClockAccumulate(clock, 1100, 100));
  uint64_t phase = clock.phase;
  CHECK(dsTimedClockAttach(owner, clock, slots, 2, 100));
  CHECK(owner.clock == &clock); CHECK_EQ(clock.phase, phase); CHECK_EQ(clock.lastMicros, 1100u);
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100100, reached), DS_TIMED_CLOCK_READY);
  CHECK(!reached); CHECK_EQ(clock.lastMicros, 10517u);
  CHECK(!dsTimedClockDetach(owner)); CHECK(clock.started);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, clock.lastMicros, token), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 10517u);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  uint64_t remaining = clock.phase;
  CHECK(dsTimedClockDetach(owner)); CHECK(clock.started); CHECK_EQ(clock.phase, remaining);
  CHECK(dsTimedClockAttach(owner, clock, slots, 2, 100));
  CHECK(dsTimedClockClose(owner)); CHECK(!clock.started);
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(dsInternalClockAccumulate(clock, 100000, 100));
  CHECK(!dsTimedClockAttach(owner, clock, slots, 2, 100));
  CHECK_EQ(clock.phase / 60000000u, 9u);
}

TEST(ds_timed_clock_detects_unowned_time_change_while_attached) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {};
  DsTimedClock owner = {};
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(dsTimedClockAttach(owner, clock, slots, 1, 100));
  clock.lastMicros = 1;
  CHECK_EQ(dsTimedClockAccumulate(owner, 2), DS_TIMED_CLOCK_FAULT);
  CHECK(owner.fault);
  CHECK(dsTimedClockAbort(owner)); CHECK(!clock.started);
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(dsTimedClockAttach(owner, clock, slots, 1, 100));
  clock.tempo = 130;
  CHECK_EQ(dsTimedClockAccumulate(owner, 1), DS_TIMED_CLOCK_FAULT);
  CHECK(dsTimedClockAbort(owner)); CHECK(!clock.started);
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(dsTimedClockAttach(owner, clock, slots, 1, 100));
  ++clock.beatMicros;
  CHECK_EQ(dsTimedClockAccumulate(owner, 1), DS_TIMED_CLOCK_FAULT);
  CHECK(dsTimedClockAbort(owner)); CHECK(!clock.started);
}

TEST(ds_timed_clock_attach_preserves_fractional_phase) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {};
  DsTimedClock owner = {};
  CHECK(dsInternalClockStart(clock, 0, 123.456));
  CHECK(dsInternalClockAccumulate(clock, 1001, 100));
  uint64_t phase = clock.phase; double fraction = clock.phaseFraction;
  CHECK(fraction > 0 && fraction < 1);
  CHECK(dsTimedClockAttach(owner, clock, slots, 1, 100));
  CHECK_EQ(clock.phase, phase); CHECK(clock.phaseFraction == fraction);
  CHECK(dsTimedClockDetach(owner)); CHECK(clock.started);
  CHECK_EQ(clock.phase, phase); CHECK(clock.phaseFraction == fraction);
}

TEST(ds_timed_clock_applies_tempo_automation_inside_held_pulse) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {};
  DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK(!reached); CHECK_EQ(owner.pending, 1);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 10417u);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token + 1u, timestamp, 240), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp + 1u, 240), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp, 180), DS_TIMED_CLOCK_READY);
  CHECK(clock.tempo == 180.0); CHECK_EQ(owner.pending, 1);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp, 240), DS_TIMED_CLOCK_READY);
  CHECK(clock.tempo == 240.0); CHECK_EQ(owner.pending, 1);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp, 120), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 15626u);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  CHECK(dsTimedClockClose(owner));
}

TEST(ds_timed_clock_rejects_held_tempo_when_a_command_is_queued) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {};
  DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available);
  CHECK_EQ(dsTimedClockSetTempo(owner, timestamp, 130), DS_TIMED_CLOCK_BUSY);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp, 240), DS_TIMED_CLOCK_INVALID);
  CHECK(clock.tempo == 120.0);
  CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempo(owner, timestamp, 130), DS_TIMED_CLOCK_READY);
  CHECK(clock.tempo == 130.0);
  CHECK(dsTimedClockClose(owner));
}
