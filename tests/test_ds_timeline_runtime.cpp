/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

struct DsTimelineRuntimeTest { byte calls, resumes, cancels; bool pause; };
static DsLatticeAsyncResult dsTimelineRuntimeTestCallback(void* raw, DsLattice&, DsLatticePart,
    bool, uint64_t, bool resume) {
  DsTimelineRuntimeTest& test = *(DsTimelineRuntimeTest*)raw;
  ++test.calls;
  if (resume) ++test.resumes;
  if (test.pause) { test.pause = false; return DS_LATTICE_ASYNC_PENDING; }
  return DS_LATTICE_ASYNC_READY;
}
static void dsTimelineRuntimeTestCancel(void* raw) { ++((DsTimelineRuntimeTest*)raw)->cancels; }

TEST(ds_timeline_runtime_holds_pulse_until_async_work_finishes) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsTimelineRuntimeTest test = {};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsTimelineRuntimeTestCallback, dsTimelineRuntimeTestCancel, &test));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {};
  CHECK(!dsTimelineRuntimeAttach(bridge, task, clock, 8, 2));
  CHECK(dsTimelineRuntimeAttach(bridge, task, clock, 0, 2));
  CHECK(!dsAsyncRuntimeService(task, 0, 1, 2, 1));
  CHECK(!dsAsyncRuntimeRelease(task));
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(clock.pending, 1);
  test.pause = true;
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_WAIT);
  CHECK_EQ(clock.pending, 1); CHECK(task.continuation.active);
  CHECK(!dsTimelineRuntimeDetach(bridge));
  CHECK(!dsTimelineRuntimeStop(bridge, timeline, true));
  DsTimelineResult result = DS_TIMELINE_WAIT;
  for (int i = 0; i < 100 && result == DS_TIMELINE_WAIT; ++i)
    result = dsTimelineServiceAtClockHorizon(timeline, clock, 10417);
  CHECK_EQ(result, DS_TIMELINE_MORE); CHECK_EQ(clock.pending, 0);
  CHECK_EQ(runtime.lattice.transport, 1u); CHECK_EQ(test.resumes, 1);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimelineRuntimeDetach(bridge));
  CHECK(!clock.active); runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeRelease(task)); CHECK_EQ(test.cancels, 0);
}

TEST(ds_timeline_runtime_abort_cancels_pending_work_and_faults_runtime) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsTimelineRuntimeTest test = {};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsTimelineRuntimeTestCallback, dsTimelineRuntimeTestCancel, &test));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, task, clock, 0, 2));
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_WAIT);
  CHECK(dsTimelineRuntimeAbort(bridge)); CHECK(runtime.fault); CHECK(runtime.notes.panic);
  CHECK_EQ(test.cancels, 1); CHECK(!clock.active); CHECK(dsTimelineAbort(timeline));
}

TEST(ds_timeline_runtime_ordered_stop_discards_future_without_fault) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsTimelineRuntimeTest test = {};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsTimelineRuntimeTestCallback, dsTimelineRuntimeTestCancel, &test));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, task, clock, 0, 2));
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK(!dsTimelineRuntimeStop(bridge, timeline, true)); CHECK(timeline.active); CHECK(clock.active);
  CHECK(dsSystemBeatClose(beat));
  CHECK_EQ(clock.pending, 1); CHECK(!dsTimelineRuntimeStop(bridge, timeline, false));
  task.timelineDependent = &clock; CHECK(!dsTimelineRuntimeStop(bridge, timeline, true)); task.timelineDependent = NULL;
  task.continuation.active = true; CHECK(!dsTimelineRuntimeStop(bridge, timeline, true)); task.continuation.active = false;
  CHECK(timeline.active); CHECK(clock.active); CHECK_EQ(clock.pending, 1); CHECK(!runtime.fault);
  CHECK(dsTimelineRuntimeStop(bridge, timeline, true));
  CHECK(!timeline.active); CHECK(!clock.active); CHECK(!runtime.clock.started);
  CHECK(!bridge.active); CHECK(!task.timelineOwned); CHECK(!task.timelineClock);
  CHECK(!runtime.fault); CHECK(!runtime.lattice.fault); CHECK(!runtime.notes.panic); CHECK_EQ(test.cancels, 0);
  CHECK(dsInternalClockStart(runtime.clock, 20000, 120));
  runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(task));
}

TEST(ds_timeline_runtime_stop_for_surface_restarts_at_stop_timestamp) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsTimelineRuntimeTest test = {};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsTimelineRuntimeTestCallback, dsTimelineRuntimeTestCancel, &test));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, task, clock, 0, 2));
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  timeline.last = 5000; // The caller has committed its ordered stop at this time.
  CHECK(!dsTimelineRuntimeStopForSurface(bridge, timeline, false));
  clock.expectedTempo = 0;
  CHECK(!dsTimelineRuntimeStopForSurface(bridge, timeline, true));
  CHECK(timeline.active); CHECK(bridge.active); CHECK(runtime.clock.started);
  clock.expectedTempo = 120;
  CHECK(dsTimelineRuntimeStopForSurface(bridge, timeline, true));
  CHECK(runtime.clock.started); CHECK_EQ(runtime.clock.lastMicros, 5000u); CHECK_EQ(runtime.clock.phase, 0u);
  CHECK_EQ(runtime.clock.tempo, 120.0); CHECK(!runtime.fault); CHECK(!task.cancelled);
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeService(task, 5000, 1, 2, 1)); CHECK(!runtime.fault);
  CHECK(dsAsyncRuntimeRelease(task));
}

struct DsTimelineRuntimeTempoTest { DsEngine* engine; bool applied; };
static DsLatticeAsyncResult dsTimelineRuntimeTempoCallback(void* raw, DsLattice&, DsLatticePart,
    bool, uint64_t, bool) {
  DsTimelineRuntimeTempoTest& test = *(DsTimelineRuntimeTempoTest*)raw;
  if (!test.applied) {
    if (dsEngineParamSet(test.engine, DS_TARGET_TEMPO, false, 240) != DS_PARAM_READY)
      return DS_LATTICE_ASYNC_ERROR;
    test.applied = true;
  }
  return DS_LATTICE_ASYNC_READY;
}
static void dsTimelineRuntimeTempoCancel(void*) {}

TEST(ds_timeline_runtime_routes_tempo_automation_through_held_pulse) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsEngine engine = {}; DsAsyncEngine async = {}; DsTimelineRuntimeTempoTest test = {&engine, false};
  CHECK(dsRuntimeInit(engine.runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(async.runtime, engine.runtime, dsTimelineRuntimeTempoCallback,
                           dsTimelineRuntimeTempoCancel, &test));
  engine.asyncEngine = &async;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, async.runtime, clock, 0, 100));
  engine.serviceMicros = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 180), DS_PARAM_ERROR);
  engine.serviceMicros = 0;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 180), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 120), DS_PARAM_READY);
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  engine.serviceMicros = 10416; async.runtime.servicing = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 240), DS_PARAM_ERROR);
  CHECK(engine.runtime.clock.tempo == 120.0); async.runtime.servicing = false;
  engine.serviceMicros = 10417;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 180), DS_PARAM_READY);
  CHECK(engine.runtime.clock.tempo == 180.0);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_MORE);
  CHECK(test.applied); CHECK(engine.runtime.clock.tempo == 240.0);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_READY);
  CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK_EQ(engine.runtime.clock.lastMicros, 15626u);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimelineRuntimeAbort(bridge)); CHECK(!clock.active);
}

struct DsTimelineRuntimeEngineTest { DsEngine* engine; DsTimelineRuntime* bridge; byte edits; };
static DsTimelineDispatch dsTimelineRuntimeEngineAction(void* raw, byte source, uint32_t timestamp,
                                                        uint64_t token, boolean resume) {
  DsTimelineRuntimeEngineTest& test = *(DsTimelineRuntimeEngineTest*)raw;
  test.engine->serviceMicros = timestamp;
  if (!source) return dsTimelineRuntimePulse(test.bridge, source, timestamp, token, resume);
  if (source != 1 || resume || dsEngineParamSet(test.engine, DS_TARGET_TEMPO, false, 240) != DS_PARAM_READY)
    return DS_TIMELINE_DISPATCH_ERROR;
  ++test.edits;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_runtime_coordinator_orders_ui_tempo_and_pulses) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsEngine engine = {}; DsAsyncEngine async = {}; DsTimelineRuntimeTest trace = {};
  CHECK(dsRuntimeInit(engine.runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(async.runtime, engine.runtime, dsTimelineRuntimeTestCallback,
                           dsTimelineRuntimeTestCancel, &trace));
  engine.asyncEngine = &async;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, async.runtime, clock, 0, 100));
  DsTimelineTestSource ui = {}; ui.events[0] = 5000; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineRuntimeEngineTest action = {&engine, &bridge, 0}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineRuntimeEngineAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, 20000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.edits, 1);
  CHECK_EQ(engine.runtime.lattice.transport, 3u); CHECK(engine.runtime.clock.tempo == 240.0);
  CHECK_EQ(engine.runtime.clock.lastMicros, 20000u); CHECK_EQ(clock.pending, 0);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimelineRuntimeDetach(bridge));
  engine.runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(async.runtime));
}

struct DsTimelineNotePumpAudit { unsigned pumps, begins, services, starts, resumes; };
static bool dsTimelineNotePumpBegin(void* raw) { ++((DsTimelineNotePumpAudit*)raw)->begins; return true; }
static DsLatticeAsyncResult dsTimelineNotePumpStage(void* raw) {
  ++((DsTimelineNotePumpAudit*)raw)->services; return DS_LATTICE_ASYNC_READY;
}
static DsLatticeAsyncResult dsTimelineNotePumpPending(void* raw) {
  DsTimelineNotePumpAudit& c = *(DsTimelineNotePumpAudit*)raw;
  return ++c.pumps == 1 ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_READY;
}
static bool dsTimelineNotePumpQuiet(void*) { return true; }
static DsLatticeAsyncResult dsTimelineNotePumpCallback(void* raw, DsLattice&, DsLatticePart part,
                                                        bool pre, uint64_t, bool resume) {
  DsTimelineNotePumpAudit& c = *(DsTimelineNotePumpAudit*)raw;
  if (part == DS_LATTICE_NOTES && !pre) { if (resume) ++c.resumes; else ++c.starts; }
  return DS_LATTICE_ASYNC_READY;
}
static bool dsTimelineNotePumpAbort(void*) { return true; }
static void dsTimelineNotePumpCancel(void*) {}
TEST(ds_timeline_note_bridge_pump_preserves_held_token_audit) {
  linn::reset();
  uint16_t divisions[DS_LATTICE_PARTS]; byte swings[DS_LATTICE_PARTS];
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) { divisions[i] = 1; swings[i] = 50; }
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsTimelineNotePumpAudit c = {};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsTimelineNotePumpCallback, dsTimelineNotePumpCancel, &c));
  DsAsyncNoteBridge note = {};
  CHECK(dsAsyncNoteBridgeAttach(task, note, dsTimelineNotePumpBegin, dsTimelineNotePumpStage,
                                dsTimelineNotePumpPending, dsTimelineNotePumpQuiet, dsTimelineNotePumpAbort, &c));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, runtime.clock, slots, 1, 1));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, task, clock, 0, 100));
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &bridge, 0));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(clock.pending, 1);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_WAIT);
  CHECK(task.continuation.active); CHECK_EQ(clock.pending, 1); CHECK_EQ(c.begins, 0u);
  DsTimelineResult result = DS_TIMELINE_WAIT;
  for (int i = 0; i < 100 && result == DS_TIMELINE_WAIT; ++i)
    result = dsTimelineServiceAtClockHorizon(timeline, clock, 10417);
  CHECK_EQ(result, DS_TIMELINE_MORE); CHECK_EQ(clock.pending, 0);
  CHECK_EQ(runtime.lattice.transport, 1u); CHECK_EQ(c.begins, 1u); CHECK_EQ(c.starts, 1u); CHECK_EQ(c.resumes, 0u);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, clock, 10417), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimelineRuntimeDetach(bridge)); CHECK(dsAsyncNoteBridgeDetach(note));
  runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(task));
}
