/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

struct DsVcaTestStore { byte data[512]; unsigned calls; bool fail; DsVirtualClockQueueAsync* corruptRead; DsVirtualClockQueueAsync* corruptWrite; };
static bool dsVcaRead(void* p, uint32_t at, byte* out, uint16_t n) {
  DsVcaTestStore& s = *(DsVcaTestStore*)p; ++s.calls;
  if (s.corruptRead) s.corruptRead->queue = 0;
  if (s.fail || at > sizeof(s.data) || n > sizeof(s.data) - at) return false;
  memcpy(out, s.data + at, n); return true;
}
static bool dsVcaWrite(void* p, uint32_t at, const byte* in, uint16_t n) {
  DsVcaTestStore& s = *(DsVcaTestStore*)p; ++s.calls;
  if (s.corruptWrite) ++s.corruptWrite->index;
  if (s.fail || at > sizeof(s.data) || n > sizeof(s.data) - at) return false;
  memcpy(s.data + at, in, n); return true;
}

TEST(ds_virtual_clock_async_faults_on_callback_continuation_mutation) {
  linn::reset();
  DsVcaTestStore s = {};
  DsStoreDevice d = {&s, dsVcaRead, dsVcaWrite, 0, sizeof(s.data)};
  DsVirtualClockQueue q = {};
  DsVirtualClockQueueAsync op = {};
  bool expired = false; uint32_t deadline = 123;
  CHECK(dsVirtualClockQueueInit(q, d, 0));
  CHECK_EQ(dsVirtualClockAsyncSchedule(op, q, 0, 10), DS_VCLOCK_ASYNC_PENDING);
  s.corruptWrite = &op;
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_FAULT);
  CHECK(q.fault); CHECK(!q.busy); CHECK(!op.queue); CHECK_EQ(deadline, 123u);
  CHECK(dsVirtualClockQueueClose(q));
  s.corruptWrite = 0;
  CHECK(dsVirtualClockQueueInit(q, d, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 0, 10), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 10, true), DS_VCLOCK_ASYNC_PENDING);
  s.corruptRead = &op;
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_FAULT);
  CHECK(q.fault); CHECK(!q.busy); CHECK(!op.queue); CHECK_EQ(deadline, 123u);
  CHECK(dsVirtualClockQueueClose(q));
}
static DsVirtualClockAsyncResult dsVcaFinish(DsVirtualClockQueueAsync& op, DsVcaTestStore& store,
                                              bool& expired, uint32_t& deadline) {
  DsVirtualClockAsyncResult result;
  unsigned polls = 0;
  bool reported = false;
  uint32_t reportedDeadline = deadline;
  do {
    unsigned before = store.calls;
    result = dsVirtualClockAsyncPoll(op, expired, deadline);
    CHECK(store.calls - before <= 1u);
    CHECK(++polls < 200u);
    if (result == DS_VCLOCK_ASYNC_DUE || (result == DS_VCLOCK_ASYNC_DONE && expired)) {
      CHECK(!reported);
      CHECK(expired);
      reported = true;
      reportedDeadline = deadline;
    }
  } while ((result == DS_VCLOCK_ASYNC_PENDING || result == DS_VCLOCK_ASYNC_DUE) && polls < 200u);
  if (result == DS_VCLOCK_ASYNC_DONE) {
    expired = reported;
    if (reported) deadline = reportedDeadline;
  }
  return result;
}

TEST(ds_virtual_clock_async_matches_synchronous_queue_with_one_io_per_poll) {
  linn::reset();
  DsVcaTestStore a = {}, b = {};
  DsStoreDevice da = {&a, dsVcaRead, dsVcaWrite, 0, sizeof(a.data)};
  DsStoreDevice db = {&b, dsVcaRead, dsVcaWrite, 0, sizeof(b.data)};
  DsVirtualClockQueue sync = {}, async = {};
  DsVirtualClockQueueAsync op = {};
  uint32_t now = 0xfffffff0u, seed = 123;
  CHECK(dsVirtualClockQueueInit(sync, da, now));
  CHECK(dsVirtualClockQueueInit(async, db, now));
  for (unsigned step = 0; step < 500; ++step) {
    seed = seed * 1664525u + 1013904223u;
    bool syncExpired = false, asyncExpired = false;
    uint32_t syncDeadline = 42, asyncDeadline = 42;
    if ((seed & 3u) && sync.count < sync.capacity) {
      uint32_t duration = 1u + ((seed >> 8) % 500u);
      CHECK_EQ(dsVirtualClockQueueSchedule(sync, now, duration), DS_VCLOCK_QUEUE_READY);
      CHECK_EQ(dsVirtualClockAsyncSchedule(op, async, now, duration), DS_VCLOCK_ASYNC_PENDING);
      CHECK(!dsVirtualClockQueueClose(async));
      CHECK_EQ(dsVcaFinish(op, b, asyncExpired, asyncDeadline), DS_VCLOCK_ASYNC_DONE);
      CHECK(!asyncExpired);
    } else {
      now += (seed >> 9) % 50u;
      bool inclusive = (seed & 4u) != 0;
      DsVirtualClockQueueResult sr;
      do {
        sr = dsVirtualClockQueueService(sync, now, inclusive, syncExpired, syncDeadline);
        CHECK_EQ(dsVirtualClockAsyncService(op, async, now, inclusive), DS_VCLOCK_ASYNC_PENDING);
        CHECK_EQ(dsVcaFinish(op, b, asyncExpired, asyncDeadline), DS_VCLOCK_ASYNC_DONE);
        CHECK_EQ(asyncExpired, syncExpired);
        if (syncExpired) CHECK_EQ(asyncDeadline, syncDeadline);
        CHECK(sr == DS_VCLOCK_QUEUE_MORE || sr == DS_VCLOCK_QUEUE_READY);
      } while (sr == DS_VCLOCK_QUEUE_MORE);
    }
    CHECK_EQ(async.count, sync.count);
  }
  CHECK(dsVirtualClockQueueClose(sync));
  CHECK(dsVirtualClockQueueClose(async));
}

TEST(ds_virtual_clock_async_fault_abort_and_early_due) {
  linn::reset();
  DsVcaTestStore s = {};
  DsStoreDevice d = {&s, dsVcaRead, dsVcaWrite, 0, sizeof(s.data)};
  DsVirtualClockQueue q = {};
  DsVirtualClockQueueAsync op = {};
  bool expired = true; uint32_t deadline = 77;
  CHECK(dsVirtualClockQueueInit(q, d, 10));
  CHECK_EQ(dsVirtualClockAsyncSchedule(op, q, 10, 1), DS_VCLOCK_ASYNC_PENDING);
  s.fail = true;
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_FAULT);
  CHECK(expired); CHECK_EQ(deadline, 77u); CHECK(q.fault); CHECK(!q.busy);
  CHECK(dsVirtualClockQueueClose(q));
  s.fail = false;
  CHECK(dsVirtualClockQueueInit(q, d, 10));
  CHECK_EQ(dsVirtualClockAsyncSchedule(op, q, 10, 1), DS_VCLOCK_ASYNC_PENDING);
  CHECK(dsVirtualClockAsyncAbort(op));
  CHECK(q.fault); CHECK(!q.busy);
  CHECK(dsVirtualClockQueueClose(q));
  CHECK(dsVirtualClockQueueInit(q, d, 10));
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 10, 1), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 10, 2), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 11, true), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_DUE);
  CHECK(expired); CHECK_EQ(deadline, 11u);
  s.fail = true;
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_FAULT);
  CHECK(expired); CHECK_EQ(deadline, 11u); CHECK(q.fault);
  CHECK(dsVirtualClockQueueClose(q));
}

TEST(ds_virtual_clock_async_reports_due_before_repair_and_preserves_ties) {
  linn::reset();
  DsVcaTestStore s = {};
  DsStoreDevice d = {&s, dsVcaRead, dsVcaWrite, 0, sizeof(s.data)};
  DsVirtualClockQueue q = {};
  DsVirtualClockQueueAsync op = {};
  bool expired = false;
  uint32_t deadline = 0;
  CHECK(dsVirtualClockQueueInit(q, d, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 0, 10), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 0, 10), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 10, false), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVcaFinish(op, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(!expired);
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 10, 10), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 10, true), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVirtualClockAsyncPoll(op, expired, deadline), DS_VCLOCK_ASYNC_DUE);
  CHECK(expired); CHECK_EQ(deadline, 10u);
  CHECK(q.busy);
  CHECK_EQ(dsVirtualClockQueueSchedule(q, 10, 1), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(dsVcaFinish(op, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(!expired);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 10, true), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVcaFinish(op, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(expired); CHECK_EQ(deadline, 10u);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 10, true), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVcaFinish(op, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(!expired);
  CHECK_EQ(dsVirtualClockAsyncService(op, q, 20, true), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVcaFinish(op, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(expired); CHECK_EQ(deadline, 20u);
  CHECK(dsVirtualClockQueueClose(q));
}

TEST(ds_virtual_clock_async_rejects_aliases_and_competing_operations) {
  linn::reset();
  DsVcaTestStore s = {};
  DsStoreDevice d = {&s, dsVcaRead, dsVcaWrite, 0, sizeof(s.data)};
  DsVirtualClockQueue q = {};
  DsVirtualClockQueueAsync first = {}, second = {};
  bool expired = false;
  uint32_t deadline = 9;
  CHECK(dsVirtualClockQueueInit(q, d, 1));
  CHECK_EQ(dsVirtualClockAsyncSchedule(first, q, 1, 0), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncSchedule(first, q, 1, 10), DS_VCLOCK_ASYNC_PENDING);
  CHECK_EQ(dsVirtualClockAsyncSchedule(second, q, 1, 10), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncService(second, q, 1, true), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncPoll(first, expired, q.count), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncPoll(first, first.polling, deadline), DS_VCLOCK_ASYNC_INVALID);
  CHECK(q.busy);
  CHECK_EQ(dsVcaFinish(first, s, expired, deadline), DS_VCLOCK_ASYNC_DONE);
  CHECK(!q.busy);
  CHECK_EQ(q.count, 1u);
  CHECK(dsVirtualClockQueueClose(q));
}
