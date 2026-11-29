/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static void dsSurfaceTestFinish(DsMode& mode, DsWorkspaceTransfer& transfer) {
  CHECK(dsModeRequestExit(mode));
  CHECK(dsSurfaceMode == NULL);
  CHECK(!dsSurfaceActive());
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

struct DsTimelineReentryProbe {
  DsMode* mode;
  uint32_t* previous;
  bool called;
  bool exitAccepted;
  bool surfaceEntered;
  DsModeMidiTimelineResult nested;
};

struct DsTransportSurfaceReentryProbe { bool called, entered; };
struct DsTimelineEnqueueProbe { uint32_t timestamp; bool called, accepted; };

static bool dsTimelineEnqueueProbe(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsTimelineEnqueueProbe& probe = *(DsTimelineEnqueueProbe*)raw;
  if (part == DS_LATTICE_NOTES && !pre && !probe.called) {
    probe.called = true;
    probe.accepted = dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_STOP, 0, probe.timestamp);
  }
  return true;
}

static DsMidiTransportDispatch dsTransportSurfaceReentryProbe(void* raw, byte command, uint32_t) {
  DsTransportSurfaceReentryProbe& probe = *(DsTransportSurfaceReentryProbe*)raw;
  if (command == DS_MIDI_COMMAND_START) {
    probe.called = true;
    uint32_t lastService = dsSurfaceLastService;
    dsSurfaceRuntimeService(lastService + 2000);
    probe.entered = dsSurfaceLastService != lastService;
  }
  return DS_MIDI_TRANSPORT_ACCEPTED;
}

static bool dsTimelineReentryProbe(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsTimelineReentryProbe& probe = *(DsTimelineReentryProbe*)raw;
  if (part == DS_LATTICE_NOTES && !pre && !probe.called) {
    probe.called = true;
    probe.exitAccepted = dsModeRequestExit(*probe.mode);
    probe.nested = dsModeServiceMidiInputTimeline(*probe.mode, *probe.previous, *probe.previous, 1);
    uint32_t lastService = dsSurfaceLastService;
    dsSurfaceRuntimeService(lastService + 2000);
    probe.surfaceEntered = dsSurfaceLastService != lastService;
  }
  return true;
}

TEST(ds_surface_start_rejects_reentrant_async_service_without_changes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->lfos[0].resetPolicy = DS_LFO_RESET_START;
  mode.engine->lfos[0].phase = 0x12345678u;
  DsLfo before[4];
  memcpy(before, mode.engine->lfos, sizeof(before));
  CHECK(dsSurfaceCanStart(mode, false));
  async.runtime.servicing = true;
  CHECK(!dsSurfaceRequestStart(micros() + 1000000u));
  CHECK(memcmp(before, mode.engine->lfos, sizeof(before)) == 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  async.runtime.servicing = false;
  CHECK(dsSurfaceCanStart(mode, false));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_capture_timestamps_serial_read) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  const byte bytes[] = {0xf8, 0xf2, 5, 0};
  host::feedSerial(bytes, sizeof(bytes));
  uint32_t staleLoopTime = micros();
  host::advanceMicros(100);
  uint32_t clockReadTime = micros();
  handleMidiInput(staleLoopTime);
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK((uint32_t)(mode.midiInputQueue.events[mode.midiInputQueue.head].timestamp - clockReadTime) <= 2);
  handleMidiInput(staleLoopTime);
  handleMidiInput(staleLoopTime);
  host::advanceMicros(100);
  uint32_t sppReadTime = micros();
  handleMidiInput(staleLoopTime);
  CHECK_EQ(mode.midiInputQueue.count, 2);
  byte tail = (mode.midiInputQueue.head + 1) % DS_MIDI_INPUT_QUEUE_CAPACITY;
  CHECK_EQ(mode.midiInputQueue.events[tail].kind, DS_MIDI_INPUT_SPP);
  CHECK_EQ(mode.midiInputQueue.events[tail].data, 5);
  CHECK((uint32_t)(mode.midiInputQueue.events[tail].timestamp - sppReadTime) <= 2);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_transport_capture_preserves_parser_and_ordinary_mode) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsMidiTransportDriverTest commands = {};
  CHECK(dsSurfaceActive());
  CHECK(mode.asyncEngine->runtime.callback != NULL);
  CHECK(mode.asyncEngine->runtime.cancel != NULL);
  CHECK(!mode.asyncEngine->runtime.cancelled);
  CHECK(!dsSurfaceRuntimeBusy());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  Global.midiIO = 0;
  linn::drainMidi();
  CHECK(dsMidiDinOutputDrained());
  CHECK_EQ(midiClockStatus, midiClockOff);
  CHECK(dsSongStateQuiescent(*mode.engine, false, true));
  mode.midiInputDriver.servicing = true;
  CHECK(!dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  mode.midiInputDriver.servicing = false;
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  CHECK(dsSurfaceMidiInputSelected());
  CHECK(!dsModeFreezeForSave(mode));
  mode.midiInputQueue.servicing = true;
  CHECK(!dsModeRequestExit(mode));
  mode.midiInputQueue.servicing = false;
  mode.engine->midiHarmonizer.enabled = false;
  linn::midiIn({0x90, 36});
  CHECK_EQ(midiMessageBytes, 3);
  CHECK_EQ(midiMessageIndex, 2);
  linn::midiIn({0xf8});
  CHECK_EQ(midiMessageBytes, 3);
  CHECK_EQ(midiMessageIndex, 2);
  linn::midiIn({100});
  CHECK_EQ(midiMessageBytes, 0);
  linn::midiIn({0xf2, 0x34, 0xf8, 0x12, 0xfa, 0xfb, 0xfc});
  CHECK_EQ(midiClockStatus, midiClockOff);
  CHECK(!receivedSongPositionPointer);
  const byte kinds[] = {DS_MIDI_INPUT_CLOCK, DS_MIDI_INPUT_CLOCK, DS_MIDI_INPUT_SPP,
                        DS_MIDI_INPUT_START, DS_MIDI_INPUT_CONTINUE, DS_MIDI_INPUT_STOP};
  for (byte i = 0; i < sizeof(kinds); ++i) {
    DsMidiTransportEvent event = {};
    uint64_t token = 0;
    CHECK(dsMidiTransportQueuePeek(mode.midiInputQueue, event, token));
    CHECK_EQ(event.kind, kinds[i]);
    CHECK_EQ(event.data, i == 2 ? 2356 : 0);
    CHECK(dsMidiTransportQueueCommit(mode.midiInputQueue, token));
  }
  Device.midiThrough = true;
  host::clearSerialOutput();
  linn::midiIn({0xf8});
  linn::drainMidi();
  std::vector<uint8_t> through = host::serialOutput();
  CHECK_EQ(through.size(), 1u);
  if (through.size() == 1) CHECK_EQ(through[0], 0xf8);
  DsMidiTransportEvent event = {};
  uint64_t token = 0;
  CHECK(dsMidiTransportQueuePeek(mode.midiInputQueue, event, token));
  CHECK(dsMidiTransportQueueCommit(mode.midiInputQueue, token));
  Device.midiThrough = false;
  CHECK(!dsModeFreezeForSave(mode));
  CHECK(dsMidiDinOutputDrained());
  CHECK(dsSongStateQuiescent(*mode.engine, false, true));
  CHECK(!mode.midiInputDriver.running);
  CHECK(!mode.midiInputDriver.failed);
  CHECK_EQ(mode.midiInputClock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK_EQ(mode.midiInputQueue.count, 0);
  mode.midiStopPending = true;
  CHECK(!dsModeEndMidiInputCapture(mode));
  mode.midiStopPending = false;
  mode.midiInputDriver.servicing = true;
  CHECK(!dsModeEndMidiInputCapture(mode));
  mode.midiInputDriver.servicing = false;
  CHECK(dsModeEndMidiInputCapture(mode));
  CHECK(!dsSurfaceMidiInputSelected());
  CHECK(dsModeFreezeForSave(mode));
  CHECK(dsSurfaceBind(mode));
  dsSurfaceTestFinish(mode, transfer);
  linn::midiIn({0xfa});
  CHECK_EQ(midiClockStatus, midiClockStart);
  midiClockStatus = midiClockOff;
}

TEST(ds_surface_midi_transport_capture_overflow_faults_and_silences) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsMidiTransportDriverTest commands = {};
  Global.midiIO = 0;
  linn::drainMidi();
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 48, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();
  for (byte i = 0; i <= DS_MIDI_INPUT_QUEUE_CAPACITY; ++i) linn::midiIn({0xf8});
  CHECK(mode.midiInputQueue.fault);
  CHECK(!mode.midiInputQueue.active);
  CHECK(mode.midiInputDriver.failed);
  CHECK(mode.engine->runtime.fault);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  CHECK(!dsModeEndMidiInputCapture(mode));
  CHECK(dsMidiServiceNotes(mode.engine->runtime.notes, 2048));
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[0] & 0xf0, 0x80);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_transport_capture_services_commands_in_order_and_faults) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  commands.startBusy = true;
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  linn::midiIn({0xf2, 0x34, 0x12, 0xfa, 0xf8, 0xfc});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 0), DS_MIDI_TRANSPORT_INVALID);
  CHECK_EQ(mode.midiInputQueue.count, 4);
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 8), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(mode.midiInputQueue.count, 3);
  CHECK_EQ(commands.accepted, 1);
  CHECK_EQ(commands.commands[0], DS_MIDI_COMMAND_SEEK);
  CHECK_EQ(commands.seekTicks, 28272u);
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 2), DS_MIDI_TRANSPORT_WAIT);
  CHECK(mode.midiInputDriver.running);
  CHECK_EQ(mode.midiInputQueue.count, 2);
  CHECK_EQ(mode.midiInputClock.pending, 0);
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK_EQ(dsMidiClockInputTake(mode.midiInputClock, 1), 1);
  dsSurfaceRuntimeServicing = true;
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_INVALID);
  dsSurfaceRuntimeServicing = false;
  async.runtime.servicing = true;
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_INVALID);
  async.runtime.servicing = false;
  async.runtime.continuation.active = true;
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(mode.midiInputQueue.count, 1);
  async.runtime.continuation.active = false;
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK_EQ(commands.accepted, 3);
  CHECK_EQ(commands.commands[1], DS_MIDI_COMMAND_START);
  CHECK_EQ(commands.commands[2], DS_MIDI_COMMAND_STOP);
  CHECK(!mode.midiInputDriver.running);
  linn::midiIn({0xfa});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_WAIT);
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK(dsAsyncEngineDetachMidiClock(async, micros()));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  linn::midiIn({0xfc});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(dsModeEndMidiInputCapture(mode));
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  commands.failStop = true;
  linn::midiIn({0xfa, 0xfc});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 2), DS_MIDI_TRANSPORT_FAULT);
  CHECK(mode.midiInputQueue.fault);
  CHECK(mode.midiInputDriver.failed);
  CHECK(mode.engine->runtime.fault);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 2), DS_MIDI_TRANSPORT_INVALID);
  CHECK_EQ(commands.accepted, 6);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_command_cannot_reenter_surface_loop) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsTransportSurfaceReentryProbe probe = {};
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsTransportSurfaceReentryProbe, &probe));
  linn::midiIn({0xfa});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(probe.called);
  CHECK(!probe.entered);
  linn::midiIn({0xfc});
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_transport_capture_faults_during_control_mode_transition) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  controlModeActive = true;
  CHECK(dsSurfaceMidiInputSelected());
  CHECK(!dsModeEndMidiInputCapture(mode));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_INVALID);
  linn::midiIn({0xfa});
  CHECK_EQ(midiClockStatus, midiClockOff);
  CHECK(mode.midiInputQueue.fault);
  CHECK(mode.engine->runtime.fault);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  controlModeActive = false;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_timeline_fences_stopped_source_events) {
  for (byte stale = 0; stale < 3; ++stale) {
    linn::reset();
    DsMode mode;
    DsWorkspaceTransfer transfer;
    DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random);
    DsAsyncEngineTest events = {};
    DsAsyncEngine async;
    dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async));
    CHECK(dsSurfaceBind(mode));
    Global.midiIO = 0;
    linn::drainMidi();
    DsMidiTransportDriverTest commands = {};
    uint32_t previous = 0xfffffff0u;
    CHECK(dsModeBeginMidiInputCapture(mode, previous, dsMidiTransportDriverTestCommand, &commands));
    if (stale == 2) {
      CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_SPP, 0, 2));
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, 4, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
      CHECK_EQ(previous, 2u);
    }
    CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, stale ? previous - 1 : 5));
    if (stale) {
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, 4, previous, 100), DS_MODE_MIDI_TIMELINE_FAULT);
      CHECK(mode.midiInputQueue.fault);
      CHECK_EQ(commands.accepted, stale == 2 ? 1 : 0);
    }
    else {
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, 4, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
      CHECK_EQ(commands.accepted, 0);
      CHECK_EQ(mode.midiInputQueue.count, 1);
      commands.startBusy = true;
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, 5, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
      CHECK_EQ(previous, 0xfffffff0u);
      CHECK_EQ(mode.midiInputQueue.count, 1);
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, 5, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
      CHECK_EQ(commands.accepted, 1);
      CHECK_EQ(previous, 5u);
      CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_STOP, 0, 5));
      CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
      CHECK(dsModeEndMidiInputCapture(mode));
    }
    dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_midi_timeline_fences_input_added_during_pulse) {
  for (byte stale = 0; stale < 2; ++stale) {
    linn::reset();
    DsMode mode;
    DsWorkspaceTransfer transfer;
    DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random);
    DsAsyncEngineTest events = {};
    DsAsyncEngine async;
    dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async));
    CHECK(dsSurfaceBind(mode));
    Global.midiIO = 0;
    linn::drainMidi();
    DsMidiTransportDriverTest commands = {};
    uint32_t base = micros();
    uint32_t previous = base;
    CHECK(dsModeBeginMidiInputCapture(mode, base, dsMidiTransportDriverTestCommand, &commands));
    CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, base));
    CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
    CHECK(dsModeAttachMidiInputClock(mode));
    DsTimelineEnqueueProbe probe = {base + (stale ? 1500u : 3000u), false, false};
    mode.engine->otherCallback = dsTimelineEnqueueProbe;
    mode.engine->otherContext = &probe;
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
    mode.engine->runtime.lattice.enabled = true;
    CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base + 1000));
    CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 1000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
    CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 2000, previous, 100),
             stale ? DS_MODE_MIDI_TIMELINE_FAULT : DS_MODE_MIDI_TIMELINE_WAIT);
    CHECK(probe.called);
    CHECK(probe.accepted);
    CHECK_EQ(commands.accepted, 1);
    if (stale) CHECK(mode.midiInputQueue.fault);
    else {
      CHECK_EQ(mode.midiInputQueue.count, 1);
      CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 3000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
      CHECK_EQ(commands.accepted, 2);
      mode.engine->runtime.lattice.enabled = false;
      CHECK(dsAsyncEngineDetachMidiClock(async, base + 3000));
      CHECK(dsModeEndMidiInputCapture(mode));
    }
    dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_midi_timeline_runs_clock_pulse_before_queued_stop) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t base = micros();
  CHECK(dsModeBeginMidiInputCapture(mode, base, dsMidiTransportDriverTestCommand, &commands));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, base));
  uint32_t previous = base;
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, mode.midiInputClock.lastMicros, 100), DS_MODE_MIDI_TIMELINE_INVALID);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 0), DS_MODE_MIDI_TIMELINE_INVALID);
  mode.midiTimelineServicing = true;
  CHECK(!dsModeRequestExit(mode));
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_INVALID);
  mode.midiTimelineServicing = false;
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK(mode.midiInputDriver.running);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK(dsModeAttachMidiInputClock(mode));
  DsTimelineReentryProbe probe = {&mode, &previous, false, false, false, DS_MODE_MIDI_TIMELINE_READY};
  mode.engine->otherCallback = dsTimelineReentryProbe;
  mode.engine->otherContext = &probe;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->runtime.lattice.enabled = true;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 8, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base + 1000));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base + 21000));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base + 41000));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_STOP, 0, base + 53000));
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 500, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK_EQ(previous, base + 500);
  CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(previous, base + 1000);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 8);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(previous, base + 21000);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 7);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  CHECK(probe.called);
  CHECK(!probe.exitAccepted);
  CHECK(!probe.surfaceEntered);
  CHECK_EQ(probe.nested, DS_MODE_MIDI_TIMELINE_INVALID);
  CHECK_EQ(mode.midiInputClock.pending, 2);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 31000, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK_EQ(previous, base + 31000);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 6);
  CHECK_EQ(mode.midiInputQueue.count, 2);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 5);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 4);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 3);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 53000, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 2);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 6u);
  CHECK_EQ(commands.accepted, 2);
  CHECK_EQ(commands.commands[1], DS_MIDI_COMMAND_STOP);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 54000, previous, 100), DS_MODE_MIDI_TIMELINE_WAIT);
  mode.engine->runtime.lattice.enabled = false;
  dsMidiBeginPanic(mode.engine->runtime.notes);
  CHECK(dsMidiServiceNotes(mode.engine->runtime.notes, 2048));
  linn::drainMidi();
  CHECK(dsMidiEndPanic(mode.engine->runtime.notes));
  CHECK(dsAsyncEngineDetachMidiClock(async, base + 54000));
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_restart_queue_tracks_latest_command) {
  DsMidiTransportQueue queue;
  dsMidiTransportQueueInit(queue);
  queue.head = DS_MIDI_INPUT_QUEUE_CAPACITY - 1;
  CHECK(!dsMidiInputRestartQueued(queue));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_CONTINUE, 0, 1));
  CHECK(dsMidiInputRestartQueued(queue));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_SPP, 0, 2));
  CHECK(dsMidiInputRestartQueued(queue));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_STOP, 0, 3));
  CHECK(!dsMidiInputRestartQueued(queue));
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 4));
  CHECK(dsMidiInputRestartQueued(queue));
}

TEST(ds_surface_midi_capture_faults_on_corrupt_queue_state) {
  for (byte corruptHead = 0; corruptHead < 2; ++corruptHead) {
    linn::reset();
    DsMode mode;
    DsWorkspaceTransfer transfer;
    DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random);
    DsAsyncEngineTest events = {};
    DsAsyncEngine async;
    dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async));
    CHECK(dsSurfaceBind(mode));
    Global.midiIO = 0;
    linn::drainMidi();
    DsMidiTransportDriverTest commands = {};
    CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
    if (corruptHead) mode.midiInputQueue.head = DS_MIDI_INPUT_QUEUE_CAPACITY;
    else mode.midiInputQueue.count = DS_MIDI_INPUT_QUEUE_CAPACITY + 1;
    CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, micros()));
    CHECK(mode.midiInputQueue.fault);
    CHECK(mode.engine->runtime.fault);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
    dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_midi_timeline_reports_loss_for_owner_cleanup) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.map = 9;
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t base = micros();
  uint32_t previous = base;
  CHECK(dsModeBeginMidiInputCapture(mode, base, dsMidiTransportDriverTestCommand, &commands));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, base));
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  async.runtime.midiRestartRequired = true;
  CHECK(!dsModeRecoverMidiInputCapture(mode, true));
  async.runtime.midiRestartRequired = false;
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 2, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 24000001u, previous, 100), DS_MODE_MIDI_TIMELINE_LOST);
  CHECK_EQ(mode.midiInputClock.status, DS_MIDI_CLOCK_INPUT_LOST);
  CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(previous, base);
  for (byte i = 0; i < DS_MIDI_INPUT_QUEUE_CAPACITY + 1; ++i) linn::midiIn({0xf8});
  CHECK_EQ(mode.midiInputQueue.count, 0);
  CHECK(!mode.midiInputQueue.fault);
  CHECK_EQ(midiClockStatus, midiClockOff);
  DsChordEditor pendingAudition = {};
  pendingAudition.auditionPending = true;
  mode.chordEditor = &pendingAudition;
  CHECK_EQ(dsModeResolveMidiInputLoss(mode, base + 24000001u), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK(!pendingAudition.auditionPending);
  mode.chordEditor = NULL;
  CHECK(async.runtime.midiSyncLost);
  CHECK(async.runtime.midiRestartRequired);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.engine->runtime.lattice.enabled);
  CHECK(mode.midiStopPending);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_YELLOW);
  mode.panel->infoHeld = true;
  DsPanelReadout lostReadout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, lostReadout));
  CHECK(lostReadout.supported);
  CHECK(!strcmp(lostReadout.label, "MIDI CLOCK"));
  CHECK(!strcmp(lostReadout.value, "SYNC LOST"));
  mode.panel->infoHeld = false;
  for (byte i = 0; i < DS_MIDI_INPUT_QUEUE_CAPACITY + 1; ++i) linn::midiIn({0xf8});
  CHECK_EQ(mode.midiInputQueue.count, 0);
  CHECK(!mode.midiInputQueue.fault);
  CHECK(!dsModeRecoverMidiInputCapture(mode, true));
  CHECK(!dsAsyncEngineClearMidiClockLoss(async, base + 24000001u));
  for (int i = 1; i <= 10 && mode.engine->runtime.notes.activeCount; ++i)
    dsSurfaceRuntimeService(base + 24000001u + i * 11000u);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK(!mode.midiStopPending);
  CHECK(!mode.midiTransportActive);
  linn::drainMidi();
  bool outgoingStop = false;
  for (uint8_t value : host::serialOutput()) if (value == 0xfc) outgoingStop = true;
  CHECK(outgoingStop);
  host::advanceMicros(1000);
  CHECK(!dsModeRecoverMidiInputCapture(mode, true));
  CHECK(dsAsyncEngineClearMidiClockLoss(async, base + 24110001u));
  CHECK(async.runtime.midiRestartRequired);
  linn::midiIn({0x90, 60, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CONTINUE, 0, base + 24000002u));
  mode.midiStopPending = true;
  CHECK(!dsModeRecoverMidiInputCapture(mode, true));
  mode.midiStopPending = false;
  host::setSerialTransmitterBusy(true);
  CHECK(!dsModeRecoverMidiInputCapture(mode, true));
  host::setSerialTransmitterBusy(false);
  CHECK(!dsModeRecoverMidiInputCapture(mode, false));
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK(dsMidiDinOutputDrained());
  CHECK(dsSongStateQuiescent(*mode.engine, false, true));
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(!async.runtime.cancelled);
  CHECK(!mode.midiInputClock.pending);
  CHECK(!mode.midiInputClock.halfPending);
  dsSurfaceService(millis());
  CHECK(!dsSurfaceDirty);
  CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_YELLOW);
  CHECK(dsModeRecoverMidiInputCapture(mode, true));
  CHECK_EQ(mode.midiInputQueue.count, 0);
  CHECK_EQ(mode.midiInputClock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK(!mode.midiInputDriver.running);
  CHECK(async.runtime.midiRestartRequired);
  // The previous yellow frame represented clock loss. Check the next scheduled repaint.
  host::advanceMicros(50000);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_YELLOW);
  mode.panel->infoHeld = true;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, lostReadout));
  CHECK(!strcmp(lostReadout.value, "SYNC LOST"));
  mode.panel->infoHeld = false;
  for (byte i = 0; i < DS_MIDI_INPUT_QUEUE_CAPACITY + 1; ++i) linn::midiIn({0xf8});
  CHECK_EQ(mode.midiInputQueue.count, 0);
  CHECK(!mode.midiInputQueue.fault);
  linn::midiIn({0x90, 60, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, base + 24110002u));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base + 24110003u));
  CHECK_EQ(mode.midiInputQueue.count, 2);
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(async.runtime.midiRestartRequired);
  linn::midiIn({0x90, 60, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  uint32_t previousService = mode.engine->serviceMicros;
  mode.engine->serviceMicros = mode.midiInputClock.lastMicros + 1;
  CHECK(!dsModeAttachMidiInputClock(mode));
  mode.engine->serviceMicros = previousService;
  uint32_t previousLfoTime = mode.engine->lfos[0].lastMicros;
  mode.engine->lfos[0].lastMicros = mode.midiInputClock.lastMicros + 1;
  CHECK(!dsModeAttachMidiInputClock(mode));
  CHECK(async.runtime.midiRestartRequired);
  mode.engine->lfos[0].lastMicros = previousLfoTime;
  host::setSerialTransmitterBusy(true);
  CHECK(!dsModeAttachMidiInputClock(mode));
  CHECK(async.runtime.midiRestartRequired);
  host::setSerialTransmitterBusy(false);
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK(!async.runtime.midiRestartRequired);
  previous = base + 24110002u;
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 24110003u, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 24110003u, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(mode.midiInputClock.pending, 0);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_CYAN);
  mode.panel->infoHeld = true;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, lostReadout));
  CHECK(strcmp(lostReadout.value, "SYNC LOST") != 0);
  mode.panel->infoHeld = false;
  linn::midiIn({0x90, 60, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 1);
  dsEngineDiscardPendingOnsets(*mode.engine);
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_STOP, 0, base + 24110004u));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK_EQ(commands.accepted, 3);
  CHECK_EQ(commands.commands[1], DS_MIDI_COMMAND_START);
  CHECK_EQ(commands.commands[2], DS_MIDI_COMMAND_STOP);
  CHECK(dsAsyncEngineDetachMidiClock(async, base + 24110005u));
  linn::drainMidi();
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_timeline_faults_on_stale_input_timestamp) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t base = micros();
  uint32_t previous = base;
  CHECK(dsModeBeginMidiInputCapture(mode, base, dsMidiTransportDriverTestCommand, &commands));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, base));
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base, previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_CLOCK, 0, base - 1));
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, base + 1, previous, 100), DS_MODE_MIDI_TIMELINE_FAULT);
  CHECK(mode.midiInputQueue.fault);
  CHECK(mode.engine->runtime.fault);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK_EQ(previous, base);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_recovered_source_can_be_explicitly_deselected) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  CHECK(dsModeBeginMidiInputCapture(mode, micros(), dsMidiTransportDriverTestCommand, &commands));
  async.runtime.midiRestartRequired = true;
  linn::midiIn({0x90, 36, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  CHECK(dsModeEndMidiInputCapture(mode));
  CHECK(!async.runtime.midiRestartRequired);
  linn::midiIn({0x90, 36, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 1);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_attach_accepts_start_across_micros_rollover) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  mode.engine->serviceMicros = 0xfffffff0u;
  for (byte i = 0; i < 4; ++i) mode.engine->lfos[i].lastMicros = 0xfffffff0u;
  CHECK(dsModeBeginMidiInputCapture(mode, 0xfffffff0u, dsMidiTransportDriverTestCommand, &commands));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_START, 0, 0x10u));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK(dsSurfaceCaptureMidiTransport(DS_MIDI_INPUT_STOP, 0, 0x20u));
  CHECK_EQ(dsModeServiceMidiInputCapture(mode, 1), DS_MIDI_TRANSPORT_READY);
  CHECK(dsAsyncEngineDetachMidiClock(async, 0x21u));
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_loss_during_partial_pulse_panics_and_allows_exit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t previous = micros();
  CHECK(dsModeBeginMidiInputCapture(mode, previous, dsMidiTransportDriverTestCommand, &commands));
  linn::midiIn({0xfa});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  previous = mode.midiInputClock.lastMicros;
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 4, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  linn::midiIn({0xf8});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 1), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK(async.runtime.continuation.active);
  uint32_t lossTime = mode.midiInputClock.lastMicros + 24000001u;
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, lossTime, previous, 100), DS_MODE_MIDI_TIMELINE_LOST);
  DsChordEditor pendingAudition = {};
  pendingAudition.auditionPending = true;
  mode.chordEditor = &pendingAudition;
  CHECK_EQ(dsModeResolveMidiInputLoss(mode, lossTime), DS_ASYNC_MIDI_CLOCK_ERROR);
  CHECK(!pendingAudition.auditionPending);
  mode.chordEditor = NULL;
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  CHECK(mode.midiInputQueue.fault);
  CHECK(mode.engine->runtime.fault);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK(!async.runtime.continuation.active);
  CHECK(dsMidiServiceNotes(mode.engine->runtime.notes, 2048));
  linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_timeline_uses_parser_clock_bytes_end_to_end) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t previous = micros();
  CHECK(dsModeBeginMidiInputCapture(mode, previous, dsMidiTransportDriverTestCommand, &commands));
  linn::midiIn({0xfa});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  previous = mode.midiInputClock.lastMicros;
  CHECK(dsModeAttachMidiInputClock(mode));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 4, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  linn::midiIn({0xf8});
  CHECK_EQ(midiClockStatus, midiClockOff);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 60), 3);
  linn::midiIn({0xfc});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  CHECK_EQ(commands.accepted, 2);
  CHECK_EQ(commands.commands[0], DS_MIDI_COMMAND_START);
  CHECK_EQ(commands.commands[1], DS_MIDI_COMMAND_STOP);
  dsMidiBeginPanic(mode.engine->runtime.notes);
  CHECK(dsMidiServiceNotes(mode.engine->runtime.notes, 2048));
  linn::drainMidi();
  CHECK(dsMidiEndPanic(mode.engine->runtime.notes));
  CHECK(dsAsyncEngineDetachMidiClock(async, micros()));
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_external_clock_does_not_run_internal_clock_and_stops_safely) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator;
  DsGeneratorSession session;
  DsGeneratorSong song = {};
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngineTest events = {};
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  linn::drainMidi();
  DsMidiTransportDriverTest commands = {};
  uint32_t previous = micros();
  CHECK(dsModeBeginMidiInputCapture(mode, previous, dsMidiTransportDriverTestCommand, &commands));
  CHECK(!dsSurfaceRequestStart(micros()));
  linn::midiIn({0xfa});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  previous = mode.midiInputClock.lastMicros;
  CHECK(dsModeAttachMidiInputClock(mode));
  mode.midiInputDriver.running = false;
  CHECK(!dsSurfaceRequestStart(micros()));
  mode.midiInputDriver.running = true;
  async.runtime.midiRestartRequired = true;
  CHECK(!dsSurfaceRequestStart(micros()));
  async.runtime.midiRestartRequired = false;
  dsSurfacePlayback = DS_SURFACE_PAUSED;
  CHECK(dsSurfaceRequestPause());
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_RESET_REQUESTED);
  CHECK(!mode.engine->runtime.fault);
  CHECK(dsSurfaceRequestStop());
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceRequestStart(micros()));
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.directGeneratorPending = true;
  mode.directGeneratorReset = true;
  mode.engine->chord.position = 3;
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 0u);
  CHECK(mode.directGeneratorPending && mode.directGeneratorReset);
  CHECK_EQ(mode.engine->chord.position, 3);
  mode.directGeneratorPending = false;
  mode.directGeneratorReset = false;
  CHECK(dsEngineEventUnbindGenerator(adapter));
  linn::midiIn({0xf8});
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 100), DS_MODE_MIDI_TIMELINE_READY);
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(mode.engine->runtime.lattice.transport, 0u);
  CHECK_EQ(mode.midiInputClock.pending, 1);
  CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(dsModeServiceMidiInputTimeline(mode, micros(), previous, 1), DS_MODE_MIDI_TIMELINE_WAIT);
  CHECK(async.runtime.continuation.active);
  CHECK(dsSurfaceRequestStop());
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOP_REQUESTED);
  CHECK(!mode.engine->runtime.fault);
  CHECK(async.runtime.continuation.active);
  linn::midiIn({0xfc});
  for (int i = 0; i < 100 && mode.midiInputDriver.running; ++i) {
    DsModeMidiTimelineResult result = dsModeServiceMidiInputTimeline(mode, micros(), previous, 1);
    CHECK(result == DS_MODE_MIDI_TIMELINE_READY || result == DS_MODE_MIDI_TIMELINE_WAIT);
  }
  CHECK(!mode.midiInputDriver.running);
  CHECK(!async.runtime.continuation.active);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.engine->runtime.fault);
  linn::drainMidi();
  CHECK(dsAsyncEngineDetachMidiClock(async, micros()));
  CHECK(dsModeEndMidiInputCapture(mode));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_k1_stages_grouped_edits_and_commits_on_last_release) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(18, 0, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK_EQ(mode.engine->harmony.tonic, 0);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(readout.integer, 1);
  for (byte i = 0; i < 2; ++i) {
    linn::press(23, 2, 2000, 2000, 600);
    linn::release(23, 2);
  }
  CHECK_EQ(mode.panel->selection[DS_PAGE_SONG], 2);
  mode.panel->decimalPlaces = 2;
  linn::press(18, 1, 2000, 2000, 600);
  CHECK(mode.panel->stripActive);
  mode.panel->stripPosition = 2000;
  linn::select(18, 1);
  sensorCell->currentCalibratedX = 2064;
  sensorCell->shouldRefreshX = false;
  dsSurfaceMove();
  linn::release(18, 1);
  CHECK(!mode.panel->stripActive);
  CHECK(mode.engine->runtime.clock.tempo == 120);
  CHECK_EQ(session.pending.count, 2);
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  mode.storageBoot = &boot;
  CHECK(!dsSurfaceDeferredReady(mode));
  mode.storageBoot = NULL;
  linn::press(1, 7, 2000, 2000, 600);
  CHECK(mode.grid->owner[7] != 0);
  linn::release(17, 0);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  mode.storageBoot = &boot;
  linn::release(18, 0);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK_EQ(mode.panel->page, DS_PAGE_SONG);
  uint32_t now = dsSurfaceLastService;
  now += 1000;
  dsSurfaceRuntimeService(now);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(session.pending.count, 2);
  boot.status = DS_STORAGE_BOOT_READY;
  now += 1000;
  dsSurfaceRuntimeService(now);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK(dsPanelStripBegin(*mode.panel, 18, 2000));
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2064), DS_PANEL_BUSY);
  CHECK(dsPanelStripEnd(*mode.panel, 18));
  linn::release(1, 7);
  now += 1000;
  dsSurfaceRuntimeService(now);
  CHECK(session.state == DS_DEFER_SESSION_COMMITTING || session.state == DS_DEFER_SESSION_FINISHED);
  for (int i = 0; i < 100 && session.state == DS_DEFER_SESSION_COMMITTING; ++i) {
    now += 1000;
    dsSurfaceRuntimeService(now);
  }
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK_EQ(mode.engine->harmony.tonic, 1);
  CHECK(mode.engine->runtime.clock.tempo == 120.01);
  mode.storageBoot = NULL;
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
  mode.panel->page = DS_PAGE_SONG;
  bool oldSync = mode.panel->syncViews;
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::release(17, 0);
  CHECK(mode.panel->syncViews != oldSync);
  CHECK_EQ(mode.panel->page, DS_PAGE_SONG);
  CHECK(dsModeDetachDeferredPanel(mode, session));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_k1_commit_error_can_retry_or_cancel) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_PANEL_SCRATCH_BYTES, 0xff), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice device = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_PANEL_SCRATCH_BYTES};
  DsPanelScratch scratch;
  CHECK(dsPanelScratchInit(scratch, device));
  DsPanelDeferredSession session;
  CHECK(dsPanelDeferredSessionInitScratch(session, scratch));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  DsBlankFinishTask fence = {};
  CHECK(dsModeBeginStorageFence(mode, fence));
  CHECK(dsModeEndStorageFence(mode, fence));
  uint32_t now = dsSurfaceLastService;
  for (int attempt = 0; attempt < 2; ++attempt) {
    linn::press(17, 0, 2000, 2000, 600);
    linn::press(25, 1, 2000, 2000, 600);
    linn::release(25, 1);
    CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
    fake.failRead = true;
    linn::release(17, 0);
    CHECK_EQ(session.state, DS_DEFER_SESSION_COMMITTING);
    CHECK(!dsModeBeginStorageFence(mode, fence));
    if (!attempt) {
      mode.engine->runtime.lattice.enabled = true;
      dsSurfacePlayback = DS_SURFACE_PLAYING;
      linn::press(20, 0, 2000, 2000, 600);
      linn::release(20, 0);
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
      CHECK(mode.engine->transportPauseRequested);
      CHECK(dsEngineCancelPause(*mode.engine));
      mode.engine->runtime.lattice.enabled = false;
      dsSurfacePlayback = DS_SURFACE_STOPPED;
    }
    for (int i = 0; i < 50 && session.commit.status != DS_DEFER_COMMIT_ERROR; ++i) {
      now += 1000;
      dsSurfaceRuntimeService(now);
    }
    CHECK_EQ(session.commit.status, DS_DEFER_COMMIT_ERROR);
    CHECK_EQ(session.pending.count, 1);
    CHECK_EQ(mode.engine->harmony.tonic, attempt);
    DsPanelReadout readout;
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
    CHECK(!readout.supported);
    CHECK(!strcmp(readout.value, "ERR"));
    CHECK(!strcmp(readout.label, "STORAGE"));
    linn::press(22, 2, 2000, 2000, 600);
    CHECK(mode.panel->infoHeld);
    linn::release(22, 2);
    CHECK(!mode.panel->infoHeld);
    dsSurfaceService(millis());
    CHECK_EQ(getLedColor(17, 0, LED_LAYER_MAIN), COLOR_RED);
    CHECK_EQ(getLedColor(20, 0, LED_LAYER_MAIN), COLOR_RED);
    CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_YELLOW);
    fake.failRead = false;
    byte action = attempt ? 20 : 23;
    linn::press(action, 0, 2000, 2000, 600);
    linn::release(action, 0);
    if (!attempt) {
      for (int i = 0; i < 50 && session.state == DS_DEFER_SESSION_COMMITTING; ++i) {
        now += 1000;
        dsSurfaceRuntimeService(now);
      }
      CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
      CHECK_EQ(mode.engine->harmony.tonic, 1);
    }
    else {
      CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
      CHECK_EQ(mode.engine->harmony.tonic, 1);
      CHECK_EQ(session.pending.count, 0);
    }
  }
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  mode.storageBoot = &boot;
  linn::release(17, 0);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK(dsPanelStripBegin(*mode.panel, 18, 2000));
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2064), DS_PANEL_BUSY);
  CHECK(dsPanelStripEnd(*mode.panel, 18));
  CHECK_EQ(mode.engine->harmony.tonic, 1);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(20, 0, LED_LAYER_MAIN), COLOR_RED);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
  CHECK_EQ(session.pending.count, 0);
  CHECK_EQ(mode.engine->harmony.tonic, 1);
  mode.storageBoot = NULL;
  CHECK(dsModeDetachDeferredPanel(mode, session));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_k1_edits_during_playback_without_stuck_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  DsEngine& engine = *mode.engine;
  engine.chord.steps[0][0] = 1;
  engine.tracks[0].sequence.rows[0][0] = 1;
  engine.tracks[0].channel = 2;
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(engine.runtime.notes.activeCount > 0);
  CHECK(!midiOutQueue.empty());
  linn::select(17, 0);
  dsSurfaceDown();
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  linn::select(25, 1);
  dsSurfaceDown();
  dsSurfaceRelease();
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK_EQ(engine.harmony.tonic, 0);
  uint64_t before = engine.runtime.lattice.transport;
  uint32_t lfoBefore = engine.lfos[0].phase;
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(engine.runtime.lattice.transport > before);
  CHECK(engine.lfos[0].phase != lfoBefore);
  CHECK_EQ(engine.harmony.tonic, 0);
  linn::select(17, 0);
  dsSurfaceRelease();
  for (int i = 0; i < 200 && session.state != DS_DEFER_SESSION_FINISHED &&
       dsSurfacePlayback != DS_SURFACE_FAULT; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(dsSurfaceRequestStop());
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 50 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
    linn::drainMidi();
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  bool hasNoteOff = false;
  for (byte b : host::serialOutput()) if ((b & 0xf0) == 0x80) hasNoteOff = true;
  CHECK(hasNoteOff);
  CHECK(dsModeDetachDeferredPanel(mode, session));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_mode_deferred_edit_is_cancelled_before_exit_and_blocks_save) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  CHECK(!dsModeAttachDeferredPanel(mode, session));
  DsEngine other;
  DsTestRandom otherRandom = {};
  CHECK(dsTestEngineInit(other, otherRandom));
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, other), DS_PANEL_INVALID);
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 2), DS_PANEL_APPLIED);
  CHECK(!dsModeDetachDeferredPanel(mode, session));
  CHECK(!dsModeFreezeForSave(mode));
  CHECK(dsSurfaceActive());
  DsModeOwner owner;
  dsModeOwnerInit(owner);
  owner.mode = &mode;
  owner.installed = true;
  owner.status = DS_OWNER_ACTIVE;
  dsSurfaceRuntimeServicing = true;
  CHECK(!dsModeOwnerRequestExit(owner));
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  dsSurfaceRuntimeServicing = false;
  CHECK(dsModeOwnerRequestExit(owner));
  CHECK_EQ(owner.status, DS_OWNER_STOPPING);
  CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
  CHECK_EQ(session.pending.count, 0);
  CHECK(mode.deferredPanel == NULL);
  CHECK(session.boundEngine == NULL);
  CHECK_EQ(mode.engine->harmony.tonic, 0);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_mode_deferred_commit_guards_save_exit_and_fault) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SONG] = 2;
  mode.panel->decimalPlaces = 2;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, *mode.panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 25), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredSessionRelease(session));
  CHECK_EQ(dsPanelDeferredSessionService(session, micros(), 1), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(session.commit.applied, 1);
  CHECK(!dsModeFreezeForSave(mode));
  DsModeOwner owner;
  dsModeOwnerInit(owner);
  owner.mode = &mode;
  owner.installed = true;
  owner.status = DS_OWNER_ACTIVE;
  CHECK(!dsModeOwnerRequestExit(owner));
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(!dsModeRequestExit(mode));
  CHECK(dsSurfaceActive());
  CHECK_EQ(mode.phase, DS_MODE_ACTIVE);
  for (int i = 0; i < 10 && session.state == DS_DEFER_SESSION_COMMITTING; ++i)
    dsPanelDeferredSessionService(session, micros(), 32);
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK(mode.engine->runtime.clock.tempo == 120.25);
  CHECK(dsModeFreezeForSave(mode));
  CHECK(!dsSurfaceActive());
  CHECK(dsSurfaceBind(mode));
  mode.panel->selection[DS_PAGE_SONG] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 1), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SONG] = 2;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, *mode.panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 1), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredSessionRelease(session));
  CHECK_EQ(dsPanelDeferredSessionService(session, micros(), 1), DS_DEFER_COMMIT_RUNNING);
  session.commit.servicing = true;
  CHECK(!dsModeMarkFault(mode));
  CHECK_EQ(mode.phase, DS_MODE_FAULT);
  CHECK(mode.engine->runtime.notes.panic);
  session.commit.servicing = false;
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
  CHECK_EQ(session.commit.applied, 1);
  CHECK_EQ(session.pending.count, 0);
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(mode.deferredPanel == NULL);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_mode_owner_reserves_and_releases_external_deferred_scratch) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  DsStoreDevice device = dsEventStoreTestBacking(fake);
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  boot.status = DS_STORAGE_BOOT_READY; // This test isolates owner lifetime from boot scanning.
  DsOwnerTaskWorkspace tasks = {};
  DsOwnerImageWorkspace images = {};
  DsSongSettingsScratch songScratch = {};
  DsMappedEventPhase phase = {};
  DsChordSnapshotReader chords = {};
  DsModeOwner owner;
  dsModeOwnerInit(owner);
  owner.installed = true;
  owner.status = DS_OWNER_ACTIVE;
  owner.mode = &mode;
  owner.transfer = &transfer;
  owner.boot = &boot;
  owner.tasks = &tasks;
  owner.imageWorkspace = &images;
  owner.scratch = &songScratch;
  owner.phase = &phase;
  owner.chords = &chords;
  DsPanelScratch scratch;
  DsPanelDeferredSession session;
  CHECK(dsModeOwnerAttachDeferredScratch(owner, scratch, session));
  CHECK(boot.panelScratchOwner == &owner);
  CHECK(mode.deferredPanel == &session);
  CHECK_EQ(scratch.device.base, DS_LAYOUT_BYTES);
  CHECK_EQ(scratch.device.size, DS_PANEL_SCRATCH_BYTES);
  CHECK(!dsModeOwnerAttachDeferredScratch(owner, scratch, session));
  DsModeOwner challenger = owner;
  challenger.panelScratch = NULL;
  challenger.panelSession = NULL;
  DsPanelScratch secondScratch;
  DsPanelDeferredSession secondSession;
  mode.deferredPanel = NULL;
  CHECK(!dsModeOwnerAttachDeferredScratch(challenger, secondScratch, secondSession));
  mode.deferredPanel = &session;
  scratch.busy = true;
  CHECK(!dsModeOwnerReleaseDeferredScratch(owner));
  scratch.busy = false;
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 2), DS_PANEL_APPLIED);
  CHECK(!dsModeOwnerReleaseDeferredScratch(owner));
  CHECK(dsPanelDeferredSessionRelease(session));
  for (int i = 0; i < 20 && session.state == DS_DEFER_SESSION_COMMITTING; ++i)
    dsPanelDeferredSessionService(session, micros(), 32);
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK_EQ(mode.engine->harmony.tonic, 2);
  CHECK(dsModeOwnerReleaseDeferredScratch(owner));
  CHECK(boot.panelScratchOwner == NULL);
  CHECK(mode.deferredPanel == NULL);
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_INVALID);

  CHECK(dsModeOwnerAttachDeferredScratch(owner, scratch, session));
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 1), DS_PANEL_APPLIED);
  CHECK(dsModeMarkFault(mode));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_FAILED; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_FAILED);
  CHECK(boot.panelScratchOwner == NULL);
  CHECK(owner.panelSession == NULL);
  CHECK(owner.panelScratch == NULL);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
}

TEST(ds_surface_midi_harmonizer_parses_running_notes_and_snapshots_route) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEngine& engine = *mode.engine;
  engine.midiHarmonizer.map = 9; // Kit maps incoming note to itself.
  engine.midiHarmonizer.channel = 3;
  linn::midiIn({0x90, 60, 1, 61, 127, 0x80, 60, 0, 0x90, 62, 0});
  CHECK_EQ(engine.midiPendingCount, 2);
  engine.midiHarmonizer.channel = 5;
  engine.midiHarmonizer.dynamics = 1;
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(engine.midiPendingCount, 0);
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0x92, 60, 88, 0x92, 61, 88};
  CHECK(host::serialOutput() == expected);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_harmonizer_overflow_faults_and_panics) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.map = 9;
  linn::midiIn({0x90, 60, 1, 61, 1, 62, 1, 63, 1, 64, 1, 65, 1, 66, 1, 67, 1, 68, 1});
  CHECK(mode.engine->runtime.fault);
  CHECK(mode.engine->runtime.notes.panic);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_harmonizer_exit_discards_unsent_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.map = 9;
  linn::midiIn({0x90, 60, 100});
  CHECK_EQ(mode.engine->midiPendingCount, 1);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

TEST(ds_surface_midi_harmonizer_retries_and_expires_while_stopped) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.map = 9;
  mode.engine->midiHarmonizer.duration = 2;
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  linn::midiIn({0x90, 60, 100});
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(mode.engine->midiPendingCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  linn::drainMidi();
  linn::midiIn({0x80, 60, 0});
  for (int i = 0; i < 6; ++i) {
    host::advanceMicros(11000);
    dsSurfaceRuntimeService(micros());
  }
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0x90, 60, 88, 0x80, 60, 0};
  CHECK(host::serialOutput() == expected);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_bind_reconciles_meter_before_activation) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsEngine& engine = *mode.engine;
  engine.runtime.lattice.parts[DS_LATTICE_MEASURE].division = 55;
  engine.meterNumerator = 4;
  engine.meterDenominator = 3;
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_MEASURE].queuedDivision, 192);
  engine.runtime.lattice.enabled = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 3), DS_PARAM_BUSY);
  CHECK_EQ(engine.meterNumerator, 4);
  engine.runtime.lattice.enabled = false;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_virtual_bank_stop_and_exit_drain_before_reuse) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsVirtualCvBank& bank = dsWorkspaceArena.dreamsequence.virtualCv;
  CHECK(dsVirtualCvBankInit(bank, micros()));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes& virtualNotes = dsWorkspaceArena.dreamsequence.virtualNotes;
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  DsVirtualCvCcRoute route = bank.ccRoutes[1];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 1, route));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 200, 0, micros()), DS_MIDI_ACCEPTED);
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK(bank.ccRoutes[1].sent);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 200 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(bank.players[1].activeNotes, 0);
  CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(!virtualNotes.panic);
  CHECK_EQ(bank.buses[1].voltage, 0);
  CHECK(bank.ccRoutes[1].enabled);
  CHECK_EQ(bank.ccRoutes[1].lastValue, 0);
  dsMidiBeginPanic(virtualNotes);
  CHECK(!dsSurfaceRequestStart(micros()));
  CHECK(dsMidiEndPanic(virtualNotes));
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(bank.owner == NULL);
  CHECK(!bank.ccRoutes[1].enabled);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_mode_exit_waits_for_virtual_release_before_workspace_restore) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsVirtualCvBank& bank = dsWorkspaceArena.dreamsequence.virtualCv;
  CHECK(dsVirtualCvBankInit(bank, micros()));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes& virtualNotes = dsWorkspaceArena.dreamsequence.virtualNotes;
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 200, 0, micros()), DS_MIDI_ACCEPTED);
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(bank.players[1].activeNotes, 0);
  CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(virtualNotes.panic);
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_RELEASE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  host::advanceMicros(1000);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(!virtualNotes.panic);
  CHECK(bank.owner == NULL);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_retained_virtual_voice_requires_bank_to_start) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsVirtualCvBank& bank = dsWorkspaceArena.dreamsequence.virtualCv;
  DsMidiNotes& notes = dsWorkspaceArena.dreamsequence.virtualNotes;
  CHECK(dsVirtualCvBankInit(bank, micros()));
  dsMidiNotesInit(notes);
  CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, notes));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 3), DS_PARAM_READY);
  CHECK(dsEngineDetachVirtualCv(*mode.engine));
  CHECK_EQ(mode.engine->tracks[0].voice, 3);
  CHECK(!dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 1), DS_PARAM_READY);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_pause_ui_async_resumes_live_note_with_song_continue) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(!async.runtime.continuation.active);
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 200, 0), DS_MIDI_ACCEPTED);
  CHECK(dsSurfaceRequestPause());
  for (int i = 0; i < 300 && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(mode.engine->transportPaused);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  byte position = mode.engine->tracks[0].sequence.cursor.position;
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.engine->transportPaused);
  CHECK_EQ(mode.engine->tracks[0].sequence.cursor.position, position);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_SONG_CONTINUE);
  for (int i = 0; i < 300 && async.midiTransportPending; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  bool positionSeen = false, continueSeen = false;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == 0xf2) positionSeen = true;
    if (out[i] == 0xfb) continueSeen = true;
  }
  CHECK(positionSeen && continueSeen);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_pause_ui_second_k2_resets_without_killing_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEventTrace trace = {};
  CHECK(dsEngineSetArranger(*mode.engine, true, dsArrangerTrace, &trace));
  mode.engine->arranger.raw[0] = 2;
  CHECK(dsArrangerRebuild(mode.engine->arranger, 1));
  mode.engine->arranger.position = 1;
  mode.engine->arranger.queued = 1;
  mode.engine->chord.steps[1][0] = 3;
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase = 1;
  mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].phase = 1;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  CHECK(dsSurfaceRequestPause());
  for (int i = 0; i < 200 && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  bool lookupBusy = true;
  mode.engine->chordLookup = dsGeneratorEventLookup;
  mode.engine->chordLookupContext = &lookupBusy;
  CHECK(dsSurfaceRequestPause());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_RESET_REQUESTED);
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_RESET_REQUESTED);
  CHECK_EQ(mode.engine->chord.activePattern, 0);
  CHECK_EQ(mode.engine->arranger.position, 1);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(mode.transportStartAfterReset);
  CHECK(dsSurfaceRequestPause());
  CHECK(!mode.transportStartAfterReset);
  uint16_t remaining = dsMidiRemaining(mode.engine->runtime.notes, 2047);
  for (int i = 0; i < 30; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK(dsMidiRemaining(mode.engine->runtime.notes, 2047) < remaining);
  lookupBusy = false;
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(mode.transportResetReady);
  CHECK_EQ(mode.engine->arranger.position, 0);
  CHECK_EQ(mode.engine->arranger.queued, 0);
  CHECK_EQ(mode.engine->chord.activePattern, 1);
  CHECK_EQ(mode.engine->chord.position, 0);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.position, 0);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  CHECK(!mode.engine->runtime.notes.panic);
  mode.engine->arranger.position = 1;
  mode.engine->arranger.queued = 1;
  CHECK(dsSurfaceRequestPause());
  CHECK_EQ(mode.engine->arranger.position, 0);
  CHECK_EQ(mode.engine->arranger.queued, 0);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].enabled);
  CHECK(!mode.transportResetReady);
  CHECK(dsEngineSetArranger(*mode.engine, false, NULL, NULL));
  CHECK(dsSurfaceRequestPause());
  for (int i = 0; i < 200 && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  lookupBusy = true;
  CHECK(dsSurfaceRequestPause());
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(mode.transportStartAfterReset);
  for (int i = 0; i < 20; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_RESET_REQUESTED);
  lookupBusy = false;
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_PLAYING; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.transportStartAfterReset);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_pause_ui_k2_k3_preserves_live_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase = 1;
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  CHECK(dsSurfaceRequestPause());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.engine->transportPauseRequested);
  linn::press(20, 0, 2000, 2000, 600);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  linn::release(20, 0);
  for (int i = 0; i < 100 && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(mode.engine->transportPaused);
  CHECK(!mode.engine->runtime.notes.panic);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  uint64_t position = mode.engine->runtime.lattice.transport;
  uint16_t remaining = dsMidiRemaining(mode.engine->runtime.notes, 2047);
  for (int i = 0; i < 30; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(mode.engine->runtime.lattice.transport, position);
  CHECK(dsMidiRemaining(mode.engine->runtime.notes, 2047) < remaining);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.engine->transportPaused);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_pause_ui_cancel_pending_resynchronizes_midi) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(!async.runtime.continuation.active);
  CHECK(dsSurfaceRequestPause());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  CHECK(!mode.midiTransportActive);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(mode.midiResumePending);
  for (int i = 0; i < 300 && (mode.midiResumePending || async.midiTransportPending); ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK(!mode.midiResumePending);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(mode.midiTransportActive);
  CHECK(!mode.engine->transportPaused);
  for (int i = 0; i < 100 && async.runtime.continuation.active; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK(!async.runtime.continuation.active);
  for (int i = 0; i < 1023 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsSurfaceRequestPause());
  CHECK(mode.midiStopPending && mode.midiTransportActive);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(!mode.midiStopPending && mode.midiTransportActive && !mode.midiResumePending);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  bool stopped = false, continued = false;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == 0xfc) stopped = true;
    if (out[i] == 0xfb && stopped) continued = true;
  }
  CHECK(stopped && continued);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_start_waits_for_clock_and_stop_cancels_queued_start) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(async.runtime.continuation.active && async.runtime.continuation.paused);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(dsSurfaceRequestStop());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(async.runtime.continuation.active);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED);
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_GENERATE), DS_PANEL_UNSUPPORTED);
  for (int i = 0; i < 100 && dsSurfacePlayback == DS_SURFACE_START_REQUESTED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!async.runtime.continuation.active);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_START);
  CHECK(dsSurfaceRequestStop());
  linn::drainMidi();
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_stop_preserves_paused_pulse_during_generator_reset) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  mode.engine->lfos[0].syncDivision = 48;
  mode.engine->lfos[0].phase = 0;
  mode.engine->runtime.lattice.enabled = false;
  CHECK(dsLatticeAsyncBegin(async.runtime.continuation, mode.engine->runtime.lattice,
                            dsAsyncRuntimeDispatch, &async.runtime));
  CHECK(async.runtime.continuation.paused);
  mode.engine->runtime.lattice.enabled = true;
  CHECK(dsSurfaceRequestStop());
  CHECK(mode.midiStopPending);
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(mode.engine->lfos[0].phase, 0u);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.engine->runtime.lattice.enabled);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_generator_reset_wait_ages_notes_without_advancing_patterns) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator;
  DsGeneratorSession session;
  DsGeneratorSong song = {};
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.position = 3;
  mode.engine->tracks[0].sequence.cursor.position = 4;
  mode.engine->tracks[0].sequence.rows[0][0] = 1;
  bool lookupBusy = true;
  mode.engine->chordLookup = dsGeneratorEventLookup;
  mode.engine->chordLookupContext = &lookupBusy;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  mode.directGeneratorPending = true;
  mode.directGeneratorReset = true;
  uint64_t transport = mode.engine->runtime.lattice.transport;
  for (int i = 0; i < 100; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK(mode.directGeneratorPending && mode.directGeneratorMidiStopped);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(mode.engine->runtime.lattice.enabled);
  CHECK_EQ(mode.engine->runtime.lattice.transport, transport);
  CHECK_EQ(mode.engine->chord.position, 3);
  CHECK_EQ(mode.engine->tracks[0].sequence.cursor.position, 4);
  CHECK(dsMidiRemaining(mode.engine->runtime.notes, 2047) < 100);
  bool stopSeen = false, clockSeen = false;
  const std::vector<uint8_t>& output = host::serialOutput();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) stopSeen = true;
    if (output[i] == 0xf8) clockSeen = true;
  }
  CHECK(stopSeen && clockSeen);
  lookupBusy = false;
  for (int i = 0; i < 100 && mode.directGeneratorPending; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_generator_resync_waits_for_stop_queue_space) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.midiTransportActive = true;
  mode.engine->chord.position = 3;
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(dsSurfaceGeneratorReset(mode), DS_PARAM_BUSY);
  CHECK(mode.midiTransportActive);
  CHECK_EQ(mode.engine->chord.position, 3);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsSurfaceGeneratorReset(mode), DS_PARAM_READY);
  CHECK_EQ(mode.engine->chord.position, 0);
  CHECK(mode.midiTransportActive);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_START);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1u);
  if (out.size() == 1) CHECK_EQ(out[0], 0xfc);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_generator_resync_midi_transport_while_playing) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom;
  CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw;
  mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator;
  DsGeneratorSession session;
  DsGeneratorSong song = {};
  song.chordAlgorithm = 1;
  song.sequenceAlgorithm = 2;
  song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  bool initialStart = false;
  for (int i = 0; i < 500 && !initialStart; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
    const std::vector<uint8_t>& bytes = host::serialOutput();
    for (size_t j = 0; j < bytes.size(); ++j) if (bytes[j] == 0xfa) initialStart = true;
  }
  CHECK(initialStart);
  host::clearSerialOutput();
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_GENERATE), DS_PANEL_APPLIED);
  bool stopped = false, restarted = false, outOfOrder = false;
  for (int i = 0; i < 2000 && !restarted; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
    const std::vector<uint8_t>& bytes = host::serialOutput();
    for (size_t j = 0; j < bytes.size(); ++j) {
      if (bytes[j] == 0xfc) stopped = true;
      if (bytes[j] == 0xfa) { if (!stopped) outOfOrder = true; else restarted = true; }
    }
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(stopped && restarted && !outOfOrder);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_clock_controls_are_safe_and_change_continue_mode) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsPanelTestFocusTarget(*mode.panel, DS_TARGET_MIDI_CLOCK_OUTPUT));
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "MIDI CLOCK OUT"));
  CHECK(!strcmp(readout.value, "OFF"));
  CHECK_EQ(dsPanelTestTouch(*mode.panel, *mode.grid, *mode.engine, 25, 1, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(*mode.panel, *mode.grid, *mode.engine, 25, 1, false), DS_PANEL_IGNORED);
  CHECK(async.midiClockEnabled);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "ON"));
  mode.midiStopPending = true;
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_BUSY);
  CHECK(async.midiClockEnabled);
  mode.midiStopPending = false;
  mode.midiTransportActive = true;
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_BUSY);
  mode.midiTransportActive = false;
  mode.midiResumePending = true;
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_BUSY);
  mode.midiResumePending = false;
  CHECK(dsPanelTestFocusTarget(*mode.panel, DS_TARGET_MIDI_CONTINUE_MODE));
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "SONG"));
  CHECK_EQ(dsPanelTestTouch(*mode.panel, *mode.grid, *mode.engine, 17, 1, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(*mode.panel, *mode.grid, *mode.engine, 17, 1, false), DS_PANEL_IGNORED);
  CHECK(!mode.engine->midiSongContinue);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "PATTERN"));
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(dsPanelTestFocusTarget(*mode.panel, DS_TARGET_MIDI_CLOCK_OUTPUT));
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_BUSY);
  CHECK(async.midiClockEnabled);
  mode.midiTransportActive = false;
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_BUSY);
  CHECK(async.midiClockEnabled);
  mode.midiTransportActive = true;
  CHECK(dsSurfaceRequestStop());
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_START);
  CHECK(dsSurfaceRequestStop());
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(dsPanelEditDelta(*mode.panel, *mode.engine, -1), DS_PANEL_APPLIED);
  CHECK(!async.midiClockEnabled);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_midi_transport_exit_waits_for_stop_admission) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsModeRequestExit(mode));
  CHECK(mode.midiStopPending);
  CHECK(!dsModeServiceExit(mode, 2048));
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsModeServiceExit(mode, 2048));
  linn::drainMidi();
  const std::vector<uint8_t>& out = host::serialOutput();
  CHECK_EQ(out.size(), 1u);
  if (out.size() == 1) CHECK_EQ(out[0], 0xfc);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_midi_transport_starts_stops_and_continues_under_backpressure) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_START);
  for (int i = 0; i < 100 && async.midiTransportPending; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 20 && async.runtime.continuation.active; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK(!async.runtime.continuation.active);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  bool startSeen = false;
  for (size_t i = 0; i < out.size(); ++i) if (out[i] == 0xfa) startSeen = true;
  CHECK(startSeen);
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsSurfaceRequestStop());
  CHECK(mode.midiStopPending);
  for (int i = 0; i < 10 && dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING);
  CHECK(mode.midiStopPending);
  linn::drainMidi();
  host::clearSerialOutput();
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.midiStopPending);
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 1u);
  if (out.size() == 1) CHECK_EQ(out[0], 0xfc);
  host::clearSerialOutput();
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_SONG_CONTINUE);
  for (int i = 0; i < 300 && async.midiTransportPending; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  out = host::serialOutput();
  bool positionSeen = false, continueSeen = false;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == 0xf2) positionSeen = true;
    if (out[i] == 0xfb) continueSeen = true;
  }
  CHECK(positionSeen && continueSeen);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_full_generator_resets_at_idle_during_playback) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom;
  CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw;
  mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator;
  DsGeneratorSession session;
  DsGeneratorSong song = {};
  song.chordAlgorithm = 1;
  song.sequenceAlgorithm = 2;
  song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_GENERATE), DS_PANEL_APPLIED);
  CHECK(mode.directGeneratorQueued);
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_GENERATE), DS_PANEL_BUSY);
  for (int i = 0; i < 10000 && mode.directGeneratorPending; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.queuedPattern, 255);
  CHECK(!mode.engine->runtime.fault);
  for (int i = 0; i < 100 && !async.runtime.continuation.active; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK(async.runtime.continuation.active);
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_SEQ_GENERATE), DS_PANEL_APPLIED);
  CHECK(mode.directGeneratorQueued);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    linn::drainMidi();
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(session.status, DS_GEN_DONE);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_generator_gesture_runs_and_exit_cancels_pending_work) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom;
  CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw;
  mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator;
  DsGeneratorSession session;
  DsGeneratorSong song = {};
  song.chordAlgorithm = 1;
  song.sequenceAlgorithm = 2;
  song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  CHECK(dsSurfaceBind(mode));
  mode.engine->tracks[0].sequence.cursor.position = 5;
  linn::press(16, 0, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  CHECK(mode.directGeneratorPending);
  CHECK_EQ(session.scope, DS_GEN_SEQUENCE);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::release(23, 0);
  linn::release(16, 0);
  uint32_t now = dsSurfaceLastService;
  for (int i = 0; i < 10000 && mode.directGeneratorPending; ++i) {
    now += 1000;
    dsSurfaceRuntimeService(now);
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(mode.engine->tracks[0].sequence.cursor.position, 5);
  CHECK(mode.engine->tracks[0].sequence.rows[0][0] != 0);
  linn::press(16, 0, 2000, 2000, 600);
  linn::press(16, 1, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  CHECK(mode.directGeneratorPending);
  CHECK_EQ(session.scope, DS_GEN_FULL);
  linn::release(23, 0);
  linn::release(16, 1);
  linn::release(16, 0);
  mode.engine->chord.position = 3;
  mode.engine->tracks[1].sequence.cursor.position = 6;
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  for (int i = 0; i < 10000 && mode.directGeneratorPending; ++i) {
    now += 1000;
    dsSurfaceRuntimeService(now);
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(mode.engine->chord.position, 0);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.position, 0);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  linn::press(16, 0, 2000, 2000, 600);
  linn::press(16, 1, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  CHECK(mode.directGeneratorPending);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(session.status, DS_GEN_CANCELLED);
  CHECK(!mode.directGeneratorPending);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_binding_checks_owner_model_and_existing_modes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsModeInit(mode);
  CHECK(!dsSurfaceBind(mode));
  dsTransferActivate(mode, transfer, random);
  seqState[LEFT].running = true;
  CHECK(!dsSurfaceBind(mode));
  seqState[LEFT].running = false;
  seqState[RIGHT].previewEvent.note = 60;
  seqState[RIGHT].previewEvent.remainingDuration = 2;
  CHECK(!dsSurfaceBind(mode));
  seqState[RIGHT].previewEvent.reset();
  seqState[LEFT].steps[1].events[2].note = 64;
  seqState[LEFT].steps[1].events[2].remainingDuration = 2;
  CHECK(!dsSurfaceBind(mode));
  seqState[LEFT].steps[1].events[2].reset();
  Split[LEFT].sequencer = true;
  CHECK(!dsSurfaceBind(mode));
  Split[LEFT].sequencer = false;
  userFirmwareActive = true;
  CHECK(!dsSurfaceBind(mode));
  userFirmwareActive = false;
  Device.serialMode = true;
  CHECK(!dsSurfaceBind(mode));
  Device.serialMode = false;
  displayMode = displayGlobal;
  CHECK(!dsSurfaceBind(mode));
  displayMode = displayNormal;
  LINNMODEL = 128;
  CHECK(!dsSurfaceBind(mode));
  LINNMODEL = 200;
  CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceActive());
  CHECK(!dsSurfaceBind(mode));
  setSplitSequencerEnabled(LEFT, true);
  CHECK(!Split[LEFT].sequencer);
  Split[RIGHT].sequencer = true;
  seqState[RIGHT].turnOn();
  CHECK(!seqState[RIGHT].running);
  Split[RIGHT].sequencer = false;
  dsSurfaceTestFinish(mode, transfer);
  setSplitSequencerEnabled(LEFT, true);
  CHECK(Split[LEFT].sequencer);
}

TEST(ds_surface_chord_editor_saves_intervals_and_keeps_held_step) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_LOADING);
  linn::release(23, 0);
  linn::release(1, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK_EQ(mode.chordEditor->draftMask, 145u);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2000), DS_PANEL_INVALID);
  CHECK(dsPanelStripBegin(*mode.panel, 18, 2000));
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2064), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->draftTag, 4);
  CHECK_EQ(mode.chordEditor->draftMask, 133u);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2000), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->draftTag, 2);
  CHECK_EQ(mode.chordEditor->draftMask, 145u);
  CHECK(dsPanelStripEnd(*mode.panel, 18));
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.chordEditor->draftTag, 4);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK_EQ(mode.chordEditor->draftTag, 2);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(1, 0, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(3, 0, LED_LAYER_MAIN), COLOR_BLUE);
  linn::press(3, 0, 2000, 2000, 600);
  linn::release(3, 0);
  CHECK_EQ(mode.chordEditor->draftMask, 149u);
  CHECK_EQ(mode.chordEditor->draftTag, 1);
  CHECK_EQ(dsChordEditorDelta(mode, -100), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->draftTag, 2);
  CHECK_EQ(dsChordEditorDelta(mode, 32767), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->draftTag, 16);
  CHECK_EQ(dsChordEditorDelta(mode, -32768), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->draftTag, 2);
  linn::press(3, 0, 2000, 2000, 600);
  linn::release(3, 0);
  CHECK_EQ(mode.chordEditor->draftMask, 149u);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_SAVING);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.liveChord == NULL);
  byte name = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 1);
  CHECK_EQ(mask, 149u);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  store.protectedBank = store.latestBank;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::release(1, 7);
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor != NULL);
  if (mode.chordEditor) {
    linn::press(1, 1, 2000, 2000, 600);
    linn::release(1, 1);
    ++store.latestGeneration;
    linn::press(23, 0, 2000, 2000, 600);
    linn::release(23, 0);
    CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_CONFLICT);
    --store.latestGeneration;
    DsModeOwner owner = {};
    owner.installed = true;
    owner.status = DS_OWNER_ACTIVE;
    owner.mode = &mode;
    CHECK(!dsModeOwnerRequestExit(owner));
    linn::press(17, 0, 2000, 2000, 600);
    linn::release(17, 0);
  }
  CHECK(mode.chordEditor == NULL);
  CHECK_EQ(mode.panel->page, DS_PAGE_SONG);
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::release(1, 7);
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor != NULL);
  if (mode.chordEditor) {
    CHECK_EQ(dsChordEditorDelta(mode, -1), DS_PANEL_APPLIED);
    CHECK_EQ(mode.chordEditor->draftMask, 145u);
    linn::press(23, 0, 2000, 2000, 600);
    linn::release(23, 0);
    for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
      now += 1000;
      CHECK(dsModeServiceLiveShift(mode, now));
    }
  }
  CHECK(mode.chordEditor == NULL);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(name, 0);
  CHECK_EQ(mask, 0u);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_chord_editor_auditions_and_releases_notes_while_stopped_and_playing) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest events = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &events));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.channel = 4;
  mode.engine->chord.dynamics = 100;
  mode.engine->chord.duration = 2;
  mode.engine->chord.muted = true;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::release(1, 7);
  uint32_t tick = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  async.runtime.midiRestartRequired = true;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_BUSY);
  CHECK(!mode.chordEditor->auditionPending);
  CHECK_EQ(dsChordEditorAudition(mode), DS_PANEL_BUSY);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  async.runtime.midiRestartRequired = false;
  linn::press(3, 0, 2000, 2000, 600);
  linn::release(3, 0);
  CHECK_EQ(mode.chordEditor->draftMask, 149u);
  mode.engine->runtime.lattice.pulsing = true;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_BUSY);
  mode.engine->runtime.lattice.pulsing = false;
  linn::drainMidi();
  host::clearSerialOutput();
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK(mode.chordEditor->auditionPending);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK(!dsSurfaceRequestStart(micros()));
  linn::press(4, 0, 2000, 2000, 600);
  linn::release(4, 0);
  CHECK_EQ(mode.chordEditor->draftMask, 157u);
  mode.engine->runtime.lattice.pulsing = true;
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK(mode.chordEditor->auditionPending);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  mode.engine->runtime.lattice.pulsing = false;
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK(!mode.chordEditor->auditionPending);
  linn::press(4, 0, 2000, 2000, 600);
  linn::release(4, 0);
  CHECK_EQ(mode.chordEditor->draftMask, 149u);
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(mode.engine->chord.position, 0);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 4);
  linn::drainMidi();
  const byte on[] = {0x93, 48, 127, 0x93, 50, 127, 0x93, 52, 127, 0x93, 55, 127};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(on));
  for (size_t i = 0; i < out.size() && i < sizeof(on); ++i) CHECK_EQ(out[i], on[i]);
  host::clearSerialOutput();
  for (int i = 0; i < 150 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  const byte off[] = {0x83, 48, 0, 0x83, 50, 0, 0x83, 52, 0, 0x83, 55, 0};
  out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(off));
  for (size_t i = 0; i < out.size() && i < sizeof(off); ++i) CHECK_EQ(out[i], off[i]);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor->auditionPending);
  CHECK(dsSurfaceRequestStop());
  CHECK(!mode.chordEditor->auditionPending);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  mode.engine->harmony.scale = 2;
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK(!mode.chordEditor->auditionPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_ERROR);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  mode.engine->harmony.scale = 1;
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->chord.pendingNext, 1);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  CHECK(dsSurfaceRequestStop());
  CHECK_EQ(mode.engine->chord.pendingCount, 0);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  for (int i = 0; i < 150 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 3u);
  if (out.size() == 3) { CHECK_EQ(out[0], 0x83); CHECK_EQ(out[1], 48); CHECK_EQ(out[2], 0); }
  for (int i = 0; i < 1023 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(!midiQueueHasRoom(4));
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  CHECK(!dsSurfaceRequestStart(micros()));
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->chord.pendingNext, 0);
  CHECK_EQ(mode.engine->chord.pendingCount, 4);
  CHECK(!dsSurfaceRequestStart(micros()));
  CHECK(dsSurfaceRequestStop());
  CHECK_EQ(mode.engine->chord.pendingCount, 0);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->chord.pendingCount, 4);
  mode.engine->chord.channel = 5;
  linn::drainMidi();
  host::clearSerialOutput();
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  host::advanceMicros(1000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(mode.engine->chord.pendingCount, 0);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 3 * 128 + 48), 2);
  CHECK_EQ(dsMidiRemaining(mode.engine->runtime.notes, 4 * 128 + 48), 0);
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(on));
  for (size_t i = 0; i < out.size() && i < sizeof(on); ++i) CHECK_EQ(out[i], on[i]);
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  for (int i = 0; i < 150 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  host::clearSerialOutput();
  mode.engine->chord.channel = 4;
  mode.engine->chord.strumStyle = 3;
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK(mode.engine->chord.strum.active);
  for (int i = 0; i < 1000 && (mode.engine->chord.pendingCount || mode.engine->runtime.notes.activeCount); ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK_EQ(mode.engine->chord.pendingCount, 0);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  out = host::serialOutput();
  const byte strum[] = {55, 52, 50, 48};
  byte onset = 0;
  for (size_t i = 0; i + 2 < out.size(); i += 3) if (out[i] == 0x93) {
    if (onset < sizeof(strum)) CHECK_EQ(out[i + 1], strum[onset]);
    ++onset;
  }
  CHECK_EQ(onset, sizeof(strum));
  mode.engine->chord.strumStyle = 1;
  DsVirtualCvBank virtualBank;
  DsMidiNotes virtualNotes;
  CHECK(dsVirtualCvBankInit(virtualBank, micros()));
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualCv(*mode.engine, virtualBank));
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  mode.engine->chord.voice = 2;
  mode.engine->runtime.clock.lastMicros = micros();
  mode.engine->runtime.clock.phase = 0;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(virtualNotes.activeCount, 4);
  CHECK_EQ(virtualBank.players[0].activeNotes, 4);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  for (int i = 0; i < 150 && virtualNotes.activeCount; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK_EQ(virtualBank.players[0].activeNotes, 0);
  mode.engine->chord.voice = 1;
  CHECK(dsEngineDetachVirtualCv(*mode.engine));
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor->auditionPending);
  CHECK(dsSurfaceRequestStop());
  CHECK(!mode.chordEditor->auditionPending);
  for (int i = 0; i < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK(dsSurfaceRequestPause());
  for (int i = 0; i < 1000 && dsSurfacePlayback != DS_SURFACE_PAUSED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 4);
  for (int i = 0; i < 150 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 100 && dsSurfacePlayback == DS_SURFACE_START_REQUESTED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  byte before = mode.engine->chord.position;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K2), DS_PANEL_APPLIED);
  tick += 1000;
  CHECK(dsModeServiceLiveShift(mode, tick));
  CHECK_EQ(mode.engine->chord.position, before);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 4);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
    linn::drainMidi();
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_routes_grid_panel_and_restores_playing) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(3, 7, 2000, 2000, 600);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  CHECK(dsSurfaceOwns(3, 7));
  linn::release(3, 7);
  CHECK(!dsSurfaceOwns(3, 7));
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  linn::press(20, 3, 2000, 2000, 600);
  linn::release(20, 3);
  CHECK_EQ(mode.panel->page, DS_PAGE_SEQ2);
  CHECK_EQ(mode.grid->view, DS_GRID_SEQUENCE);
  CHECK_EQ(mode.grid->track, 1);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.engine->tracks[1].channel, 2);
  CHECK_EQ(mode.engine->tracks[0].channel, 1);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(20, 3, LED_LAYER_MAIN), COLOR_GREEN);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
  linn::press(4, 4, 2000, 2000, 600);
  CHECK_EQ(noteTouchMapping[LEFT].noteCount, 1);
  linn::release(4, 4);
}

TEST(ds_surface_snapshot_uses_captured_coordinates_instead_of_live_scan) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  linn::select(8, 0);
  DsTouchEvent touch = {100, 1, 0, 3, 7, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3); CHECK(dsSurfaceOwns(3, 7));
  CHECK(!dsSurfaceOwns(8, 0));
  touch.kind = DS_TOUCH_UP;
  dsSurfaceReleaseSnapshot(touch, NULL);
  CHECK(!dsSurfaceOwns(3, 7)); CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  touch = {200, 1234, 0, 22, 2, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK(mode.panel->infoHeld); CHECK_EQ(mode.panel->infoStartMillis, 1234u);
  touch.kind = DS_TOUCH_UP; dsSurfaceReleaseSnapshot(touch, NULL);
  CHECK(!mode.panel->infoHeld);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_foot_sustain_emits_press_and_release) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  Global.currentPerSplit = LEFT; Global.splitActive = false;
  Global.switchAssignment[SWITCH_FOOT_L] = ASSIGNED_SUSTAIN;
  Global.ccForSwitchSustain[SWITCH_FOOT_L] = 64;
  Split[LEFT].midiMode = oneChannel; Split[LEFT].midiChanMain = 1;
  footSwitchState[SWITCH_FOOT_L] = false;
  handleFootSwitchState(SWITCH_FOOT_L, true);
  host::advanceMicros(10000);
  handleFootSwitchState(SWITCH_FOOT_L, false);
  linn::drainMidi();
  CHECK(host::serialOutput() == std::vector<byte>({0xb0, 64, 127, 0xb0, 64, 0}));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(midi_settings_reset_ordinary_poly_pressure_tracking) {
  linn::reset();
  Split[LEFT].midiMode = oneChannel; Split[LEFT].midiChanMain = 1;
  MidiExpressionTable& pressure = midiExpressionHistory()->polyPressure;
  pressure.moment[15][127] = 0x12345678;
  receivedNrpn(0, oneChannel, 1);
  CHECK_EQ(pressure.moment[15][127], 0u);
}

TEST(ds_surface_guitar_preview_uses_ordinary_note_tracking) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  Global.currentPerSplit = LEFT; Global.guitarTuning[0] = 60;
  Split[LEFT].midiMode = oneChannel; Split[LEFT].midiChanMain = 1;
  guitarTuningPreviewNote = guitarTuningPreviewChannel = -1;
  lastValueMidiNotesOn[LEFT][60][0] = 0;
  setDisplayMode(displayGuitarTuning); linn::select(1, 0);
  handleNonPlayingTouch();
  CHECK(dsSurfaceActive()); CHECK_EQ(guitarTuningPreviewNote, 60);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  ensureGuitarTuningPreviewNoteRelease();
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  setDisplayMode(displayNormal); linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_keeps_order_and_uses_captured_input) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {};
  CHECK(dsTouchQueueInit(queue, slots, 2, 0));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 0));
  DsTouchEvent touch = {10, 1, 0, 3, 7, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, touch));
  touch = {20, 2, 0, 3, 7, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, touch));
  DsTimelineSource source = {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTouchReplayDispatch, &replay, 0));
  linn::select(8, 0);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3); CHECK(dsSurfaceOwns(3, 7));
  CHECK(!dsTouchReplayClose(replay));
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK(!dsSurfaceOwns(3, 7)); CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayClose(replay)); CHECK(dsTouchQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_strip_handoff_uses_captured_position) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  DsTouchEvent slots[4] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 4, 0));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 0));
  DsTouchEvent touch = {10, 1, 1000, 18, 1, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, touch));
  touch = {20, 2, 1300, 19, 1, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, touch));
  touch = {30, 3, 0, 18, 1, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, touch));
  touch = {40, 4, 0, 19, 1, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, touch));
  DsTimelineSource source = {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTouchReplayDispatch, &replay, 0));
  cell(19, 1).currentCalibratedX = 3500;
  CHECK_EQ(dsTimelineService(timeline, 40), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 40), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 40), DS_TIMELINE_MORE);
  CHECK_EQ(mode.panel->stripOwner, 19); CHECK_EQ(mode.panel->stripPosition, 1300);
  CHECK_EQ(dsTimelineService(timeline, 40), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 40), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayClose(replay)); CHECK(dsTouchQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_abort_requires_queue_cleanup) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  DsTouchEvent slots[1] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 1, 0));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 0));
  CHECK(!dsTouchReplayAbort(replay)); CHECK(dsTouchQueueAbort(queue));
  mode.panel->infoHeld = true; CHECK(!dsTouchReplayAbort(replay));
  mode.panel->infoHeld = false; CHECK(dsTouchReplayAbort(replay));
  dsSurfaceTestFinish(mode, transfer);
}

struct DsSurfaceTimelineComposition {
  DsMode* mode;
  DsTimelineRuntime* runtime;
  DsTouchReplay* touch;
};

struct DsSurfaceResumeComposition {
  DsMode* mode;
  DsTimelineRuntime* runtime;
  DsSurfaceOrderedResume* start;
};
static DsTimelineDispatch dsSurfaceResumeCompositionAction(void* raw, byte source, uint32_t timestamp,
                                                           uint64_t token, boolean resume) {
  DsSurfaceResumeComposition& action = *(DsSurfaceResumeComposition*)raw;
  action.mode->engine->serviceMicros = timestamp;
  return source == 0 ? dsTimelineRuntimePulse(action.runtime, source, timestamp, token, resume) :
    dsSurfaceOrderedResumeDispatch(action.start, source, timestamp, token, resume);
}

TEST(ds_surface_ordered_resume_retries_stop_then_cancels_without_losing_start) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) {
    mode.engine->tracks[i].sequence.muted = true;
    mode.engine->tracks[i].sequence.cursor.startMode = 1;
    mode.engine->tracks[i].sequence.cursor.playing = false;
  }
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; mode.engine->midiSongContinue = true;
  mode.midiTransportStarted = false; mode.midiTransportActive = false;
  dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t start = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = start;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume task = {};
  CHECK(!dsSurfaceOrderedResumeAttach(task, mode, source, 8));
  CHECK(dsSurfaceOrderedResumeAttach(task, mode, source, 1));
  CHECK(!dsSurfaceOrderedResumeAttach(task, mode, source, 1));
  CHECK(!dsQuarterResumeClose(source)); CHECK(!dsQuarterResumeAbort(source)); CHECK(source.active);
  async.runtime.servicing = true;
  CHECK(!dsSurfaceOrderedResumeClose(task)); CHECK(!dsSurfaceOrderedResumeAbort(task));
  async.runtime.servicing = false;
  uint32_t deadline = 0; uint64_t token = 0;
  CHECK_EQ(dsSurfaceOrderedResumePeek(&task, task.stopTimestamp, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK_EQ(dsSurfaceOrderedResumePeek(&task, mode.engine->serviceMicros, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK_EQ(dsSurfaceOrderedResumePeek(&task, deadline, token), DS_TIMELINE_EMPTY);
  CHECK(!dsSurfaceOrderedResumeBegin(task, mode, source, 1, start + 1)); CHECK(!source.scheduled);
  CHECK(dsSurfaceOrderedResumeBegin(task, mode, source, 1, start));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED); CHECK(source.scheduled);
  for (byte i = 0; i < 3; ++i) CHECK(mode.engine->tracks[i].sequence.cursor.playing);
  async.runtime.servicing = true; CHECK(!dsSurfaceOrderedResumeCancelPause(task, start));
  async.runtime.servicing = false;
  mode.engine->transportPaused = false; CHECK(!dsSurfaceOrderedResumeCancelPause(task, start));
  mode.engine->transportPaused = true;
  CHECK(dsSurfaceOrderedResumeCancelPause(task, start)); CHECK(source.scheduled);
  CHECK_EQ(dsSurfaceOrderedResumePause(task, start, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsSurfaceOrderedResumePeek(&task, deadline, token), DS_TIMELINE_ITEM);
  CHECK_EQ(dsSurfaceOrderedResumeDispatch(&task, 2, deadline, token, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(!task.dispatched); CHECK(dsSurfaceOrderedResumeRelease(&task, token));
  CHECK(!dsSurfaceOrderedResumeCommit(&task, token));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsSurfaceOrderedResumePause(task, start, false), DS_TIMELINE_PENDING);
  CHECK(task.stopPending); CHECK(!task.stopRequested); CHECK(source.scheduled);
  CHECK(!dsSurfaceOrderedResumeCancelPause(task, start));
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSurfaceOrderedResumePause(task, start, true), DS_TIMELINE_ACCEPTED);
  CHECK(task.stopRequested); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  linn::drainMidi(); std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1u); if (out.size() == 1) CHECK_EQ(out[0], 0xfcu);
  host::clearSerialOutput(); CHECK(dsSurfaceOrderedResumeCancelPause(task, start));
  CHECK(!task.stopRequested); CHECK(source.scheduled);
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&task, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 1, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceResumeComposition action = {&mode, &runtime, &task}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceResumeCompositionAction, &action, start));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 30000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 400 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(task.active); CHECK(!task.completed); CHECK(source.scheduled);
  CHECK_EQ(dsTimedClockSetTempo(clock, start + 30000, 240), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsSurfaceOrderedResumePeek(&task, deadline, token), DS_TIMELINE_ITEM);
  CHECK(deadline >= start + 77500 && deadline <= start + 77501);
  CHECK(dsSurfaceOrderedResumeRelease(&task, token));
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 77501)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 400 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(task.active); CHECK(task.completed); CHECK(!source.scheduled); CHECK(!mode.engine->transportPaused);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_SONG_CONTINUE);
  CHECK(dsTimelineClose(timeline)); CHECK(dsSurfaceOrderedResumeClose(task));
  CHECK(dsQuarterResumeClose(source)); CHECK(dsSystemBeatClose(beat));
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK_EQ(dsAsyncEngineStopMidiTransport(async), DS_MIDI_ACCEPTED);
  mode.midiTransportActive = false; mode.engine->runtime.lattice.enabled = false;
  dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

struct DsOrderedResetLookup {
  DsSurfaceOrderedResume* task; uint32_t timestamp; bool busy, inside;
  DsTimelineDispatch nested;
};
static DsCustomChordStatus dsOrderedResetLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsOrderedResetLookup& state = *(DsOrderedResetLookup*)raw;
  if (state.inside) return DS_CUSTOM_BUSY;
  state.inside = true;
  state.nested = dsSurfaceOrderedResumeReset(*state.task, state.timestamp, true);
  state.inside = false;
  return state.busy ? DS_CUSTOM_BUSY : DS_CUSTOM_DEFAULT;
}
static DsCustomChordStatus dsOrderedResetModeFaultLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  ((DsMode*)raw)->phase = DS_MODE_FAULT;
  return DS_CUSTOM_BUSY;
}

TEST(ds_surface_ordered_reset_retries_midi_and_storage_without_losing_start) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume task = {}; CHECK(dsSurfaceOrderedResumeAttach(task, mode, source, 1));
  CHECK(dsSurfaceOrderedResumeBegin(task, mode, source, 1, now));
  CHECK_EQ(dsSurfaceOrderedResumePause(task, now, false), DS_TIMELINE_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  DsOrderedResetLookup lookup = {&task, now, true, false, DS_TIMELINE_ACCEPTED};
  mode.engine->chordLookup = dsOrderedResetLookup; mode.engine->chordLookupContext = &lookup;
  mode.engine->arrangerEnabled = true; mode.engine->arranger.raw[0] = 2;
  mode.engine->arranger.position = 1; mode.engine->arranger.queued = 1;
  mode.engine->chord.position = 3; mode.engine->runtime.lattice.transport = 77;
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, false), DS_TIMELINE_PENDING);
  CHECK_EQ(task.resetStage, 1); CHECK(source.scheduled); CHECK(task.stopRequested);
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now + 1, true), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(!dsSurfaceOrderedResumeCancelPendingReset(task, now + 1));
  CHECK(dsSurfaceOrderedResumeCancelPendingReset(task, now)); CHECK_EQ(task.resetStage, 0);
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, false), DS_TIMELINE_PENDING);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, true), DS_TIMELINE_PENDING);
  CHECK_EQ(task.resetStage, 2); CHECK_EQ(mode.engine->chord.position, 3);
  CHECK_EQ(lookup.nested, DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(mode.engine->chord.activePattern, 0); CHECK_EQ(mode.engine->arranger.position, 1);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 77u); CHECK(source.scheduled);
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, true), DS_TIMELINE_PENDING);
  linn::drainMidi(); std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 1u); if (output.size() == 1) CHECK_EQ(output[0], 0xfcu);
  lookup.busy = false;
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, true), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(task.resetStage, 0); CHECK(task.restartAsStart); CHECK(task.stopRequested);
  CHECK(source.scheduled); CHECK_EQ(mode.engine->chord.position, 0);
  CHECK_EQ(mode.engine->chord.activePattern, 1); CHECK_EQ(mode.engine->arranger.position, 0);
  CHECK_EQ(mode.engine->arranger.queued, 0);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 0u); CHECK(mode.engine->transportPaused);
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, true), DS_TIMELINE_DISPATCH_ERROR);
  mode.engine->arranger.position = 3; mode.engine->arranger.queued = 2;
  CHECK_EQ(dsSurfaceOrderedResumeReset(task, now, false), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(mode.engine->arranger.position, 0); CHECK_EQ(mode.engine->arranger.queued, 0);
  linn::drainMidi(); CHECK_EQ(host::serialOutput().size(), 1u);
  CHECK(dsSurfaceOrderedResumeAbort(task)); CHECK(dsSystemBeatClose(beat));
  CHECK(dsTimelineRuntimeDetach(runtime)); mode.surfaceStartFromPause = false;
  dsSurfacePlayback = DS_SURFACE_PAUSED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_resume_pause_then_restart_reuses_timeline_source) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t start = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = start;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume task = {}; CHECK(dsSurfaceOrderedResumeAttach(task, mode, source, 1));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&task, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 1, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceResumeComposition action = {&mode, &runtime, &task}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceResumeCompositionAction, &action, start));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start));
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_READY);
  CHECK(dsSurfaceOrderedResumeBegin(task, mode, source, 1, start));
  CHECK(!dsSurfaceOrderedResumeClose(task));
  CHECK_EQ(dsSurfaceOrderedResumePause(task, start, false), DS_TIMELINE_ACCEPTED);
  CHECK(task.stopRequested); CHECK(source.scheduled);
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 150000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(task.completed); CHECK(mode.engine->transportPaused); CHECK(!source.scheduled);
  uint32_t second = clock.clock->lastMicros; mode.engine->serviceMicros = second;
  CHECK(dsSurfaceOrderedResumeBegin(task, mode, source, 1, second));
  CHECK(dsSurfaceOrderedResumeCancelPause(task, second)); CHECK(source.scheduled);
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 300000)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(task.completed); CHECK(!mode.engine->transportPaused); CHECK(!source.scheduled);
  CHECK(dsTimelineClose(timeline)); CHECK(dsSurfaceOrderedResumeClose(task));
  CHECK(dsQuarterResumeClose(source)); CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeDetach(runtime));
  mode.engine->runtime.lattice.enabled = false; dsSurfacePlayback = DS_SURFACE_STOPPED;
  linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_resume_abort_releases_pins_after_pending_stop) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t start = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = start;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume task = {}; CHECK(dsSurfaceOrderedResumeAttach(task, mode, source, 1));
  CHECK(dsSurfaceOrderedResumeBegin(task, mode, source, 1, start));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsSurfaceOrderedResumePause(task, start, false), DS_TIMELINE_PENDING);
  linn::drainMidi(); host::clearSerialOutput();
  uint64_t serial = source.serial; source.serial = UINT64_MAX;
  CHECK(!dsSurfaceOrderedResumeAbort(task)); CHECK(task.active); CHECK(task.stopPending);
  CHECK(source.dependent == &task); CHECK(beat.dependent == &source);
  source.serial = serial; source.fault = true; mode.phase = DS_MODE_FAULT;
  CHECK(dsSurfaceOrderedResumeAbort(task)); mode.phase = DS_MODE_ACTIVE;
  CHECK(!task.active); CHECK(!source.active); CHECK(source.fault); CHECK(beat.dependent == NULL);
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeDetach(runtime));
  mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_PAUSED;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_starts_stopped_transport_at_sync) {
  for (byte resume = 0; resume < 2; ++resume) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode)); mode.engine->chord.muted = true;
  mode.engine->midiSongContinue = true;
  for (byte i = 0; i < 3; ++i) {
    mode.engine->tracks[i].sequence.muted = true;
    mode.engine->tracks[i].sequence.cursor.startMode = 1;
    mode.engine->tracks[i].sequence.cursor.playing = false;
  }
  mode.engine->lfos[0].resetPolicy = DS_LFO_RESET_START;
  mode.engine->lfos[0].syncDivision = 12; mode.engine->lfos[0].phase = 0x12345678u;
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!mode.engine->transportPaused);
  mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].phase = 1;
  mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].downbeat = true;
  uint16_t newDivision = mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].division == 24 ? 12 : 24;
  CHECK(dsSprocketQueueDivision(mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD], newDivision));
  uint16_t oldSixteenth = mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].division;
  uint16_t newSixteenth = oldSixteenth == 24 ? 12 : 24;
  CHECK(dsSprocketQueueDivision(mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH], newSixteenth));
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  CHECK(start.restartAsStart);
  CHECK(dsSurfaceOrderedResumeSetStartMethod(start, !resume));
  DsTouchEvent touchSlots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 2, now));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1)); CHECK(dsTouchReplayBindResume(touch, start));
  DsTouchEvent down = {now + 1000u, 1, 0, 23, 0, DS_TOUCH_DOWN};
  DsTouchEvent up = {now + 1500u, 2, 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(queue, down)); CHECK(dsTouchQueuePush(queue, up));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &touch, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, now + 2000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED);
  CHECK(start.startedStopped); CHECK_EQ(start.restartAsStart, !resume); CHECK(source.scheduled);
  CHECK(!dsSurfaceOrderedResumeSetStartMethod(start, resume));
  CHECK_EQ(mode.engine->lfos[0].phase, 0u);
  for (byte i = 0; i < 3; ++i) CHECK(mode.engine->tracks[i].sequence.cursor.playing);
  CHECK(mode.engine->transportPaused); CHECK(!mode.engine->runtime.lattice.enabled);
  CHECK_EQ(mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].phase,
           mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].division);
  CHECK_EQ(mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].division, newDivision);
  CHECK_EQ(mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].queuedDivision, newDivision);
  CHECK_EQ(mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].division, oldSixteenth);
  CHECK_EQ(mode.engine->runtime.lattice.parts[DS_LATTICE_SIXTEENTH].queuedDivision, newSixteenth);
  CHECK(!mode.engine->runtime.lattice.parts[DS_LATTICE_CHORD].downbeat);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi(); CHECK(host::serialOutput().empty());
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, now + 200000)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(start.completed); CHECK(!mode.engine->transportPaused); CHECK(!source.scheduled);
  linn::drainMidi(); std::vector<uint8_t> output = host::serialOutput();
  unsigned starts = 0, continues = 0;
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfau) ++starts;
    if (output[i] == 0xfbu) ++continues;
  }
  CHECK_EQ(starts, resume ? 0u : 1u); CHECK_EQ(continues, resume ? 1u : 0u);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayUnbindResume(touch)); CHECK(dsTouchReplayClose(touch));
  CHECK(dsTouchQueueClose(queue)); CHECK(dsSurfaceOrderedResumeClose(start)); CHECK(dsQuarterResumeClose(source));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeDetach(runtime));
  CHECK_EQ(dsAsyncEngineStopMidiTransport(async), DS_MIDI_ACCEPTED);
  mode.midiTransportActive = false; mode.engine->runtime.lattice.enabled = false;
  dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_touch_replay_resumes_and_retries_stop_before_k3_cancel) {
  for (byte stopped = 0; stopped < 2; ++stopped) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode)); mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = !stopped; mode.engine->midiSongContinue = true;
  mode.midiTransportStarted = false; mode.midiTransportActive = false;
  dsSurfacePlayback = stopped ? DS_SURFACE_STOPPED : DS_SURFACE_PAUSED;
  uint32_t startTime = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = startTime;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[6] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 6, startTime));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1));
  CHECK(dsTouchReplayBindResume(touch, start)); CHECK(!dsSurfaceOrderedResumeClose(start));
  CHECK(!dsSurfaceOrderedResumeAbort(start)); CHECK(!dsTouchReplayClose(touch));
  const byte columns[] = {23,23,20,20,23,23};
  for (byte i = 0; i < 6; ++i) {
    DsTouchEvent event = {startTime + 1000u + i * 500u, (uint32_t)i + 1, 0, columns[i], 0,
      (byte)(i % 2 ? DS_TOUCH_UP : DS_TOUCH_DOWN)};
    CHECK(dsTouchQueuePush(queue, event));
  }
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &touch, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, startTime));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 4000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && !start.stopPending && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(start.stopPending); CHECK(source.scheduled);
  CHECK(dsSurfaceOwns(20, 0)); CHECK_EQ(queue.count, 4);
  linn::drainMidi(); host::clearSerialOutput();
  for (int i = 0; i < 150 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(queue.count, 0); CHECK(source.scheduled);
  CHECK(!start.stopPending); CHECK(!start.stopRequested); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED);
  linn::drainMidi(); std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1u); if (out.size() == 1) CHECK_EQ(out[0], 0xfcu);
  host::clearSerialOutput(); CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 125001));
  result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(start.completed); CHECK(!source.scheduled); CHECK(!mode.engine->transportPaused);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_SONG_CONTINUE);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayUnbindResume(touch)); CHECK(dsTouchReplayClose(touch));
  CHECK(dsTouchQueueClose(queue)); CHECK(dsSurfaceOrderedResumeClose(start)); CHECK(dsQuarterResumeClose(source));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeDetach(runtime));
  CHECK_EQ(dsAsyncEngineStopMidiTransport(async), DS_MIDI_ACCEPTED);
  mode.midiTransportActive = false; mode.engine->runtime.lattice.enabled = false;
  dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_touch_replay_second_k2_resets_then_restarts_at_measure) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode)); mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; mode.engine->midiSongContinue = true;
  dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t startTime = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = startTime;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[6] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 6, startTime));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1)); CHECK(dsTouchReplayBindResume(touch, start));
  bool busy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &busy;
  const byte columns[] = {23,23,20,20,20,20};
  for (byte i = 0; i < 6; ++i) {
    DsTouchEvent event = {startTime + 1000u + i * 500u, (uint32_t)i + 1, 0, columns[i], 0,
      (byte)(i % 2 ? DS_TOUCH_UP : DS_TOUCH_DOWN)};
    CHECK(dsTouchQueuePush(queue, event));
  }
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &touch, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, startTime));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 4000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && result != DS_TIMELINE_WAIT && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(start.resetStage, 2); CHECK(start.stopRequested);
  CHECK(source.scheduled); CHECK_EQ(queue.count, 2); CHECK(dsSurfaceOwns(20, 0));
  linn::drainMidi(); std::vector<uint8_t> stopped = host::serialOutput();
  CHECK_EQ(stopped.size(), 2u); if (stopped.size() == 2) { CHECK_EQ(stopped[0], 0xfcu); CHECK_EQ(stopped[1], 0xfcu); }
  host::clearSerialOutput();
  busy = false;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(queue.count, 0); CHECK(start.restartAsStart);
  CHECK(start.stopRequested); CHECK(source.scheduled);
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 150000)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(start.completed); CHECK(mode.engine->transportPaused); CHECK(!source.scheduled);
  uint32_t next = clock.clock->lastMicros; mode.engine->serviceMicros = next;
  CHECK(dsSurfaceOrderedResumeBegin(start, mode, source, 2, next));
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 300000)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  linn::drainMidi(); std::vector<uint8_t> restarted = host::serialOutput();
  unsigned starts = 0, continues = 0;
  for (size_t i = 0; i < restarted.size(); ++i) {
    if (restarted[i] == 0xfau) ++starts;
    if (restarted[i] == 0xfbu) ++continues;
  }
  CHECK_EQ(starts, 1u); CHECK_EQ(continues, 0u);
  uint32_t pauseAt = clock.clock->lastMicros + 1000u;
  DsTouchEvent pauseDown = {pauseAt, 20, 0, 20, 0, DS_TOUCH_DOWN};
  DsTouchEvent pauseUp = {pauseAt + 500u, 21, 0, 20, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(queue, pauseDown)); CHECK(dsTouchQueuePush(queue, pauseUp));
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, pauseAt + 500u)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!start.restartAsStart);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayUnbindResume(touch)); CHECK(dsTouchReplayClose(touch));
  CHECK(dsTouchQueueClose(queue)); CHECK(dsSurfaceOrderedResumeClose(start)); CHECK(dsQuarterResumeClose(source));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeDetach(runtime));
  CHECK_EQ(dsAsyncEngineStopMidiTransport(async), DS_MIDI_ACCEPTED);
  mode.midiTransportActive = false; mode.engine->runtime.lattice.enabled = false;
  dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_aborts_reset_wait_after_fault) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[6] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 6, now));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1)); CHECK(dsTouchReplayBindResume(touch, start));
  bool busy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &busy;
  mode.engine->arrangerEnabled = true; mode.engine->arranger.raw[0] = 2;
  const byte columns[] = {23,23,20,20,20,20};
  for (byte i = 0; i < 6; ++i) {
    DsTouchEvent event = {now + 1000u + i * 500u, (uint32_t)i + 1, 0, columns[i], 0,
      (byte)(i % 2 ? DS_TOUCH_UP : DS_TOUCH_DOWN)};
    CHECK(dsTouchQueuePush(queue, event));
  }
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &touch, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, now + 4000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && result != DS_TIMELINE_WAIT && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(start.resetStage, 2); CHECK(dsSurfaceOwns(20, 0));
  mode.engine->chordLookup = dsOrderedResetModeFaultLookup; mode.engine->chordLookupContext = &mode;
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_FAULT);
  CHECK_EQ(start.resetStage, 2); CHECK_EQ(mode.phase, DS_MODE_FAULT); CHECK(touch.fault);
  CHECK_EQ(mode.engine->chord.activePattern, 0);
  for (byte i = 0; i < 4; ++i) {
    DsTouchEvent extra = {now + 5000u + i, (uint32_t)i + 30, 0, 3, 7, DS_TOUCH_DOWN};
    CHECK(dsTouchQueuePush(queue, extra));
  }
  DsTouchEvent overflow = {now + 6000u, 40, 0, 4, 7, DS_TOUCH_DOWN};
  CHECK(!dsTouchQueuePush(queue, overflow)); CHECK(queue.fault);
  source.fault = true;
  CHECK(dsTimelineAbort(timeline)); CHECK(!dsTimelineRuntimeAbort(runtime));
  CHECK(dsTouchReplayCancelPendingResumePause(touch)); CHECK_EQ(start.resetStage, 0);
  CHECK(!(mode.panel->held[0] & (1u << (20 - 17))));
  CHECK(dsTouchQueueAbort(queue)); CHECK(dsTouchReplayDetachResumeAfterAbort(touch));
  CHECK(dsSurfaceOrderedResumeAbort(start)); CHECK(dsTouchReplayAbort(touch));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeAbort(runtime)); CHECK(dsTimelineClockRunAbort(run));
  linn::drainMidi(); std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 2u); if (output.size() == 2) { CHECK_EQ(output[0], 0xfcu); CHECK_EQ(output[1], 0xfcu); }
  mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_PAUSED;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_aborts_unadmitted_stop_during_resume) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode)); mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  mode.engine->runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  mode.engine->transportPaused = true; dsSurfacePlayback = DS_SURFACE_PAUSED;
  uint32_t startTime = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = startTime;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[3] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 3, startTime));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1)); CHECK(dsTouchReplayBindResume(touch, start));
  const byte columns[] = {23,23,20};
  for (byte i = 0; i < 3; ++i) {
    DsTouchEvent event = {startTime + 1000u + i * 500u, (uint32_t)i + 1, 0, columns[i], 0,
      (byte)(i == 1 ? DS_TOUCH_UP : DS_TOUCH_DOWN)};
    CHECK(dsTouchQueuePush(queue, event));
  }
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &touch, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, startTime));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, startTime + 4000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && !start.stopPending && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(start.stopPending); CHECK(dsSurfaceOwns(20, 0));
  for (byte i = 0; i < 2; ++i) {
    DsTouchEvent extra = {startTime + 3000u + i, (uint32_t)i + 10, 0, 3, 7, DS_TOUCH_DOWN};
    CHECK(dsTouchQueuePush(queue, extra));
  }
  DsTouchEvent overflow = {startTime + 4000u, 20, 0, 4, 7, DS_TOUCH_DOWN};
  CHECK(!dsTouchQueuePush(queue, overflow)); CHECK(queue.fault);
  source.fault = true; mode.phase = DS_MODE_FAULT; touch.fault = true;
  CHECK(dsTimelineAbort(timeline)); CHECK(!dsTimelineRuntimeAbort(runtime)); CHECK(async.runtime.cancelled);
  CHECK(dsTouchReplayCancelPendingResumePause(touch)); CHECK(touch.fault); CHECK(!start.stopPending);
  CHECK(!(mode.panel->held[0] & (1u << (20 - 17)))); CHECK(source.scheduled);
  CHECK(dsTouchQueueAbort(queue)); CHECK(dsTouchReplayDetachResumeAfterAbort(touch));
  CHECK(dsSurfaceOrderedResumeAbort(start)); CHECK(dsTouchReplayAbort(touch));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeAbort(runtime)); CHECK(dsTimelineClockRunAbort(run));
  linn::drainMidi(); std::vector<uint8_t> out = host::serialOutput();
  for (size_t i = 0; i < out.size(); ++i) CHECK(out[i] != 0xfc);
  mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_PAUSED;
  dsSurfaceTestFinish(mode, transfer);
}

static DsTimelineDispatch dsSurfaceTimelineCompositionAction(void* raw, byte source, uint32_t timestamp,
                                                              uint64_t token, boolean resume) {
  DsSurfaceTimelineComposition& action = *(DsSurfaceTimelineComposition*)raw;
  action.mode->engine->serviceMicros = timestamp;
  return source == 0 ? dsTimelineRuntimePulse(action.runtime, source, timestamp, token, resume) :
    dsTouchReplayDispatch(action.touch, source, timestamp, token, resume);
}

TEST(ds_surface_touch_replay_and_async_clock_share_a_timeline) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  uint32_t previousService = dsSurfaceLastService;
  dsSurfaceRuntimeService(start + 30000);
  CHECK_EQ(dsSurfaceLastService, previousService); CHECK_EQ(mode.engine->runtime.clock.lastMicros, start);
  CHECK(!dsSurfaceCanStart(mode, true));
  CHECK(!dsSurfaceRequestStart(start + 30000));
  mode.engine->chord.pendingCount = 1;
  CHECK(!dsSurfaceRequestStop()); CHECK_EQ(mode.engine->chord.pendingCount, 1);
  mode.engine->chord.pendingCount = 0;
  mode.engine->arranger.position = 3;
  CHECK(!dsSurfaceRequestPause()); CHECK_EQ(mode.engine->arranger.position, 3);
  CHECK_EQ(dsSurfaceResetTransport(mode), DS_PARAM_BUSY); CHECK_EQ(mode.engine->arranger.position, 3);
  mode.engine->arranger.position = 0;
  CHECK(!dsModeRequestExit(mode)); CHECK(dsSurfaceActive());
  DsTouchEvent touchSlots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 2, start));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1));
  DsTouchEvent event = {start + 5000, 5, 0, 3, 7, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, event));
  event = {start + 6000, 6, 0, 3, 7, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, event));
  DsTimelineSource sources[2] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1}
  };
  DsSurfaceTimelineComposition action = {&mode, &runtime, &touch}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceTimelineCompositionAction, &action, start));
  mode.engine->runtime.lattice.enabled = true;
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 20000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  CHECK(!dsSurfaceOwns(3, 7)); CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  CHECK_EQ(clock.pending, 0); CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayClose(touch));
  CHECK(dsTouchQueueClose(queue)); CHECK(dsTimelineRuntimeDetach(runtime));
  mode.engine->runtime.lattice.enabled = false;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_pause_retries_midi_and_pauses_on_sixteenth) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000); handlePendingMidi(micros()); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE); CHECK(!async.runtime.continuation.active);
  linn::drainMidi(); host::clearSerialOutput();
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  mode.engine->serviceMicros = start;
  DsSurfaceOrderedPause pause = {};
  CHECK(dsSurfaceOrderedPauseBegin(pause, mode, start));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsSurfaceOrderedPauseService(pause, false), DS_TIMELINE_PENDING);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!mode.engine->transportPauseRequested);
  CHECK(mode.midiTransportActive); CHECK_EQ(dsSurfaceOrderedPauseService(pause, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(dsSurfaceOrderedPauseCancel(pause)); CHECK(!pause.active); CHECK(mode.midiTransportActive);
  CHECK(dsSurfaceOrderedPauseBegin(pause, mode, start));
  CHECK_EQ(dsSurfaceOrderedPauseService(pause, false), DS_TIMELINE_PENDING);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSurfaceOrderedPauseService(pause, true), DS_TIMELINE_ACCEPTED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED); CHECK(mode.engine->transportPauseRequested);
  CHECK(!mode.midiTransportActive); CHECK(!dsSurfaceOrderedPauseObserve(mode));
  linn::drainMidi();
  std::vector<uint8_t> stop = host::serialOutput(); CHECK_EQ(stop.size(), 1u);
  if (!stop.empty()) CHECK_EQ(stop[0], 0xfcu);
  DsTimelineSource source = {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineRuntimePulse, &runtime, start));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 150000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsTimelineClockRunService(run); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(mode.engine->transportPaused);
  CHECK(!mode.engine->transportPauseRequested); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(!dsSurfaceOrderedPauseObserve(mode));
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimelineRuntimeDetach(runtime));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_k2_waits_for_midi_then_pauses) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000); handlePendingMidi(micros()); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE); CHECK(!async.runtime.continuation.active);
  linn::drainMidi(); host::clearSerialOutput();
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsTouchEvent touchSlots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 2, start));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1));
  DsTouchEvent event = {start + 1000, 1, 0, 20, 0, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, event));
  event = {start + 2000, 2, 0, 20, 0, DS_TOUCH_UP}; CHECK(dsTouchQueuePush(queue, event));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1}
  };
  DsSurfaceTimelineComposition action = {&mode, &runtime, &touch}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceTimelineCompositionAction, &action, start));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 150000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 30 && !touch.pause.pending && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(touch.pause.pending); CHECK_EQ(queue.count, 2);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!mode.engine->transportPauseRequested);
  CHECK(!dsTouchReplayClose(touch));
  linn::drainMidi(); host::clearSerialOutput();
  result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_MORE); CHECK_EQ(queue.count, 1); CHECK(!touch.pause.active);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED); CHECK(mode.engine->transportPauseRequested);
  linn::drainMidi();
  std::vector<uint8_t> stop = host::serialOutput(); CHECK_EQ(stop.size(), 1u);
  if (!stop.empty()) CHECK_EQ(stop[0], 0xfcu);
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsTimelineClockRunService(run); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(queue.count, 0); CHECK(mode.engine->transportPaused);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED); CHECK(!dsSurfaceOwns(20, 0));
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayClose(touch)); CHECK(dsTouchQueueClose(queue));
  CHECK(dsTimelineRuntimeDetach(runtime)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_touch_replay_cancels_unadmitted_k2_before_exit) {
  for (byte faulted = 0; faulted < 2; ++faulted) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000); handlePendingMidi(micros()); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE); CHECK(!async.runtime.continuation.active);
  linn::drainMidi(); host::clearSerialOutput();
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  mode.engine->runtime.clock.phase = 0; mode.engine->runtime.clock.phaseFraction = 0;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsTouchEvent touchSlots[1] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 1, start));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1));
  DsTouchEvent event = {start + 1000, 1, 0, 20, 0, DS_TOUCH_DOWN}; CHECK(dsTouchQueuePush(queue, event));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1}
  };
  DsSurfaceTimelineComposition action = {&mode, &runtime, &touch}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceTimelineCompositionAction, &action, start));
  while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 20000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 30 && !touch.pause.pending && result != DS_TIMELINE_FAULT; ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(touch.pause.pending); CHECK(dsSurfaceOwns(20, 0));
  CHECK(dsTimelineAbort(timeline));
  if (faulted) {
    DsTouchEvent overflow = {start + 2000u, 2, 0, 3, 7, DS_TOUCH_DOWN};
    CHECK(!dsTouchQueuePush(queue, overflow)); CHECK(queue.fault);
    mode.phase = DS_MODE_FAULT; touch.fault = true;
  }
  CHECK(dsTouchReplayCancelPendingPause(touch)); CHECK(touch.fault); CHECK(!touch.pause.active);
  CHECK(!(mode.panel->held[0] & (1u << (20 - 17))));
  CHECK(!mode.engine->transportPauseRequested); CHECK(mode.midiTransportActive);
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK(dsTimelineClockRunAbort(run));
  CHECK(dsTouchQueueAbort(queue)); CHECK(dsTouchReplayAbort(touch));
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  for (size_t i = 0; i < out.size(); ++i) CHECK(out[i] != 0xfc);
  dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_touch_replay_k3_cancels_pending_pause_like_upstream) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200 && (async.midiTransportPending || async.runtime.continuation.active); ++i) {
    host::advanceMicros(1000); handlePendingMidi(micros()); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE); CHECK(!async.runtime.continuation.active);
  linn::drainMidi(); host::clearSerialOutput();
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  mode.engine->runtime.clock.phase = 0; mode.engine->runtime.clock.phaseFraction = 0;
  DsPulseTimeInterval pulseSlots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, pulseSlots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsTouchEvent touchSlots[6] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 6, start));
  DsTouchReplay touch = {}; CHECK(dsTouchReplayInit(touch, mode, queue, 1));
  const byte columns[] = {20,20,23,23,20,20};
  for (byte i = 0; i < 6; ++i) {
    DsTouchEvent event = {start + 1000u + i * 500u, (uint32_t)i + 1, 0, columns[i], 0,
      (byte)(i % 2 ? DS_TOUCH_UP : DS_TOUCH_DOWN)};
    CHECK(dsTouchQueuePush(queue, event));
  }
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1}
  };
  DsSurfaceTimelineComposition action = {&mode, &runtime, &touch}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsSurfaceTimelineCompositionAction, &action, start));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 4000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(queue.count, 0); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  CHECK(mode.engine->transportPauseRequested); CHECK(!mode.engine->transportPaused); CHECK(!mode.midiResumePending);
  linn::drainMidi();
  const uint8_t expected[] = {0xfc, 0xfc};
  std::vector<uint8_t> out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsTimelineClockRunBegin(run, timeline, clock, start + 150000));
  result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsTimelineClockRunService(run); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(mode.engine->transportPaused); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTouchReplayClose(touch)); CHECK(dsTouchQueueClose(queue));
  CHECK(dsTimelineRuntimeDetach(runtime)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_owns_clock_touch_and_mode_lifetime) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  linn::touch(2, 2, 600);
  CHECK(!dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 100));
  CHECK(!owner.active); CHECK(!owner.fault); CHECK(!async.runtime.timelineOwned); CHECK(!dsTouchCaptureBound());
  cellTouched(2, 2, untouchedCell); cell(2, 2).currentRawZ = 0;
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 100));
  CHECK(owner.active); CHECK(async.runtime.timelineOwned); CHECK(dsTouchCaptureBound());
  CHECK(!dsModeRequestExit(mode));
  uint32_t origin = owner.timeline.last;
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, origin, true), DS_TIMELINE_WAIT);
  linn::select(4, 4); modeLoopPerformance(); CHECK(owner.capture.scannerSealed);
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, false), DS_TIMELINE_WAIT);
  CHECK(!owner.run.active);
  linn::press(3, 3, 2000, 2000, 600); CHECK_EQ(owner.queue.count, 1); CHECK(!dsSurfaceOrderedOwnerClose(owner));
  linn::release(3, 3); CHECK_EQ(owner.queue.count, 2); CHECK(dsTouchCaptureSealScanner());
  CHECK(!dsSurfaceOrderedOwnerClose(owner));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsSurfaceOrderedOwnerService(owner, origin, true);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(owner.queue.count, 2); CHECK_EQ(owner.timeline.last, origin);
  uint32_t horizon = owner.capture.scannerWatermark; result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsSurfaceOrderedOwnerService(owner, horizon, true);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(owner.queue.count, 0); CHECK_EQ(owner.timeline.last, horizon);
  CHECK(!owner.fault); CHECK(dsSurfaceOrderedOwnerClose(owner));
  CHECK(!async.runtime.timelineOwned); CHECK(!dsTouchCaptureBound()); CHECK(!owner.active);
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 100));
  CHECK(dsSurfaceOrderedOwnerClose(owner));
  linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_services_virtual_pulse_low) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  CHECK(dsSurfaceOrderedPulseAdapterConnected(mode, adapter));
  DsMappedEventPhase phase = {}; phase.delegate = dsEngineEventOperations(adapter);
  DsEventAsyncOps savedOps = async.eventOps; async.eventOps = dsMappedEventPhaseOperations(phase);
  mode.mappedPhase = &phase; CHECK(dsSurfaceOrderedPulseAdapterConnected(mode, adapter));
  phase.delegate.lease = NULL; CHECK(!dsSurfaceOrderedPulseAdapterConnected(mode, adapter));
  mode.mappedPhase = NULL; async.eventOps = savedOps;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  DsVirtualPulseSource pulse = {};
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, false));
  DsEngineEventAdapter other; dsEngineEventAdapterInitState(other);
  CHECK(dsEngineEventAdapterInit(other, *mode.engine, dsAsyncEngineTestRead, &events));
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, other, true));
  async.events.status = DS_EVENT_ASYNC_RUNNING;
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  async.events.status = DS_EVENT_ASYNC_IDLE;
  virtualNotes.panic = true;
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  virtualNotes.panic = false;
  CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK_EQ(owner.timeline.count, 4); CHECK(adapter.pulseSource == &pulse);
  uint32_t origin = owner.timeline.last; mode.engine->serviceMicros = origin;
  DsEventAsyncOps ops = dsEngineEventOperations(adapter); DsEventRecord record = {};
  record.target = 123; record.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(ops.begin(ops.context, *mode.engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, *mode.engine), DS_EVENT_OP_DONE);
  CHECK(!dsSurfaceOrderedOwnerClose(owner)); linn::drainMidi(); host::clearSerialOutput();
  host::advanceMicros(11000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK(!bank.buses[0].pulseActive); CHECK(pulse.sealed); CHECK_EQ(pulse.last, horizon);
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(!pulse.active); CHECK(adapter.pulseSource == NULL);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_aborts_pending_virtual_high_with_low) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  mode.engine->serviceMicros = owner.timeline.last;
  DsEventAsyncOps ops = dsEngineEventOperations(adapter); DsEventRecord record = {};
  record.target = 123; record.operation = DS_PARAM_TRIGGER;
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(ops.begin(ops.context, *mode.engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, *mode.engine), DS_EVENT_OP_PENDING); CHECK(pulse.highPending);
  bank.envelopeActive[1] = true; bank.slews[2].active = true;
  dsSurfaceOrderedOwnerFault(owner);
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, false), DS_TIMELINE_WAIT);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 10 && owner.abortStage != 3 && result == DS_TIMELINE_MORE; ++i)
    result = dsSurfaceOrderedOwnerAbort(owner, true);
  CHECK_EQ(owner.abortStage, 3); CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_WAIT);
  linn::drainMidi(); host::clearSerialOutput();
  for (byte i = 0; i < 20 && result != DS_TIMELINE_READY; ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!pulse.active);
  CHECK(adapter.pulseSource == NULL); CHECK(mode.engine->randomOwner == NULL);
  CHECK(!bank.buses[0].pulseActive); CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK(!bank.envelopeActive[1]); CHECK(!bank.slews[2].active);
  CHECK(dsVirtualCvBankService(bank, owner.abortMicros)); CHECK_EQ(bank.buses[0].voltage, 0);
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_abort_cancels_pending_pulse_clear) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK_EQ(dsVirtualPulseTrigger(pulse, 0, owner.timeline.last, false), DS_TIMELINE_ACCEPTED);
  DsVirtualPulseClearTask clear = {};
  CHECK(dsVirtualPulseClearBegin(clear, pulse, owner.timeline.last + 1));
  CHECK_EQ(dsVirtualPulseClearPoll(clear), DS_TIMELINE_PENDING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!pulse.active);
  CHECK(!clear.active); CHECK(clear.fault); CHECK(adapter.pulseSource == NULL);
  CHECK(!bank.buses[0].pulseActive); CHECK_EQ(bank.buses[0].voltage, 0);
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_dispatches_mapped_virtual_trigger) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord stored = {}; stored.target = 123; stored.operation = DS_PARAM_TRIGGER;
  stored.order = 1; stored.probability = 100;
  CHECK(dsEventStoreEncode(&stored, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing; CHECK(dsSnapshotInit(backing, backingDevice)); CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map; dsEventSegmentMapIdentity(map);
  DsMappedEventReader initial; dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest manifest; CHECK(dsMappedManifestCreate(manifest, initial, mode.engine->arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metadataFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metadataDevice = {&metadataFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metadataFake.data.size()};
  DsSnapshot metadata; CHECK(dsSnapshotInit(metadata, metadataDevice)); CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsMappedEventPhase phase = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsMappedEventReaderRead, &phase.reader));
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, dsEngineEventOperations(adapter)));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsMappedEventPhaseOperations(phase), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); mode.mappedPhase = &phase; CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  DsEventAsyncOps ops = dsMappedEventPhaseOperations(phase); DsEventRecord loaded = {};
  CHECK_EQ(ops.lease(ops.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.read(ops.context, 1, 1, 1, loaded), DS_EVENT_READY); CHECK_EQ(loaded.target, 123);
  CHECK_EQ(ops.lease(ops.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsEventAsyncBegin(async.events, ops, 1, 1, 1));
  for (int i = 0; i < 100 && async.events.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(async.events, *mode.engine, 32);
  CHECK_EQ(async.events.status, DS_EVENT_ASYNC_DONE); CHECK(bank.buses[0].pulseActive);
  linn::drainMidi(); host::clearSerialOutput();
  host::advanceMicros(11000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(bank.buses[0].voltage, 0); CHECK(!bank.buses[0].pulseActive);
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  host::clearSerialOutput();
  mode.engine->arrangerEnabled = true; mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  bool highSeen = false, lowSeen = false;
  for (int tick = 0; tick < 300 && !lowSeen && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    horizon = owner.capture.scannerWatermark; result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
      const std::vector<uint8_t>& bytes = host::serialOutput();
      for (size_t j = 0; j + 2 < bytes.size(); ++j) if (bytes[j] == 0xb1 && bytes[j + 1] == 74) {
        if (bytes[j + 2] == 127) highSeen = true;
        if (highSeen && bytes[j + 2] == 0) lowSeen = true;
      }
      if (lowSeen) break;
    }
  }
  CHECK(highSeen); CHECK(lowSeen); CHECK(!owner.fault);
  dsSurfaceOrderedOwnerFault(owner); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); mode.mappedPhase = NULL;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_faults_if_producer_watermark_recedes) {
  for (byte lostFence = 0; lostFence < 2; ++lostFence) {
    linn::reset();
    DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random);
    DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
    mode.engine->chord.muted = true;
    for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
    DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
    CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
    host::advanceMicros(50000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
    CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_MORE); CHECK(owner.run.active);
    CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 100, 0), DS_MIDI_ACCEPTED);
    linn::drainMidi(); host::clearSerialOutput();
    CHECK_EQ(dsSurfaceOrderedOwnerService(owner, lostFence ? horizon : horizon - 1, !lostFence), DS_TIMELINE_FAULT);
    CHECK(owner.fault); CHECK(dsTouchCaptureFaulted()); CHECK_EQ(mode.phase, DS_MODE_FAULT);
    CHECK(mode.engine->runtime.notes.panic); CHECK(!dsSurfaceOrderedOwnerClose(owner));
    linn::touch(5, 5, 600);
    CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, false), DS_TIMELINE_WAIT); CHECK(owner.timeline.active);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (byte i = 0; i < 20 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsSurfaceOrderedOwnerAbort(owner, true);
    CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(owner.fault);
    CHECK(!owner.run.active); CHECK(!owner.runtime.active); CHECK(!async.runtime.timelineOwned);
    CHECK(!dsTouchCaptureBound()); CHECK_EQ(cell(5, 5).touched, ignoredCell);
    mode.surfaceStartFromPause = false; dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
    boolean noteOff = false;
    for (byte b : host::serialOutput()) if ((b & 0xf0) == MIDINoteOff) noteOff = true;
    CHECK(noteOff);
  }
}

TEST(ds_surface_ordered_owner_abort_waits_for_virtual_clock_low) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, virtualCv));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  uint32_t clockOrigin = owner.clock.clock->lastMicros;
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, clockOrigin));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, false));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, clockOrigin, 500000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (byte i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); linn::drainMidi();
  host::advanceMicros(50000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_MORE); CHECK(owner.run.active);
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, false), DS_TIMELINE_FAULT);
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDINoteOn, 1, 1, 0);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 10 && owner.abortStage != 3 && result == DS_TIMELINE_MORE; ++i)
    result = dsSurfaceOrderedOwnerAbort(owner, true);
  CHECK_EQ(owner.abortStage, 3); CHECK_EQ(result, DS_TIMELINE_MORE);
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_WAIT);
  CHECK(owner.active); CHECK(sink.high); CHECK(sink.pending); CHECK(async.runtime.timelineDependent == &bus);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_MORE);
  CHECK(!sink.high); CHECK(!sink.pending); CHECK(!bus.active); CHECK(!async.runtime.timelineDependent);
  result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 20 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    linn::drainMidi(); result = dsSurfaceOrderedOwnerAbort(owner, true);
  }
  CHECK_EQ(result, DS_TIMELINE_READY);
  CHECK(!owner.active); CHECK(!async.runtime.timelineOwned); CHECK(dsClockCcClose(sink));
  CHECK(!deadline.active); CHECK(deadline.fault); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_surface_ordered_owner_sends_cc_from_advanced_lfo) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); linn::drainMidi(); CHECK(dsSurfaceBind(mode));
  DsCcRoute route = mode.engine->ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74; route.base = 42; route.amount = 20;
  CHECK(dsEngineSetCcRoute(*mode.engine, 0, route));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  const uint32_t origin = owner.timeline.last;
  CHECK(dsLfoInit(mode.engine->lfos[0], origin, 1000, DS_LFO_RISE, 1));
  host::clearSerialOutput();
  host::advanceMicros(500000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  CHECK_EQ(horizon - origin, 500000u);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 1000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(owner.timeline.last, horizon);
  CHECK(mode.engine->ccState[0].sent); CHECK_EQ(mode.engine->ccState[0].lastSentMicros, horizon);
  CHECK_EQ(mode.engine->ccState[0].lastValue, 42);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 42};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_surface_ordered_owner_retries_lfo_cc_at_pinned_watermark) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  for (byte i = 0; i < 2; ++i) {
    DsCcRoute route = mode.engine->ccRoutes[i];
    route.enabled = true; route.channel = i + 2; route.control = i + 74;
    route.base = i + 42; route.amount = 0;
    CHECK(dsEngineSetCcRoute(*mode.engine, i, route));
  }
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  linn::drainMidi(); host::clearSerialOutput();
  host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
  const uint32_t pinned = owner.capture.scannerWatermark;
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && result == DS_TIMELINE_MORE; ++i)
    result = dsSurfaceOrderedOwnerService(owner, pinned, true);
  CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(owner.ccPending); CHECK_EQ(owner.ccTimestamp, pinned);
  CHECK(mode.engine->ccState[0].sent); CHECK(!mode.engine->ccState[1].sent);
  CHECK(!dsSurfaceOrderedOwnerClose(owner));
  linn::drainMidi();
  host::advanceMicros(50000); CHECK(dsTouchCaptureSealScanner());
  uint32_t later = owner.capture.scannerWatermark; CHECK(later != pinned);
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, later, true), DS_TIMELINE_READY);
  CHECK(!owner.ccPending); CHECK_EQ(owner.timeline.last, pinned);
  CHECK(mode.engine->ccState[1].sent); CHECK_EQ(mode.engine->ccState[1].lastSentMicros, pinned);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 42, 0xb2, 75, 43};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_surface_ordered_owner_faults_if_cc_watermark_is_withdrawn) {
  for (byte lostFence = 0; lostFence < 4; ++lostFence) {
    linn::reset();
    DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
    DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
    DsCcRoute route = mode.engine->ccRoutes[0];
    route.enabled = true; route.channel = 2; route.control = 74; route.amount = 0; route.base = 42;
    CHECK(dsEngineSetCcRoute(*mode.engine, 0, route));
    DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
    CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
    linn::drainMidi(); CHECK(dsMidiQueueNote(true, 60, 100, 1));
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner()); uint32_t pinned = owner.capture.scannerWatermark;
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 100 && result == DS_TIMELINE_MORE; ++i)
      result = dsSurfaceOrderedOwnerService(owner, pinned, true);
    CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(owner.ccPending);
    if (lostFence == 2) owner.capture.scannerSealed = false;
    if (lostFence == 3) dsRuntimeBeginPanic(mode.engine->runtime);
    CHECK_EQ(dsSurfaceOrderedOwnerService(owner, lostFence == 0 ? pinned - 1 : pinned, lostFence != 1), DS_TIMELINE_FAULT);
    CHECK(owner.fault); CHECK_EQ(mode.phase, DS_MODE_FAULT);
    linn::drainMidi(); result = DS_TIMELINE_MORE;
    for (byte i = 0; i < 20 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsSurfaceOrderedOwnerAbort(owner, true);
    CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.ccPending); CHECK(!owner.active);
    dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  }
}

TEST(ds_surface_ordered_owner_advances_free_lfo_at_watermark) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  const uint32_t origin = owner.timeline.last;
  CHECK(dsLfoInit(mode.engine->lfos[0], origin, 1000, DS_LFO_RISE, 1));
  host::advanceMicros(250101); CHECK(dsTouchCaptureSealScanner());
  const uint32_t horizon = owner.capture.scannerWatermark;
  CHECK_EQ(horizon - origin, 250101u);
  DsTimelineResult result = DS_TIMELINE_MORE; boolean sawClockEvent = false;
  for (int i = 0; i < 1000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (result == DS_TIMELINE_MORE && owner.timeline.last != origin &&
        owner.timeline.timestamp == owner.timeline.last) {
      sawClockEvent = true;
      CHECK_EQ(mode.engine->lfos[0].lastMicros, owner.timeline.last);
      CHECK_EQ(mode.engine->lfos[0].phase, (uint32_t)(((uint64_t)(owner.timeline.last - origin) << 32) / 1000000u));
    }
    linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(owner.timeline.last, horizon); CHECK(sawClockEvent);
  CHECK_EQ(mode.engine->lfos[0].lastMicros, horizon);
  CHECK_EQ(mode.engine->lfos[0].phase, (uint32_t)(((uint64_t)(horizon - origin) << 32) / 1000000u));
  CHECK(dsLfoSample(mode.engine->lfos[0]) > -17000);
  CHECK(dsLfoSample(mode.engine->lfos[0]) < -16000);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
}

TEST(ds_surface_ordered_owner_orders_virtual_clock_deadline) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, virtualCv));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
  dsSprocketInit(mode.engine->runtime.lattice.parts[DS_LATTICE_CROW_CLOCK], 1, 50);
  mode.engine->runtime.lattice.parts[DS_LATTICE_CROW_CLOCK].enabled = true;
  mode.engine->crowOutputMode[3] = 5;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  uint32_t origin = owner.clock.clock->lastMicros;
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, origin));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(owner.timeline.count, 4); CHECK(owner.sources[3].priority < owner.sources[0].priority);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, origin, 10417), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (byte i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high);
  mode.engine->runtime.lattice.enabled = true; dsSurfacePlayback = DS_SURFACE_PLAYING;
  host::advanceMicros(20000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 1000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(owner.timeline.last, horizon);
  CHECK_EQ(queue.count, 0u); CHECK_EQ(virtualCv.buses[3].voltage, 0); CHECK(!sink.high);
  mode.engine->runtime.lattice.enabled = false; dsSurfacePlayback = DS_SURFACE_STOPPED;
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(!async.virtualClock); CHECK(!async.runtime.timelineDependent);
  CHECK(dsVirtualClockBusClose(bus)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsClockCcClose(sink)); dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0, 0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_surface_scanner_queues_touch_and_retains_release_across_settings) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[4] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 4, now));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 1)); CHECK(dsTouchReplayBindResume(replay, start));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &replay, &start}; DsTimeline timeline = {};
  CHECK_EQ(dsSurfaceOrderedCompositionAction(NULL, 0, now + 1, 1, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsSurfaceOrderedCompositionAction(&action, 7, now + 1, 1, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(mode.engine->serviceMicros, now);
  start.sourceIndex = runtime.source;
  CHECK_EQ(dsSurfaceOrderedCompositionAction(&action, runtime.source, now + 1, 1, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(mode.engine->serviceMicros, now); start.sourceIndex = 2;
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
  DsTouchCapture capture = {}; linn::touch(2, 2, 600);
  CHECK(!dsTouchCaptureInstall(capture, replay, timeline));
  cellTouched(2, 2, untouchedCell); cell(2, 2).currentRawZ = 0;
  sources[1].priority = 2;
  CHECK(!dsTouchCaptureInstall(capture, replay, timeline));
  sources[1].priority = 1;
  sources[1].context = &clock;
  CHECK(!dsTouchCaptureInstall(capture, replay, timeline));
  sources[1].context = &queue;
  timeline.action = dsSurfaceResumeCompositionAction;
  CHECK(!dsTouchCaptureInstall(capture, replay, timeline));
  timeline.action = dsSurfaceOrderedCompositionAction;
  action.touch = NULL; CHECK(!dsTouchCaptureInstall(capture, replay, timeline)); action.touch = &replay;
  CHECK(dsTouchCaptureInstall(capture, replay, timeline));
  CHECK(dsTouchCaptureBound()); CHECK(!dsTouchCaptureFaulted()); CHECK(!dsTouchReplayUnbindResume(replay));
  DsTimelineClockRun unsafe = {}; uint32_t boundary = 0x12345678u;
  boolean reached = false;
  CHECK(!dsTimelineClockRunBegin(unsafe, timeline, clock, now));
  CHECK_EQ(dsTimelineService(timeline, now), DS_TIMELINE_INVALID);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, clock, now, boundary), DS_TIMELINE_INVALID);
  CHECK_EQ(dsTimedClockAccumulate(clock, now), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockAdvanceBoundary(clock, now, reached), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempo(clock, now, 240), DS_TIMED_CLOCK_INVALID);
  CHECK(!reached); CHECK(!clock.tempoPending); CHECK_EQ(clock.clock->lastMicros, now);
  CHECK_EQ(boundary, 0x12345678u); CHECK_EQ(timeline.last, now);
  CHECK(!capture.scannerSealed); linn::select(4, 4); modeLoopPerformance();
  CHECK(capture.scannerSealed); CHECK(!dsTouchCaptureFaulted());
  uint32_t beyond = capture.scannerWatermark + 1;
  CHECK(!dsTimelineClockRunBegin(unsafe, timeline, clock, beyond));
  CHECK_EQ(dsTimelineService(timeline, beyond), DS_TIMELINE_INVALID);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, clock, beyond, boundary), DS_TIMELINE_INVALID);
  CHECK_EQ(dsTimedClockAccumulate(clock, beyond), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockAdvanceBoundary(clock, beyond, reached), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempo(clock, beyond, 240), DS_TIMED_CLOCK_INVALID);
  CHECK(!reached); CHECK(!clock.tempoPending); CHECK_EQ(clock.clock->lastMicros, now);
  CHECK_EQ(boundary, 0x12345678u); CHECK_EQ(timeline.last, now);
  action.touch = NULL;
  CHECK(!dsTimelineClockRunBegin(unsafe, timeline, clock, capture.scannerWatermark));
  CHECK_EQ(dsTimelineService(timeline, capture.scannerWatermark), DS_TIMELINE_INVALID);
  action.touch = &replay;
  start.dependent = NULL;
  CHECK(!dsTimelineClockRunBegin(unsafe, timeline, clock, capture.scannerWatermark));
  start.dependent = &replay;
  uint32_t beforeShortCircuit = capture.scannerWatermark;
  setDisplayMode(displayGlobal); linn::select(5, 5);
  sensorCell->velocityZ = 80; sensorCell->shouldRefreshZ = false; host::advanceMicros(50);
  modeLoopPerformance();
  CHECK_EQ(sensorCol, 5); CHECK_EQ(sensorRow, 5);
  CHECK((uint32_t)(capture.scannerWatermark - beforeShortCircuit) > 0u); CHECK(!dsTouchCaptureFaulted());
  cellTouched(5, 5, untouchedCell); cell(5, 5).velocityZ = 0; cell(5, 5).currentRawZ = 0;
  setDisplayMode(displayNormal);
  CHECK(!dsTouchCaptureRemove(capture));
  linn::press(23, 0, 2000, 2000, 600);
  CHECK(dsTouchCaptureOwns(23, 0)); CHECK_EQ(queue.count, 1);
  CHECK(!(mode.panel->held[0] & (1u << (23 - 17)))); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  setDisplayMode(displayGlobal);
  linn::release(23, 0);
  CHECK(!dsTouchCaptureOwns(23, 0)); CHECK_EQ(queue.count, 2);
  setDisplayMode(displayNormal);
  CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = capture.scannerWatermark;
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, horizon));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(queue.count, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(start.completed); CHECK(!source.scheduled);
  CHECK(!dsTouchCaptureRemove(capture));
  host::advanceMicros(50000); CHECK(dsTouchCaptureSealScanner());
  CHECK_EQ(dsTimedClockAdvanceBoundary(clock, capture.scannerWatermark, reached), DS_TIMED_CLOCK_READY);
  boolean pulseAvailable = false; uint32_t pulseTime = 0; uint64_t pulseToken = 0;
  CHECK_EQ(dsTimedClockPeek(clock, pulseAvailable, pulseTime, pulseToken), DS_TIMED_CLOCK_READY); CHECK(pulseAvailable);
  CHECK(dsTimelineClose(timeline));
  CHECK_EQ(dsTimedClockAccumulate(clock, horizon), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockSetTempoAtHeldPulse(clock, pulseToken, pulseTime, 240), DS_TIMED_CLOCK_INVALID);
  CHECK_EQ(dsTimedClockCommit(clock, pulseToken), DS_TIMED_CLOCK_READY);
  CHECK(dsTouchCaptureRemove(capture)); CHECK(!dsTouchCaptureBound());
  CHECK(dsTouchReplayUnbindResume(replay)); CHECK(dsTouchReplayClose(replay)); CHECK(dsTouchQueueClose(queue));
  CHECK(dsSurfaceOrderedResumeClose(start)); CHECK(dsQuarterResumeClose(source)); CHECK(dsSystemBeatClose(beat));
  CHECK(dsTimelineRuntimeDetach(runtime)); mode.engine->runtime.lattice.enabled = false;
  dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi(); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_overflow_faults_and_quarantines_input) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[1] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 1, now));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 1)); CHECK(dsTouchReplayBindResume(replay, start));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &replay, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
  DsTouchCapture capture = {}; CHECK(dsTouchCaptureInstall(capture, replay, timeline));
  linn::press(23, 0, 2000, 2000, 600); CHECK_EQ(queue.count, 1); CHECK(dsTouchCaptureOwns(23, 0));
  linn::press(1, 0, 2000, 2000, 600);
  CHECK(dsTouchCaptureFaulted()); CHECK(queue.fault); CHECK(replay.fault);
  CHECK_EQ(mode.phase, DS_MODE_FAULT); CHECK(mode.engine->runtime.fault); CHECK(mode.engine->runtime.notes.panic);
  linn::release(23, 0); CHECK(!dsTouchCaptureOwns(23, 0));
  CHECK(!dsTouchCaptureAbort(capture, true)); CHECK(dsTimelineAbort(timeline)); CHECK(dsTouchQueueAbort(queue));
  CHECK(!dsTouchCaptureAbort(capture, false)); linn::touch(5, 5, 600);
  CHECK(!dsTouchCaptureAbort(capture, true)); dsModeQuarantineSurfaceTouches();
  CHECK(dsTouchCaptureAbort(capture, true)); CHECK(!dsTouchCaptureBound());
  CHECK(dsTouchReplayDetachResumeAfterAbort(replay)); CHECK(dsSurfaceOrderedResumeAbort(start)); CHECK(dsTouchReplayAbort(replay));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeAbort(runtime));
  mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_faults_if_bound_surface_disappears) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
  DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
  DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
  DsTouchEvent touchSlots[1] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 1, now));
  DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 1)); CHECK(dsTouchReplayBindResume(replay, start));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
    {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
  };
  DsSurfaceOrderedComposition action = {&mode, &runtime, &replay, &start}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
  DsTouchCapture capture = {}; CHECK(dsTouchCaptureInstall(capture, replay, timeline));
  mode.phase = DS_MODE_INACTIVE;
  linn::press(3, 3, 2000, 2000, 600);
  CHECK(dsTouchCaptureFaulted()); CHECK_EQ(mode.phase, DS_MODE_FAULT); CHECK(mode.engine->runtime.notes.panic);
  CHECK_EQ(queue.count, 0); CHECK_EQ(cell(3, 3).touched, ignoredCell);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTouchQueueAbort(queue)); dsModeQuarantineSurfaceTouches();
  CHECK(dsTouchCaptureAbort(capture, true)); CHECK(dsTouchReplayDetachResumeAfterAbort(replay));
  CHECK(dsSurfaceOrderedResumeAbort(start)); CHECK(dsTouchReplayAbort(replay));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeAbort(runtime));
  mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_rejects_input_behind_the_timeline_horizon) {
  for (byte tied = 0; tied < 9; ++tied) {
    linn::reset();
    DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random);
    DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
    uint32_t now = mode.engine->runtime.clock.lastMicros; mode.engine->serviceMicros = now;
    DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
    CHECK(dsTimedClockAttach(clock, mode.engine->runtime.clock, slots, 1, 1));
    DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, async.runtime, clock, 0, 100));
    DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, clock, 0));
    DsQuarterResume source = {}; CHECK(dsQuarterResumeInit(source, beat));
    DsSurfaceOrderedResume start = {}; CHECK(dsSurfaceOrderedResumeAttach(start, mode, source, 2));
    DsTouchEvent touchSlots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, touchSlots, 2, now));
    DsTouchReplay replay = {}; CHECK(dsTouchReplayInit(replay, mode, queue, 1)); CHECK(dsTouchReplayBindResume(replay, start));
    DsTimelineSource sources[] = {
      {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
      {&queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1},
      {&start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit, 2, dsSurfaceOrderedResumeRelease}
    };
    DsSurfaceOrderedComposition action = {&mode, &runtime, &replay, &start}; DsTimeline timeline = {};
    CHECK(dsTimelineInit(timeline, sources, 3, dsSurfaceOrderedCompositionAction, &action, now));
    if (tied == 6) timeline.last = queue.lastMicros = clock.clock->lastMicros = clock.queue.lastEnd = 0xfffffffeu;
    DsTouchCapture capture = {}; CHECK(dsTouchCaptureInstall(capture, replay, timeline));
    linn::select(4, 4);
    if (tied == 0) queue.lastMicros = now - 1;
    if (tied == 1) { timeline.fenced = true; timeline.horizon = now + 10; }
    if (tied == 2) sources[1].priority = sources[2].priority;
    if (tied == 3) sources[0].context = &queue;
    if (tied == 7) action.touch = NULL;
    if (tied == 4 || tied == 5) CHECK(dsTouchCaptureSealScanner());
    if (tied == 5) {
      timeline.last = capture.scannerWatermark + 1;
      CHECK(!dsTouchCaptureSealScanner());
    }
    else if (tied == 6) {
      host::setMicros(0xfffffffeu);
      CHECK(dsTouchCaptureSealScanner()); CHECK_EQ(capture.scannerWatermark, 0xfffffffeu);
      CHECK(dsTouchCaptureSensor(DS_TOUCH_DOWN, 0xffffffffu, 0));
      CHECK(dsTouchCaptureSealScanner()); CHECK_EQ(capture.scannerWatermark, 0xffffffffu);
      CHECK(dsTouchCaptureSensor(DS_TOUCH_UP, 0, 0));
      CHECK(dsTouchCaptureSealScanner()); CHECK_EQ(capture.scannerWatermark, 0u);
      CHECK(!dsTouchCaptureSensor(DS_TOUCH_DOWN, 0, 0));
    }
    else if (tied == 8) {
      host::setMicros(0x6fffffffu);
      CHECK(dsTouchCaptureSealScanner()); CHECK_EQ(queue.lastMicros, 0x6fffffffu);
      timeline.last = clock.clock->lastMicros = clock.queue.lastEnd = capture.scannerWatermark;
      host::setMicros(0xdfffffffu);
      CHECK(dsTouchCaptureSealScanner()); CHECK_EQ(queue.lastMicros, 0xdfffffffu);
      CHECK(dsTouchCaptureSensor(DS_TOUCH_DOWN, 0xe0000000u, 0));
      CHECK(!dsTouchCaptureSensor(DS_TOUCH_UP, capture.scannerWatermark, 0));
      CHECK(!dsTouchCaptureSensor(DS_TOUCH_UP, 0xe0000001u, 0));
    }
    else CHECK(!dsTouchCaptureSensor(DS_TOUCH_DOWN,
      tied == 0 ? now - 1 : tied == 4 ? capture.scannerWatermark : now + 10, 0));
    CHECK(dsTouchCaptureFaulted()); CHECK_EQ(queue.count, tied == 6 ? 2 : tied == 8 ? 1 : 0);
    CHECK_EQ(mode.phase, DS_MODE_FAULT);
    CHECK(mode.engine->runtime.notes.panic); CHECK(!dsTouchCaptureOwns(4, 4));
    CHECK(dsTimelineAbort(timeline)); CHECK(dsTouchQueueAbort(queue)); dsModeQuarantineSurfaceTouches();
    CHECK(dsTouchCaptureAbort(capture, true)); CHECK(dsTouchReplayDetachResumeAfterAbort(replay));
    CHECK(dsSurfaceOrderedResumeAbort(start)); CHECK(dsTouchReplayAbort(replay));
    CHECK(dsSystemBeatClose(beat)); CHECK(dsTimelineRuntimeAbort(runtime));
    mode.surfaceStartFromPause = false; dsSurfacePlayback = DS_SURFACE_STOPPED; linn::drainMidi();
    dsSurfaceTestFinish(mode, transfer);
  }
}

TEST(ds_surface_touch_capture_snapshots_current_cell_and_time) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  DsTouchEvent slots[1] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 1, 0));
  linn::select(3, 7);
  CHECK(dsSurfaceCaptureTouch(queue, DS_TOUCH_DOWN, 123, 456));
  linn::select(8, 0);
  DsTouchEvent event = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, event, token));
  CHECK_EQ(event.column, 3); CHECK_EQ(event.row, 7); CHECK_EQ(event.kind, DS_TOUCH_DOWN);
  CHECK_EQ(event.micros, 123u); CHECK_EQ(event.millis, 456u);
  CHECK(dsTouchQueueCommit(queue, token)); CHECK(dsTouchQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_edits_arranger_segment_64) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(16, 2, 2000, 2000, 600);
  linn::release(16, 2);
  CHECK_EQ(mode.grid->view, DS_GRID_ARRANGER);
  linn::press(10, 0, 2000, 2000, 600);
  linn::release(10, 0);
  CHECK_EQ(mode.grid->arrangerOffset, 48);
  linn::press(16, 7, 2000, 2000, 600);
  linn::release(16, 7);
  CHECK_EQ(mode.engine->arranger.raw[63], 1);
  CHECK_EQ(mode.engine->arranger.length, 64);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(16, 7, LED_LAYER_MAIN), COLOR_GREEN);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_tempo_decimal_precision_uses_info_and_grid_controls) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 2;
  linn::press(22, 2, 2000, 2000, 600); // Info
  linn::press(20, 2, 2000, 2000, 600); // increase decimal precision
  linn::release(20, 2);
  linn::press(20, 2, 2000, 2000, 600);
  linn::release(20, 2);
  CHECK_EQ(mode.panel->decimalPlaces, 2);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "TEMPO STEP 0.01"));
  linn::release(22, 2);
  CHECK(!mode.panel->infoHeld);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.engine->runtime.clock.tempo, 120.01);
  CHECK(!mode.engine->runtime.clock.fault);
  CHECK(fabs(mode.engine->runtime.clock.tempo - 120.01) < 0.000000001);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "120.01"));
  mode.panel->selection[DS_PAGE_SONG] = 0;
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.engine->harmony.tonic, 1);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_mask_editor_toggles_selects_and_preserves_touch_ownership) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(16, 0, 2000, 2000, 600);
  CHECK_EQ(mode.grid->view, DS_GRID_SEQUENCE);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK(mode.grid->maskEditing);
  linn::release(16, 0);
  CHECK_EQ(mode.grid->viewHeld, 0);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SCALE MASK"));
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(1, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(2, 7, LED_LAYER_MAIN), COLOR_OFF);
  linn::press(2, 7, 2000, 2000, 600);
  CHECK(dsSurfaceOwns(2, 7));
  CHECK(mode.engine->scaleMasks[0][0] & 2);
  CHECK_EQ(mode.engine->harmony.masks[0], mode.engine->scaleMasks[0][0]);
  linn::press(16, 0, 2000, 2000, 600);
  linn::release(16, 0);
  CHECK_EQ(mode.grid->maskSelected, 8);
  linn::press(1, 0, 2000, 2000, 600);
  linn::release(1, 0);
  CHECK_EQ(mode.engine->scaleMasks[0][7], 1);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK(mode.grid->maskPresetFocus);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.grid->maskPreset, 1);
  CHECK_EQ(mode.engine->scaleMasks[0][7], dsMaskPresetBits(1));
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "ALTERED SCALE"));
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK(!mode.grid->maskEditing);
  CHECK(dsSurfaceOwns(2, 7));
  linn::release(2, 7);
  CHECK(!dsSurfaceOwns(2, 7));
  CHECK_EQ(mode.engine->chord.steps[0][0], 0);
  CHECK(dsModeMasksDirty(mode));
  CHECK(!dsModeRequestExit(mode));
  CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "UNSAVED MASKS"));
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 2);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "READY"));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(mode.panel->fileConfirm);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "CONFIRM DISCARD"));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(!dsModeMasksDirty(mode));
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "DONE"));
  CHECK_EQ(mode.engine->scaleMasks[0][0], dsDefaultScaleMask(1, 1));
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_mask_file_save_load_confirm_and_exit_drain) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEventStoreTestDevice fake = {std::vector<byte>((DS_MASK_BANK_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  DsMaskBankTransfer task;
  dsMaskTransferInit(task);
  CHECK(dsModeAttachMaskStore(mode, task, snapshot));
  CHECK(dsEngineSetMaskPreset(*mode.engine, 1, 2, 20));
  CHECK(dsModeMasksDirty(mode));
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SAVE MASKS"));
  CHECK(readout.supported);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_WRITING);
  CHECK(!dsSurfaceRequestStart(micros()));
  mode.panel->selection[DS_PAGE_FILE] = 1;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "BUSY"));
  mode.panel->selection[DS_PAGE_FILE] = 0;
  CHECK(dsEngineSetScaleMask(*mode.engine, 3, 4, 0x123));
  for (int i = 0; i < 300 && task.status != DS_MASK_TRANSFER_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_MASK_TRANSFER_DONE);
  CHECK(dsModeMasksDirty(mode)); // A later edit was not part of the saved snapshot.
  CHECK(dsEngineSetScaleMask(*mode.engine, 3, 4, 0));
  CHECK(!dsModeMasksDirty(mode));
  CHECK(dsEngineSetScaleMask(*mode.engine, 1, 2, 1));
  CHECK(dsModeMasksDirty(mode));
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 1);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "READY"));
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(mode.panel->fileConfirm);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_DONE);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "CONFIRM LOAD"));
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_READING);
  CHECK(!dsSurfaceRequestStart(micros()));
  uint16_t before = mode.engine->harmony.masks[1];
  linn::press(2, 6, 2000, 2000, 600);
  linn::release(2, 6);
  CHECK_EQ(mode.engine->harmony.masks[1], before);
  for (int i = 0; i < 300 && task.status != DS_MASK_TRANSFER_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_MASK_TRANSFER_DONE);
  CHECK_EQ(mode.engine->harmony.maskPresets[1], 20);
  CHECK(!dsModeMasksDirty(mode));
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "DONE"));
  linn::press(17, 2, 2000, 2000, 600);
  linn::release(17, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 0);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "READY"));
  int32_t note = -1;
  CHECK(dsMapNote(mode.engine->harmony, 12, 4, 0, note));
  CHECK_EQ(note, 2);
  CHECK_EQ(dsModeRequestMaskTransfer(mode, false), DS_PANEL_APPLIED);
  fake.blocked = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_MASK_TRANSFER_CANCELLING);
  fake.blocked = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_MASK_TRANSFER_CANCELLED);
  CHECK(mode.maskTransfer == NULL);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

static void dsStockFileTap(byte column, byte row) {
  linn::press(column, row, 2000, 2000, 600);
  linn::release(column, row);
}

static void dsStockFileConfirm() {
  dsStockFileTap(23, 0);
  dsStockFileTap(23, 0);
}

static void dsStockFileScan(DsStockLibrary& library) {
  linn::select(1, 0);
  for (uint16_t step = 0; step < 1000 && library.busy; ++step) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
}

// TEST-005
TEST(ds_stock_mode_file_pads_save_and_recall_stopped_song) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsVirtualCvBankInit(workspace.virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, workspace.virtualCv));
  dsMidiNotesInit(workspace.virtualNotes);
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, workspace.virtualNotes));
  workspace.song.chordAlgorithm = workspace.song.sequenceAlgorithm = 1;
  workspace.generatorEvent.song = &workspace.song;
  workspace.generatorEvent.bound = true;
  mode.engine->generator = &workspace.generatorEvent;
  DsStockLibrary library = {};
  CHECK_EQ(dsStockLibraryOpen(library, {512, 256}), DS_STOCK_LIBRARY_READY);
  DsStockFileSurface files = {};
  byte event[DS_STOCK_EVENT_BYTES], chord[DS_STOCK_CHORD_BYTES];
  DsStockSongRecords records = {event, chord, {}, {1, 1}};
  CHECK(dsStockFileSurfaceAttach(files, mode, library, records));

  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_TONIC, false, 3), DS_PARAM_READY);
  dsStockFileTap(3, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  dsStockFileTap(17, 0);
  for (byte i = 0; i < 3; ++i) dsStockFileTap(23, 2);
  CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 3);

  dsSurfacePlayback = DS_SURFACE_PLAYING;
  mode.engine->runtime.lattice.enabled = true;
  dsStockFileConfirm();
  DsPanelReadout readout;
  CHECK_EQ(mode.panel->fileResult, DS_PANEL_STOP_REQUIRED);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "STOP REQUIRED"));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!library.busy);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  mode.engine->runtime.lattice.enabled = false;
  dsStockFileConfirm();
  CHECK(library.busy);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_WORKING);
  CHECK(!dsSurfaceRequestStart(micros()));
  dsStockFileScan(library);
  CHECK(!library.busy);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK(!mode.engine->runtime.fault);

  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_TONIC, false, -2), DS_PARAM_READY);
  mode.engine->chord.steps[0][0] = 5;
  mode.engine->midiHarmonizer.enabled = true;
  mode.engine->midiHarmonizer.map = 9; // The Kit map passes this note through.
  dsMidiTransportQueueInit(mode.midiInputQueue);
  mode.midiInputSelected = true;
  linn::midiIn({0x90, 60, 96});
  CHECK_EQ(mode.midiInputQueue.count, 1);
  CHECK_EQ(mode.midiInputQueue.events[0].kind, DS_MIDI_INPUT_NOTE);
  CHECK(dsMidiTransportQueueCommit(mode.midiInputQueue, mode.midiInputQueue.readSerial));
  dsStockFileTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 4);
  dsSurfacePlayback = DS_SURFACE_PAUSED;
  dsStockFileConfirm();
  CHECK_EQ(mode.panel->fileResult, DS_PANEL_STOP_REQUIRED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(!library.busy);
  CHECK_EQ(mode.engine->harmony.tonic, -2);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  dsStockFileConfirm();
  CHECK(library.busy);
  dsStockFileTap(20, 0);
  CHECK(!library.busy);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_CANCELLED);
  CHECK_EQ(mode.engine->harmony.tonic, -2);
  dsStockFileConfirm();
  CHECK(library.busy);
  if (library.busy) {
    const uint32_t lastService = dsSurfaceLastService;
    dsSurfaceRuntimeService(lastService + 2000);
    CHECK_EQ(dsSurfaceLastService, lastService);
    linn::midiIn({0x90, 60, 96});
    CHECK_EQ(mode.midiInputQueue.count, 0);
    CHECK(!dsModeRequestExit(mode));
    dsStockFileTap(3, 7);
    CHECK_EQ(mode.engine->chord.steps[0][0], 5);
  }
  dsStockFileScan(library);
  CHECK(!library.busy);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK_EQ(mode.engine->harmony.tonic, 3);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "DONE"));

  for (byte i = 0; i < 5; ++i) dsStockFileTap(25, 1);
  CHECK_EQ(mode.panel->fileSlot, DS_STOCK_TEMPLATE_SLOT);
  dsStockFileConfirm();
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_EMPTY);
  CHECK_EQ(mode.engine->harmony.tonic, 3);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "EMPTY"));

  for (byte i = 0; i < DS_STOCK_TEMPLATE_SLOT; ++i) dsStockFileTap(17, 1);
  CHECK_EQ(mode.panel->fileSlot, 0);
  DsMemorySource saved = {};
  CHECK(dsStockLibrarySong(library, 0, saved));
  if (saved.bytes && saved.length > 4) {
    byte* checksum = dueFlashStorage.storage + (saved.bytes - dueFlashStorage.storage) + saved.length - 4;
    *checksum ^= 1;
    CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_TONIC, false, 1), DS_PARAM_READY);
    dsStockFileConfirm();
    dsStockFileScan(library);
    CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_INVALID);
    CHECK_EQ(mode.engine->harmony.tonic, 1);
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
    CHECK(!strcmp(readout.value, "INVALID FILE"));
  }
  dsStockFileTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 5);
  dsStockFileConfirm();
  CHECK(library.busy);
  dsStockFileScan(library);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK(dsStockLibrarySong(library, 0, saved));
  CHECK(!saved.bytes && !saved.length);
  dsSurfaceTestFinish(mode, transfer);
  CHECK(!dsFileActionsOwnsMode(mode));
}

struct DsFileActionTestBackend { bool available; byte action, slot; unsigned calls; DsFileProgress progress; };
static bool dsFileActionTestAvailable(void* raw, byte) { return ((DsFileActionTestBackend*)raw)->available; }
static DsPanelResult dsFileActionTestStart(void* raw, byte action, byte slot) {
  DsFileActionTestBackend& backend = *(DsFileActionTestBackend*)raw;
  backend.action = action;
  backend.slot = slot;
  ++backend.calls;
  return DS_PANEL_APPLIED;
}
static DsFileProgress dsFileActionTestProgress(void* raw) { return ((DsFileActionTestBackend*)raw)->progress; }
static bool dsFileActionTestCancel(void*) { return true; }

TEST(ds_surface_file_status_follows_action_and_slot) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsFileActionTestBackend backend = {true, 255, 255, 0, DS_FILE_READY};
  CHECK(dsFileActionsInstall(mode, &backend, dsFileActionTestAvailable, dsFileActionTestStart,
                             dsFileActionTestProgress, dsFileActionTestCancel));
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_FILE), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_FILE] = 3;
  CHECK_EQ(dsFileActionsStart(mode, 0, 0), DS_PANEL_APPLIED);
  backend.progress = DS_FILE_DONE;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "DONE"));
  mode.panel->fileResult = DS_PANEL_ERROR;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "FAILED"));
  mode.panel->fileResult = DS_PANEL_BUSY;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "BUSY"));
  mode.panel->fileResult = DS_PANEL_IGNORED;
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.panel->fileSlot, 1);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SAVE SONG 2"));
  CHECK(!strcmp(readout.value, "READY"));
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK_EQ(mode.panel->fileSlot, 0);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "DONE"));
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 4);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "READY"));
  backend.progress = DS_FILE_WORKING;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "BUSY"));
  backend.progress = DS_FILE_RECOVERY;
  backend.available = false;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "RECOVERY"));
  CHECK(readout.supported);
  backend.available = true;
  CHECK(dsFileActionsRemove(mode, &backend));
  CHECK(dsFileActionsInstall(mode, &backend, dsFileActionTestAvailable, dsFileActionTestStart,
                             dsFileActionTestProgress, dsFileActionTestCancel));
  backend.progress = DS_FILE_DONE;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "READY"));
  CHECK(dsFileActionsRemove(mode, &backend));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_song_file_controls_require_backend_and_confirmation) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  for (int i = 0; i < 3; ++i) { linn::press(23, 2, 2000, 2000, 600); linn::release(23, 2); }
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 3);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SAVE SONG 1"));
  CHECK(!strcmp(readout.value, "UNAVAILABLE"));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(!mode.panel->fileConfirm);
  DsFileActionTestBackend backend = {true, 255, 255, 0};
  CHECK(dsFileActionsInstall(mode, &backend, dsFileActionTestAvailable, dsFileActionTestStart,
                             dsFileActionTestProgress, dsFileActionTestCancel));
  CHECK(!dsFileActionsInstall(mode, &backend, dsFileActionTestAvailable, dsFileActionTestStart,
                              dsFileActionTestProgress, dsFileActionTestCancel));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(mode.panel->fileConfirm);
  CHECK_EQ(backend.calls, 0u);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.panel->fileSlot, 1);
  CHECK(!mode.panel->fileConfirm);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SAVE SONG 2"));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK(!mode.panel->fileConfirm);
  CHECK_EQ(backend.calls, 0u);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(backend.calls, 1u);
  CHECK_EQ(backend.action, 0);
  CHECK_EQ(backend.slot, 1);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 4);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  backend.available = false;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(!mode.panel->fileConfirm);
  CHECK_EQ(backend.calls, 1u);
  backend.available = true;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(backend.action, 1);
  CHECK_EQ(backend.calls, 2u);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(backend.action, 2);
  CHECK_EQ(backend.calls, 3u);
  CHECK(dsFileActionsRemove(mode, &backend));
  CHECK(!dsFileActionsRemove(mode, &backend));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_fault_with_unsaved_masks_drains_notes_and_retains_workspace) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsEngineSetScaleMask(*mode.engine, 1, 2, 1));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 24, 0), DS_MIDI_ACCEPTED);
  CHECK(dsModeMarkFault(mode));
  CHECK_EQ(mode.phase, DS_MODE_ACTIVE);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  CHECK(dsModeMasksDirty(mode));
  for (int i = 0; i < 20 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK(!dsModeRequestExit(mode));
  CHECK_EQ(dsModeDiscardMaskEdits(mode), DS_PANEL_APPLIED);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_held_view_mutes_track_without_changing_pattern) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(16, 0, 2000, 2000, 600);
  linn::press(15, 6, 2000, 2000, 600);
  linn::release(15, 6);
  CHECK(mode.engine->tracks[1].sequence.muted);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 0);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.queuedPattern, 255);
  linn::release(16, 0);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_arranger_timeline_cues_without_transport_action) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->arranger.raw[63] = 2;
  CHECK(dsArrangerRebuild(mode.engine->arranger, 1));
  linn::press(16, 2, 2000, 2000, 600);
  linn::release(16, 2);
  linn::press(10, 0, 2000, 2000, 600);
  linn::release(10, 0);
  linn::press(16, 3, 2000, 2000, 600);
  CHECK(mode.grid->timelineHeld);
  CHECK_EQ(mode.grid->timelineSegment, 64);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.engine->arranger.queued, 64);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::release(16, 3);
  CHECK(!mode.grid->timelineHeld);
  CHECK_EQ(mode.grid->timelineSegment, 0);
  linn::press(16, 2, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::release(16, 2);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_arranger_shift_retains_failed_request_and_moves_events) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveArrangerShift task;
  dsLiveArrangerShiftInit(task);
  dsModeInit(mode);
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveShift(mode, task));
  mode.engine->arranger.raw[1] = 2;
  CHECK(dsArrangerRebuild(mode.engine->arranger, 1));
  const uint32_t eventOffset = 64;
  std::vector<byte> source(eventOffset + DS_EVENT_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->arranger.raw, 64);
  DsEventRecord event = {};
  event.target = 18; event.order = 1; event.probability = 100; event.operation = DS_PARAM_SET; event.value = 1;
  CHECK(dsEventStoreEncode(&event, source.data() + eventOffset + 240 * DS_EVENT_STORE_RECORD_SIZE,
                           DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  CHECK(!dsModeConfigureArrangerStorage(mode, snapshot, 0, 63));
  CHECK(dsModeConfigureArrangerStorage(mode, snapshot, 0, eventOffset));
  linn::press(16, 2, 2000, 2000, 600);
  linn::release(16, 2);
  linn::press(2, 3, 2000, 2000, 600);
  CHECK_EQ(mode.grid->timelineSegment, 2);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.grid->timelineShift, 1);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.engine->arranger.queued, 0);
  linn::press(18, 1, 2000, 2000, 600);
  CHECK(mode.panel->stripActive);
  int16_t start = mode.panel->stripPosition;
  CHECK(start >= 128);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, start - 128), DS_PANEL_APPLIED);
  CHECK_EQ(mode.grid->timelineShift, 0);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, start), DS_PANEL_APPLIED);
  CHECK_EQ(mode.grid->timelineShift, 1);
  linn::release(18, 1);
  fake.blocked = true;
  linn::release(2, 3);
  CHECK(mode.grid->timelinePending);
  CHECK_EQ(mode.grid->timelineShift, 1);
  CHECK_EQ(task.status, DS_LIVE_SHIFT_IDLE);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(2, 3, LED_LAYER_MAIN), COLOR_RED);
  fake.blocked = false;
  linn::press(2, 3, 2000, 2000, 600);
  linn::release(2, 3);
  CHECK(!mode.grid->timelinePending);
  CHECK_EQ(task.status, DS_LIVE_SHIFT_RUNNING);
  dsSurfaceService(millis());
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 2, 3) & 7, cellSlowPulse);
  for (int i = 0; i < 20000 && task.status == DS_LIVE_SHIFT_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_LIVE_SHIFT_DONE);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(2, 3, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(mode.engine->arranger.raw[0], 1);
  CHECK_EQ(mode.engine->arranger.raw[1], 0);
  CHECK_EQ(mode.engine->arranger.raw[2], 2);
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  DsEventRecord observed = {};
  CHECK_EQ(dsEventSnapshotRead(&reader, 2, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(dsEventSnapshotRead(&reader, 3, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, event.target);
  CHECK(dsEventSnapshotUnbind(reader));
  linn::press(2, 3, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  fake.blocked = true;
  linn::release(2, 3);
  CHECK(mode.grid->timelinePending);
  CHECK_EQ(task.status, DS_LIVE_SHIFT_DONE);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(2, 3, LED_LAYER_MAIN), COLOR_RED);
  fake.blocked = false;
  linn::press(2, 3, 2000, 2000, 600);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK_EQ(mode.grid->timelineShift, 0);
  linn::release(2, 3);
  CHECK(!mode.grid->timelinePending);
  CHECK(dsModeReleaseFinishedEdit(mode));
  CHECK(mode.shiftStore == NULL);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_mapped_arranger_shift_uses_playback_lease_and_drains_on_exit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->arranger.raw[1] = 2;
  CHECK(dsArrangerRebuild(mode.engine->arranger, 1));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  CHECK(dsEventStoreEncode(&event, source.data() + 240 * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader initial;
  dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, initial, mode.engine->arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  CHECK(!dsModeAttachMappedShift(mode, shift, phase));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, dsMappedEventPhaseOperations(phase), 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  DsEventReader correctRead = workspace.asyncEngine.eventOps.read;
  workspace.asyncEngine.eventOps.read = dsTransferRead;
  CHECK(!dsModeAttachMappedShift(mode, shift, phase));
  workspace.asyncEngine.eventOps.read = correctRead;
  CHECK(dsModeAttachMappedShift(mode, shift, phase));
  DsEventAsyncOps playback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  linn::press(16, 2, 2000, 2000, 600);
  linn::release(16, 2);
  linn::press(4, 5, 2000, 2000, 600);
  linn::release(4, 5);
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_CHECKING);
  for (int i = 0; i < 40 && shift.status != DS_MAPPED_SHIFT_WAITING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_WAITING);
  CHECK_EQ(mode.engine->arranger.raw[3], 0);
  dsSurfaceService(millis());
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 4, 5) & 7, cellSlowPulse);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  host::advanceMicros(1000);
  modeLoopPerformance();
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(mode.engine->arranger.raw[3], 3);
  CHECK_EQ(manifest.arranger[3], 3);
  CHECK(!dsModeReleaseFinishedEdit(mode));
  linn::press(4, 5, 2000, 2000, 600);
  linn::release(4, 5);
  for (int i = 0; i < 40 && shift.status != DS_MAPPED_SHIFT_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(mode.engine->arranger.raw[3], 0);
  CHECK_EQ(manifest.arranger[3], 0);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  linn::press(2, 3, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  linn::release(2, 3);
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_CHECKING);
  for (int i = 0; i < 40 && shift.status != DS_MAPPED_SHIFT_WAITING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_WAITING);
  dsSurfaceService(millis());
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 2, 3) & 7, cellSlowPulse);
  CHECK_EQ(mode.engine->arranger.raw[1], 2);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  host::advanceMicros(1000);
  modeLoopPerformance();
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(mode.engine->arranger.raw[1], 0);
  CHECK_EQ(mode.engine->arranger.raw[2], 2);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(2, 3, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  DsEventRecord observed = {};
  CHECK_EQ(playback.read(playback.context, 3, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 9);
  DsMappedEventEdit eventTask;
  dsMappedEventEditInit(eventTask);
  CHECK(dsModeAttachMappedEventEdit(mode, eventTask));
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 2, 1, 1, NULL), DS_PANEL_APPLIED);
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_IDLE);
  DsEventRecord newEvent = event;
  newEvent.target = 10;
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 16, 15, &newEvent), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 4, 3), DS_PANEL_BUSY);
  DsLiveChordRotation blockedChord;
  dsLiveChordRotationInit(blockedChord);
  CHECK(!dsModeAttachLiveChord(mode, blockedChord));
  for (int i = 0; i < 20000 && eventTask.status != DS_MAPPED_EVENT_BARRIER && eventTask.status != DS_MAPPED_EVENT_FAILED; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_BARRIER);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  for (int i = 0; i < 10 && eventTask.status != DS_MAPPED_EVENT_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  linn::press(1, 3, 2000, 2000, 600);
  CHECK(mode.grid->timelineHeld);
  linn::press(4, 3, 2000, 2000, 600);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(eventTask.logicalSegment, 4);
  CHECK(eventTask.copySegment);
  CHECK(dsSurfaceOwns(4, 3));
  linn::press(6, 3, 2000, 2000, 600);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(mode.copyQueueCount, 1);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(6, 3, LED_LAYER_MAIN), COLOR_YELLOW);
  linn::press(7, 4, 2000, 2000, 600);
  linn::release(7, 4);
  linn::press(7, 4, 2000, 2000, 600);
  linn::release(7, 4);
  CHECK_EQ(mode.copyQueueCount, 3);
  linn::release(1, 3);
  CHECK(!mode.grid->timelineHeld);
  CHECK(dsSurfaceOwns(4, 3));
  linn::release(4, 3);
  linn::release(6, 3);
  for (int i = 0; i < 20000 && eventTask.status != DS_MAPPED_EVENT_BARRIER && eventTask.status != DS_MAPPED_EVENT_FAILED; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_BARRIER);
  CHECK_EQ(playback.read(playback.context, 4, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  for (int i = 0; i < 50000 && (eventTask.status != DS_MAPPED_EVENT_DONE || mode.copySource); ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 4, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  CHECK_EQ(playback.read(playback.context, 6, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  CHECK_EQ(playback.read(playback.context, 7, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  CHECK_EQ(mode.engine->arranger.raw[6], 0);
  CHECK_EQ(manifest.arranger[6], 0);
  linn::press(1, 3, 2000, 2000, 600);
  linn::press(5, 5, 2000, 2000, 600);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(eventTask.copyPattern, 3);
  CHECK_EQ(mode.engine->arranger.raw[4], 0);
  CHECK_EQ(manifest.arranger[4], 0);
  linn::release(5, 5);
  linn::release(1, 3);
  for (int i = 0; i < 20000 && eventTask.status != DS_MAPPED_EVENT_BARRIER && eventTask.status != DS_MAPPED_EVENT_FAILED; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_BARRIER);
  CHECK_EQ(playback.read(playback.context, 5, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(mode.engine->arranger.raw[4], 0);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  for (int i = 0; i < 10 && eventTask.status != DS_MAPPED_EVENT_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(mode.engine->arranger.raw[4], 3);
  CHECK_EQ(manifest.arranger[4], 3);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 5, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(dsModeRequestMappedSegmentCopy(mode, 1, 8), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestMappedSegmentCopy(mode, 1, 9), DS_PANEL_APPLIED);
  mode.engine->arranger.raw[10] = 4; // Force a conflict before the publication barrier.
  for (int i = 0; i < 20000 && !mode.copyQueueFailed; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK(mode.copyQueueFailed);
  CHECK_EQ(mode.copyQueueCount, 0);
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_FAILED);
  mode.engine->arranger.raw[10] = manifest.arranger[10];
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 9, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 1, 1, &newEvent), DS_PANEL_APPLIED);
  for (int i = 0; i < 20000 && eventTask.status != DS_MAPPED_EVENT_BACKING_COMMIT && eventTask.status != DS_MAPPED_EVENT_FAILED; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_BACKING_COMMIT);
  metaFake.blocked = true;
  CHECK(!dsModeDrainMappedEvent(mode));
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_METADATA_COMMIT);
  CHECK(!dsModeDrainMappedEvent(mode));
  CHECK(phase.publishBarrier);
  metaFake.blocked = false;
  CHECK(dsModeDrainMappedEvent(mode));
  CHECK_EQ(eventTask.status, DS_MAPPED_EVENT_DONE);
  CHECK(mode.mappedEvent == NULL);
  CHECK(!phase.publishBarrier);
  DsLiveChordRotation chordTask;
  dsLiveChordRotationInit(chordTask);
  CHECK(dsModeAttachLiveChord(mode, chordTask));
  mode.engine->chord.steps[0][0] = 1;
  std::vector<byte> chordBytes(64 + DS_CHORD_STORE_BYTES, 0);
  memcpy(chordBytes.data(), mode.engine->chord.steps, 64);
  DsEventStoreTestDevice chordFake = {std::vector<byte>((chordBytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice chordDevice = {&chordFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)chordFake.data.size()};
  DsSnapshot chordStore;
  CHECK(dsSnapshotInit(chordStore, chordDevice));
  CHECK(dsSnapshotBeginScan(chordStore));
  while (chordStore.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(chordStore));
  CHECK(dsEventStoreTestSave(chordStore, chordBytes));
  CHECK(!dsModeConfigureChordStorage(mode, backing, 0, 64));
  CHECK(dsModeConfigureChordStorage(mode, chordStore, 0, 64));
  CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 4, 3), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestChordTranspose(mode, 1), DS_PANEL_BUSY);
  for (int i = 0; i < 40 && shift.status != DS_MAPPED_SHIFT_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(dsModeRequestChordTranspose(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 4, 3), DS_PANEL_BUSY);
  for (int i = 0; i < 3000 && chordTask.status == DS_LIVE_CHORD_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(chordTask.status, DS_LIVE_CHORD_DONE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 8);
  CHECK(dsModeReleaseFinishedEdit(mode));
  CHECK(mode.liveChord == NULL);
  CHECK(mode.mappedShift == &shift);
  CHECK(!dsModeReleaseFinishedEdit(mode));
  CHECK_EQ(dsModeRequestArrangerShift(mode, 3, -1), DS_PANEL_APPLIED);
  for (int i = 0; i < 5; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_WRITING);
  metaFake.blocked = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_CANCELLING);
  metaFake.blocked = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_CANCELLED);
  CHECK(mode.mappedShift == NULL);
  CHECK_EQ(backing.pins, 0);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_mode_mapped_event_exit_waits_for_irrevocable_commit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader initial;
  dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, initial, mode.engine->arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, dsMappedEventPhaseOperations(phase), 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  CHECK(dsModeAttachMappedShift(mode, shift, phase));
  DsMappedEventEdit task;
  dsMappedEventEditInit(task);
  CHECK(dsModeAttachMappedEventEdit(mode, task));
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 1, 1, &event), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 1, 2), DS_PANEL_BUSY);
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_BACKING_COMMIT && task.status != DS_MAPPED_EVENT_FAILED; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_MAPPED_EVENT_BACKING_COMMIT);
  CHECK(phase.publishBarrier);
  metaFake.blocked = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_MAPPED_EVENT_METADATA_COMMIT);
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK(phase.publishBarrier);
  CHECK(mode.mappedEvent == &task);
  metaFake.blocked = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK(mode.mappedEvent == NULL);
  CHECK(mode.mappedShift == NULL);
  CHECK(!phase.publishBarrier);
  CHECK(dsMappedManifestMatches(manifest, backing));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_event_quick_clear_preserves_other_segments_and_checks_snapshot) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  CHECK(dsEventStoreEncode(&event, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&event, source.data() + 239u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  event.value = 7;
  CHECK(dsEventStoreEncode(&event, source.data() + 240u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  map.segment[2] = 255;
  DsMappedEventReader initial;
  dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, initial, mode.engine->arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, dsMappedEventPhaseOperations(phase), 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  CHECK(dsModeAttachMappedShift(mode, shift, phase));
  DsMappedEventEdit task;
  dsMappedEventEditInit(task);
  CHECK(dsModeAttachMappedEventEdit(mode, task));
  DsMappedEventGrid view;
  dsMappedEventGridInit(view);
  CHECK(dsMappedEventGridAttach(view, mode));
  CHECK(dsEventViewBegin(mode, 1));
  for (int i = 0; i < 300 && view.status == DS_MAPPED_GRID_SCANNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK(dsMappedEventGridFresh(view));
  linn::press(1, 7, 2000, 2000, 600);
  linn::release(1, 7);
  for (int i = 0; i < 20 && view.editor.status == DS_MAPPED_EDITOR_LOADING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_CLEAN);
  DsEventRecord draft = view.editor.saved;
  draft.value = 99;
  CHECK(dsMappedEventEditorSet(view.editor, &draft));
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
  uint32_t oldGeneration = metadata.latestGeneration;
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK_EQ(metadata.latestGeneration, oldGeneration);
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  mode.storageBoot = &boot;
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  linn::release(17, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_WAIT);
  host::advanceMicros(1000);
  CHECK(dsModeServiceLiveShift(mode, micros()));
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_WAIT);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK_EQ(metadata.latestGeneration, oldGeneration);
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
  CHECK_EQ(view.editor.draft.value, 99);
  mode.storageBoot = NULL;
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(18, 0, 2000, 2000, 600);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_MENU);
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK(view.quickClear);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK(!view.quickClear);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(view.quickClear);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "CLEAR SEGMENT"));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_MENU);
  linn::release(17, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_MENU);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_IDLE);
  DsEventAsyncOps playback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  linn::release(18, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_WAIT);
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_BARRIER && view.quickState != DS_EVENT_QUICK_FAILED; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK_EQ(task.status, DS_MAPPED_EVENT_BARRIER);
  DsEventRecord observed = {};
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK(view.quickCancel);
  for (int i = 0; i < 50 && view.quickState == DS_EVENT_QUICK_RUNNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_CANCELLED);
  CHECK_EQ(metadata.latestGeneration, oldGeneration);
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
  CHECK_EQ(view.editor.draft.value, 99);
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventGridBegin(view, mode, 1));
  for (int i = 0; i < 300 && view.status == DS_MAPPED_GRID_SCANNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK(dsMappedEventGridFresh(view));
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  linn::release(17, 0);
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_BARRIER && view.quickState != DS_EVENT_QUICK_FAILED; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK_EQ(task.status, DS_MAPPED_EVENT_BARRIER);
  metaFake.ambiguousCommit = true;
  for (int i = 0; i < 50 && view.quickState == DS_EVENT_QUICK_RUNNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK(mode.mappedEditor == NULL);
  CHECK(!metaFake.ambiguousCommit);
  CHECK_EQ(metadata.latestGeneration, oldGeneration + 1);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.read(playback.context, 2, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.value, 7);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventGridBegin(view, mode, 1));
  for (int i = 0; i < 300 && view.status == DS_MAPPED_GRID_SCANNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK(dsMappedEventGridFresh(view));
  oldGeneration = metadata.latestGeneration;
  ++metadata.latestGeneration; // The visible view is now stale.
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  linn::release(17, 0);
  host::advanceMicros(1000);
  CHECK(dsModeServiceLiveShift(mode, micros()));
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_FAILED);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  metadata.latestGeneration = oldGeneration;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_FAILED);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK(dsMappedEventGridPause(view));
  view.active = false;
  CHECK(dsEventViewBegin(mode, 3)); // This logical segment has no physical allocation.
  for (int i = 0; i < 300 && view.status == DS_MAPPED_GRID_SCANNING; ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
  }
  CHECK(dsMappedEventGridFresh(view));
  linn::press(17, 0, 2000, 2000, 600);
  linn::press(18, 1, 2000, 2000, 600);
  CHECK(mode.panel->stripActive);
  mode.panel->stripPosition = 2000;
  linn::select(18, 1);
  sensorCell->currentCalibratedX = 2064;
  sensorCell->shouldRefreshX = false;
  dsSurfaceMove();
  linn::release(18, 1);
  CHECK(view.quickClear);
  linn::release(17, 0);
  host::advanceMicros(1000);
  CHECK(dsModeServiceLiveShift(mode, micros()));
  CHECK_EQ(view.quickState, DS_EVENT_QUICK_OFF);
  CHECK_EQ(metadata.latestGeneration, oldGeneration);
  CHECK_EQ(manifest.map.segment[2], 255);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK(dsMappedEventGridClose(view));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_mode_mapped_event_editor_keeps_drafts_private_and_detects_conflicts) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  CHECK(dsEventStoreEncode(&event, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&event, source.data() + 239u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader initial;
  dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, initial, mode.engine->arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, dsMappedEventPhaseOperations(phase), 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  CHECK(dsModeAttachMappedShift(mode, shift, phase));
  DsMappedEventEdit task;
  dsMappedEventEditInit(task);
  CHECK(dsModeAttachMappedEventEdit(mode, task));
  DsMappedEventGrid view;
  dsMappedEventGridInit(view);
  CHECK(dsMappedEventGridAttach(view, mode));
  shift.engine = mode.engine;
  shift.status = DS_MAPPED_SHIFT_DONE;
  shift.position = 1;
  shift.shiftOperation = true;
  linn::press(16, 2, 2000, 2000, 600);
  linn::release(16, 2);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::press(1, 3, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::release(1, 3);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(view.active);
  CHECK_EQ(mode.panel->page, DS_PAGE_EVENTS);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK((uint32_t)(micros() - mode.engine->runtime.clock.lastMicros) < 250000u);
  CHECK(mode.engine->runtime.clock.phase / DS_CLOCK_QUANTUM <= 32);
  CHECK_EQ(mode.engine->runtime.clock.phase / DS_CLOCK_QUANTUM, 0u);
  CHECK_EQ(mode.engine->runtime.clock.tempo, 120);
  int faultAt = -1;
  for (int i = 0; i < 240; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
    if (faultAt < 0 && mode.engine->runtime.clock.fault) faultAt = i;
  }
  CHECK_EQ(faultAt, -1);
  CHECK(dsMappedEventGridFresh(view));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(1, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(1, 3, LED_LAYER_MAIN), COLOR_OFF);
  linn::press(21, 2, 2000, 2000, 600);
  linn::release(21, 2);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.stepOffset, 1);
  for (int i = 0; i < 7; ++i) CHECK_EQ(dsEventViewKey(mode, DS_PANEL_GRID_DOWN), DS_PANEL_APPLIED);
  dsSurfaceDirty = true;
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(15, 0, LED_LAYER_MAIN), COLOR_GREEN);
  linn::press(15, 0, 2000, 2000, 600);
  linn::release(15, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.step, 16);
  CHECK_EQ(view.editor.lane, 15);
  linn::press(15, 0, 2000, 2000, 600);
  for (int i = 0; i < 4; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  DsEventRecord unsaved = view.editor.saved;
  unsaved.target = 10;
  CHECK(dsMappedEventEditorSet(view.editor, &unsaved));
  linn::press(14, 0, 2000, 2000, 600);
  CHECK_EQ(view.copyCount, 1);
  linn::release(15, 0);
  linn::release(14, 0);
  for (int i = 0; i < 20000 && (view.copyCount || view.copyRunning); ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK(!view.copyRunning);
  CHECK(!view.copyFailed);
  CHECK(!mode.engine->runtime.clock.fault);
  CHECK_EQ(view.editor.draft.target, 10);
  DsEventAsyncOps copiedPlayback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  DsEventRecord copied = {};
  CHECK_EQ(copiedPlayback.read(copiedPlayback.context, 1, 16, 14, copied), DS_EVENT_READY);
  CHECK_EQ(copied.target, 9);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  linn::press(13, 0, 2000, 2000, 600);
  linn::press(14, 0, 2000, 2000, 600);
  linn::release(13, 0);
  linn::release(14, 0);
  for (int i = 0; i < 20000 && (view.copyCount || view.copyRunning || view.editor.status == DS_MAPPED_EDITOR_LOADING); ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK(!view.copyFailed);
  CHECK(!mode.engine->runtime.clock.fault);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(copiedPlayback.read(copiedPlayback.context, 1, 16, 14, copied), DS_EVENT_ABSENT);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  linn::press(15, 0, 2000, 2000, 600);
  linn::release(15, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.saved.target, 9);
  CHECK(!mode.engine->runtime.clock.fault);
  linn::press(15, 0, 2000, 2000, 600);
  DsEventRecord savedWhileHeld = view.editor.saved;
  savedWhileHeld.value = 55;
  uint32_t beforeSaveGeneration = metadata.latestGeneration;
  CHECK(dsMappedEventEditorSet(view.editor, &savedWhileHeld));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_SAVING);
  CHECK(!mode.engine->runtime.clock.fault);
  linn::press(12, 0, 2000, 2000, 600);
  linn::press(11, 0, 2000, 2000, 600);
  linn::press(10, 0, 2000, 2000, 600);
  CHECK_EQ(view.copyCount, 3);
  linn::release(15, 0);
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(!mode.engine->runtime.clock.fault);
  linn::release(12, 0);
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::release(11, 0);
  for (int i = 0; i < 150; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  linn::release(10, 0);
  int saveFaultAt = -1;
  for (int i = 0; i < 40000 && mode.mappedEditor; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
    if (saveFaultAt < 0 && mode.engine->runtime.clock.fault) saveFaultAt = i;
  }
  CHECK(mode.mappedEditor == NULL);
  CHECK_EQ(saveFaultAt, -1);
  CHECK(!mode.engine->runtime.clock.fault);
  CHECK_EQ(metadata.latestGeneration, beforeSaveGeneration + 2);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(copiedPlayback.read(copiedPlayback.context, 1, 16, 12, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 55);
  CHECK_EQ(copiedPlayback.read(copiedPlayback.context, 1, 16, 11, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 55);
  CHECK_EQ(copiedPlayback.read(copiedPlayback.context, 1, 16, 10, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 55);
  CHECK_EQ(copiedPlayback.lease(copiedPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  linn::press(15, 0, 2000, 2000, 600);
  linn::release(15, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.saved.value, 55);
  DsEventRecord trial = view.editor.saved;
  trial.target = 10;
  CHECK(dsMappedEventEditorSet(view.editor, &trial));
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  linn::press(15, 0, 2000, 2000, 600);
  linn::release(15, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_CLEAN);
  CHECK_EQ(view.editor.draft.target, 9);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == NULL);
  for (int i = 0; i < 8; ++i) CHECK_EQ(dsEventViewKey(mode, DS_PANEL_GRID_UP), DS_PANEL_APPLIED);
  linn::press(16, 7, 2000, 2000, 600);
  linn::release(16, 7);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == NULL);
  linn::press(2, 7, 2000, 2000, 600);
  linn::release(2, 7);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == &view.editor);
  CHECK(view.editor.draftPresent);
  CHECK_EQ(view.editor.draft.target, DS_TARGET_TONIC);
  CHECK_EQ(view.selectedTarget, 1);
  DsPanelReadout eventReadout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, eventReadout));
  CHECK(eventReadout.supported);
  CHECK(!strcmp(eventReadout.value, "SONG"));
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.field, DS_EVENT_FIELD_SUBCATEGORY);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.selectedTarget, 4);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_TARGET);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, eventReadout));
  CHECK(eventReadout.supported);
  CHECK_EQ(dsEventViewDelta(mode, 5), DS_PANEL_APPLIED);
  CHECK_EQ(view.selectedTarget, DS_TARGET_CROW_CLOCK_SWING);
  CHECK(view.editor.draftPresent);
  double defaultValue = view.editor.draft.value;
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.field, DS_EVENT_FIELD_OPERATION);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_VALUE);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.draft.value, defaultValue + 1);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_PROBABILITY);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.editor.draft.probability, 99);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, eventReadout));
  CHECK_EQ(eventReadout.integer, 99);
  CHECK(eventReadout.percent);
  DsEventAsyncOps draftPlayback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(draftPlayback.lease(draftPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  DsEventRecord draftObserved = {};
  CHECK_EQ(draftPlayback.read(draftPlayback.context, 1, 1, 2, draftObserved), DS_EVENT_ABSENT);
  CHECK_EQ(draftPlayback.lease(draftPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_SAVING);
  for (int i = 0; i < 20000 && mode.mappedEditor; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == NULL);
  CHECK_EQ(draftPlayback.lease(draftPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(draftPlayback.read(draftPlayback.context, 1, 1, 2, draftObserved), DS_EVENT_READY);
  CHECK_EQ(draftObserved.target, DS_TARGET_CROW_CLOCK_SWING);
  CHECK_EQ(draftObserved.value, defaultValue + 1);
  CHECK_EQ(draftObserved.probability, 99);
  CHECK_EQ(draftPlayback.lease(draftPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  linn::press(1, 7, 2000, 2000, 600);
  linn::release(1, 7);
  host::advanceMicros(1000);
  modeLoopPerformance();
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_CLEAN);
  CHECK_EQ(view.editor.saved.target, 9);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(view.selectedTarget, 16);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_SUBCATEGORY);
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(view.selectedTarget, 18);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_TARGET);
  CHECK_EQ(dsEventViewDelta(mode, 2), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.target, DS_TARGET_CHORD_CHANNEL);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_SAVING);
  for (int i = 0; i < 20000 && mode.mappedEditor; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == NULL);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  linn::press(1, 7, 2000, 2000, 600);
  linn::release(1, 7);
  for (int i = 0; i < 20; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == &view.editor);
  CHECK_EQ(view.editor.saved.target, DS_TARGET_CHORD_CHANNEL);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_SAVING);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  for (int i = 0; i < 20000 && mode.mappedEditor; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK(mode.mappedEditor == NULL);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  DsEventAsyncOps viewPlayback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(viewPlayback.lease(viewPlayback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  DsEventRecord viewObserved = {};
  CHECK_EQ(viewPlayback.read(viewPlayback.context, 1, 1, 1, viewObserved), DS_EVENT_ABSENT);
  CHECK_EQ(viewPlayback.lease(viewPlayback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.engine->runtime.clock.fault);
  CHECK(!mode.engine->runtime.lattice.fault);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(!view.active);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 1, 1, &event), DS_PANEL_APPLIED);
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE; ++i) { host::advanceMicros(1000); modeLoopPerformance(); }
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  DsMappedEventEditor editor;
  dsMappedEventEditorInit(editor);
  CHECK(dsMappedEventEditorOpen(editor, mode, 1, 1, 1));
  CHECK_EQ(metadata.pins, 1);
  host::advanceMicros(1000);
  modeLoopPerformance();
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_CLEAN);
  CHECK_EQ(editor.saved.target, 9);
  CHECK_EQ(metadata.pins, 0);
  DsEventRecord changed = event;
  changed.target = 10;
  CHECK(dsMappedEventEditorSet(editor, &changed));
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_DIRTY);
  DsEventAsyncOps playback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  DsEventRecord observed = {};
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 9);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventEditorUndo(editor));
  CHECK_EQ(editor.draft.target, 9);
  CHECK_EQ(dsMappedEventEditorSave(editor), DS_PANEL_IGNORED);
  CHECK(dsMappedEventEditorSet(editor, &changed));
  CHECK_EQ(dsMappedEventEditorSave(editor), DS_PANEL_APPLIED);
  CHECK(!dsMappedEventEditorClose(editor, false));
  for (int i = 0; i < 20000 && editor.status == DS_MAPPED_EDITOR_SAVING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_CLEAN);
  CHECK_EQ(editor.saved.target, 10);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 10);
  CHECK_EQ(playback.lease(playback.context, *mode.engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventEditorSet(editor, &event));
  CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 4, 2), DS_PANEL_APPLIED);
  for (int i = 0; i < 40 && shift.status != DS_MAPPED_SHIFT_DONE; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(dsMappedEventEditorSave(editor), DS_PANEL_ERROR);
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_CONFLICT);
  CHECK(dsMappedEventEditorClose(editor, false));
  CHECK(dsMappedEventEditorOpen(editor, mode, 1, 1, 1));
  backingFake.blocked = true;
  host::advanceMicros(1000);
  modeLoopPerformance();
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_LOADING);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(editor.status, DS_MAPPED_EDITOR_IDLE);
  CHECK_EQ(backing.pins, 0);
  CHECK_EQ(metadata.pins, 0);
  backingFake.blocked = false;
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_scanner_info_preserves_owned_releases) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(4, 7, 2000, 2000, 600);
  CHECK(dsSurfaceOwns(4, 7));
  linn::press(22, 2, 2000, 2000, 600);
  CHECK(mode.panel->infoHeld);
  linn::press(5, 6, 2000, 2000, 600);
  CHECK_EQ(mode.engine->chord.steps[0][1], 0);
  linn::release(4, 7);
  CHECK(!dsSurfaceOwns(4, 7));
  linn::release(5, 6);
  linn::release(22, 2);
  CHECK(!mode.panel->infoHeld);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_releases_owned_touches_during_settings) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  linn::press(4, 7, 2000, 2000, 600);
  CHECK(dsSurfaceOwns(4, 7));
  displayMode = displayGlobal;
  setLed(20, 3, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  dsSurfaceService(2000);
  CHECK_EQ(getLedColor(20, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  linn::release(4, 7);
  CHECK(!dsSurfaceOwns(4, 7));
  displayMode = displayNormal;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_distant_strip_touch_does_not_jump) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ1), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ1] = 1;
  linn::press(18, 1, 2000, 2000, 600);
  linn::press(24, 1, 2000, 2000, 600);
  // The mock's default calibration is flat; model two distinct real positions.
  mode.panel->stripPosition = 1000;
  cell(24, 1).currentCalibratedX = 3000;
  CHECK_EQ(mode.engine->tracks[0].channel, 1);
  linn::release(18, 1);
  CHECK_EQ(mode.panel->stripOwner, 24);
  CHECK_EQ(mode.engine->tracks[0].channel, 1);
  linn::release(24, 1);
  CHECK(!mode.panel->stripActive);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_scanner_strip_handoff_and_exit_quarantine) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ1), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ1] = 1;
  linn::press(18, 1, 2000, 2000, 600);
  CHECK(mode.panel->stripActive);
  CHECK_EQ(mode.panel->stripOwner, 18);
  linn::press(19, 1, 2000, 2000, 600);
  CHECK_EQ(mode.panel->stripOwner, 18);
  linn::release(18, 1);
  CHECK(mode.panel->stripActive);
  CHECK_EQ(mode.panel->stripOwner, 19);
  CHECK(mode.engine->tracks[0].channel >= 1 && mode.engine->tracks[0].channel <= 4);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsSurfaceMode == NULL);
  CHECK(!dsSurfaceActive());
  CHECK_EQ(cell(19, 1).touched, ignoredCell);
  linn::release(19, 1);
  CHECK_EQ(cell(19, 1).touched, untouchedCell);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_runtime_scanner_start_stop_and_note_backpressure) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEngine& engine = *mode.engine;
  engine.chord.steps[0][0] = 1;
  engine.tracks[0].sequence.rows[0][0] = 1;
  engine.tracks[0].channel = 2;
  uint32_t lfoBefore = engine.lfos[0].phase;
  host::advanceMicros(5000);
  dsSurfaceRuntimeService(micros());
  CHECK(engine.lfos[0].phase != lfoBefore);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  engine.lfos[0].resetPolicy = DS_LFO_RESET_START;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.lfos[0].phase, 0u);
  CHECK(engine.tracks[0].sequence.cursor.playing);
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  CHECK(engine.runtime.notes.activeCount > 0);
  linn::drainMidi();
  CHECK(!host::serialOutput().empty());
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsSurfaceRequestStop());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOP_REQUESTED);
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING);
  CHECK(engine.runtime.notes.activeCount > 0);
  CHECK(!dsSurfaceRequestStart(micros()));
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 16 && dsSurfacePlayback == DS_SURFACE_STOPPING; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK(!engine.runtime.notes.panic);
  CHECK(!engine.runtime.lattice.enabled);
  linn::drainMidi();
  std::vector<uint8_t> released = host::serialOutput();
  bool hasNoteOff = false;
  for (size_t i = 0; i < released.size(); ++i) if ((released[i] & 0xf0) == 0x80) hasNoteOff = true;
  CHECK(hasNoteOff);
  uint64_t stoppedTransport = engine.runtime.lattice.transport;
  host::advanceMicros(12000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(engine.runtime.lattice.transport, stoppedTransport);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_one_shot_stops_and_can_restart) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsEngine& engine = *mode.engine;
  DsEventTrace trace = {};
  CHECK(dsEngineSetArranger(engine, true, dsArrangerTrace, &trace));
  CHECK(dsSurfaceRequestStart(micros()));
  engine.arranger.position = 1;
  engine.chord.position = engine.chord.lengths[engine.chord.activePattern];
  engine.tracks[0].sequence.cursor.position = 3;
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(engine.arrangementEnded);
  CHECK(!engine.runtime.notes.panic);
  CHECK(!engine.runtime.fault);
  CHECK_EQ(engine.arranger.position, 0);
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 0);
  engine.runtime.clock.phaseFraction = 0.5;
  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(engine.runtime.clock.phaseFraction, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!engine.arrangementEnded);
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) CHECK(engine.runtime.lattice.parts[i].enabled);
  for (byte i = 0; i < 3 && !engine.arranger.position; ++i) {
    host::advanceMicros(10500);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.chord.position, 1);
  CHECK(dsSurfaceRequestStop());
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_one_shot_waits_for_pattern_reset) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  DsEngine& engine = *mode.engine; DsEventTrace trace = {};
  CHECK(dsEngineSetArranger(engine, true, dsArrangerTrace, &trace));
  CHECK(dsSurfaceRequestStart(micros()));
  engine.arranger.position = 1;
  engine.chord.position = engine.chord.lengths[engine.chord.activePattern];
  engine.tracks[0].sequence.cursor.position = 3;
  bool busy = true; engine.chordLookup = dsGeneratorEventLookup; engine.chordLookupContext = &busy;
  host::advanceMicros(11000); dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING); CHECK(engine.arrangementEnded);
  CHECK(!engine.runtime.notes.panic); CHECK(!engine.runtime.fault);
  engine.tracks[0].sequence.cursor.position = 3;
  busy = false; engine.randomOwner = &mode;
  host::advanceMicros(2000); dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING); CHECK_EQ(engine.tracks[0].sequence.cursor.position, 3);
  engine.randomOwner = NULL; host::advanceMicros(2000); dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK_EQ(engine.tracks[0].sequence.cursor.position, 0);
  CHECK(!engine.runtime.fault); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_one_shot_cancels_pending_generator_restart) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {}; DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session; DsGeneratorSong song = {};
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  mode.engine->arrangementEnded = true; dsRuntimeBeginPanic(mode.engine->runtime);
  dsSurfacePlayback = DS_SURFACE_STOPPING;
  mode.directGeneratorPending = true; mode.directGeneratorReset = true; mode.directGeneratorMidiStopped = true;
  host::advanceMicros(2000); dsSurfaceRuntimeService(micros());
  CHECK(!mode.directGeneratorPending); CHECK(!mode.directGeneratorReset); CHECK(!mode.directGeneratorMidiStopped);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_IGNORED); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.midiTransportActive); CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK(!mode.engine->runtime.fault); CHECK(dsEngineEventUnbindGenerator(adapter));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_one_shot_stops_without_fault) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, ops, 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.run.active); CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(dsAsyncEngineSetArranger(async, true));
  CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, blocked = false, endingPulse = false, resetWait = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) { resetWait = true; lookupBusy = false; }
      if (owner.timeline.pending && mode.engine->arrangementEnded && mode.engine->runtime.notes.panic &&
          async.runtime.continuation.active) endingPulse = true;
      if (owner.endStage == 1 && !injected) {
        linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !blocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 1); CHECK(mode.midiTransportActive);
        blocked = true;
      }
      linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(mode.engine->arrangementEnded); CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(injected && blocked); CHECK(endingPulse); CHECK(resetWait); CHECK(!mode.midiTransportActive); CHECK(owner.start.restartAsStart);
  const std::vector<uint8_t>& output = host::serialOutput();
  int stops = 0; size_t stopAt = output.size(), noteOffAt = output.size();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) { ++stops; stopAt = i; }
    if (i + 2 < output.size() && output[i] == 0x8f && output[i + 1] == 127 && output[i + 2] == 0)
      noteOffAt = i;
  }
  CHECK_EQ(stops, 1); CHECK(noteOffAt < output.size()); CHECK(stopAt < noteOffAt);
  CHECK(!owner.run.active); CHECK(!owner.timeline.fenced); CHECK(!owner.clock.pending);
  CHECK(!owner.mode->engine->runtime.lattice.pulsing); CHECK(!owner.mode->engine->runtime.notes.panic);
  bool closed = !owner.fault && dsSurfaceOrderedOwnerClose(owner); CHECK(closed);
  if (!closed) {
    if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_one_shot_clears_virtual_outputs) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, ops, 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.run.active);
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(dsAsyncEngineSetArranger(async, true));
  CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualPulseTrigger(pulse, 0, owner.timeline.last + 1, false), DS_TIMELINE_ACCEPTED);
  // Keep the synthetic pulse high until the one-shot end boundary.
  bank.buses[0].pulseDuration = 1000000000u;
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 2), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, blocked = false, endingPulse = false, clearWait = false;
  bool clearInjected = false, clearBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        clearInjected = true; continue;
      }
      if (clearInjected && !clearBlocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 5);
        CHECK(owner.endClear.active); CHECK_EQ(owner.endClear.sent, 0); clearBlocked = true;
      }
      if (owner.endStage == 5 && owner.endClear.active && result == DS_TIMELINE_WAIT) clearWait = true;
      if (owner.timeline.pending && mode.engine->arrangementEnded && mode.engine->runtime.notes.panic &&
          async.runtime.continuation.active) endingPulse = true;
      if (owner.endStage == 1 && !injected) {
        CHECK(bank.buses[0].pulseActive); CHECK_EQ(virtualNotes.activeCount, 1);
        CHECK_EQ(bank.players[4].activeNotes, 1);
        linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !blocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 1); CHECK(mode.midiTransportActive);
        blocked = true;
      }
      linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(mode.engine->arrangementEnded); CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(injected && blocked); CHECK(endingPulse); CHECK(clearWait); CHECK(clearInjected && clearBlocked);
  CHECK(!mode.midiTransportActive); CHECK(owner.start.restartAsStart);
  const std::vector<uint8_t>& output = host::serialOutput();
  int stops = 0; size_t stopAt = output.size(), noteOffAt = output.size();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) { ++stops; stopAt = i; }
    if (i + 2 < output.size() && output[i] == 0x8f && output[i + 1] == 127 && output[i + 2] == 0)
      noteOffAt = i;
  }
  CHECK_EQ(stops, 1); CHECK(noteOffAt < output.size()); CHECK(stopAt < noteOffAt);
  size_t lowAt = output.size(); for (size_t i = 0; i + 2 < output.size(); ++i)
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) lowAt = i;
  CHECK(lowAt < output.size()); CHECK(noteOffAt < lowAt);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK(!bank.buses[0].pulseActive);
  CHECK_EQ(virtualNotes.activeCount, 0); CHECK(!virtualNotes.panic); CHECK_EQ(bank.players[4].activeNotes, 0);
  CHECK_EQ(bank.buses[1].voltage, 0);
  CHECK(!owner.run.active); CHECK(!owner.timeline.fenced); CHECK(!owner.clock.pending);
  CHECK(!owner.mode->engine->runtime.lattice.pulsing); CHECK(!owner.mode->engine->runtime.notes.panic);
  bool closed = !owner.fault && dsSurfaceOrderedOwnerClose(owner); CHECK(closed);
  if (!closed) {
    if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

struct DsOwnerEndSwapAsync { DsMode* mode; DsAsyncEngine* replacement; bool called; };
static DsCustomChordStatus dsOwnerEndSwapAsync(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsOwnerEndSwapAsync& state = *(DsOwnerEndSwapAsync*)raw;
  state.called = true; state.mode->asyncEngine = state.replacement; return DS_CUSTOM_DEFAULT;
}

TEST(ds_surface_ordered_owner_faults_if_end_reset_changes_engine_owner) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, ops, 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK(!owner.run.active); CHECK(dsAsyncEngineSetArranger(async, true));
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  DsAsyncEngine replacement; dsAsyncEngineInitState(replacement);
  DsOwnerEndSwapAsync swap = {&mode, &replacement, false};
  mode.engine->chordLookup = dsOwnerEndSwapAsync; mode.engine->chordLookupContext = &swap;
  for (int tick = 0; tick < 300 && !swap.called && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && !swap.called && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (swap.called) { CHECK_EQ(result, DS_TIMELINE_FAULT); CHECK(owner.fault); }
  }
  CHECK(swap.called); mode.asyncEngine = &async; mode.engine->chordLookup = NULL;
  if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_stops_when_serial_mode_blocks_midi) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.steps[0][0] = 1;
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(mode.engine->runtime.notes.activeCount > 0);
  linn::drainMidi();
  Device.serialMode = true;
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING);
  CHECK(mode.engine->runtime.notes.activeCount > 0);
  CHECK(!dsSurfaceRequestStart(micros()));
  Device.serialMode = false;
  for (int i = 0; i < 16 && dsSurfacePlayback == DS_SURFACE_STOPPING; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_queued_restart_serial_interruption_drains_live_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  mode.transportResetReady = true;
  dsSurfacePlayback = DS_SURFACE_START_REQUESTED;
  Device.serialMode = true;
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOP_REQUESTED);
  Device.serialMode = false;
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_queued_restart_ages_notes_while_midi_stop_is_blocked) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  mode.transportResetReady = true;
  mode.midiStopPending = true;
  mode.midiTransportActive = true;
  dsSurfacePlayback = DS_SURFACE_START_REQUESTED;
  for (int i = 0; i < 1023 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  uint16_t remaining = dsMidiRemaining(mode.engine->runtime.notes, 2047);
  for (int i = 0; i < 30; ++i) {
    host::advanceMicros(1000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED);
  CHECK(mode.midiStopPending);
  CHECK(dsMidiRemaining(mode.engine->runtime.notes, 2047) < remaining);
  for (int i = 0; i < 100 && dsSurfacePlayback == DS_SURFACE_START_REQUESTED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(1000);
    handlePendingMidi(micros());
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_backlog_fault_stops_new_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.steps[0][0] = 1;
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(mode.engine->runtime.notes.activeCount > 0);
  linn::drainMidi();
  host::advanceMicros(5000000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  CHECK(mode.engine->runtime.fault);
  CHECK(!mode.engine->runtime.lattice.enabled);
  CHECK(!dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 16 && mode.engine->runtime.notes.activeCount; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_async_stop_waits_for_pending_pulse) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, ops, 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(workspace.asyncEngine.runtime.continuation.active);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 32 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!workspace.asyncEngine.runtime.continuation.active);
  CHECK(!workspace.engine.runtime.fault);
  CHECK(workspace.engine.runtime.asyncOwned);
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  for (int i = 0; i < 16 && workspace.engine.runtime.lattice.transport < 2; ++i) {
    dsSurfaceRuntimeService(micros());
    host::advanceMicros(2000);
  }
  CHECK(workspace.engine.runtime.lattice.transport >= 2);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_async_one_shot_finishes_pulse_before_restart) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, ops, 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  CHECK(dsAsyncEngineSetArranger(workspace.asyncEngine, true));
  CHECK(dsSurfaceRequestStart(micros()));
  workspace.engine.arranger.position = 1;
  workspace.engine.chord.position = workspace.engine.chord.lengths[0];
  bool sawPendingAtEnd = false;
  for (byte i = 0; i < 32 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(i ? 2000 : 11000);
    dsSurfaceRuntimeService(micros());
    if (workspace.engine.arrangementEnded && workspace.asyncEngine.runtime.continuation.active)
      sawPendingAtEnd = true;
  }
  CHECK(sawPendingAtEnd);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(workspace.engine.arrangementEnded);
  CHECK(!workspace.engine.runtime.fault);
  CHECK(!workspace.asyncEngine.runtime.continuation.active);
  CHECK(dsSurfaceRequestStart(micros()));
  for (byte i = 0; i < 32 && !workspace.engine.arranger.position; ++i) {
    host::advanceMicros(i ? 2000 : 11000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(workspace.engine.arranger.position, 1);
  CHECK(!workspace.engine.runtime.fault);
  dsSurfaceTestFinish(mode, transfer);
}

static DsLatticeAsyncResult dsSurfaceTestPendingPulse(void* context, DsLattice&, DsLatticePart,
                                                       boolean, uint64_t, boolean) {
  return *(bool*)context ? DS_LATTICE_ASYNC_PENDING : DS_LATTICE_ASYNC_READY;
}

TEST(ds_surface_runtime_waits_for_async_one_shot_pulse) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, ops, 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  CHECK(dsSurfaceRequestStart(micros()));
  bool blocked = true;
  CHECK(dsLatticeAsyncBegin(workspace.asyncEngine.runtime.continuation,
                            workspace.engine.runtime.lattice, dsSurfaceTestPendingPulse, &blocked));
  workspace.engine.arrangementEnded = true;
  dsRuntimeBeginPanic(workspace.engine.runtime);
  dsSurfacePlayback = DS_SURFACE_STOPPING;
  host::advanceMicros(2000);
  dsSurfaceRuntimeService(micros());
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPING);
  CHECK(workspace.asyncEngine.runtime.continuation.active);
  CHECK(!dsSurfaceRequestStart(micros()));
  blocked = false;
  for (byte i = 0; i < 8 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(2000);
    dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!workspace.asyncEngine.runtime.continuation.active);
  CHECK(!workspace.engine.runtime.fault);
  dsSurfaceTestFinish(mode, transfer);
}

struct DsSurfaceRuntimeExitTest {
  DsMode* mode;
  bool requested;
  bool earlyExit;
};
static bool dsSurfaceRuntimeExitCallback(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsSurfaceRuntimeExitTest& test = *(DsSurfaceRuntimeExitTest*)raw;
  if (part == DS_LATTICE_CHORD && pre && !test.requested) {
    test.requested = dsModeRequestExit(*test.mode);
    test.earlyExit = dsModeServiceExit(*test.mode, 2048);
  }
  return true;
}

TEST(ds_surface_runtime_reentrant_exit_waits_for_service_to_unwind) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsSurfaceRuntimeExitTest context = {&mode, false, false};
  mode.engine->otherCallback = dsSurfaceRuntimeExitCallback;
  mode.engine->otherContext = &context;
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  dsSurfaceRuntimeService(micros());
  CHECK(context.requested);
  CHECK(!context.earlyExit);
  CHECK(!dsSurfaceRuntimeBusy());
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(!dsSurfaceActive());
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_runtime_runs_from_firmware_performance_loop) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  mode.engine->chord.steps[0][0] = 1;
  CHECK(dsSurfaceRequestStart(micros()));
  host::advanceMicros(11000);
  linn::select(2, 2);
  sensorCell->shouldRefreshData();
  modeLoopPerformance();
  CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  CHECK(mode.engine->runtime.notes.activeCount > 0);
  linn::drainMidi();
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_runtime_enforces_service_interval_and_pulse_budget) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  uint32_t start = micros();
  CHECK(dsSurfaceRequestStart(start));
  dsSurfaceRuntimeService(start + 999);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 0u);
  CHECK_EQ(dsSurfaceLastService, start);
  dsSurfaceRuntimeService(start + 50000);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  CHECK(mode.engine->runtime.clock.phase >= DS_CLOCK_QUANTUM);
  dsSurfaceRuntimeService(start + 51000);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 2u);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_mode_live_shift_runs_in_loop_and_drains_on_exit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveArrangerShift task;
  dsLiveArrangerShiftInit(task);
  dsModeInit(mode);
  CHECK(!dsModeAttachLiveShift(mode, task));
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveShift(mode, task));
  CHECK(!dsModeAttachLiveShift(mode, task));
  DsLiveChordRotation chordTask;
  dsLiveChordRotationInit(chordTask);
  CHECK(!dsModeAttachLiveChord(mode, chordTask));
  const uint32_t eventOffset = 64;
  std::vector<byte> source(eventOffset + DS_EVENT_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->arranger.raw, 64);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  CHECK(dsLiveArrangerShiftBegin(task, *mode.engine, snapshot, 0, eventOffset, 2, 1));
  CHECK(!dsModeReleaseFinishedEdit(mode));
  host::advanceMicros(2000);
  linn::select(2, 2);
  sensorCell->shouldRefreshData();
  modeLoopPerformance();
  CHECK_EQ(snapshot.phase, 1);
  CHECK_EQ(task.status, DS_LIVE_SHIFT_RUNNING);
  uint32_t last = mode.liveShiftLastService;
  CHECK(dsModeServiceLiveShift(mode, last + 999));
  CHECK_EQ(snapshot.cursor, 0u);
  CHECK(dsModeServiceLiveShift(mode, last + 1000));
  CHECK_EQ(snapshot.cursor, 64u);
  mode.liveShiftServicing = true;
  CHECK(!dsModeRequestExit(mode));
  mode.liveShiftServicing = false;
  fake.blocked = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsSurfaceActive());
  mode.phase = DS_MODE_RESTORE_READY;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  mode.phase = DS_MODE_LEAVING;
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_LIVE_SHIFT_CANCELLING);
  CHECK(mode.liveShift == &task);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  fake.blocked = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_LIVE_SHIFT_CANCELLED);
  CHECK(mode.liveShift == NULL);
  CHECK(task.engine == NULL);
  CHECK(task.edit.snapshot == NULL);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_CANCELLED);
}

TEST(ds_mode_live_chord_runs_in_loop_and_drains_on_exit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  DsLiveArrangerShift shift;
  dsLiveArrangerShiftInit(shift);
  dsModeInit(mode);
  CHECK(!dsModeAttachLiveChord(mode, task));
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveChord(mode, task));
  CHECK(!dsModeAttachLiveChord(mode, task));
  CHECK(!dsModeAttachLiveShift(mode, shift));
  const uint32_t chordOffset = 64;
  std::vector<byte> source(chordOffset + DS_CHORD_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->chord.steps, 64);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  CHECK(dsLiveChordRotationBegin(task, *mode.engine, snapshot, 0, chordOffset, 0, 1, true));
  host::advanceMicros(2000);
  linn::select(2, 2);
  sensorCell->shouldRefreshData();
  modeLoopPerformance();
  CHECK_EQ(snapshot.phase, 1);
  CHECK_EQ(task.status, DS_LIVE_CHORD_RUNNING);
  uint32_t last = mode.liveShiftLastService;
  CHECK(dsModeServiceLiveShift(mode, last + 999));
  CHECK_EQ(snapshot.cursor, 0u);
  CHECK(dsModeServiceLiveShift(mode, last + 1000));
  CHECK_EQ(snapshot.cursor, 64u);
  mode.liveShiftServicing = true;
  CHECK(!dsModeRequestExit(mode));
  mode.liveShiftServicing = false;
  fake.blocked = true;
  CHECK(dsModeRequestExit(mode));
  mode.phase = DS_MODE_RESTORE_READY;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  mode.phase = DS_MODE_LEAVING;
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_LIVE_CHORD_CANCELLING);
  CHECK(mode.liveChord == &task);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  fake.blocked = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(task.status, DS_LIVE_CHORD_CANCELLED);
  CHECK(mode.liveChord == NULL);
  CHECK(task.engine == NULL);
  CHECK(task.edit.snapshot == NULL);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CANCELLED);
}

TEST(ds_mode_releases_finished_edit_and_accepts_next_kind) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  DsLiveArrangerShift shift;
  dsLiveArrangerShiftInit(shift);
  dsModeInit(mode);
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveChord(mode, task));
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.steps[0][1] = 2;
  std::vector<byte> source(64 + DS_CHORD_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->chord.steps, 64);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  CHECK(dsLiveChordRotationBegin(task, *mode.engine, snapshot, 0, 64, 0, 1, true));
  CHECK(!dsModeReleaseFinishedEdit(mode));
  linn::select(2, 2);
  sensorCell->shouldRefreshData();
  for (int i = 0; i < 3000 && task.status == DS_LIVE_CHORD_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_LIVE_CHORD_DONE);
  CHECK_EQ(mode.engine->chord.steps[0][1], 1);
  CHECK(dsModeReleaseFinishedEdit(mode));
  CHECK(mode.liveChord == NULL);
  CHECK(task.engine == NULL);
  CHECK(task.edit.snapshot == NULL);
  CHECK(dsModeAttachLiveShift(mode, shift));
  CHECK(dsModeReleaseFinishedEdit(mode));
  CHECK(mode.liveShift == NULL);
  CHECK(!dsModeReleaseFinishedEdit(mode));
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

TEST(ds_surface_view_hold_starts_chord_rotation_from_scanner) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  dsModeInit(mode);
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveChord(mode, task));
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.steps[0][1] = 2;
  std::vector<byte> source(64 + DS_CHORD_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->chord.steps, 64);
  CHECK(dsChordStoreEncode(3, 0x201, source.data() + 64, 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  linn::press(16, 1, 2000, 2000, 600);
  linn::press(21, 2, 2000, 2000, 600);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_UNSUPPORTED);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(21, 2, LED_LAYER_MAIN), COLOR_RED);
  linn::release(21, 2);
  linn::release(16, 1);
  CHECK(!dsModeConfigureChordStorage(mode, snapshot, 0, 63));
  CHECK(dsModeConfigureChordStorage(mode, snapshot, 0, 64));
  mode.engine->chord.lengths[0] = 1;
  CHECK_EQ(dsModeRequestChordRotation(mode, 1, true), DS_PANEL_APPLIED);
  CHECK_EQ(task.status, DS_LIVE_CHORD_IDLE);
  mode.engine->chord.lengths[0] = 4;
  linn::press(16, 1, 2000, 2000, 600);
  CHECK_EQ(mode.grid->viewHeld, 1);
  linn::press(21, 2, 2000, 2000, 600);
  CHECK_EQ(task.status, DS_LIVE_CHORD_RUNNING);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(21, 2, LED_LAYER_MAIN), COLOR_YELLOW);
  CHECK_EQ(dsModeRequestChordRotation(mode, 1, true), DS_PANEL_BUSY);
  linn::release(21, 2);
  linn::release(16, 1);
  CHECK_EQ(mode.grid->viewHeld, 0);
  for (int i = 0; i < 3000 && task.status == DS_LIVE_CHORD_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_LIVE_CHORD_DONE);
  CHECK_EQ(mode.engine->chord.steps[0][1], 1);
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 64));
  byte name = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 1, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 3);
  CHECK_EQ(mask, 0x201u);
  CHECK(dsModeReleaseFinishedEdit(mode));
  CHECK(mode.chordStore == NULL);
  CHECK_EQ(dsModeRequestChordRotation(mode, 1, false), DS_PANEL_UNSUPPORTED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_view_hold_transforms_sequence_from_scanner) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3;
  track.rows[0][0] = 1;
  track.rows[0][1] = 2;
  track.rows[0][2] = 4;
  track.rows[0][15] = 8;
  linn::press(16, 0, 2000, 2000, 600);
  CHECK_EQ(mode.grid->view, DS_GRID_SEQUENCE);
  CHECK_EQ(mode.grid->viewHeld, 2);
  linn::press(21, 2, 2000, 2000, 600);
  linn::release(21, 2);
  CHECK_EQ(track.rows[0][0], 8);
  CHECK_EQ(track.rows[0][1], 1);
  linn::press(17, 2, 2000, 2000, 600);
  linn::release(17, 2);
  CHECK_EQ(track.rows[0][0], 1);
  CHECK_EQ(track.rows[0][2], 8);
  linn::release(16, 0);
  CHECK_EQ(mode.grid->viewHeld, 0);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_chord_view_transposes_from_buttons_and_strip) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  dsModeInit(mode);
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeAttachLiveChord(mode, task));
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.steps[0][1] = 8;
  std::vector<byte> source(64 + DS_CHORD_STORE_BYTES, 0);
  memcpy(source.data(), mode.engine->chord.steps, 64);
  CHECK(dsChordStoreEncode(3, 0x201, source.data() + 64, 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  CHECK(dsModeConfigureChordStorage(mode, snapshot, 0, 64));
  linn::press(16, 1, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  CHECK_EQ(task.status, DS_LIVE_CHORD_RUNNING);
  dsSurfaceService(millis());
  CHECK_EQ(getLedColor(25, 1, LED_LAYER_MAIN), COLOR_YELLOW);
  linn::release(25, 1);
  for (int i = 0; i < 3000 && task.status == DS_LIVE_CHORD_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_LIVE_CHORD_DONE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 8);
  CHECK_EQ(mode.engine->chord.steps[0][1], 1);
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 64));
  byte name = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 8, 0, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 3);
  CHECK_EQ(mask, 0x201u);
  linn::press(18, 1, 2000, 2000, 600);
  CHECK(mode.panel->stripActive);
  int16_t position = mode.panel->stripPosition;
  CHECK(position >= 128);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, position - 128), DS_PANEL_APPLIED);
  CHECK_EQ(task.status, DS_LIVE_CHORD_RUNNING);
  int16_t heldPosition = mode.panel->stripPosition;
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, heldPosition + 128), DS_PANEL_BUSY);
  CHECK_EQ(mode.panel->stripPosition, heldPosition);
  linn::release(18, 1);
  for (int i = 0; i < 3000 && task.status == DS_LIVE_CHORD_RUNNING; ++i) {
    host::advanceMicros(1000);
    modeLoopPerformance();
  }
  CHECK_EQ(task.status, DS_LIVE_CHORD_DONE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  CHECK_EQ(mode.engine->chord.steps[0][1], 8);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 3);
  CHECK_EQ(mask, 0x201u);
  linn::release(16, 1);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_activation_attaches_a_restored_midi_clock_after_workspace_transfer) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(workspace.engine, random));
  workspace.engine.runtime.lattice.enabled = false;
  workspace.engine.midiClockOutput = true;
  CHECK(!workspace.engine.runtime.asyncOwned);
  CHECK(dsWorkspaceActivate(transfer, mode));
  DsAsyncEngineTest eventTest = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(eventTest, workspace.engine);
  dsAsyncEngineInitState(workspace.asyncEngine);
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, ops, 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  CHECK(workspace.asyncEngine.midiClockEnabled);
  linn::drainMidi();
  CHECK(dsSurfaceBind(mode));
  CHECK(midiOutQueue.empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_held_chord_k2_propagates_without_pausing_or_clearing_step) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  CHECK(dsChordStoreEncode(1, 0x800001, source.data(), 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  DsSurfacePlayback playback = dsSurfacePlayback;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(20, 0, 2000, 2000, 600);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK(mode.chordEditor != NULL);
  CHECK_EQ(dsSurfacePlayback, playback);
  CHECK(!mode.engine->transportPauseRequested);
  linn::release(20, 0);
  linn::release(1, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  uint32_t now = mode.liveShiftLastService;
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.liveChord == NULL);
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step) {
    byte name = 0;
    uint32_t mask = 0;
    CHECK_EQ(dsChordSnapshotGet(reader, 1, p, 1, step, name, mask), DS_CUSTOM_PRESENT);
    CHECK_EQ(name, 1);
    CHECK_EQ(mask, 0x800001u);
  }
  byte name = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 2, 0, name, mask), DS_CUSTOM_DEFAULT);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_quick_chord_overlay_updates_engine_until_commit_and_restores_lookup) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.hasCurrentChord = true;
  mode.engine->chord.lastPattern = 0;
  mode.engine->chord.lastStep = 0;
  mode.engine->harmony.degree = 1;
  linn::press(1, 7, 2000, 2000, 600);
  CHECK(dsChordQuickBegin(mode, 1, 7));
  if (!mode.chordEditor) return;
  uint32_t mask = 77;
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_DEFAULT);
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK_EQ(dsChordEditorDelta(mode, 1), DS_PANEL_APPLIED);
  uint32_t expected = mode.chordEditor->draftMask;
  CHECK(expected != 145u);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 1, 1, 0, mask), DS_CUSTOM_DEFAULT);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);
  DsNoteMapContext harmony;
  CHECK_EQ(dsEnginePrepareScale(*mode.engine, 1, harmony), DS_PARAM_READY);
  byte at = 0;
  for (byte i = 0; i < 24; ++i) if (expected & (1ul << i)) {
    CHECK(at < harmony.rawCount);
    if (at < harmony.rawCount) CHECK_EQ(harmony.raw[at], harmony.triad[0] + i);
    ++at;
  }
  CHECK_EQ(harmony.rawCount, at);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K3), DS_PANEL_APPLIED);
  linn::release(1, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.liveChord == NULL);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  CHECK(mode.engine->chordLookupContext == &reader);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_buttons_apply_in_order_and_commit_on_release) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  if (!mode.chordEditor) return;
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK_EQ(mode.chordEditor->quickCount, 3);
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  byte tags[33];
  CHECK(dsChordPresetMenu(1, 1, tags, sizeof(tags)) >= 2);
  uint32_t expected = 0, mask = 0;
  CHECK(dsCustomChordPattern(tags[1], expected));
  CHECK_EQ(mode.chordEditor->draftMask, expected);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);
  linn::release(1, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  CHECK(mode.chordEditor->quickReleased);
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) { dsSurfaceTestFinish(mode, transfer); return; }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_SAVING);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  CHECK(mode.engine->chordLookupContext == &reader);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_strip_retries_busy_load_and_preserves_delta_order) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  CHECK(dsPanelStripBegin(*mode.panel, 18, 2000));
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2064), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  if (!mode.chordEditor) return;
  for (byte i = 0; i < 7; ++i) CHECK_EQ(dsChordQuickDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->quickCount, 8);
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_BUSY);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2128), DS_PANEL_BUSY);
  CHECK_EQ(mode.panel->stripPosition, 2064);
  linn::release(1, 7);
  CHECK(!mode.panel->stripActive);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, 2128), DS_PANEL_INVALID);
  fake.blocked = true;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_LOADING);
  CHECK_EQ(mode.chordEditor->quickCount, 8);
  fake.blocked = false;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  byte tags[33];
  CHECK(dsChordPresetMenu(1, 1, tags, sizeof(tags)) >= 9);
  uint32_t expected = 0;
  CHECK(dsCustomChordPattern(tags[8], expected));
  CHECK_EQ(mode.chordEditor->draftMask, expected);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  byte tag = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, expected);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_cancels_or_opens_full_editor_without_leaking_lookup) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  CHECK(mode.engine->chordLookupContext == &reader);
  linn::release(1, 7);
  CHECK_EQ(mode.engine->chord.steps[0][0], 1);
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  uint32_t draft = mode.chordEditor->draftMask;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  CHECK(!mode.chordEditor->quick);
  CHECK_EQ(mode.chordEditor->draftMask, draft);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  CHECK(mode.engine->chordLookupContext == &reader);
  linn::release(1, 7);
  CHECK(mode.chordEditor != NULL);
  linn::press(17, 0, 2000, 2000, 600);
  linn::release(17, 0);
  CHECK(mode.chordEditor == NULL);
  byte tag = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_propagates_captured_draft_and_keeps_later_source_edit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  uint32_t propagated = mode.chordEditor->draftMask;
  store.pins = 1;
  DsBlankFinishTask fence = {};
  mode.storageFence = &fence;
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->quickCount, 1);
  CHECK(!mode.chordEditor->quickPropagating);
  mode.storageFence = NULL;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor->quickPropagating);
  uint32_t mask = 0;
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 4, 1, 0, mask), DS_CUSTOM_CORRUPT);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 16, mask), DS_CUSTOM_CORRUPT);
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step) {
    CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, p, 1, step, mask), DS_CUSTOM_PRESENT);
    CHECK_EQ(mask, propagated);
  }
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_DEFAULT);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  uint32_t later = mode.chordEditor->draftMask;
  CHECK(later != propagated);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, later);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 3, 1, 15, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, propagated);
  linn::release(1, 7);
  for (int i = 0; i < 3000 && mode.chordEditor && mode.chordEditor->task.edit.status != DS_EVENT_EDIT_WAITING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) { store.pins = 0; dsSurfaceTestFinish(mode, transfer); return; }
  CHECK_EQ(mode.chordEditor->task.edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_DEFAULT);
  store.pins = 0;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK(!mode.chordEditor->quickPropagating);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, propagated);
  CHECK(dsModeStoragePending(mode));
  store.protectedBank = store.latestBank;
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step) {
    CHECK_EQ(dsChordSnapshotGet(reader, 1, p, 1, step, tag, mask), DS_CUSTOM_PRESENT);
    CHECK_EQ(mask, p == 0 && step == 0 ? later : propagated);
  }
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 2, 0, tag, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsChordSnapshotGet(reader, 2, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_propagates_default_and_closes_after_commit) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  byte tags[33];
  CHECK(dsChordPresetMenu(1, 1, tags, sizeof(tags)) >= 2);
  uint32_t custom = 0;
  CHECK(dsCustomChordPattern(tags[1], custom));
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step) {
    uint32_t index;
    CHECK(dsChordStoreIndex(1, p, 1, step, index));
    CHECK(dsChordStoreEncode(tags[1], custom, source.data() + index * 4, 4));
  }
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->draftMask, 145u);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK(mode.chordEditor->quickPropagating);
  uint32_t mask = 0;
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 3, 1, 15, mask), DS_CUSTOM_DEFAULT);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_PRESENT);
  linn::release(1, 7);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step)
    CHECK_EQ(dsChordSnapshotGet(reader, 1, p, 1, step, tag, mask), DS_CUSTOM_DEFAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_propagation_conflict_and_corruption_do_not_publish) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  ++store.latestGeneration;
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_ERROR);
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_CONFLICT);
  CHECK_EQ(mode.chordEditor->task.status, DS_LIVE_CHORD_IDLE);
  mode.chordEditor->quickDeltas[0] = 1;
  mode.chordEditor->quickCount = 1;
  CHECK_EQ(dsChordQuickDelta(mode, 1), DS_PANEL_BUSY);
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_BUSY);
  CHECK_EQ(mode.chordEditor->quickCount, 1);
  --store.latestGeneration;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  linn::release(1, 7);
  CHECK(mode.engine->chordLookupContext == &reader);
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  uint32_t draft = mode.chordEditor->draftMask;
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_APPLIED);
  uint32_t mask = 0;
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 3, 1, 15, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, draft);
  for (int i = 0; i < 3000 && mode.chordEditor->task.edit.status != DS_EVENT_EDIT_VERIFYING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->task.edit.status, DS_EVENT_EDIT_VERIFYING);
  uint32_t address = store.device.base + store.bank * store.bankSize + 24 + 123;
  CHECK(address < fake.data.size());
  if (address < fake.data.size()) fake.data[address] ^= 1;
  for (int i = 0; i < 3000 && mode.chordEditor->status == DS_CHORD_EDITOR_SAVING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_FAILED);
  CHECK(!mode.chordEditor->quickPropagating);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 3, 1, 15, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, draft);
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  linn::release(1, 7);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_DEFAULT);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_queues_propagations_and_deltas_in_touch_order) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  linn::press(17, 1, 2000, 2000, 600);
  linn::release(17, 1);
  CHECK_EQ(mode.chordEditor->quickCount, 5);
  linn::release(1, 7);
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_SAVING);
  CHECK(mode.chordEditor->quickPropagating);
  CHECK_EQ(mode.chordEditor->quickCount, 2);
  byte tags[33];
  CHECK(dsChordPresetMenu(1, 1, tags, sizeof(tags)) >= 3);
  uint32_t first = 0, second = 0, mask = 0;
  CHECK(dsCustomChordPattern(tags[1], first));
  CHECK(dsCustomChordPattern(tags[2], second));
  CHECK_EQ(mode.chordEditor->propagationMask, first);
  CHECK_EQ(mode.chordEditor->draftMask, second);
  for (int i = 0; i < 3000 && mode.chordEditor->status == DS_CHORD_EDITOR_SAVING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK_EQ(mode.chordEditor->quickCount, 2);
  CHECK(dsModeStoragePending(mode));
  store.protectedBank = store.latestBank;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_SAVING);
  CHECK_EQ(mode.chordEditor->quickCount, 0);
  CHECK_EQ(mode.chordEditor->propagationMask, second);
  CHECK_EQ(mode.chordEditor->draftMask, first);
  for (int i = 0; i < 3000 && mode.chordEditor->status == DS_CHORD_EDITOR_SAVING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK(dsModeStoragePending(mode));
  store.protectedBank = store.latestBank;
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, first);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 3, 1, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, second);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_propagation_captures_the_current_scale) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  uint32_t index = 0;
  CHECK(dsChordStoreIndex(2, 0, 1, 0, index));
  CHECK(dsChordStoreEncode(2, 145, source.data() + index * DS_CHORD_STORE_RECORD_SIZE, DS_CHORD_STORE_RECORD_SIZE));
  CHECK(dsChordStoreIndex(3, 3, 1, 15, index));
  CHECK(dsChordStoreEncode(4, 133, source.data() + index * DS_CHORD_STORE_RECORD_SIZE, DS_CHORD_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->scale, 1);
  uint32_t originalDraft = mode.chordEditor->draftMask;
  uint32_t originalSavedMask = mode.chordEditor->savedMask;
  byte originalSavedTag = mode.chordEditor->savedTag;
  DsBlankFinishTask fence = {};
  mode.storageFence = &fence;
  mode.engine->harmony.scale = 2;
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_APPLIED);
  CHECK_EQ(mode.chordEditor->quickScales[0], 2);
  mode.engine->harmony.scale = 3;
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_APPLIED);
  mode.engine->harmony.scale = 4;
  mode.storageFence = NULL;
  fake.blocked = true;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->quickCount, 2);
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  fake.blocked = false;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor->quickPropagating);
  CHECK_EQ(mode.chordEditor->propagationScale, 2);
  CHECK_EQ(mode.chordEditor->propagationMask, 145u);
  CHECK_EQ(mode.chordEditor->quickScales[0], 3);
  uint32_t mask = 0;
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 2, 3, 1, 15, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 145u);
  for (int i = 0; i < 3000 && mode.chordEditor->status == DS_CHORD_EDITOR_SAVING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK_EQ(mode.chordEditor->draftMask, originalDraft);
  CHECK_EQ(mode.chordEditor->savedMask, originalSavedMask);
  CHECK_EQ(mode.chordEditor->savedTag, originalSavedTag);
  store.protectedBank = store.latestBank;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor->quickPropagating);
  CHECK_EQ(mode.chordEditor->propagationScale, 3);
  CHECK_EQ(mode.chordEditor->propagationTag, 0);
  CHECK_EQ(mode.engine->chordLookup(mode.engine->chordLookupContext, 3, 3, 1, 15, mask), DS_CUSTOM_DEFAULT);
  for (int i = 0; i < 3000 && mode.chordEditor->status == DS_CHORD_EDITOR_SAVING; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
  store.protectedBank = store.latestBank;
  mode.engine->harmony.scale = 1;
  linn::release(1, 7);
  for (int i = 0; i < 3000 && mode.chordEditor; ++i) {
    now += 1000;
    CHECK(dsModeServiceLiveShift(mode, now));
  }
  CHECK(mode.chordEditor == NULL);
  byte tag = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 2, 3, 1, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 145u);
  CHECK_EQ(dsChordSnapshotGet(reader, 3, 3, 1, 15, tag, mask), DS_CUSTOM_DEFAULT);
  store.protectedBank = store.latestBank;
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(dsChordStoreIndex(4, 0, 1, 0, index));
  uint32_t corruptAddress = store.device.base + store.latestBank * store.bankSize + 24 + index * DS_CHORD_STORE_RECORD_SIZE;
  CHECK(corruptAddress < fake.data.size());
  if (corruptAddress >= fake.data.size()) return;
  byte original = fake.data[corruptAddress];
  fake.data[corruptAddress] = 255;
  byte originalBank = store.latestBank;
  uint32_t originalGeneration = store.latestGeneration;
  mode.engine->harmony.scale = 4;
  CHECK_EQ(dsChordQuickPropagate(mode), DS_PANEL_APPLIED);
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_FAILED);
  CHECK_EQ(store.latestBank, originalBank);
  CHECK_EQ(store.latestGeneration, originalGeneration);
  fake.data[corruptAddress] = original;
  mode.engine->harmony.scale = 1;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  linn::release(1, 7);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_preloads_stopped_harmony_and_restores_on_cancel) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.steps[0][0] = 1;
  mode.engine->chord.position = 0;
  CHECK(dsSetChord(mode.engine->harmony, 1, 1, false, 0));
  linn::press(1, 7, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor && mode.chordEditor->quick);
  if (!mode.chordEditor) return;
  CHECK(!dsSurfaceCanStart(mode, false));
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor->quickPreloadApplied);
  CHECK(!mode.chordEditor->quickPreloadPending);
  uint32_t draft = mode.chordEditor->draftMask;
  byte at = 0;
  for (byte i = 0; i < 24; ++i) if (draft & (1ul << i)) {
    CHECK(at < mode.engine->harmony.rawCount);
    if (at < mode.engine->harmony.rawCount) CHECK_EQ(mode.engine->harmony.raw[at], mode.engine->harmony.triad[0] + i);
    ++at;
  }
  CHECK_EQ(mode.engine->harmony.rawCount, at);
  CHECK_EQ(mode.engine->chord.position, 0);
  CHECK_EQ(mode.engine->chord.lastPattern, 0);
  CHECK_EQ(mode.engine->chord.lastStep, 0);
  CHECK(mode.engine->chord.hasCurrentChord);
  fake.blocked = true;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_BUSY);
  CHECK(mode.chordEditor != NULL);
  CHECK_EQ(mode.engine->harmony.rawCount, at);
  fake.blocked = false;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor == NULL);
  CHECK(mode.engine->chordLookup == dsChordSnapshotLookup);
  CHECK(mode.engine->chordLookupContext == &reader);
  CHECK_EQ(mode.engine->harmony.rawCount, 3);
  for (byte i = 0; i < 3; ++i) CHECK_EQ(mode.engine->harmony.raw[i], dsTriadInterval(1, 1, i));
  CHECK_EQ(mode.engine->chord.position, 0);
  linn::release(1, 7);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_quick_chord_preload_uses_first_step_and_waits_without_advancing) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  uint32_t index;
  CHECK(dsChordStoreIndex(1, 2, 5, 0, index));
  CHECK(dsChordStoreEncode(1, 0x800081u, source.data() + index * 4, 4));
  CHECK(dsChordStoreIndex(1, 2, 7, 0, index));
  CHECK(dsChordStoreEncode(1, 0x100011u, source.data() + index * 4, 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& store = boot.stores[1];
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  store.protectedBank = store.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, store, 0));
  mode.storageBoot = &boot;
  mode.engine->chordLookup = dsChordSnapshotLookup;
  mode.engine->chordLookupContext = &reader;
  mode.engine->chord.activePattern = 2;
  mode.engine->chord.position = 0;
  mode.engine->chord.steps[2][0] = 5;
  mode.engine->chord.steps[2][1] = 1;
  CHECK(dsSetChord(mode.engine->harmony, 1, 2, false, 0));
  linn::press(1, 6, 2000, 2000, 600);
  linn::press(25, 1, 2000, 2000, 600);
  linn::release(25, 1);
  CHECK(mode.chordEditor != NULL);
  if (!mode.chordEditor) return;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(mode.engine->harmony.degree, 5);
  CHECK_EQ(mode.engine->harmony.rawCount, 3);
  CHECK_EQ(mode.engine->harmony.raw[2], dsTriadInterval(1, 5, 0) + 23);
  CHECK_EQ(mode.engine->chord.lastPattern, 2);
  CHECK_EQ(mode.engine->chord.lastStep, 0);
  CHECK_EQ(mode.engine->chord.position, 0);
  fake.blocked = true;
  CHECK_EQ(dsChordQuickDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor->quickPreloadPending);
  CHECK(!dsSurfaceCanStart(mode, false));
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(mode.chordEditor->quickPreloadPending);
  CHECK_EQ(mode.engine->harmony.degree, 5);
  CHECK_EQ(mode.engine->chord.position, 0);
  fake.blocked = false;
  mode.engine->chord.steps[2][0] = 0;
  CHECK(dsSetChord(mode.engine->harmony, 1, 7, false, 0));
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(!mode.chordEditor->quickPreloadPending);
  CHECK_EQ(mode.engine->harmony.degree, 7);
  CHECK_EQ(mode.engine->harmony.rawCount, 3);
  CHECK_EQ(mode.engine->harmony.raw[2], dsTriadInterval(1, 7, 0) + 20);
  CHECK_EQ(mode.engine->chord.position, 0);
  DsNoteMapContext before = mode.engine->harmony;
  CHECK_EQ(dsChordQuickDelta(mode, -1), DS_PANEL_APPLIED);
  CHECK(mode.chordEditor->quickPreloadPending);
  mode.engine->chord.steps[2][0] = 5;
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK(!mode.chordEditor->quickPreloadPending);
  CHECK(memcmp(&before, &mode.engine->harmony, sizeof(before)) == 0);
  CHECK_EQ(dsChordQuickDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK(!mode.chordEditor->quickPreloadPending);
  CHECK(memcmp(&before, &mode.engine->harmony, sizeof(before)) == 0);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  mode.engine->chord.steps[2][0] = 0;
  CHECK_EQ(dsChordEditorKey(mode, DS_PANEL_K1), DS_PANEL_APPLIED);
  linn::release(1, 6);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_silent_voices_start_without_virtual_resources) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); CHECK(dsSurfaceBind(mode));
  CHECK(!mode.engine->virtualCv); CHECK(!mode.engine->virtualNotes);
  const uint16_t targets[] = {DS_TARGET_CHORD_VOICE, DS_TARGET_SEQ_MUTE_1 + 1,
    DS_TARGET_SEQ_MUTE_1 + 1 + DS_TARGET_SEQ_STRIDE, DS_TARGET_SEQ_MUTE_1 + 1 + 2 * DS_TARGET_SEQ_STRIDE,
    DS_TARGET_MIDI_VOICE, DS_TARGET_CV_VOICE};
  for (byte i = 0; i < 6; ++i)
    CHECK_EQ(dsEngineParamSet(mode.engine, targets[i], false, 1), DS_PARAM_READY);
  uint32_t start = mode.engine->runtime.clock.lastMicros;
  CHECK(dsSurfaceCanStart(mode, true)); CHECK(dsSurfaceRequestStart(start));
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 30 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i)
    dsSurfaceRuntimeService(start + (i + 1u) * 1000u);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_clock_one_shot_stops_clock_and_bank) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, clockBlocked = false, bankBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !clockBlocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 5); CHECK(owner.endClock.active);
        CHECK(sink.high); clockBlocked = true;
      }
      if (owner.endStage == 6 && owner.endBank.active && result == DS_TIMELINE_WAIT) bankBlocked = true;
      linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(injected && clockBlocked && bankBlocked);
  CHECK(mode.engine->arrangementEnded); CHECK(owner.start.restartAsStart); CHECK_EQ(queue.count, 0u);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!sink.high);
  CHECK_EQ(virtualNotes.activeCount, 0); CHECK(!virtualNotes.panic); CHECK_EQ(bank.players[4].activeNotes, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  size_t stopAt = output.size(), noteOffAt = output.size(), clockLowAt = output.size(), bankLowAt = output.size();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) stopAt = i;
    if (i + 2 < output.size() && output[i] == 0x8f && output[i + 1] == 127 && output[i + 2] == 0) noteOffAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLowAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLowAt = i;
  }
  CHECK(stopAt < noteOffAt); CHECK(noteOffAt < clockLowAt); CHECK(clockLowAt < bankLowAt); CHECK(bankLowAt < output.size());
  CHECK(!owner.run.active); CHECK(!owner.timeline.fenced);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_clock_abort_during_clock_low_quiets_bank) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endClock.active) { dsSurfaceOrderedOwnerFault(owner); faulted = true; break; }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endClock.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
  }
  CHECK(clockLow); CHECK(bankLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_clock_abort_during_bank_clear_quiets_bank) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endBank.active) { dsSurfaceOrderedOwnerFault(owner); faulted = true; break; }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endBank.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
  }
  CHECK(clockLow); CHECK(bankLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_clock_abort_uses_pinned_bank_routes) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endClock.active) {
        bank.ccRoutes[0].control = 75;
        CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_FAULT);
        faulted = true; break;
      }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endClock.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false, wrongLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 75 && output[i + 2] == 0) wrongLow = true;
  }
  CHECK(clockLow); CHECK(bankLow); CHECK(!wrongLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_surface_ordered_owner_clock_abort_pins_routes_before_midi_stop) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 1 && !injected) {
        linn::drainMidi(); while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        bank.ccRoutes[0].control = 75;
        CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_FAULT);
        injected = faulted = true; break;
      }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.abortRoutesReady); CHECK(!owner.endClock.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false, wrongLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 75 && output[i + 2] == 0) wrongLow = true;
  }
  CHECK(clockLow); CHECK(bankLow); CHECK(!wrongLow);
  CHECK_EQ(virtualNotes.activeCount, 0); CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  int stops = 0; for (size_t i = 0; i < output.size(); ++i) if (output[i] == 0xfc) ++stops;
  CHECK_EQ(stops, 1); CHECK(!mode.midiTransportActive); CHECK(!mode.midiStopPending);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsModeRequestExit(mode)); CHECK(!dsSurfaceActive());
  bool exited = false;
  for (int i = 0; i < 30 && !exited; ++i) { exited = dsModeServiceExit(mode, 2048); linn::drainMidi(); }
  CHECK(exited); CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

struct DsScratchEndRouteSwap { DsVirtualCvBank* bank; bool called; };
static DsCustomChordStatus dsScratchEndRouteSwap(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsScratchEndRouteSwap& state = *(DsScratchEndRouteSwap*)raw;
  state.called = true; state.bank->ccRoutes[0].control = 75; return DS_CUSTOM_BUSY;
}

TEST(ds_surface_ordered_owner_clock_faults_if_reset_changes_bank_route) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  DsScratchEndRouteSwap swap = {&bank, false};
  mode.engine->chordLookup = dsScratchEndRouteSwap; mode.engine->chordLookupContext = &swap;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (swap.called) {
        CHECK_EQ(result, DS_TIMELINE_FAULT);
        if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
        injected = faulted = true; break;
      }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(swap.called); CHECK(owner.fault); CHECK(owner.abortRoutesReady);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false, wrongLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 75 && output[i + 2] == 0) wrongLow = true;
  }
  CHECK(clockLow); CHECK(bankLow); CHECK(!wrongLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}



struct DsScratchEndSnapshotSwap { DsVirtualCvBank* bank; DsSurfaceOrderedOwner* owner; bool called; };
static DsCustomChordStatus dsScratchEndSnapshotLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsScratchEndSnapshotSwap& state = *(DsScratchEndSnapshotSwap*)raw;
  state.called = true; state.bank->ccRoutes[0].control = 75; state.owner->abortRoutes[0].control = 75;
  return DS_CUSTOM_DEFAULT;
}

TEST(ds_surface_ordered_owner_clock_faults_if_reset_changes_route_snapshot) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  DsScratchEndSnapshotSwap swap = {&bank, &owner, false};
  mode.engine->chordLookup = dsScratchEndSnapshotLookup; mode.engine->chordLookupContext = &swap;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (swap.called) {
        CHECK_EQ(result, DS_TIMELINE_FAULT);
        if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
        injected = faulted = true; break;
      }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(swap.called); CHECK(owner.fault); CHECK(owner.abortRoutesReady);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false, wrongLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 75 && output[i + 2] == 0) wrongLow = true;
  }
  CHECK(clockLow); CHECK(bankLow); CHECK(!wrongLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_owner_clock_rejects_reassigned_bank_before_clock_abort) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(*mode.engine, virtualCv));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 100));
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  uint32_t clockOrigin = owner.clock.clock->lastMicros;
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, clockOrigin));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(!dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, false));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, clockOrigin, 500000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (byte i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); linn::drainMidi();
  host::advanceMicros(50000); CHECK(dsTouchCaptureSealScanner()); uint32_t horizon = owner.capture.scannerWatermark;
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_MORE); CHECK(owner.run.active);
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, false), DS_TIMELINE_FAULT);
  DsEngine foreign = {}; virtualCv.owner = &foreign;
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDINoteOn, 1, 1, 0);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 10 && owner.abortStage != 3 && result == DS_TIMELINE_MORE; ++i)
    result = dsSurfaceOrderedOwnerAbort(owner, true);
  CHECK_EQ(owner.abortStage, 3); CHECK_EQ(result, DS_TIMELINE_MORE);
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_FAULT);
  CHECK(sink.high); CHECK_EQ(virtualCv.buses[3].voltage, 655360);
  virtualCv.owner = mode.engine;
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_WAIT);
  CHECK(owner.active); CHECK(sink.high); CHECK(sink.pending); CHECK(async.runtime.timelineDependent == &bus);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSurfaceOrderedOwnerAbort(owner, true), DS_TIMELINE_MORE);
  CHECK(!sink.high); CHECK(!sink.pending); CHECK(!bus.active); CHECK(!async.runtime.timelineDependent);
  result = DS_TIMELINE_MORE;
  for (byte i = 0; i < 20 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    linn::drainMidi(); result = dsSurfaceOrderedOwnerAbort(owner, true);
  }
  CHECK_EQ(result, DS_TIMELINE_READY);
  CHECK(!owner.active); CHECK(!async.runtime.timelineOwned); CHECK(dsClockCcClose(sink));
  CHECK(!deadline.active); CHECK(deadline.fault); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer); linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}


TEST(ds_surface_direct_shuffle_uses_selected_track_and_preserves_transport) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 1; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  session.scope = DS_GEN_FULL;
  CHECK(dsSurfaceBind(mode));
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SONG), DS_PANEL_APPLIED);
  const char* gestures[] = {"HOLD CHORD + K3", "HOLD SEQUENCE + K3", "HOLD CHORD + SEQUENCE + K3"};
  for (byte action = 0; action < 3; ++action) {
    byte index = 0; uint16_t target = 0;
    while (index < dsPanelTargetCount(DS_PAGE_SONG) &&
           (!dsPanelTargetAt(DS_PAGE_SONG, index, target) || target != DS_TARGET_CHORD_GENERATE + action)) ++index;
    CHECK(index < dsPanelTargetCount(DS_PAGE_SONG));
    mode.panel->selection[DS_PAGE_SONG] = index;
    DsPanelReadout actionReadout;
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, actionReadout));
    CHECK(actionReadout.supported); CHECK(std::strcmp(actionReadout.value, gestures[action]) == 0);
    generator.bound = false;
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, actionReadout));
    CHECK(!actionReadout.supported); CHECK(std::strcmp(actionReadout.value, "UNAVAILABLE") == 0);
    generator.bound = true;
  }
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(readout.supported); CHECK(std::strcmp(readout.value, "+/- SHUFFLE") == 0);
  CHECK(dsPanelPaintControls(*mode.panel, *mode.grid, *mode.engine, 200));
  CHECK_EQ(getLedColor(17, 1, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(18, 1, LED_LAYER_MAIN), COLOR_OFF);
  for (byte i = 0; i < 3; ++i) {
    CHECK(dsSurfaceShuffleTarget(DS_TARGET_SEQ_SHUFFLE_1 + i * DS_TARGET_SEQ_STRIDE));
    CHECK(dsSurfaceShuffleTarget(DS_TARGET_SEQ_SHUFFLE_LOOP_1 + i * DS_TARGET_SEQ_STRIDE));
  }
  CHECK(!dsSurfaceShuffleTarget(DS_TARGET_SEQ_SHUFFLE_1 + 2));
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2;
  track.rows[0][2] = 4; track.rows[0][3] = 8;
  mode.engine->randomOwner = &random;
  DsTouchEvent touch = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK(mode.directGeneratorPending && mode.directGeneratorQueued);
  CHECK_EQ(track.rows[0][0], 1);
  touch.kind = DS_TOUCH_UP; dsSurfaceReleaseSnapshot(touch, NULL);
  mode.engine->randomOwner = NULL;
  for (int i = 0; i < 200 && mode.directGeneratorPending; ++i) {
    host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
  }
  CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(track.rows[0][0], 2); CHECK_EQ(track.rows[0][1], 4);
  CHECK_EQ(track.rows[0][2], 1); CHECK_EQ(track.rows[0][3], 8);
  CHECK_EQ(mode.engine->tracks[0].sequence.rows[0][0], 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.directGeneratorReset);
  CHECK_EQ(dsSurfaceRequestGenerator(mode, DS_TARGET_SEQ_SHUFFLE_1), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ3), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ3] = 23;
  DsSeqTrack& pattern = mode.engine->tracks[2].sequence;
  pattern.lengths[0] = 3;
  for (byte i = 0; i < 16; ++i) pattern.rows[0][i] = 1u << (i % 12);
  touch = {micros(), millis(), 0, 17, 1, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK(mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  touch.kind = DS_TOUCH_UP; dsSurfaceReleaseSnapshot(touch, NULL);
  for (int i = 0; i < 200 && mode.directGeneratorPending; ++i) {
    host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
  }
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(pattern.rows[0][0], 2); CHECK_EQ(pattern.rows[0][3], 16);
  CHECK_EQ(pattern.rows[0][15], 1);
  CHECK_EQ(track.rows[0][0], 2);
  generator.bound = false;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!readout.supported); CHECK(std::strcmp(readout.value, "UNAVAILABLE") == 0);
  CHECK(dsPanelPaintControls(*mode.panel, *mode.grid, *mode.engine, 200));
  CHECK_EQ(getLedColor(17, 1, LED_LAYER_MAIN), COLOR_OFF);
  touch = {micros(), millis(), 0, 17, 1, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_UNSUPPORTED); CHECK(!mode.directGeneratorPending);
  touch.kind = DS_TOUCH_UP; dsSurfaceReleaseSnapshot(touch, NULL);
  generator.bound = true;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_direct_shuffle_during_playback_keeps_the_clock_running) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 1; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  session.scope = DS_GEN_FULL;
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  async.runtime.timelineOwned = true;
  DsPanelResult guarded = dsSurfaceRequestAction(mode, DS_TARGET_SEQ_SHUFFLE_LOOP_1);
  CHECK_EQ(guarded, DS_PANEL_BUSY);
  if (guarded == DS_PANEL_APPLIED) {
    dsEngineEventCancel(&adapter);
    mode.directGeneratorPending = mode.directGeneratorQueued = false;
  }
  guarded = dsSurfaceRequestGenerator(mode, DS_TARGET_GENERATE);
  CHECK_EQ(guarded, DS_PANEL_BUSY);
  if (guarded == DS_PANEL_APPLIED) {
    dsEngineEventCancel(&adapter);
    mode.directGeneratorPending = mode.directGeneratorQueued = false;
  }
  CHECK(!mode.directGeneratorPending);
  async.runtime.timelineOwned = false;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_PLAYING; ++i) {
    host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  uint64_t before = mode.engine->runtime.lattice.transport;
  DsTouchEvent touch = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  dsSurfaceDownSnapshot(touch);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  touch.kind = DS_TOUCH_UP; dsSurfaceReleaseSnapshot(touch, NULL);
  bool resetSeen = false;
  for (int i = 0; i < 1000 && mode.directGeneratorPending; ++i) {
    host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
    resetSeen = resetSeen || mode.directGeneratorReset;
  }
  CHECK(!resetSeen);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(track.rows[0][0], 2); CHECK_EQ(track.rows[0][1], 4); CHECK_EQ(track.rows[0][2], 1);
  for (int i = 0; i < 100 && mode.engine->runtime.lattice.transport <= before; ++i) {
    host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
  }
  CHECK(mode.engine->runtime.lattice.transport > before);
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 1000 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    linn::drainMidi(); host::advanceMicros(1000); dsSurfaceRuntimeService(micros());
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_fault_preserves_pending_generator_and_silences_notes) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  Global.midiIO = 0;
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 48, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();
  mode.directGeneratorPending = true;
  mode.directGeneratorTarget = DS_TARGET_GENERATE;
  mode.engine->runtime.fault = true;
  dsRuntimeBeginPanic(mode.engine->runtime);
  dsSurfacePlayback = DS_SURFACE_FAULT;
  for (int i = 0; i < 10; ++i) dsSurfaceRuntimeService(dsSurfaceLastService + 1000);
  CHECK(mode.directGeneratorPending);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  DsModeOwner owner = {};
  owner.mode = &mode;
  owner.transfer = &transfer;
  owner.installed = true;
  owner.status = DS_OWNER_ACTIVE;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 64, true, true), DS_OWNER_FAULTED);
  linn::drainMidi();
  bool noteOff = false;
  for (byte b : host::serialOutput()) if ((b & 0xf0) == 0x80) noteOff = true;
  CHECK(noteOff);
  mode.directGeneratorPending = false;
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_fault_preserves_deferred_panel_edits) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  CHECK(dsSurfaceBind(mode));
  DsPanelDeferredSession session;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, values));
  CHECK(dsModeAttachDeferredPanel(mode, session));
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, *mode.panel, 1), DS_PANEL_APPLIED);
  CHECK_EQ(session.pending.count, 1);
  mode.engine->runtime.fault = true;
  dsRuntimeBeginPanic(mode.engine->runtime);
  dsSurfacePlayback = DS_SURFACE_FAULT;
  dsSurfaceRuntimeService(dsSurfaceLastService + 1000);
  CHECK_EQ(session.state, DS_DEFER_SESSION_EDITING);
  CHECK_EQ(session.pending.count, 1);
  CHECK_EQ(mode.engine->harmony.tonic, 0);
  CHECK(dsPanelDeferredSessionCancel(session));
  CHECK(dsModeDetachDeferredPanel(mode, session));
  dsSurfaceTestFinish(mode, transfer);
}
