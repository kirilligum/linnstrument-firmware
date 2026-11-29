/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsAsyncRuntimeTest {
  DsAsyncEventTest event;
  DsEventAsyncTask eventTask;
  DsAsyncRuntime* runtimeTask;
  DsEngine* engine;
  byte noteCalls;
  byte chordCalls;
  byte preStarts;
  byte preResumes;
  bool neverFinish;
  bool nestedChecked;
  bool nestedResult;
  bool abortInsideNote;
  byte cancellations;
};

static void dsAsyncRuntimeTestCancel(void* raw) {
  DsAsyncRuntimeTest& test = *(DsAsyncRuntimeTest*)raw;
  ++test.cancellations;
  dsEventAsyncCancel(test.eventTask);
}

static DsLatticeAsyncResult dsAsyncRuntimeTestCallback(void* raw, DsLattice&, DsLatticePart part,
    bool pre, uint64_t, bool resume) {
  DsAsyncRuntimeTest& test = *(DsAsyncRuntimeTest*)raw;
  if (part == DS_LATTICE_NOTES && !pre) {
    ++test.noteCalls;
    if (test.abortInsideNote) {
      dsAsyncRuntimeAbort(*test.runtimeTask);
      return DS_LATTICE_ASYNC_READY;
    }
    if (!test.nestedChecked) {
      test.nestedChecked = true;
      test.nestedResult = dsAsyncRuntimeService(*test.runtimeTask, 10417, 1, 100, 4);
    }
  }
  if (part != DS_LATTICE_CHORD) return DS_LATTICE_ASYNC_READY;
  if (!pre) { ++test.chordCalls; return DS_LATTICE_ASYNC_READY; }
  if (test.neverFinish) return DS_LATTICE_ASYNC_PENDING;
  if (!resume) {
    ++test.preStarts;
    if (!dsEventAsyncBegin(test.eventTask, dsAsyncTestOps(test.event), 2, 3, 1))
      return DS_LATTICE_ASYNC_ERROR;
  }
  else ++test.preResumes;
  DsEventAsyncStatus status = dsEventAsyncService(test.eventTask, *test.engine, 2);
  if (status == DS_EVENT_ASYNC_RUNNING) return DS_LATTICE_ASYNC_PENDING;
  return status == DS_EVENT_ASYNC_DONE ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
}

static bool dsAsyncRuntimeTestInit(DsEngine& engine, DsAsyncRuntime& runtime,
                                   DsAsyncRuntimeTest& test) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  if (!dsRuntimeInit(engine.runtime, 0, 120, divisions, swings)) return false;
  test.engine = &engine;
  test.runtimeTask = &runtime;
  dsAsyncTestInit(test.event);
  dsEventAsyncInit(test.eventTask);
  test.event.present[0] = true;
  test.event.records[0].target = 42;
  test.event.records[0].order = 1;
  test.event.records[0].probability = 100;
  test.event.records[0].operation = DS_PARAM_SET;
  test.event.records[0].value = 7;
  return dsAsyncRuntimeInit(runtime, engine.runtime, dsAsyncRuntimeTestCallback,
                            dsAsyncRuntimeTestCancel, &test);
}

TEST(ds_async_runtime_preserves_pulses_while_events_are_pending) {
  linn::reset();
  DsEngine engine = {};
  DsAsyncRuntime runtime;
  DsAsyncRuntimeTest test = {};
  CHECK(dsAsyncRuntimeTestInit(engine, runtime, test));
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK(dsAsyncRuntimeService(runtime, 10417, 1, 100, 4));
  CHECK(runtime.continuation.active);
  CHECK_EQ(engine.runtime.lattice.transport, 0);
  CHECK_EQ(test.noteCalls, 1);
  CHECK(test.nestedChecked);
  CHECK(!test.nestedResult);
  CHECK(!engine.runtime.fault);
  CHECK_EQ(test.chordCalls, 0);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 60), 1);
  CHECK(dsAsyncRuntimeService(runtime, 20834, 1, 100, 4));
  CHECK_EQ(engine.runtime.clock.phase / DS_CLOCK_QUANTUM, 1);
  CHECK_EQ(test.noteCalls, 1);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 60), 1);
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncRuntimeService(runtime, 20834, 1, 100, 4));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK_EQ(test.preStarts, 1);
  CHECK(test.preResumes > 0);
  CHECK_EQ(test.chordCalls, 1);
  CHECK(test.event.parameter.trace == "S=7");
  CHECK_EQ(engine.runtime.clock.phase / DS_CLOCK_QUANTUM, 1);
  CHECK(dsAsyncRuntimeService(runtime, 20834, 1, 100, 4));
  CHECK_EQ(engine.runtime.lattice.transport, 2);
  CHECK_EQ(test.noteCalls, 2);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.runtime.clock.phase / DS_CLOCK_QUANTUM, 0);
}

TEST(ds_async_runtime_overdue_event_faults_without_silent_pulse_loss) {
  linn::reset();
  DsEngine engine = {};
  DsAsyncRuntime runtime;
  DsAsyncRuntimeTest test = {};
  CHECK(dsAsyncRuntimeTestInit(engine, runtime, test));
  test.neverFinish = true;
  CHECK(dsAsyncRuntimeService(runtime, 10417, 1, 100, 2));
  CHECK(runtime.continuation.active);
  CHECK(!dsAsyncRuntimeService(runtime, 41668, 1, 100, 2));
  CHECK(engine.runtime.fault);
  CHECK(engine.runtime.lattice.fault);
  CHECK(engine.runtime.notes.panic);
  CHECK(!runtime.continuation.active);
  CHECK_EQ(engine.runtime.lattice.transport, 0);
  CHECK_EQ(test.chordCalls, 0);
  CHECK_EQ(test.cancellations, 1);
}

struct DsAsyncNotePauseTest { byte starts; byte resumes; };
static void dsAsyncNotePauseCancel(void*) {}
static DsLatticeAsyncResult dsAsyncNotePause(void* raw, DsLattice&, DsLatticePart part,
                                             bool, uint64_t, bool resume) {
  DsAsyncNotePauseTest& test = *(DsAsyncNotePauseTest*)raw;
  if (part != DS_LATTICE_NOTES) return DS_LATTICE_ASYNC_READY;
  if (!resume) { ++test.starts; return DS_LATTICE_ASYNC_PENDING; }
  ++test.resumes;
  return DS_LATTICE_ASYNC_READY;
}

TEST(ds_async_runtime_midi_clock_preserves_pending_pulses_and_reports_loss) {
  linn::reset();
  DsRuntime runtime = {};
  DsAsyncRuntime task = {};
  DsAsyncNotePauseTest trace = {};
  DsMidiClockInput clock = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncNotePause, dsAsyncNotePauseCancel, &trace));
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(!dsAsyncRuntimeAttachMidiClock(task, clock)); // transport is running
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  CHECK(!dsAsyncRuntimeService(task, 0, 1, 100, 8));
  CHECK(!dsAsyncRuntimeRelease(task));
  runtime.lattice.enabled = true;
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 0, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK(task.continuation.active);
  CHECK_EQ(trace.starts, 1);
  CHECK_EQ(clock.pending, 0);
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(clock.pending, 2);
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 20000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(trace.resumes, 1);
  CHECK_EQ(runtime.lattice.transport, 1u);
  CHECK_EQ(clock.pending, 2);
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 20000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK(task.continuation.active);
  CHECK_EQ(trace.starts, 2);
  CHECK_EQ(clock.pending, 1);
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 520001, 1, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK(task.continuation.active);
  CHECK_EQ(trace.starts, 2);
  CHECK(!runtime.fault);
  CHECK(!dsAsyncRuntimeAgeAfterMidiClockLoss(task, 520001));
  CHECK(!dsAsyncRuntimeDetachMidiClock(task, 520001));
}

TEST(ds_async_runtime_midi_clock_detach_requires_stopped_silent_runtime) {
  linn::reset();
  DsRuntime runtime = {};
  DsAsyncRuntime task = {};
  DsAsyncNotePauseTest trace = {};
  DsMidiClockInput clock = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncNotePause, dsAsyncNotePauseCancel, &trace));
  CHECK(dsMidiClockInputStart(clock, 100, 8));
  clock.halfPending = true;
  CHECK(!dsAsyncRuntimeAttachMidiClock(task, clock));
  clock.halfPending = false;
  runtime.notes.panic = true;
  CHECK(!dsAsyncRuntimeAttachMidiClock(task, clock));
  runtime.notes.panic = false;
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  runtime.notes.activeCount = 1;
  CHECK(!dsAsyncRuntimeDetachMidiClock(task, 200));
  runtime.notes.activeCount = 0;
  runtime.notes.panic = true;
  CHECK(!dsAsyncRuntimeDetachMidiClock(task, 200));
  runtime.notes.panic = false;
  CHECK(dsAsyncRuntimeDetachMidiClock(task, 200));
  CHECK_EQ(clock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK_EQ(runtime.clock.lastMicros, 200u);
  CHECK(dsMidiClockInputStart(clock, 200, 8));
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 24000201, 1, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK(!dsAsyncRuntimeDetachMidiClock(task, 24000201));
  CHECK(dsAsyncRuntimeAgeAfterMidiClockLoss(task, 24000201));
  CHECK(dsAsyncRuntimeClearMidiClockLoss(task, 24000201));
  CHECK(dsAsyncRuntimeRelease(task));
}

struct DsAsyncMidiLossContext { DsMidiClockInput* clock; byte noteCalls; byte laterCalls; };
static void dsAsyncMidiLossCancel(void*) {}
static DsLatticeAsyncResult dsAsyncMidiLossCallback(void* raw, DsLattice&, DsLatticePart part,
                                                   bool pre, uint64_t, bool) {
  DsAsyncMidiLossContext& context = *(DsAsyncMidiLossContext*)raw;
  if (part == DS_LATTICE_NOTES && !pre) {
    ++context.noteCalls;
    dsMidiClockInputService(*context.clock, 520001);
  }
  else ++context.laterCalls;
  return DS_LATTICE_ASYNC_READY;
}

TEST(ds_async_runtime_midi_clock_stops_after_reentrant_loss) {
  linn::reset();
  DsRuntime runtime = {};
  DsAsyncRuntime task = {};
  DsMidiClockInput clock = {};
  DsAsyncMidiLossContext trace = {&clock, 0, 0};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncMidiLossCallback, dsAsyncMidiLossCancel, &trace));
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  runtime.lattice.enabled = true;
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 20000, 4, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK_EQ(trace.noteCalls, 1);
  CHECK_EQ(trace.laterCalls, 0);
  CHECK_EQ(clock.pending, 0);
  CHECK(!runtime.fault);
}

TEST(ds_async_runtime_midi_clock_overflow_faults_and_panics) {
  linn::reset();
  DsRuntime runtime = {};
  DsAsyncRuntime task = {};
  DsMidiClockInput clock = {};
  DsAsyncNotePauseTest trace = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncNotePause, dsAsyncNotePauseCancel, &trace));
  CHECK(dsMidiClockInputStart(clock, 0, 2));
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK(!dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 20000, 1, 100), DS_ASYNC_MIDI_CLOCK_ERROR);
  CHECK(runtime.fault);
  CHECK(runtime.notes.panic);
  CHECK(!runtime.lattice.enabled);
  CHECK(!dsAsyncRuntimeDetachMidiClock(task, 20000));
  CHECK(dsMidiEndPanic(runtime.notes));
  CHECK(dsAsyncRuntimeDetachMidiClock(task, 20000));
  CHECK(runtime.fault);
  CHECK(dsAsyncRuntimeRelease(task));
}

struct DsAsyncMidiAgingContext { unsigned notes; unsigned musical; };
static void dsAsyncMidiAgingCancel(void*) {}
static DsLatticeAsyncResult dsAsyncMidiAgingCallback(void* raw, DsLattice&, DsLatticePart part,
                                                    bool pre, uint64_t, bool) {
  DsAsyncMidiAgingContext& context = *(DsAsyncMidiAgingContext*)raw;
  if (part == DS_LATTICE_NOTES && !pre) ++context.notes;
  else ++context.musical;
  return DS_LATTICE_ASYNC_READY;
}

TEST(ds_async_runtime_midi_loss_ages_notes_without_new_musical_pulses) {
  linn::reset();
  DsRuntime runtime = {};
  DsAsyncRuntime task = {};
  DsMidiClockInput clock = {};
  DsAsyncMidiAgingContext trace = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncMidiAgingCallback, dsAsyncMidiAgingCancel, &trace));
  CHECK(!task.midiRestartRequired);
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  runtime.lattice.enabled = true;
  task.midiRestartRequired = true;
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 0, 1, 100), DS_ASYNC_MIDI_CLOCK_INVALID);
  CHECK_EQ(clock.pending, 0);
  task.midiRestartRequired = false;
  CHECK_EQ(dsMidiRequest(runtime.notes, 60, 100, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 0, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK(!task.continuation.active);
  CHECK_EQ(dsMidiRemaining(runtime.notes, 60), 1);
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 520001, 1, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  unsigned musicalAtLoss = trace.musical;
  CHECK(dsAsyncRuntimeAgeAfterMidiClockLoss(task, 520001));
  CHECK(task.midiSyncLost);
  CHECK(!runtime.lattice.enabled);
  CHECK_EQ(runtime.clock.tempo, 125.0);
  CHECK(!dsAsyncRuntimeClearMidiClockLoss(task, 520001));
  runtime.lattice.enabled = true;
  CHECK(!dsAsyncRuntimeService(task, 530001, 1, 100, 8));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeService(task, 530001, 1, 100, 8));
  CHECK_EQ(runtime.notes.activeCount, 0);
  CHECK_EQ(trace.musical, musicalAtLoss);
  runtime.clock.phase = DS_CLOCK_QUANTUM * 4u;
  CHECK(dsAsyncRuntimeClearMidiClockLoss(task, 530001));
  CHECK_EQ(runtime.clock.phase, 0u);
  CHECK_EQ(runtime.clock.lastMicros, 530001u);
  task.midiRestartRequired = true;
  runtime.lattice.enabled = true;
  CHECK(!dsAsyncRuntimeService(task, 530002, 1, 100, 8));
  runtime.lattice.enabled = false;
  task.midiRestartRequired = false;
  CHECK(dsMidiClockInputStart(clock, 530001, 8));
  CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  CHECK(dsAsyncRuntimeDetachMidiClock(task, 530001));
  CHECK(dsAsyncRuntimeRelease(task));
}

TEST(ds_async_runtime_ages_notes_once_when_note_callback_yields) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  for (bool enabled : {false, true}) {
    linn::reset();
    DsRuntime base;
    CHECK(dsRuntimeInit(base, 0, 120, divisions, swings));
    base.lattice.enabled = enabled;
    DsAsyncRuntime runtime;
    DsAsyncNotePauseTest test = {};
    CHECK(dsAsyncRuntimeInit(runtime, base, dsAsyncNotePause, dsAsyncNotePauseCancel, &test));
    CHECK_EQ(dsMidiRequest(base.notes, 60, 100, 1, 2, 0), DS_MIDI_ACCEPTED);
    CHECK(dsAsyncRuntimeService(runtime, 10417, 1, 100, 4));
    CHECK_EQ(dsMidiRemaining(base.notes, 60), 1);
    CHECK_EQ(test.starts, 1);
    CHECK(dsAsyncRuntimeService(runtime, 10417, 1, 100, 4));
    CHECK_EQ(test.resumes, 1);
    CHECK_EQ(dsMidiRemaining(base.notes, 60), 1);
    CHECK_EQ(base.lattice.transport, enabled ? 1 : 0);
  }
}

TEST(ds_async_runtime_fault_cancels_pending_event) {
  linn::reset();
  DsEngine engine = {};
  DsAsyncRuntime runtime;
  DsAsyncRuntimeTest test = {};
  CHECK(dsAsyncRuntimeTestInit(engine, runtime, test));
  CHECK(dsAsyncRuntimeService(runtime, 10417, 1, 100, 2));
  CHECK_EQ(test.eventTask.status, DS_EVENT_ASYNC_RUNNING);
  CHECK(!dsAsyncRuntimeService(runtime, 41668, 1, 100, 2));
  CHECK_EQ(test.eventTask.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK_EQ(test.cancellations, 1);
  dsAsyncRuntimeAbort(runtime);
  CHECK_EQ(test.cancellations, 1);
}

TEST(ds_async_runtime_reentrant_abort_stops_later_callbacks) {
  linn::reset();
  DsEngine engine = {};
  DsAsyncRuntime runtime;
  DsAsyncRuntimeTest test = {};
  CHECK(dsAsyncRuntimeTestInit(engine, runtime, test));
  test.abortInsideNote = true;
  CHECK(!dsAsyncRuntimeService(runtime, 10417, 1, 100, 2));
  CHECK(engine.runtime.fault);
  CHECK(engine.runtime.notes.panic);
  CHECK_EQ(test.cancellations, 1);
  CHECK_EQ(test.preStarts, 0);
  CHECK_EQ(test.chordCalls, 0);
  CHECK_EQ(engine.runtime.lattice.transport, 0);
}

static bool dsAsyncRuntimeSyncTestCallback(void* raw, DsLattice&, DsLatticePart, bool, uint64_t) {
  ++*(int*)raw;
  return true;
}

TEST(ds_async_runtime_blocks_sync_dispatch) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsRuntime base;
  CHECK(dsRuntimeInit(base, 0, 120, divisions, swings));
  DsAsyncRuntime first;
  DsAsyncNotePauseTest callback = {};
  CHECK(dsAsyncRuntimeInit(first, base, dsAsyncNotePause, dsAsyncNotePauseCancel, &callback));
  int calls = 0;
  CHECK(!dsRuntimeService(base, 10417, 1, 4, dsAsyncRuntimeSyncTestCallback, &calls));
  CHECK_EQ(base.clock.lastMicros, 0u);
  CHECK_EQ(calls, 0);
  CHECK(!base.fault);
}

TEST(ds_async_runtime_rejects_second_owner_until_release) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsRuntime base;
  CHECK(dsRuntimeInit(base, 0, 120, divisions, swings));
  DsAsyncRuntime first, second;
  DsAsyncNotePauseTest callback = {};
  CHECK(dsAsyncRuntimeInit(first, base, dsAsyncNotePause, dsAsyncNotePauseCancel, &callback));
  CHECK(!dsAsyncRuntimeInit(second, base, dsAsyncNotePause, dsAsyncNotePauseCancel, &callback));
  CHECK(!dsAsyncRuntimeRelease(first));
  base.lattice.enabled = false;
  CHECK(dsAsyncRuntimeRelease(first));
  CHECK(!base.asyncOwned);
  CHECK(dsAsyncRuntimeInit(second, base, dsAsyncNotePause, dsAsyncNotePauseCancel, &callback));
  CHECK(dsAsyncRuntimeRelease(second));
}

struct DsAsyncNoteBridgeAudit {
  DsMidiNotes* notes;
  DsAsyncNoteBridge* bridge;
  unsigned begins, services, downstreamStarts, downstreamResumes;
};
static bool dsAsyncNoteBridgeAuditBegin(void* raw) {
  DsAsyncNoteBridgeAudit& c = *(DsAsyncNoteBridgeAudit*)raw;
  ++c.begins; dsMidiAgeNotes(*c.notes); return true;
}
static DsLatticeAsyncResult dsAsyncNoteBridgeAuditService(void* raw) {
  DsAsyncNoteBridgeAudit& c = *(DsAsyncNoteBridgeAudit*)raw;
  ++c.services;
  return c.services <= 2 ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_READY;
}
static DsLatticeAsyncResult dsAsyncNoteBridgeAuditDownstream(void* raw, DsLattice&, DsLatticePart part,
                                                             bool pre, uint64_t, bool resume) {
  DsAsyncNoteBridgeAudit& c = *(DsAsyncNoteBridgeAudit*)raw;
  if (part != DS_LATTICE_NOTES || pre) return DS_LATTICE_ASYNC_READY;
  if (!resume) { ++c.downstreamStarts; return DS_LATTICE_ASYNC_PENDING; }
  ++c.downstreamResumes; return DS_LATTICE_ASYNC_READY;
}
static DsLatticeAsyncResult dsAsyncNoteBridgeAuditPump(void*) { return DS_LATTICE_ASYNC_READY; }
static bool dsAsyncNoteBridgeAuditQuiescent(void* raw) { return !((DsAsyncNoteBridgeAudit*)raw)->notes->activeCount; }
static bool dsAsyncNoteBridgeAuditAbort(void*) { return true; }
static void dsAsyncNoteBridgeAuditCancel(void*) {}
TEST(ds_async_note_bridge_ages_once_and_preserves_downstream_resume_audit) {
  linn::reset();
  DsRuntime runtime;
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  DsAsyncRuntime task = {};
  DsAsyncNoteBridge bridge = {};
  DsAsyncNoteBridgeAudit context = {&runtime.notes, &bridge, 0, 0, 0, 0};
  CHECK(dsAsyncRuntimeInit(task, runtime, dsAsyncNoteBridgeAuditDownstream, dsAsyncNoteBridgeAuditCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsAsyncNoteBridgeAuditBegin, dsAsyncNoteBridgeAuditService,
                                dsAsyncNoteBridgeAuditPump, dsAsyncNoteBridgeAuditQuiescent, dsAsyncNoteBridgeAuditAbort, &context));
  CHECK(!dsAsyncRuntimeRelease(task));
  CHECK_EQ(dsMidiRequest(runtime.notes, 60, 100, 1, 4, 0), DS_MIDI_ACCEPTED);
  for (int i = 0; i < 30 && !runtime.lattice.transport && !runtime.fault; ++i)
    CHECK(dsAsyncRuntimeService(task, 10417, 1, 100, 4));
  CHECK(!runtime.fault); CHECK_EQ(runtime.lattice.transport, 1u);
  CHECK_EQ(context.begins, 1u); CHECK_EQ(context.services, 3u);
  CHECK_EQ(context.downstreamStarts, 1u); CHECK_EQ(context.downstreamResumes, 1u);
  CHECK_EQ(dsMidiRemaining(runtime.notes, 60), 3);
  CHECK(!bridge.stageActive && !bridge.downstreamStarted && !bridge.servicing);
  CHECK(!dsAsyncNoteBridgeDetach(bridge));
  dsMidiBeginPanic(runtime.notes); CHECK(dsMidiServiceNotes(runtime.notes, 2048)); CHECK(dsMidiEndPanic(runtime.notes));
  CHECK(dsAsyncNoteBridgeDetach(bridge));
  runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeRelease(task));
}

TEST(ds_async_note_bridge_prevents_virtual_double_aging_audit) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsVirtualCvBank bank; DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0)); dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 69, 100, 4, 0, 0), DS_MIDI_ACCEPTED);
  DsAsyncEngine async = {}; DsAsyncNoteBridge bridge = {};
  engine.asyncEngine = &async; async.runtime.noteBridge = &bridge;
  bridge.stageActive = true; bridge.servicing = true;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_NOTES, false, 0));
  CHECK_EQ(dsMidiRemaining(notes, 197), 4);
  bridge.servicing = false;
  CHECK(!dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_NOTES, false, 0));
  CHECK_EQ(dsMidiRemaining(notes, 197), 4);
  async.runtime.noteBridge = NULL; engine.asyncEngine = NULL;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_NOTES, false, 0));
  CHECK_EQ(dsMidiRemaining(notes, 197), 3);
  dsMidiBeginPanic(notes); CHECK(dsVirtualCvNotesService(notes, bank, 2048, 0)); CHECK(dsMidiEndPanic(notes));
  CHECK(dsVirtualCvBankService(bank, 1000000));
  CHECK(dsEngineDetachVirtualCv(engine));
}

/* Experimental indexed note owner under the asynchronous runtime. */
struct DsIndexedRuntimeBridgeAudit {
  DsIndexedNoteOwnerPrototype* owner;
  unsigned begins, services, downstreamStarts, downstreamResumes;
};
static bool dsIndexedRuntimeBridgeBegin(void* raw) {
  DsIndexedRuntimeBridgeAudit& c = *(DsIndexedRuntimeBridgeAudit*)raw;
  ++c.begins; return c.owner->beginTick(1000, 2);
}
static DsLatticeAsyncResult dsIndexedRuntimeBridgeService(void* raw) {
  DsIndexedRuntimeBridgeAudit& c = *(DsIndexedRuntimeBridgeAudit*)raw;
  ++c.services;
  DsIndexedNoteOwnerPrototype::Progress result = c.owner->service(64);
  return result == DsIndexedNoteOwnerPrototype::READY ? DS_LATTICE_ASYNC_READY :
    result == DsIndexedNoteOwnerPrototype::WAIT ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_ERROR;
}
static DsLatticeAsyncResult dsIndexedRuntimeBridgeDownstream(void* raw, DsLattice&, DsLatticePart part,
                                                              bool pre, uint64_t, bool resume) {
  DsIndexedRuntimeBridgeAudit& c = *(DsIndexedRuntimeBridgeAudit*)raw;
  if (part != DS_LATTICE_NOTES || pre) return DS_LATTICE_ASYNC_READY;
  if (!resume) { ++c.downstreamStarts; return DS_LATTICE_ASYNC_PENDING; }
  ++c.downstreamResumes; return DS_LATTICE_ASYNC_READY;
}
static DsLatticeAsyncResult dsIndexedRuntimeBridgePump(void* raw) {
  DsIndexedRuntimeBridgeAudit& c = *(DsIndexedRuntimeBridgeAudit*)raw;
  DsIndexedNoteOwnerPrototype::Progress result = c.owner->service(64);
  return result == DsIndexedNoteOwnerPrototype::READY ? DS_LATTICE_ASYNC_READY :
    result == DsIndexedNoteOwnerPrototype::WAIT ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_ERROR;
}
static bool dsIndexedRuntimeBridgeQuiescent(void* raw) {
  DsIndexedNoteOwnerPrototype& owner = *((DsIndexedRuntimeBridgeAudit*)raw)->owner;
  return !owner.order.count && !owner.tickActive && owner.pending == DsIndexedNoteOwnerPrototype::NOTHING;
}
static bool dsIndexedRuntimeBridgeAbort(void* raw) {
  return ((DsIndexedRuntimeBridgeAudit*)raw)->owner->requestStop(2000, 2);
}
static void dsIndexedRuntimeBridgeCancel(void*) {}
TEST(ds_async_note_bridge_indexed_owner_real_callbacks_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  DsRuntime runtime;
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  c.physicalRef = &runtime.notes; dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, runtime.notes.active, c.virtualNotes.active, callbacks));
  DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
  DsIndexedRuntimeBridgeAudit context = {&owner, 0, 0, 0, 0};
  CHECK(dsAsyncRuntimeInit(task, runtime, dsIndexedRuntimeBridgeDownstream, dsIndexedRuntimeBridgeCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsIndexedRuntimeBridgeBegin, dsIndexedRuntimeBridgeService,
                                dsIndexedRuntimeBridgePump, dsIndexedRuntimeBridgeQuiescent, dsIndexedRuntimeBridgeAbort, &context));
  CHECK_EQ(owner.request(60, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.request(2112, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.request(67, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  for (int i = 0; i < 400 && !runtime.lattice.transport && !runtime.fault; ++i)
    CHECK(dsAsyncRuntimeService(task, 10417, 1, 100, 4));
  CHECK(!runtime.fault); CHECK_EQ(runtime.lattice.transport, 1u);
  CHECK_EQ(context.begins, 1u); CHECK(context.services > 1);
  CHECK_EQ(context.downstreamStarts, 1u); CHECK_EQ(context.downstreamResumes, 1u);
  CHECK_EQ(owner.order.count, 0); CHECK_EQ(runtime.notes.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  CHECK_EQ(c.offOrder.size(), 3u);
  if (c.offOrder.size() == 3) { CHECK_EQ(c.offOrder[0], 67); CHECK_EQ(c.offOrder[1], 2112); CHECK_EQ(c.offOrder[2], 60); }
  linn::drainMidi();
  const byte expected[] = {0x90, 60, 88, 0x90, 67, 88, 0x80, 67, 0, 0x80, 60, 0};
  const std::vector<byte>& output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  CHECK_EQ(owner.request(2113, 88, 3, 0, 2000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(runtime.notes.activeCount, 0);
  CHECK_EQ(c.virtualNotes.activeCount, 1);
  CHECK(!dsAsyncNoteBridgeDetach(bridge));
  CHECK(owner.requestStop(3000, 2));
  for (int i = 0; i < 500 && !owner.stopped; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK(owner.stopped); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK(dsAsyncNoteBridgeDetach(bridge));
  runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(task));
  CHECK(owner.close());
}

static DsLatticeAsyncResult dsIndexedRuntimeChordWait(void* raw, DsLattice&, DsLatticePart part,
                                                       bool pre, uint64_t, bool) {
  DsIndexedRuntimeBridgeAudit& c = *(DsIndexedRuntimeBridgeAudit*)raw;
  if (part != DS_LATTICE_CHORD || pre) return DS_LATTICE_ASYNC_READY;
  DsIndexedNoteOwnerPrototype::Result result = c.owner->request(60, 88, 10, 0, 0);
  return result == DsIndexedNoteOwnerPrototype::ACCEPTED ? DS_LATTICE_ASYNC_READY :
    result == DsIndexedNoteOwnerPrototype::BUSY ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_ERROR;
}
TEST(ds_async_note_bridge_pending_insert_unblocks_chord_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  DsRuntime runtime;
  const uint16_t divisions[] = {1, 12, 48, 24, 1, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings)); runtime.lattice.enabled = true;
  c.physicalRef = &runtime.notes; dsMidiNotesInit(c.virtualNotes); CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, runtime.notes.active, c.virtualNotes.active, callbacks));
  DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
  DsIndexedRuntimeBridgeAudit context = {&owner, 0, 0, 0, 0};
  CHECK(dsAsyncRuntimeInit(task, runtime, dsIndexedRuntimeChordWait, dsIndexedRuntimeBridgeCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsIndexedRuntimeBridgeBegin, dsIndexedRuntimeBridgeService,
                                dsIndexedRuntimeBridgePump, dsIndexedRuntimeBridgeQuiescent, dsIndexedRuntimeBridgeAbort, &context));
  CHECK_EQ(owner.request(48, 88, 10, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  c.failAfterOn = true;
  CHECK_EQ(owner.request(2112, 88, 10, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::INSERT);
  c.memory.failWrite = false;
  for (int i = 0; i < 300 && !runtime.lattice.transport && !runtime.fault; ++i)
    CHECK(dsAsyncRuntimeService(task, 10417, 1, 100, 4));
  CHECK(!runtime.fault); CHECK_EQ(runtime.lattice.transport, 1u);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::NOTHING);
  CHECK(owner.order.contains(60));
  CHECK_EQ(context.begins, 1u); CHECK_EQ(context.services, 1u);
}

struct DsMidiClockNotePumpAudit { unsigned pumps, begins, notes; };
static bool dsMidiClockNotePumpBegin(void* raw) { ++((DsMidiClockNotePumpAudit*)raw)->begins; return true; }
static DsLatticeAsyncResult dsMidiClockNotePumpStage(void*) { return DS_LATTICE_ASYNC_READY; }
static DsLatticeAsyncResult dsMidiClockNotePumpPending(void* raw) {
  DsMidiClockNotePumpAudit& c = *(DsMidiClockNotePumpAudit*)raw;
  return ++c.pumps == 1 ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_READY;
}
static bool dsMidiClockNotePumpQuiet(void*) { return true; }
static DsLatticeAsyncResult dsMidiClockNotePumpCallback(void* raw, DsLattice&, DsLatticePart part,
                                                         bool pre, uint64_t, bool resume) {
  DsMidiClockNotePumpAudit& c = *(DsMidiClockNotePumpAudit*)raw;
  if (part == DS_LATTICE_NOTES && !pre) { CHECK(!resume); ++c.notes; }
  return DS_LATTICE_ASYNC_READY;
}
static bool dsMidiClockNotePumpAbort(void*) { return true; }
static void dsMidiClockNotePumpCancel(void*) {}
TEST(ds_async_note_bridge_midi_clock_pump_retains_edge_audit) {
  linn::reset();
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsMidiClockInput clock = {};
  DsMidiClockNotePumpAudit c = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings)); runtime.lattice.enabled = false;
  CHECK(dsAsyncRuntimeInit(task, runtime, dsMidiClockNotePumpCallback, dsMidiClockNotePumpCancel, &c));
  DsAsyncNoteBridge note = {};
  CHECK(dsAsyncNoteBridgeAttach(task, note, dsMidiClockNotePumpBegin, dsMidiClockNotePumpStage,
                                dsMidiClockNotePumpPending, dsMidiClockNotePumpQuiet, dsMidiClockNotePumpAbort, &c));
  CHECK(dsMidiClockInputStart(clock, 0, 8)); CHECK(dsAsyncRuntimeAttachMidiClock(task, clock));
  CHECK(dsMidiClockInputEdge(clock, 0)); CHECK_EQ(clock.pending, 1);
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 0, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(clock.pending, 1); CHECK(!task.continuation.active); CHECK_EQ(c.begins, 0u);
  CHECK_EQ(dsAsyncRuntimeServiceMidiClock(task, 0, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(clock.pending, 0); CHECK(!task.continuation.active);
  CHECK_EQ(c.begins, 1u); CHECK_EQ(c.notes, 1u);
  CHECK(dsAsyncRuntimeDetachMidiClock(task, 0)); CHECK(dsAsyncNoteBridgeDetach(note));
  CHECK(dsAsyncRuntimeRelease(task));
}

TEST(ds_async_note_bridge_abort_drains_indexed_notes_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  DsRuntime runtime;
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  c.physicalRef = &runtime.notes; dsMidiNotesInit(c.virtualNotes); CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, runtime.notes.active, c.virtualNotes.active, callbacks));
  DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
  DsIndexedRuntimeBridgeAudit context = {&owner, 0, 0, 0, 0};
  CHECK(dsAsyncRuntimeInit(task, runtime, dsIndexedRuntimeBridgeDownstream, dsIndexedRuntimeBridgeCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsIndexedRuntimeBridgeBegin, dsIndexedRuntimeBridgeService,
                                dsIndexedRuntimeBridgePump, dsIndexedRuntimeBridgeQuiescent, dsIndexedRuntimeBridgeAbort, &context));
  CHECK_EQ(owner.request(60, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.request(2112, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK(dsAsyncRuntimeService(task, 10417, 1, 100, 4));
  CHECK(task.continuation.active); CHECK(bridge.stageActive); CHECK(owner.tickActive);
  dsAsyncRuntimeAbort(task);
  CHECK(runtime.fault); CHECK(!runtime.notes.panic); CHECK(!task.continuation.active); CHECK(bridge.abortPending);
  CHECK(!dsAsyncNoteBridgeDetach(bridge));
  c.failAfterOff = true;
  DsLatticeAsyncResult result = DS_LATTICE_ASYNC_PENDING; bool retried = false;
  for (int i = 0; i < 1000 && result == DS_LATTICE_ASYNC_PENDING; ++i) {
    result = dsAsyncNoteBridgeAbortService(bridge);
    if (c.memory.failWrite) {
      size_t before = c.offOrder.size();
      CHECK_EQ(dsAsyncNoteBridgeAbortService(bridge), DS_LATTICE_ASYNC_PENDING);
      CHECK_EQ(c.offOrder.size(), before);
      c.memory.failWrite = false; retried = true;
    }
  }
  CHECK(retried); CHECK_EQ(result, DS_LATTICE_ASYNC_READY);
  CHECK(!bridge.abortPending); CHECK(!bridge.stageActive); CHECK(owner.stopped);
  dsAsyncRuntimeAbort(task);
  CHECK(!bridge.abortPending);
  CHECK_EQ(runtime.notes.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.bank.players[0].activeNotes, 0); CHECK_EQ(c.offOrder.size(), 2u);
  if (c.offOrder.size() == 2) { CHECK_EQ(c.offOrder[0], 2112); CHECK_EQ(c.offOrder[1], 60); }
  CHECK(dsAsyncNoteBridgeDetach(bridge)); CHECK(dsAsyncRuntimeRelease(task)); CHECK(owner.close());
}

struct DsAsyncNoteAbortRebindAudit { DsAsyncNoteBridge* bridge; bool changeInAbort, changeInQuiet; unsigned pumps; };
static bool dsNoteAbortRebindBegin(void*) { return true; }
static DsLatticeAsyncResult dsNoteAbortRebindStage(void*) { return DS_LATTICE_ASYNC_READY; }
static DsLatticeAsyncResult dsNoteAbortRebindAlternate(void*) { return DS_LATTICE_ASYNC_READY; }
static DsLatticeAsyncResult dsNoteAbortRebindPump(void* raw) {
  ++((DsAsyncNoteAbortRebindAudit*)raw)->pumps; return DS_LATTICE_ASYNC_READY;
}
static bool dsNoteAbortRebindQuiet(void* raw) {
  DsAsyncNoteAbortRebindAudit& c = *(DsAsyncNoteAbortRebindAudit*)raw;
  if (c.changeInQuiet) c.bridge->pump = dsNoteAbortRebindAlternate;
  return true;
}
static bool dsNoteAbortRebindAbort(void* raw) {
  DsAsyncNoteAbortRebindAudit& c = *(DsAsyncNoteAbortRebindAudit*)raw;
  if (c.changeInAbort) c.bridge->pump = dsNoteAbortRebindAlternate;
  return true;
}
static DsLatticeAsyncResult dsNoteAbortRebindDownstream(void*, DsLattice&, DsLatticePart, bool, uint64_t, bool) {
  return DS_LATTICE_ASYNC_READY;
}
static void dsNoteAbortRebindCancel(void*) {}
TEST(ds_async_note_bridge_abort_rejects_binding_mutation_before_next_callback_audit) {
  for (byte trial = 0; trial < 2; ++trial) {
    linn::reset();
    DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
    const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
    const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
    CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
    DsAsyncNoteAbortRebindAudit context = {&bridge, false, false, 0};
    CHECK(dsAsyncRuntimeInit(task, runtime, dsNoteAbortRebindDownstream, dsNoteAbortRebindCancel, &context));
    CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsNoteAbortRebindBegin, dsNoteAbortRebindStage,
                                  dsNoteAbortRebindPump, dsNoteAbortRebindQuiet, dsNoteAbortRebindAbort, &context));
    dsAsyncRuntimeAbort(task);
    context.changeInAbort = trial == 0;
    context.changeInQuiet = trial == 1;
    CHECK_EQ(dsAsyncNoteBridgeAbortService(bridge), DS_LATTICE_ASYNC_ERROR);
    CHECK_EQ(context.pumps, trial == 0 ? 0u : 1u);
    CHECK(bridge.abortPending);
  }
}

struct DsAsyncNoteDispatchRebindAudit { DsAsyncNoteBridge* bridge; bool changeInPump, changeInBegin; unsigned stages; };
static DsLatticeAsyncResult dsNoteDispatchRebindStage(void* raw) {
  ++((DsAsyncNoteDispatchRebindAudit*)raw)->stages; return DS_LATTICE_ASYNC_READY;
}
static DsLatticeAsyncResult dsNoteDispatchRebindAlternate(void* raw) {
  ++((DsAsyncNoteDispatchRebindAudit*)raw)->stages; return DS_LATTICE_ASYNC_READY;
}
static bool dsNoteDispatchRebindAbort(void*) { return true; }
static bool dsNoteDispatchRebindAlternateAbort(void*) { return true; }
static bool dsNoteDispatchRebindBegin(void* raw) {
  DsAsyncNoteDispatchRebindAudit& c = *(DsAsyncNoteDispatchRebindAudit*)raw;
  if (c.changeInBegin) c.bridge->abort = dsNoteDispatchRebindAlternateAbort;
  return true;
}
static DsLatticeAsyncResult dsNoteDispatchRebindPump(void* raw) {
  DsAsyncNoteDispatchRebindAudit& c = *(DsAsyncNoteDispatchRebindAudit*)raw;
  if (c.changeInPump) c.bridge->service = dsNoteDispatchRebindAlternate;
  return DS_LATTICE_ASYNC_READY;
}
static bool dsNoteDispatchRebindQuiet(void*) { return true; }
static DsLatticeAsyncResult dsNoteDispatchRebindDownstream(void*, DsLattice&, DsLatticePart, bool, uint64_t, bool) {
  return DS_LATTICE_ASYNC_READY;
}
static void dsNoteDispatchRebindCancel(void*) {}
TEST(ds_async_note_bridge_dispatch_rejects_binding_mutation_before_next_callback_audit) {
  for (byte trial = 0; trial < 2; ++trial) {
    linn::reset();
    DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
    const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
    const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
    CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
    DsAsyncNoteDispatchRebindAudit context = {&bridge, false, false, 0};
    CHECK(dsAsyncRuntimeInit(task, runtime, dsNoteDispatchRebindDownstream, dsNoteDispatchRebindCancel, &context));
    CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsNoteDispatchRebindBegin, dsNoteDispatchRebindStage,
                                  dsNoteDispatchRebindPump, dsNoteDispatchRebindQuiet, dsNoteDispatchRebindAbort, &context));
    context.changeInPump = trial == 0;
    context.changeInBegin = trial == 1;
    CHECK(!dsAsyncRuntimeService(task, 10417, 1, 100, 4));
    CHECK(runtime.fault); CHECK_EQ(context.stages, 0u); CHECK(bridge.abortPending);
  }
}

struct DsNoteDetachAbortAudit { DsAsyncRuntime* task; bool trigger; };
static bool dsNoteDetachAbortQuiet(void* raw) {
  DsNoteDetachAbortAudit& c = *(DsNoteDetachAbortAudit*)raw;
  if (c.trigger) dsAsyncRuntimeAbort(*c.task);
  return true;
}
TEST(ds_async_note_bridge_detach_preserves_reentrant_abort_audit) {
  linn::reset();
  DsRuntime runtime = {}; DsAsyncRuntime task = {}; DsAsyncNoteBridge bridge = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(runtime, 0, 120, divisions, swings));
  DsNoteDetachAbortAudit context = {&task, false};
  CHECK(dsAsyncRuntimeInit(task, runtime, dsNoteAbortRebindDownstream, dsNoteAbortRebindCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(task, bridge, dsNoteAbortRebindBegin, dsNoteAbortRebindStage,
                                dsAsyncNoteBridgeAuditPump, dsNoteDetachAbortQuiet, dsAsyncNoteBridgeAuditAbort, &context));
  context.trigger = true;
  CHECK(!dsAsyncNoteBridgeDetach(bridge));
  CHECK(runtime.fault); CHECK(bridge.abortPending); CHECK(task.noteBridge == &bridge);
  context.trigger = false;
  CHECK_EQ(dsAsyncNoteBridgeAbortService(bridge), DS_LATTICE_ASYNC_READY);
  CHECK(dsAsyncNoteBridgeDetach(bridge)); CHECK(dsAsyncRuntimeRelease(task));
}
