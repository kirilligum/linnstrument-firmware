/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

struct DsScratchSharedDispatch { DsVirtualDeadlineSource* clock; DsVirtualPulseSource* pulse; };
static DsTimelineDispatch dsScratchSharedAction(void* context, byte source, uint32_t timestamp, uint64_t token, boolean resume) {
  DsScratchSharedDispatch& action = *(DsScratchSharedDispatch*)context;
  if (source == 0) return dsVirtualDeadlineDispatch(action.clock, source, timestamp, token, resume);
  if (source == 1) return dsVirtualPulseDispatch(action.pulse, source, timestamp, token, resume);
  return DS_TIMELINE_DISPATCH_ERROR;
}

static void dsScratchBindSharedRoute(DsVirtualClockBus& clock, DsVirtualCvCcRoute& route) {
  clock.scratchSharedRoute = &route; clock.scratchMinimum = route.minimum; clock.scratchMaximum = route.maximum;
  clock.scratchChannel = route.channel; clock.scratchControl = route.control;
}

TEST(ds_scratch_shared_clock_and_pulse_can_bind) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock timed = {};
  CHECK(dsTimedClockAttach(timed, engine.runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, timed, 0, 100));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus clock = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &clock));
  CHECK(dsVirtualClockBusInit(clock, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(clock, sink));
  CHECK(dsAsyncEngineAttachVirtualClock(async, clock));
  dsScratchBindSharedRoute(clock, bank.ccRoutes[3]);
  DsVirtualPulseSource pulse = {};
  bool attached = dsVirtualPulseInitCore(pulse, bank, 1, 0, true);
  CHECK(attached);
  if (attached) {
    pulse.scratchSharedClock = &clock;
    CHECK(dsMidiQueueCc(1, 70, 1));
    CHECK_EQ(dsVirtualClockBusBeginHigh(clock, 0, 5000), DS_VCLOCK_BUS_PENDING);
    DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
    for (int i = 0; i < 30 && !clock.highEdgePending; ++i) high = dsVirtualClockBusPoll(clock);
    CHECK(clock.highEdgePending); CHECK_EQ(dsVirtualClockBusPoll(clock), DS_VCLOCK_BUS_PENDING);
    CHECK(!bank.ccRoutes[3].sent); CHECK_EQ(bank.buses[3].voltage, 0);
    linn::drainMidi(); high = dsVirtualClockBusPoll(clock);
    CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK_EQ(bank.buses[3].voltage, 655360);
    CHECK(bank.ccRoutes[3].sent); CHECK_EQ(bank.ccRoutes[3].lastValue, 127); linn::drainMidi();
    CHECK_EQ(dsVirtualPulseTrigger(pulse, 3, 1000, false), DS_TIMELINE_ACCEPTED);
    CHECK(bank.buses[3].pulseActive); linn::drainMidi();
    DsTimelineSource sources[] = {
      {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease},
      {&pulse, dsVirtualPulsePeek, dsVirtualPulseCommit, 1, dsVirtualPulseRelease}
    };
    DsScratchSharedDispatch action = {&deadline, &pulse};
    DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsScratchSharedAction, &action, 0));
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsTimelineService(timeline, 5000);
    CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!bank.buses[3].pulseActive);
    CHECK(!sink.high); CHECK_EQ(bank.ccRoutes[3].lastValue, 0); linn::drainMidi();
    uint32_t when = 0; uint64_t token = 0;
    CHECK_EQ(dsVirtualPulsePeek(&pulse, when, token), DS_TIMELINE_EMPTY);
    CHECK(dsVirtualPulseAdvance(pulse, 5000));
    CHECK_EQ(dsVirtualClockBusAdvance(clock, 5001), DS_VCLOCK_BUS_READY);
    CHECK_EQ(dsVirtualClockBusBeginHigh(clock, 5001, 20000), DS_VCLOCK_BUS_PENDING);
    high = DS_VCLOCK_BUS_PENDING;
    for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(clock);
    CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi();
    CHECK_EQ(dsVirtualPulseTrigger(pulse, 3, 6001, false), DS_TIMELINE_ACCEPTED); linn::drainMidi();
    result = DS_TIMELINE_MORE;
    for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsTimelineService(timeline, 16001);
    CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bank.ccRoutes[3].lastValue, 0);
    CHECK(!sink.high); linn::drainMidi();
    result = DS_TIMELINE_MORE;
    for (int i = 0; i < 30 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsTimelineService(timeline, 25001);
    CHECK_EQ(result, DS_TIMELINE_READY); linn::drainMidi();
    CHECK(dsVirtualCvEventSet(bank, 146, 30, 70002));
    CHECK(dsVirtualCvBankServiceCc(bank, 70002)); linn::drainMidi();
    CHECK_EQ(bank.ccRoutes[3].lastValue, 38);
    CHECK(sink.high); // An arbitrary non-low value also needs shutdown cleanup.
    if (!sink.high) sink.high = true; // Continue cleanup after recording the failure.
    CHECK_EQ(dsVirtualClockBusQuietCc(clock, 70002), DS_TIMELINE_ACCEPTED); linn::drainMidi();
    CHECK_EQ(bank.ccRoutes[3].lastValue, 0);
    CHECK(dsVirtualCvBankSet(bank, 3, 0, 70002));
    CHECK(dsTimelineClose(timeline)); CHECK(dsVirtualPulseClose(pulse));
    bool reopened = dsVirtualPulseInit(pulse, bank, 1, 70002);
    CHECK(!reopened); if (reopened) CHECK(dsVirtualPulseClose(pulse));
  }
  CHECK(dsAsyncEngineDetachVirtualClock(async)); CHECK(dsVirtualClockBusClose(clock));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK(dsAsyncEngineRelease(async)); CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_scratch_shared_clock_blocks_changed_route_during_high) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus clock = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &clock));
  CHECK(dsVirtualClockBusInit(clock, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(clock, sink));
  dsScratchBindSharedRoute(clock, bank.ccRoutes[3]);
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualClockBusBeginHigh(clock, 0, 5000), DS_VCLOCK_BUS_PENDING);
  for (int i = 0; i < 30 && !clock.highEdgePending; ++i) dsVirtualClockBusPoll(clock);
  CHECK(clock.highEdgePending); CHECK_EQ(dsVirtualClockBusPoll(clock), DS_VCLOCK_BUS_PENDING);
  bank.ccRoutes[3].control = 75; linn::drainMidi();
  CHECK_EQ(dsVirtualClockBusPoll(clock), DS_VCLOCK_BUS_FAULT);
  CHECK(midiQueueIsEmpty()); CHECK_EQ(bank.buses[3].voltage, 0);
}

TEST(ds_scratch_shared_clock_blocks_changed_route_during_low) {
  linn::reset();
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus clock = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &clock));
  CHECK(dsVirtualClockBusInit(clock, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(clock, sink));
  dsScratchBindSharedRoute(clock, bank.ccRoutes[3]);
  CHECK_EQ(dsVirtualClockBusBeginHigh(clock, 0, 5000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 30 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(clock);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); linn::drainMidi(); CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsVirtualClockBusLow(&clock, 5000, false), DS_TIMELINE_PENDING);
  bank.ccRoutes[3].control = 75; linn::drainMidi();
  CHECK_EQ(dsVirtualClockBusLow(&clock, 5000, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(midiQueueIsEmpty()); host::clearSerialOutput();
  CHECK_EQ(dsVirtualClockBusQuietCc(clock, 5000), DS_TIMELINE_ACCEPTED); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& output = host::serialOutput(); CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  CHECK_EQ(bank.ccRoutes[3].control, 75); CHECK_EQ(bank.ccRoutes[3].lastValue, 127);
  CHECK(dsVirtualClockBusAbort(clock)); CHECK(clock.scratchSharedRoute == NULL);
}

TEST(ds_scratch_shared_rejects_unowned_permission) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock timed = {};
  CHECK(dsTimedClockAttach(timed, engine.runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, timed, 0, 100));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus clock = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &clock));
  CHECK(dsVirtualClockBusInit(clock, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(clock, sink));
  CHECK(dsAsyncEngineAttachVirtualClock(async, clock));
  dsScratchBindSharedRoute(clock, bank.ccRoutes[3]);
  DsVirtualPulseSource pulse = {};
  bool attached = dsVirtualPulseInit(pulse, bank, 1, 0);
  CHECK(!attached);
  if (attached) CHECK(dsVirtualPulseClose(pulse));
  CHECK(dsAsyncEngineDetachVirtualClock(async)); CHECK(dsVirtualClockBusClose(clock));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK(dsAsyncEngineRelease(async)); CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_shared_cc_route_change_is_fenced_before_any_output) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock timed = {}; CHECK(dsTimedClockAttach(timed, engine.runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, timed, 0, 100));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus clock = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &clock));
  CHECK(dsVirtualClockBusInit(clock, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(clock, sink));
  CHECK(dsAsyncEngineAttachVirtualClock(async, clock)); CHECK(clock.scratchSharedRoute == &bank.ccRoutes[3]);
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route)); // An unchanged configuration is safe.
  int filled = 0; while (filled < 2048 && dsMidiQueueCc(1, 1, 1)) ++filled;
  CHECK(filled > 0); CHECK(filled < 2048);
  CHECK_EQ(dsClockCcEmit(sink, 0, true, false), DS_TIMELINE_PENDING); CHECK(sink.pending);
  linn::drainMidi(); CHECK(midiQueueIsEmpty());
  CHECK(!dsVirtualCvBankServiceCc(bank, 50000)); CHECK(midiQueueIsEmpty()); CHECK(!sink.sent);
  CHECK(dsClockCcCancelPending(sink));
  DsVirtualCvCcRoute changed = bank.ccRoutes[3]; changed.control = 75;
  CHECK(!dsVirtualCvBankSetCcRoute(bank, 3, changed));
  CHECK_EQ(bank.ccRoutes[3].control, 74);
  bank.ccRoutes[3].control = 75; // Simulate corruption of a pinned route.
  CHECK(!dsVirtualCvBankServiceCc(bank, 50000)); CHECK(midiQueueIsEmpty()); CHECK(!sink.sent);
  bank.ccRoutes[3].control = 74;
  CHECK(dsAsyncEngineDetachVirtualClock(async)); CHECK(dsVirtualClockBusClose(clock));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK(dsAsyncEngineRelease(async)); CHECK(dsEngineDetachVirtualCv(engine));
}
