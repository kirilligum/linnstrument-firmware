/* Dreamsequence producer ordering experiment, GPL-3.0. */
TEST(ds_ordered_midi_note_waits_behind_earlier_touch) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  host::advanceMicros(100);
  DsTouchEvent earlier = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, earlier));
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100, 61, 110, 0x80, 60, 0});
  CHECK_EQ(owner.queue.count, 3);
  CHECK_EQ(mode.engine->midiPendingCount, 0);
  host::advanceMicros(100); CHECK(dsTouchCaptureSealScanner());
  for (int i = 0; i < 100 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult work = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (work == DS_TIMELINE_FAULT || work == DS_TIMELINE_INVALID) break;
  }
  CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0); CHECK_EQ(mode.engine->midiPendingCount, 0);
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0x90, 60, 88, 0x90, 61, 88};
  CHECK(host::serialOutput() == expected);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_overflow_faults_without_direct_note) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[1] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 1, 2, 4));
  host::advanceMicros(100);
  DsTouchEvent earlier = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, earlier));
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100});
  CHECK(dsTouchCaptureFaulted()); CHECK(mode.engine->runtime.fault);
  CHECK_EQ(mode.engine->midiPendingCount, 0); CHECK_EQ(owner.queue.count, 1);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_after_fenced_horizon_can_arrive_reentrantly) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  host::advanceMicros(100);
  DsTouchEvent earlier = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, earlier));
  owner.timeline.fenced = true; owner.timeline.horizon = earlier.micros;
  owner.timeline.servicing = true; owner.replay.servicing = true;
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100});
  CHECK(!dsTouchCaptureFaulted()); CHECK(!mode.engine->runtime.fault);
  CHECK_EQ(owner.queue.count, 2); CHECK_EQ(mode.engine->midiPendingCount, 0);
  owner.timeline.servicing = false; owner.replay.servicing = false; owner.timeline.fenced = false;
  host::advanceMicros(100); CHECK(dsTouchCaptureSealScanner());
  for (int i = 0; i < 100 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult work = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (work == DS_TIMELINE_FAULT || work == DS_TIMELINE_INVALID) break;
  }
  CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0); CHECK_EQ(mode.engine->midiPendingCount, 0);
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0x90, 60, 88};
  CHECK(host::serialOutput() == expected);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_at_fenced_horizon_faults) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  host::advanceMicros(100);
  DsTouchEvent earlier = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, earlier));
  owner.timeline.fenced = true; owner.timeline.horizon = earlier.micros;
  owner.timeline.servicing = true; owner.replay.servicing = true;
  CHECK(!dsTouchCaptureMidiNote(60, 100, earlier.micros));
  CHECK(dsTouchCaptureFaulted()); CHECK(mode.engine->runtime.fault);
  CHECK_EQ(owner.queue.count, 1); CHECK_EQ(mode.engine->midiPendingCount, 0);
  owner.timeline.servicing = false; owner.replay.servicing = false; owner.timeline.fenced = false;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_retries_output_backpressure) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100});
  CHECK_EQ(owner.queue.count, 1); CHECK_EQ(mode.engine->midiPendingCount, 0);
  host::advanceMicros(100); CHECK(dsTouchCaptureSealScanner());
  for (int i = 0; i < 100 && !owner.replay.midiPending && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  CHECK(!owner.fault); CHECK(owner.replay.midiPending); CHECK_EQ(owner.queue.count, 1);
  CHECK_EQ(mode.engine->midiPendingCount, 1); CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi(); host::clearSerialOutput();
  for (int i = 0; i < 100 && owner.queue.count && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0); CHECK(!owner.replay.midiPending);
  CHECK_EQ(mode.engine->midiPendingCount, 0); linn::drainMidi();
  const std::vector<uint8_t> expected = {0x90, 60, 88}; CHECK(host::serialOutput() == expected);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_abort_discards_blocked_output) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100});
  CHECK_EQ(owner.queue.count, 1); CHECK_EQ(mode.engine->midiPendingCount, 0);
  host::advanceMicros(100); CHECK(dsTouchCaptureSealScanner());
  for (int i = 0; i < 100 && !owner.replay.midiPending && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  CHECK(!owner.fault); CHECK(owner.replay.midiPending); CHECK_EQ(owner.queue.count, 1);
  CHECK_EQ(mode.engine->midiPendingCount, 1); CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK_EQ(mode.engine->midiPendingCount, 0); CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  linn::drainMidi();
  for (byte value : host::serialOutput()) CHECK(value != 0x90);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_owner_rejects_existing_pending_note) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  CHECK(dsEngineMidiInput(*mode.engine, 60, 100)); CHECK_EQ(mode.engine->midiPendingCount, 1);
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  bool attached = dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4);
  CHECK(!attached); CHECK(!owner.active); CHECK_EQ(mode.engine->midiPendingCount, 1); CHECK(!dsTouchCaptureBound());
  if (attached) CHECK(dsSurfaceOrderedOwnerClose(owner));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_midi_note_expires_while_transport_stopped) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  mode.engine->midiHarmonizer.duration = 1;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  host::advanceMicros(100); linn::midiIn({0x90, 60, 100});
  for (int tick = 0; tick < 200 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    const std::vector<uint8_t>& bytes = host::serialOutput();
    if (bytes.size() >= 6) break;
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  const std::vector<uint8_t> expected = {0x90, 60, 88, 0x80, 60, 0};
  CHECK(host::serialOutput() == expected); CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); dsSurfaceTestFinish(mode, transfer);
}

struct DsOrderedMidiReentryProbe { DsSurfaceOrderedOwner* owner; bool called; bool inside; };
static bool dsOrderedMidiReentryCallback(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsOrderedMidiReentryProbe& probe = *(DsOrderedMidiReentryProbe*)raw;
  if (!probe.called && part == DS_LATTICE_CHORD && !pre) {
    probe.called = true; probe.inside = probe.owner->timeline.servicing && probe.owner->timeline.fenced;
    host::advanceMicros(1000); linn::midiIn({0x90, 60, 100});
  }
  return true;
}
TEST(ds_ordered_midi_note_during_real_timeline_callback) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->midiHarmonizer.enabled = true; mode.engine->midiHarmonizer.map = 9;
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[2] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 2, touches, 4, 2, 4));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault);
  DsOrderedMidiReentryProbe probe = {&owner, false, false};
  mode.engine->otherCallback = dsOrderedMidiReentryCallback; mode.engine->otherContext = &probe;
  host::clearSerialOutput();
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    if (probe.called && !owner.queue.count && !owner.replay.midiPending) break;
  }
  CHECK(probe.called); CHECK(probe.inside); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  const std::vector<uint8_t> expected = {0x90, 60, 88}; CHECK(host::serialOutput() == expected);
  mode.engine->otherCallback = NULL; mode.engine->otherContext = NULL;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); dsSurfaceTestFinish(mode, transfer);
}
