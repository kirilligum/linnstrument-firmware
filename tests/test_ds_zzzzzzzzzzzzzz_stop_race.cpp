/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_surface_ordered_owner_automatic_end_with_queued_stop) {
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
  bool injected = false, blocked = false, endingPulse = false, resetWait = false, queuedStop = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) { resetWait = true; lookupBusy = false; }
      if (owner.timeline.pending && mode.engine->arrangementEnded && mode.engine->runtime.notes.panic &&
          async.runtime.continuation.active) {
        endingPulse = true;
        if (!queuedStop) { CHECK(dsSurfaceRequestStop()); queuedStop = true; }
      }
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
  CHECK(queuedStop); CHECK(!owner.queue.stopPending);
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


TEST(ds_touch_queue_reserved_stop_cancel_preserves_ordered_touches) {
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 2, 100));
  DsTouchEvent touch = {}; touch.kind = DS_TOUCH_DOWN; touch.column = 3; touch.micros = 101;
  CHECK(dsTouchQueuePush(queue, touch)); CHECK(dsTouchQueueRequestStop(queue, 102, 0));
  touch.column = 4; touch.micros = 103; CHECK(dsTouchQueuePush(queue, touch));
  CHECK(dsTouchQueueCancelStop(queue)); CHECK(queue.stopPending); CHECK_EQ(queue.stopAhead, 1);
  DsTouchEvent out = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 3); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.kind, DS_TOUCH_STOP);
  CHECK(dsTouchQueueCancelStop(queue)); CHECK(!queue.stopPending); CHECK(!dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 4); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueueClose(queue));
}

TEST(ds_surface_freeze_rejects_active_ordered_owner) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 1, touches, 2, 1, 1));
  CHECK(!dsModeFreezeForSave(mode)); CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) dsSurfaceMode = &mode;
  CHECK(!dsModeFreezeForCheckpoint(mode)); CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) dsSurfaceMode = &mode;
  CHECK(dsSurfaceOrderedOwnerClose(owner));
  CHECK(dsModeFreezeForCheckpoint(mode)); CHECK(dsSurfaceBind(mode)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_checkpoint_rejects_overlapping_slot_storage) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  union Scratch { DsOrderedCheckpoint task; DsTouchEvent touches[8]; } scratch = {};
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[1] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 1, scratch.touches, 8, 1, 1));
  DsModeOwner modeOwner = {}; modeOwner.installed = true; modeOwner.status = DS_OWNER_ACTIVE; modeOwner.mode = &mode;
  CHECK(!dsOrderedCheckpointBegin(scratch.task, modeOwner, ordered));
  CHECK_EQ(modeOwner.status, DS_OWNER_ACTIVE); CHECK(ordered.active); CHECK(dsSurfaceActive());
  CHECK(dsSurfaceOrderedOwnerClose(ordered)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_checkpoint_waits_for_delivered_output) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 1, touches, 2, 1, 1));
  DsModeOwner modeOwner = {}; modeOwner.installed = true; modeOwner.status = DS_OWNER_ACTIVE; modeOwner.mode = &mode;
  DsOrderedCheckpoint task = {}; CHECK(dsOrderedCheckpointBegin(task, modeOwner, ordered));
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, false, true), DS_ORDERED_CHECKPOINT_WAIT);
  CHECK(ordered.active); CHECK(!task.detached); CHECK_EQ(modeOwner.status, DS_OWNER_STOPPING);
  if (!ordered.active) {
    modeOwner.status = DS_OWNER_ACTIVE; modeOwner.checkpoint = false;
    dsOrderedCheckpointService(task, micros(), 64, true, true);
    if (ordered.active) dsSurfaceOrderedOwnerClose(ordered);
    dsSurfaceTestFinish(mode, transfer); return;
  }
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_WAIT);
  CHECK(!ordered.active); CHECK(task.detached);
  modeOwner.status = DS_OWNER_ACTIVE; modeOwner.checkpoint = false;
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_DONE);
  CHECK(ordered.active); CHECK(dsSurfaceOrderedOwnerClose(ordered)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_virtual_clock_detached_rebase_requires_quiet_empty_owner) {
  for (byte trial = 0; trial < 2; ++trial) {
    uint32_t start = trial ? 0xfffffff0u : 100u, later = start + 32u;
    byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
    CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
    DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, start));
    DsVirtualCvBus output = {}; DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
    CHECK(dsVirtualDeadlineInit(deadline, queue, 0, dsVirtualClockBusLow, &bus));
    CHECK(dsVirtualClockBusInit(bus, output, deadline));
    CHECK(!dsVirtualClockBusRebaseDetached(bus, later, false));
    output.voltage = 655360; CHECK(!dsVirtualClockBusRebaseDetached(bus, later, true)); output.voltage = 0;
    output.pulseActive = true; CHECK(!dsVirtualClockBusRebaseDetached(bus, later, true)); output.pulseActive = false;
    DsAsyncEngine attached = {}; bus.engineOwner = &attached;
    CHECK(!dsVirtualClockBusRebaseDetached(bus, later, true)); bus.engineOwner = NULL;
    queue.count = 1; CHECK(!dsVirtualClockBusRebaseDetached(bus, later, true)); queue.count = 0;
    deadline.reserved = true; CHECK(!dsVirtualClockBusRebaseDetached(bus, later, true)); deadline.reserved = false;
    CHECK_EQ(queue.now, start); CHECK_EQ(bus.last, start);
    CHECK(dsVirtualClockBusRebaseDetached(bus, later, true)); CHECK_EQ(queue.now, later); CHECK_EQ(bus.last, later);
    CHECK(!dsVirtualClockBusRebaseDetached(bus, later - 1, true)); CHECK_EQ(queue.now, later); CHECK_EQ(bus.last, later);
    CHECK(dsVirtualClockBusClose(bus)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  }
}

TEST(ds_ordered_checkpoint_failed_reattach_faults_mode) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsAsyncEngineTest events = {}; DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 1, touches, 2, 1, 1));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(ordered, pulse, adapter, true));
  DsModeOwner modeOwner = {}; modeOwner.installed = true; modeOwner.status = DS_OWNER_ACTIVE; modeOwner.mode = &mode;
  DsOrderedCheckpoint task = {}; CHECK(dsOrderedCheckpointBegin(task, modeOwner, ordered));
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_WAIT);
  CHECK(!ordered.active); CHECK(task.detached);
  modeOwner.status = DS_OWNER_ACTIVE; modeOwner.checkpoint = false; adapter.engine = NULL;
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_FAILED);
  CHECK(ordered.fault); CHECK_EQ(mode.phase, DS_MODE_FAULT); CHECK(!dsSurfaceActive());
  adapter.engine = mode.engine;
  if (ordered.active) {
    if (!ordered.fault) dsSurfaceOrderedOwnerFault(ordered);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(ordered, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_ordered_checkpoint_failed_base_reattach_faults_mode) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 1, touches, 2, 1, 1));
  DsModeOwner modeOwner = {}; modeOwner.installed = true; modeOwner.status = DS_OWNER_ACTIVE; modeOwner.mode = &mode;
  DsOrderedCheckpoint task = {}; CHECK(dsOrderedCheckpointBegin(task, modeOwner, ordered));
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_WAIT);
  CHECK(!ordered.active); CHECK(task.detached);
  modeOwner.status = DS_OWNER_ACTIVE; modeOwner.checkpoint = false; task.clockSlots = NULL;
  CHECK_EQ(dsOrderedCheckpointService(task, micros(), 64, true, true), DS_ORDERED_CHECKPOINT_FAILED);
  CHECK(!ordered.active); CHECK_EQ(mode.phase, DS_MODE_FAULT); CHECK(!dsSurfaceActive()); CHECK(virtualNotes.panic);
  if (mode.phase != DS_MODE_FAULT) { mode.phase = DS_MODE_FAULT; dsRuntimeBeginPanic(mode.engine->runtime); }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_start_accepts_completed_pre_action_markers) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    DsSprocket& part = mode.engine->runtime.lattice.parts[i];
    part.phase = part.division; boolean pre = false, action = false;
    CHECK(dsSprocketBegin(part, 0, pre)); CHECK(pre); CHECK(dsSprocketEnd(part, action));
    CHECK(!part.pulsePending); CHECK(part.prePending);
  }
  mode.engine->runtime.lattice.parts[1].pulsePending = true;
  CHECK(!dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  mode.engine->runtime.lattice.parts[1].pulsePending = false;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(mode.midiTransportActive); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 1536, 0), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi(); host::clearSerialOutput();
  CHECK(dsSurfaceRequestStop()); CHECK(dsSurfaceRequestStop()); CHECK(dsSurfaceRequestStop());
  owner.capture.servicing = true; CHECK(!dsSurfaceRequestStop()); owner.capture.servicing = false;
  owner.timeline.servicing = true; CHECK(!dsSurfaceRequestStop()); owner.timeline.servicing = false;
  owner.replay.mode = NULL; CHECK(!dsSurfaceRequestStop()); owner.replay.mode = &mode;
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!owner.run.active);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  const std::vector<uint8_t>& output = host::serialOutput(); size_t stopAt = output.size(), noteOffAt = output.size(); unsigned stopCount = 0;
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) { if (stopAt == output.size()) stopAt = i; ++stopCount; }
    if (i + 2 < output.size() && output[i] == 0x80 && output[i + 1] == 60 && output[i + 2] == 0) noteOffAt = i;
  }
  CHECK(stopAt < noteOffAt); CHECK(noteOffAt < output.size()); CHECK_EQ(stopCount, 1u); CHECK_EQ(owner.queue.count, 0);
  if (!owner.fault && dsSurfacePlayback == DS_SURFACE_STOPPED) CHECK(dsSurfaceOrderedOwnerClose(owner));
  else {
    if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  CHECK(!owner.active); dsSurfaceTestFinish(mode, transfer);
}


