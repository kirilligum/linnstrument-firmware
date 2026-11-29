/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

TEST(ds_virtual_clock_bus_cc_edges_wait_for_queue_and_preserve_order) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127));
  CHECK(dsVirtualClockBusBindCc(owner, sink));
  CHECK(!dsClockCcClose(sink));
  CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 5000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 20 && !owner.highEdgePending; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_PENDING); CHECK(owner.highEdgePending); CHECK_EQ(bus.voltage, 0);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_PENDING); CHECK(sink.pending);
  CHECK(!dsVirtualClockBusAbort(owner));
  linn::drainMidi();
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY); CHECK_EQ(bus.voltage, 655360);
  CHECK(!dsVirtualClockBusAbort(owner));
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  CHECK_EQ(dsTimelineService(timeline, 5000), DS_TIMELINE_WAIT);
  CHECK(sink.pending); CHECK_EQ(bus.voltage, 655360);
  linn::drainMidi();
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 5000);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bus.voltage, 0); CHECK(!sink.high);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 60, 100, 0xb1, 74, 127, 0xb1, 74, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualClockBusClose(owner));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_stop_retries_and_reuses_heap) {
  linn::reset();
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource source = {};
  CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, source));
  DsVirtualDeadlineSource competing = {}; DsVirtualClockBus competingOwner = {};
  CHECK(!dsVirtualDeadlineInit(competing, queue, 1, dsVirtualClockBusLow, &competingOwner));
  CHECK(!dsVirtualClockQueueClose(queue));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 10000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK_EQ(queue.count, 1u); linn::drainMidi(); host::clearSerialOutput();
  DsVirtualClockStopTask task = {};
  queue.deadlineOwner = NULL; CHECK(!dsVirtualClockStopBegin(task, owner, 5000));
  CHECK_EQ(queue.now, 0u); queue.deadlineOwner = &source;
  sink.control = 128; CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK_EQ(queue.now, 0u); sink.control = 74;
  bus.pulseActive = true; CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK_EQ(queue.now, 0u); bus.pulseActive = false;
  sink.sent = false; CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK_EQ(queue.now, 0u); sink.sent = true;
  sink.lastTime = 6000; CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK_EQ(queue.now, 0u); sink.lastTime = 0;
  source.reported = true; CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK_EQ(queue.now, 0u); source.reported = false;
  CHECK(!dsVirtualClockStopBegin(task, owner, 10000));
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualDeadlinePeek(&source, timestamp, token), DS_TIMELINE_ITEM);
  uint64_t oldToken = token;
  CHECK(!dsVirtualClockStopBegin(task, owner, 5000)); CHECK(dsVirtualDeadlineRelease(&source, token));
  CHECK(dsVirtualClockStopBegin(task, owner, 5000));
  CHECK_EQ(dsVirtualDeadlinePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_BUSY);
  bool available = false; uint32_t root = 0;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, root), DS_VCLOCK_ROOT_BUSY);
  DsVirtualDeadlineSource other = {}; DsVirtualClockBus otherOwner = {};
  CHECK(!dsVirtualDeadlineInit(other, queue, 1, dsVirtualClockBusLow, &otherOwner));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 5000, 10), DS_VCLOCK_QUEUE_INVALID);
  bool expired = false; CHECK_EQ(dsVirtualClockQueueService(queue, 5000, true, expired, root), DS_VCLOCK_QUEUE_INVALID);
  CHECK(!dsVirtualClockQueueClose(queue));
  DsVirtualClockQueueAsync operation = {};
  CHECK_EQ(dsVirtualClockAsyncSchedule(operation, queue, 5000, 10), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncService(operation, queue, 5000, true), DS_VCLOCK_ASYNC_INVALID);
  operation.queue = &queue;
  CHECK_EQ(dsVirtualClockAsyncPoll(operation, expired, root), DS_VCLOCK_ASYNC_INVALID);
  CHECK(!dsVirtualClockAsyncAbort(operation)); operation.queue = NULL;
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 5000, 100), DS_VCLOCK_BUS_INVALID);
  CHECK(!dsVirtualClockBusClose(owner)); CHECK(!dsVirtualDeadlineAbort(source));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_PENDING);
  CHECK(sink.pending); CHECK(sink.high); CHECK_EQ(queue.count, 1u); CHECK_EQ(bus.voltage, 655360);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_ACCEPTED); CHECK(!task.active);
  CHECK_EQ(queue.count, 0u); CHECK_EQ(bus.voltage, 0); CHECK(!sink.high);
  CHECK_EQ(dsVirtualDeadlinePeek(&source, timestamp, token), DS_TIMELINE_EMPTY);
  CHECK(!dsVirtualDeadlineRelease(&source, oldToken)); CHECK_EQ(source.serial, oldToken + 2);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0}; const std::vector<uint8_t>& output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 5001), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 5001, 10000), DS_VCLOCK_BUS_PENDING);
  high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi();
  CHECK(dsVirtualClockStopBegin(task, owner, 5002));
  CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  CHECK(dsVirtualClockBusClose(owner)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(source)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_stop_cancels_pending_low_safely) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource source = {};
  CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner)); CHECK(dsVirtualClockBusInit(owner, bus, source));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 10000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi();
  DsVirtualClockStopTask task = {}; CHECK(dsVirtualClockStopBegin(task, owner, 10));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_PENDING);
  owner.stopOwner = NULL; queue.stopOwner = NULL;
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 10), DS_VCLOCK_BUS_INVALID);
  CHECK(!dsVirtualClockBusAbort(owner));
  owner.stopOwner = &task; queue.stopOwner = &task;
  source.stopOwner = NULL; queue.stopOwner = NULL; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualDeadlinePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_BUSY);
  CHECK(!dsVirtualDeadlineAbort(source)); source.stopOwner = &task; queue.stopOwner = &task;
  CHECK(!dsVirtualClockStopCancel(task, false)); CHECK(dsVirtualClockStopCancel(task, true));
  CHECK(owner.fault); CHECK(source.fault); CHECK(queue.fault); CHECK(!sink.pending); CHECK(sink.high); linn::drainMidi();
  CHECK_EQ(dsVirtualClockBusQuietCc(owner, 11), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineAbort(source)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_stop_rejects_changed_heap) {
  for (byte trial = 0; trial < 4; ++trial) {
    linn::reset();
    byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
    CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
    DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
    DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource source = {};
    CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner)); CHECK(dsVirtualClockBusInit(owner, bus, source));
    DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
    CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 10000), DS_VCLOCK_BUS_PENDING);
    DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
    for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
    CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi();
    DsVirtualClockStopTask task = {}; CHECK(dsVirtualClockStopBegin(task, owner, 10));
    CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_PENDING);
    if (trial == 3) queue.deadlineOwner = NULL;
    else if (trial == 2) queue.stopOwner = NULL;
    else if (trial) queue.drainInclusive = !queue.drainInclusive;
    else queue.count = 0;
    CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(task.fault); CHECK(owner.fault);
    CHECK(!dsVirtualClockStopCancel(task, true)); CHECK(!dsVirtualClockStopAbandon(task, true, false));
    // Model an independently quieted output before abandoning corrupt state.
    if (trial == 3) queue.deadlineOwner = &source;
    if (trial == 2) queue.stopOwner = &task;
    sink.high = false; dsVirtualCvBusGate(bus, false);
    CHECK(dsVirtualClockStopAbandon(task, true, true)); CHECK(!sink.pending); CHECK(queue.fault);
    CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsClockCcClose(sink));
    CHECK(dsVirtualDeadlineAbort(source)); CHECK(dsVirtualClockQueueClose(queue)); linn::drainMidi();
  }
}

TEST(ds_virtual_clock_stop_requires_quiet_on_route_change) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource source = {};
  CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner)); CHECK(dsVirtualClockBusInit(owner, bus, source));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 10000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi(); host::clearSerialOutput();
  DsVirtualClockStopTask task = {}; CHECK(dsVirtualClockStopBegin(task, owner, 10));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_PENDING);
  sink.control = 75;
  CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_DISPATCH_ERROR); CHECK(owner.fault); CHECK(task.fault);
  CHECK(!dsVirtualClockStopCancel(task, true)); CHECK(!dsVirtualClockStopAbandon(task, true, false));
  // Model an independently quieted output before abandoning corrupt state.
  sink.high = false; dsVirtualCvBusGate(bus, false);
  CHECK(dsVirtualClockStopAbandon(task, true, true)); CHECK(!sink.pending); CHECK(queue.fault);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineAbort(source));
  CHECK(dsVirtualClockQueueClose(queue)); linn::drainMidi();
  const uint8_t expected[] = {0xb0, 70, 1}; const std::vector<uint8_t>& output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_virtual_clock_stop_inactive_source_ignores_stale_context) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualDeadlineSource source = {}; source.output = dsVirtualClockBusLow; source.context = (void*)1;
  uint32_t timestamp = 0; uint64_t token = 0;
  CHECK(!dsVirtualDeadlineAbort(source)); CHECK(!dsVirtualDeadlineClose(source));
  CHECK_EQ(dsVirtualDeadlinePeek(&source, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
  DsVirtualClockBus owner = {};
  CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockStopTask stop = {};
  source.stopOwner = &stop; CHECK(!dsVirtualClockBusInit(owner, bus, source)); source.stopOwner = NULL;
  queue.stopOwner = &stop; CHECK(!dsVirtualClockBusInit(owner, bus, source)); queue.stopOwner = NULL;
  queue.deadlineOwner = NULL; CHECK(!dsVirtualClockBusInit(owner, bus, source)); queue.deadlineOwner = &source;
  CHECK(dsVirtualDeadlineAbort(source)); CHECK(queue.fault);
  DsVirtualDeadlineSource other = {};
  CHECK(!dsVirtualDeadlineInit(other, queue, 1, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_stop_wraps_timestamp) {
  linn::reset();
  const uint32_t start = 0xfffffff0u;
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, start));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource source = {};
  CHECK(dsVirtualDeadlineInit(source, queue, 0, dsVirtualClockBusLow, &owner)); CHECK(dsVirtualClockBusInit(owner, bus, source));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, start, 64), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY);
  DsVirtualClockStopTask task = {}; CHECK(!dsVirtualClockStopBegin(task, owner, 48));
  CHECK(dsVirtualClockStopBegin(task, owner, 16));
  owner.stopOwner = NULL; CHECK(!dsVirtualClockBusAbort(owner)); owner.stopOwner = &task;
  CHECK_EQ(dsVirtualClockStopPoll(task), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(queue.now, 16u); CHECK_EQ(queue.count, 0u); CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualClockBusClose(owner)); CHECK(dsVirtualDeadlineClose(source)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_quiets_cc_before_abort) {
  for (byte trial = 0; trial < 2; ++trial) {
    linn::reset();
    byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
    CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
    DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
    DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
    CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
    CHECK(dsVirtualClockBusInit(owner, bus, deadline));
    DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
    if (trial) CHECK(dsMidiQueueNote(true, 60, 100, 1));
    CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 5000), DS_VCLOCK_BUS_PENDING);
    DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
    for (byte i = 0; i < 20 && !owner.highEdgePending; ++i) high = dsVirtualClockBusPoll(owner);
    CHECK(owner.highEdgePending);
    high = dsVirtualClockBusPoll(owner);
    if (trial) {
      CHECK_EQ(high, DS_VCLOCK_BUS_PENDING); CHECK(sink.pending); CHECK(!sink.high);
      CHECK_EQ(dsVirtualClockBusQuietCc(owner, 100), DS_TIMELINE_ACCEPTED); CHECK(!sink.pending);
    }
    else {
      CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high);
      CHECK_EQ(dsVirtualClockBusQuietCc(owner, 100), DS_TIMELINE_PENDING);
      CHECK(!dsVirtualClockBusAbort(owner));
      CHECK_EQ(dsVirtualClockBusQuietCc(owner, 101), DS_TIMELINE_DISPATCH_ERROR);
      linn::drainMidi();
      CHECK_EQ(dsVirtualClockBusQuietCc(owner, 100), DS_TIMELINE_ACCEPTED); CHECK(!sink.high);
    }
    CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsClockCcClose(sink));
    CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
    linn::drainMidi();
    const uint8_t expectedLow[] = {0xb1, 74, 127, 0xb1, 74, 0};
    const uint8_t expectedCancelled[] = {0x90, 60, 100};
    const uint8_t* expected = trial ? expectedCancelled : expectedLow;
    size_t count = trial ? sizeof(expectedCancelled) : sizeof(expectedLow);
    std::vector<uint8_t> out = host::serialOutput(); CHECK_EQ(out.size(), count);
    for (size_t i = 0; i < out.size() && i < count; ++i) CHECK_EQ(out[i], expected[i]);
  }
}

TEST(ds_virtual_clock_bus_preserves_overlapping_pulse_expirations) {
  linn::reset();
  byte memory[24] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus);
  DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 200), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(bus.voltage, 0);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK_EQ(bus.voltage, 655360); CHECK(!bus.pulseActive);
  uint32_t reservedTime = 0; uint64_t reservedToken = 0;
  CHECK_EQ(dsVirtualDeadlinePeek(&deadline, reservedTime, reservedToken), DS_TIMELINE_ITEM);
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_INVALID);
  CHECK(dsVirtualDeadlineRelease(&deadline, reservedToken));
  bool expired = false; uint32_t ignored = 0;
  CHECK_EQ(dsVirtualClockQueueService(queue, 100, true, expired, ignored), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired); CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 100, 200), DS_VCLOCK_BUS_PENDING);
  high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(owner);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK_EQ(queue.count, 2u);
  DsTimelineSource source = {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsVirtualDeadlineDispatch, &deadline, 0));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 200);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bus.voltage, 0); CHECK_EQ(queue.count, 1u);
  result = DS_TIMELINE_MORE;
  for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 300);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bus.voltage, 0); CHECK_EQ(queue.count, 0u);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualClockBusClose(owner));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_reports_full_without_losing_existing_pulse) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 200), DS_VCLOCK_BUS_FULL);
  CHECK_EQ(queue.count, 1u); CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_lowers_existing_high_on_heap_fault) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY); CHECK_EQ(bus.voltage, 655360);
  queue.fault = true;
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 200), DS_VCLOCK_BUS_FAULT);
  CHECK_EQ(bus.voltage, 0); CHECK(owner.fault);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

static bool dsVirtualClockBusFailRead(void*, uint32_t, byte*, uint16_t) { return false; }
static bool dsVirtualClockBusFailWrite(void*, uint32_t, const byte*, uint16_t) { return false; }

TEST(ds_virtual_clock_bus_never_raises_on_failed_timer_write) {
  linn::reset();
  byte context = 0; DsStoreDevice device = {&context, dsVirtualClockBusFailRead, dsVirtualClockBusFailWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus);
  DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_FAULT);
  CHECK_EQ(bus.voltage, 0); CHECK(owner.fault); CHECK(queue.fault);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

struct DsClockBusMutatingStore { byte bytes[8]; DsVirtualClockBus* owner; DsVirtualDeadlineSource* source; DsClockCcSink* sink; bool corruptRead, corruptWrite, corruptSource, corruptSink; };
static bool dsClockBusMutatingRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsClockBusMutatingStore& store = *(DsClockBusMutatingStore*)raw;
  if (offset || size != sizeof(store.bytes)) return false;
  memcpy(out, store.bytes, size); if (store.corruptRead) ++store.owner->last;
  if (store.corruptSource) store.source->queue = NULL;
  return true;
}
static bool dsClockBusMutatingWrite(void* raw, uint32_t offset, const byte* data, uint16_t size) {
  DsClockBusMutatingStore& store = *(DsClockBusMutatingStore*)raw;
  if (offset || size != sizeof(store.bytes)) return false;
  memcpy(store.bytes, data, size); if (store.corruptWrite) ++store.owner->last; return true;
}

static bool dsClockBusCorruptSinkWrite(void* raw, uint32_t offset, const byte* data, uint16_t size) {
  DsClockBusMutatingStore& store = *(DsClockBusMutatingStore*)raw;
  if (offset || size != sizeof(store.bytes)) return false;
  memcpy(store.bytes, data, size);
  if (store.corruptSink) store.sink->channel = 0;
  return true;
}

TEST(ds_virtual_clock_bus_restores_cc_sink_after_storage_mutation) {
  linn::reset();
  DsVirtualClockBus owner = {}; DsClockCcSink sink = {}; DsClockBusMutatingStore store = {};
  store.owner = &owner; store.sink = &sink; store.corruptSink = true;
  DsStoreDevice device = {&store, dsClockBusMutatingRead, dsClockBusCorruptSinkWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(owner, sink));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_FAULT);
  CHECK_EQ(sink.channel, 2); CHECK(!sink.sent); CHECK(midiQueueIsEmpty()); CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_faults_if_storage_mutates_its_owner) {
  linn::reset();
  DsVirtualClockBus owner = {}; DsClockBusMutatingStore store = {}; store.owner = &owner; store.corruptWrite = true;
  DsStoreDevice device = {&store, dsClockBusMutatingRead, dsClockBusMutatingWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_FAULT);
  CHECK(owner.fault); CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_advance_faults_on_callback_owner_mutation) {
  linn::reset();
  DsVirtualClockBus owner = {}; DsClockBusMutatingStore store = {}; store.owner = &owner;
  DsStoreDevice device = {&store, dsClockBusMutatingRead, dsClockBusMutatingWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY); CHECK_EQ(bus.voltage, 655360);
  store.corruptRead = true;
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 50), DS_VCLOCK_BUS_FAULT);
  CHECK(owner.fault); CHECK_EQ(owner.last, 0u); CHECK_EQ(bus.voltage, 0); CHECK_EQ(queue.now, 0u);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_advance_restores_source_after_callback_mutation) {
  linn::reset();
  DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  DsClockBusMutatingStore store = {}; store.owner = &owner; store.source = &deadline;
  DsStoreDevice device = {&store, dsClockBusMutatingRead, dsClockBusMutatingWrite, 0, 8};
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus);
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0, 100), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY);
  store.corruptSource = true;
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 50), DS_VCLOCK_BUS_FAULT);
  CHECK(owner.fault); CHECK(deadline.queue == &queue); CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

struct DsClockBusTimelineHighs { byte next; };
static DsTimelineProbe dsClockBusTimelineHighPeek(void* raw, uint32_t& timestamp, uint64_t& token) {
  DsClockBusTimelineHighs& highs = *(DsClockBusTimelineHighs*)raw;
  if (highs.next == 2) return DS_TIMELINE_EMPTY;
  timestamp = highs.next ? 250 : 100; token = highs.next + 1;
  return DS_TIMELINE_ITEM;
}
static bool dsClockBusTimelineHighCommit(void* raw, uint64_t token) {
  DsClockBusTimelineHighs& highs = *(DsClockBusTimelineHighs*)raw;
  if (highs.next >= 2 || token != highs.next + 1u) return false;
  ++highs.next; return true;
}
struct DsClockBusTimelineAction {
  DsVirtualClockBus* bus; DsVirtualDeadlineSource* deadline;
  byte count; uint32_t timestamps[4]; int32_t voltages[4];
};
static DsTimelineDispatch dsClockBusTimelineDispatch(void* raw, byte source, uint32_t timestamp,
                                                     uint64_t token, bool resume) {
  DsClockBusTimelineAction& action = *(DsClockBusTimelineAction*)raw;
  if (!source) {
    DsTimelineDispatch result = dsVirtualDeadlineDispatch(action.deadline, source, timestamp, token, resume);
    if (!resume && result != DS_TIMELINE_DISPATCH_ERROR && action.count < 4) {
      action.timestamps[action.count] = timestamp;
      action.voltages[action.count++] = action.bus->bus->voltage;
    }
    return result;
  }
  if (source != 1) return DS_TIMELINE_DISPATCH_ERROR;
  if (!resume) {
    if (dsVirtualClockBusAdvance(*action.bus, timestamp) != DS_VCLOCK_BUS_READY ||
        dsVirtualClockBusBeginHigh(*action.bus, timestamp, 200) != DS_VCLOCK_BUS_PENDING)
      return DS_TIMELINE_DISPATCH_ERROR;
  }
  DsVirtualClockBusResult result = dsVirtualClockBusPoll(*action.bus);
  if (result == DS_VCLOCK_BUS_PENDING) return DS_TIMELINE_PENDING;
  if (result != DS_VCLOCK_BUS_READY || action.count >= 4) return DS_TIMELINE_DISPATCH_ERROR;
  action.timestamps[action.count] = timestamp;
  action.voltages[action.count++] = action.bus->bus->voltage;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_virtual_clock_bus_advance_does_not_skip_due_deadlines) {
  linn::reset();
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0xfffffff0u));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  CHECK_EQ(dsVirtualClockBusBeginHigh(owner, 0xfffffff0u, 32), DS_VCLOCK_BUS_PENDING);
  CHECK_EQ(dsVirtualClockBusPoll(owner), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 0), DS_VCLOCK_BUS_READY); CHECK_EQ(queue.now, 0u);
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 16), DS_VCLOCK_BUS_DUE); CHECK_EQ(queue.now, 0u);
  CHECK_EQ(dsVirtualClockBusAdvance(owner, 17), DS_VCLOCK_BUS_DUE); CHECK_EQ(queue.now, 0u);
  CHECK_EQ(bus.voltage, 655360); CHECK_EQ(queue.count, 1u);
  CHECK(dsVirtualClockBusAbort(owner)); CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_bus_interleaves_highs_and_lows_on_one_timeline) {
  linn::reset();
  byte memory[24] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualCvBus bus = {}; dsVirtualCvBusInit(bus); DsVirtualClockBus owner = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &owner));
  CHECK(dsVirtualClockBusInit(owner, bus, deadline));
  DsClockBusTimelineHighs highs = {};
  DsTimelineSource sources[2] = {
    {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease},
    {&highs, dsClockBusTimelineHighPeek, dsClockBusTimelineHighCommit, 1}
  };
  DsClockBusTimelineAction action = {&owner, &deadline, 0, {}, {}};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsClockBusTimelineDispatch, &action, 0));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineService(timeline, 500);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.count, 4);
  const uint32_t times[] = {100, 250, 300, 450};
  const int32_t levels[] = {655360, 655360, 0, 0};
  for (byte i = 0; i < 4; ++i) { CHECK_EQ(action.timestamps[i], times[i]); CHECK_EQ(action.voltages[i], levels[i]); }
  CHECK_EQ(queue.count, 0u); CHECK_EQ(bus.voltage, 0);
  CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualClockBusClose(owner));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
}
