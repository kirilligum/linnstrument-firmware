/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_surface_ordered_owner_explicit_stop_accepts_stop_request) {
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

TEST(ds_surface_ordered_owner_explicit_stop_stop_when_touch_queue_full) {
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
  DsTouchEvent event = {}; event.column = 2; event.row = 0; event.kind = DS_TOUCH_DOWN;
  event.micros = micros(); event.millis = millis(); CHECK(dsTouchQueuePush(owner.queue, event));
  event.column = 3; event.micros = micros(); event.millis = millis(); CHECK(dsTouchQueuePush(owner.queue, event));
  CHECK_EQ(owner.queue.count, 2); CHECK(dsSurfaceRequestStop()); CHECK(!owner.queue.fault);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_touch_queue_reserved_stop_reserved_slot_keeps_touch_order_across_wrap) {
  for (byte trial = 0; trial < 2; ++trial) {
    uint32_t start = trial ? 0xfffffffdu : 100u;
    DsTouchEvent slots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 2, start));
    DsTouchEvent event = {}; event.column = 2; event.kind = DS_TOUCH_DOWN;
    event.micros = start + 1; CHECK(dsTouchQueuePush(queue, event));
    event.column = 3; event.micros = start + 2; CHECK(dsTouchQueuePush(queue, event));
    CHECK(dsTouchQueueRequestStop(queue, start + 3, 1)); CHECK(dsTouchQueueRequestStop(queue, start + 4, 2));
    CHECK(!queue.fault); CHECK_EQ(queue.count, 2);
    DsTouchEvent out = {}; uint64_t token = 0;
    CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 2); CHECK(dsTouchQueueCommit(queue, token));
    event.column = 4; event.micros = start + 4; CHECK(dsTouchQueuePush(queue, event));
    CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 3); CHECK(dsTouchQueueCommit(queue, token));
    CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.kind, DS_TOUCH_STOP); CHECK_EQ(out.micros, start + 3);
    CHECK(dsTouchQueueCommit(queue, token));
    CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 4); CHECK(dsTouchQueueCommit(queue, token));
    CHECK_EQ(queue.count, 0); CHECK(!queue.stopPending); CHECK(dsTouchQueueClose(queue));
  }
}

TEST(ds_surface_ordered_owner_explicit_stop_stops_after_full_scanner_queue) {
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
  linn::press(3, 3, 2000, 2000, 600); linn::release(3, 3);
  CHECK_EQ(owner.queue.count, 2);
  CHECK(mode.midiTransportActive); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 100, 1, 1536, 0), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi(); host::clearSerialOutput();
  CHECK(dsSurfaceRequestStop()); CHECK(dsSurfaceRequestStop()); CHECK(dsSurfaceRequestStop());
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


TEST(ds_touch_queue_reserved_stop_peek_stays_stable_when_equal_time_touch_arrives) {
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 2, 100));
  CHECK(dsTouchQueueRequestStop(queue, 101, 0));
  DsTouchEvent out = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.kind, DS_TOUCH_STOP);
  DsTouchEvent touch = {}; touch.kind = DS_TOUCH_DOWN; touch.column = 3; touch.micros = 101;
  CHECK(dsTouchQueuePush(queue, touch)); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.kind, DS_TOUCH_DOWN); CHECK_EQ(out.column, 3);
  CHECK(dsTouchQueueCommit(queue, token)); CHECK(dsTouchQueueClose(queue));
}

TEST(ds_touch_queue_reserved_stop_preserves_equal_time_insertion_order) {
  DsTouchEvent slots[2] = {}; DsTouchQueue queue = {}; CHECK(dsTouchQueueInit(queue, slots, 2, 100));
  DsTouchEvent touch = {}; touch.kind = DS_TOUCH_DOWN; touch.column = 2; touch.micros = 101;
  CHECK(dsTouchQueuePush(queue, touch)); CHECK(dsTouchQueueRequestStop(queue, 101, 0));
  touch.column = 3; CHECK(dsTouchQueuePush(queue, touch));
  DsTouchEvent out = {}; uint64_t token = 0;
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 2); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.kind, DS_TOUCH_STOP); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueuePeek(queue, out, token)); CHECK_EQ(out.column, 3); CHECK(dsTouchQueueCommit(queue, token));
  CHECK(dsTouchQueueClose(queue));
}

TEST(ds_surface_ordered_owner_explicit_stop_accepts_stop_from_pause) {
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
  linn::press(20, 0, 2000, 2000, 600); linn::release(20, 0);
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PAUSED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED); CHECK(!owner.run.active);
  CHECK(dsSurfaceRequestStop());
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

TEST(ds_surface_ordered_owner_explicit_stop_accepts_stop_during_pause_transition) {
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
  linn::press(20, 0, 2000, 2000, 600); linn::release(20, 0);
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
      if (dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED) break;
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED);
  CHECK(dsSurfaceRequestStop());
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

TEST(ds_surface_ordered_owner_explicit_stop_accepts_stop_during_pending_start) {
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
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED); CHECK(owner.quarter.scheduled);
  host::clearSerialOutput(); CHECK(dsSurfaceRequestStop());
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
  CHECK(!owner.quarter.scheduled); CHECK(owner.start.completed);
  const std::vector<uint8_t>& output = host::serialOutput();
  for (size_t i = 0; i < output.size(); ++i) CHECK(output[i] != 0xfa && output[i] != 0xfb);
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

TEST(ds_surface_ordered_owner_explicit_stop_stops_start_after_pause_requested) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_START_REQUESTED); CHECK(owner.quarter.scheduled);
  linn::press(20, 0, 2000, 2000, 600);
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
      if (dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED) break;
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSE_REQUESTED); CHECK(owner.quarter.scheduled);
  host::clearSerialOutput(); CHECK(dsSurfaceRequestStop());
  uint32_t untilResume = owner.quarter.deadline - owner.queue.stopMicros;
  CHECK(untilResume && untilResume <= 0x7fffffffu);
  linn::release(20, 0);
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
  CHECK(!owner.quarter.scheduled); CHECK(owner.start.completed);
  const std::vector<uint8_t>& output = host::serialOutput();
  for (size_t i = 0; i < output.size(); ++i) CHECK(output[i] != 0xfa && output[i] != 0xfb);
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

TEST(ds_surface_ordered_owner_explicit_stop_stop_retries_blocked_midi) {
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
  bool injected = false, blocked = false;
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (!injected && owner.endStage == 1) {
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !blocked) { CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 1); blocked = true; }
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!owner.run.active); CHECK(injected && blocked);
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


TEST(ds_surface_ordered_owner_explicit_stop_stop_clears_virtual_clock_and_notes) {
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
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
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
  if (!midiQueueIsEmpty()) linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  CHECK(dsSurfaceRequestStop());
  bool injected = false, clockBlocked = false, bankBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; if (!midiQueueIsEmpty()) linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !clockBlocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 5); CHECK(owner.endClock.active);
        CHECK(sink.high); clockBlocked = true;
      }
      if (owner.endStage == 6 && owner.endBank.active && result == DS_TIMELINE_WAIT) bankBlocked = true;
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(injected && clockBlocked && bankBlocked);
  CHECK(owner.start.restartAsStart); CHECK_EQ(queue.count, 0u);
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

TEST(ds_surface_ordered_owner_explicit_stop_stop_clears_virtual_pulse_and_notes) {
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
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
    if (!midiQueueIsEmpty()) if (!midiQueueIsEmpty()) linn::drainMidi();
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
  if (!midiQueueIsEmpty()) linn::drainMidi();
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  CHECK(dsSurfaceRequestStop());
  bool injected = false, blocked = false, endingPulse = false, clearWait = false;
  bool clearInjected = false, clearBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; if (!midiQueueIsEmpty()) linn::drainMidi();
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
        if (!midiQueueIsEmpty()) linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !blocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 1); CHECK(mode.midiTransportActive);
        blocked = true;
      }
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true);
    if (!midiQueueIsEmpty()) if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(injected && blocked); CHECK(clearWait); CHECK(clearInjected && clearBlocked);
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
      result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_shuffle_holds_touch_until_commit) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) {
      pendingSeen = true;
      CHECK(owner.timeline.pending); CHECK_EQ(owner.queue.count, 2);
      CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(track.rows[0][0], 2); CHECK_EQ(track.rows[0][1], 4); CHECK_EQ(track.rows[0][2], 1);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_shuffle_abort_cancels_uncommitted_action) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(owner.timeline.pending); CHECK_EQ(track.rows[0][0], 1);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!mode.directGeneratorPending); CHECK(!adapter.shufflePending); CHECK(mode.engine->randomOwner == NULL);
  CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_shuffle_keeps_later_stop_ordered) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(owner.timeline.pending); CHECK_EQ(owner.queue.count, 2);
  host::advanceMicros(10); CHECK(dsSurfaceRequestStop()); CHECK(owner.queue.stopPending);
  for (int i = 0; i < 1000 && mode.directGeneratorPending && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, horizon, true);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    if (mode.directGeneratorPending) CHECK_EQ(track.rows[0][0], 1);
  }
  CHECK(!mode.directGeneratorPending); CHECK_EQ(track.rows[0][0], 2);
  CHECK_EQ(track.rows[0][1], 4); CHECK_EQ(track.rows[0][2], 1);
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t next = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, next, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

static byte dsOrderedShuffleFaultDraw(void* raw, byte maximum) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  dsSurfaceOrderedOwnerFault(owner);
  return maximum;
}

TEST(ds_surface_ordered_shuffle_fault_during_draw_cancels_action) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  mode.engine->randomDraw = dsOrderedShuffleFaultDraw;
  mode.engine->randomContext = &owner;
  for (int i = 0; i < 1000 && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, horizon, true);
  CHECK(owner.fault); CHECK_EQ(track.rows[0][0], 1);
  CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!mode.directGeneratorPending); CHECK(!adapter.shufflePending); CHECK(mode.engine->randomOwner == NULL);
  CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_shuffle_changed_target_faults_safely) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(owner.timeline.pending);
  mode.directGeneratorTarget += DS_TARGET_SEQ_STRIDE;
  CHECK(dsSurfaceShuffleTarget(mode.directGeneratorTarget));
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_FAULT);
  CHECK(owner.fault); CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!mode.directGeneratorPending); CHECK(!adapter.shufflePending); CHECK(mode.engine->randomOwner == NULL);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_shuffle_foreign_owner_is_not_cancelled) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(owner.timeline.pending);
  mode.engine->randomOwner = &random;
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_FAULT);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsSurfaceOrderedOwnerAbort(owner, true);
  CHECK(result != DS_TIMELINE_READY); CHECK(owner.active); CHECK(mode.engine->randomOwner == &random);
  CHECK(adapter.shufflePending); CHECK(mode.directGeneratorPending);
  CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  mode.engine->randomOwner = &adapter;
  result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(mode.engine->randomOwner == NULL);
  dsSurfaceTestFinish(mode, transfer);
}

static byte dsOrderedShuffleInvalidDraw(void*, byte) { return 0; }

TEST(ds_surface_ordered_shuffle_invalid_draw_reports_error) {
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
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[1].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent down = {micros(), millis(), 0, 25, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 25, 1, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  mode.engine->randomDraw = dsOrderedShuffleInvalidDraw;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0); CHECK(!mode.directGeneratorPending);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_ERROR); CHECK(mode.engine->randomOwner == NULL);
  CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_sequence_generator_gesture_commits) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) {
      pendingSeen = true;
      CHECK(owner.timeline.pending); CHECK_EQ(owner.queue.count, 2);
      CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(session.scope, DS_GEN_SEQUENCE); CHECK_EQ(session.status, DS_GEN_DONE);
  CHECK(track.rows[0][0] != 1 || track.rows[0][1] != 2 || track.rows[0][2] != 4);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_surface_ordered_sequence_generator_abort_cancels) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && owner.queue.count && !owner.fault; ++i) {
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, horizon, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(owner.timeline.pending); CHECK_EQ(track.rows[0][0], 1);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!mode.directGeneratorPending); CHECK(!generator.pending); CHECK(mode.engine->randomOwner == NULL);
  CHECK_EQ(session.status, DS_GEN_CANCELLED);
  CHECK_EQ(track.rows[0][0], 1); CHECK_EQ(track.rows[0][1], 2); CHECK_EQ(track.rows[0][2], 4);
  dsSurfaceTestFinish(mode, transfer);
}



TEST(ds_surface_ordered_background_chord_gesture_completes) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) { pendingSeen = true; CHECK(mode.engine->randomOwner == NULL); }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(owner.background.session.scope, DS_GEN_CHORD_LITE);
  CHECK_EQ(owner.background.session.status, DS_GEN_DONE);
  CHECK(memcmp(mode.engine->chord.steps[0], owner.background.session.staged.chordRows, 16) == 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}



TEST(ds_surface_ordered_background_chord_keeps_clock_moving) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 3; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false; bool noteIssued = false;
  uint32_t startingClock = owner.clock.clock->lastMicros;
  for (int i = 0; i < 512 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) {
      pendingSeen = true;
      if (!noteIssued) {
        CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 88, 1, 1, 0), DS_MIDI_ACCEPTED);
        noteIssued = true;
      }
    }
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(pendingSeen); CHECK(noteIssued); CHECK(!owner.fault); CHECK(mode.directGeneratorPending);
  CHECK_EQ(mode.engine->runtime.notes.activeCount, 0);
  CHECK((uint32_t)(owner.clock.clock->lastMicros - startingClock) > 100000);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}




TEST(ds_surface_ordered_background_chord_stop_cancels_generation) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 3; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
  }
  CHECK(pendingSeen); CHECK(owner.background.active);
  host::advanceMicros(10); CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t next = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, next, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.directGeneratorPending); CHECK(!owner.background.active);
  CHECK_EQ(owner.background.status, DS_BG_CANCELLED);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}





TEST(ds_surface_ordered_background_chord_preserves_concurrent_edit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false; bool changed = false;
  for (int i = 0; i < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending && !changed) {
      pendingSeen = true; changed = true; mode.engine->chord.steps[0][0] = 7;
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_ERROR);
  CHECK_EQ(owner.background.status, DS_BG_CONFLICT);
  CHECK_EQ(mode.engine->chord.steps[0][0], 7);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}




static byte dsBgOwnerReenter(void* raw, byte) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  return 1;
}
TEST(ds_surface_ordered_background_chord_reentrant_callback_faults) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 3; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  mode.engine->randomDraw = dsBgOwnerReenter; mode.engine->randomContext = &owner;
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int i = 0; i < 1000 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  }
  CHECK(owner.fault);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}





TEST(ds_surface_ordered_background_chord_serial_mode_faults_before_work) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 3; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 1000 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) { pendingSeen = true; break; }
  }
  CHECK(pendingSeen); CHECK(owner.background.active);
  byte stage = owner.background.session.stage;
  Device.serialMode = true;
  CHECK_EQ(dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true), DS_TIMELINE_FAULT);
  CHECK(owner.fault); CHECK_EQ(owner.background.session.stage, stage);
  Device.serialMode = false;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}





static byte dsBgOwnerSerial(void*, byte) {
  Device.serialMode = true;
  return 1;
}
TEST(ds_surface_ordered_background_chord_serial_from_callback_faults) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 3; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  mode.engine->randomDraw = dsBgOwnerSerial; mode.engine->randomContext = &owner;
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int i = 0; i < 1000 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (Device.serialMode) { CHECK_EQ(result, DS_TIMELINE_FAULT); CHECK(owner.fault); break; }
  }
  CHECK(owner.fault); CHECK(Device.serialMode);
  Device.serialMode = false;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}






static byte dsBgDrawMaximum(void*, byte maximum) { return maximum; }
static DsCustomChordStatus dsBgSerialLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  if (owner.background.servicing && owner.background.status == DS_BG_READY) Device.serialMode = true;
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_background_chord_serial_from_lookup_does_not_commit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chordLookup = dsBgSerialLookup; mode.engine->chordLookupContext = &owner;
  mode.engine->chord.hasCurrentChord = true;
  byte originalScale = mode.engine->harmony.scale;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int i = 0; i < 1000 && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  }
  CHECK(owner.fault); CHECK(Device.serialMode);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  Device.serialMode = false;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}







TEST(ds_surface_ordered_background_full_generator_resets_patterns) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  DsIntegration borrowedIntegration = {};
  borrowedIntegration.status = DS_INTEGRATION_READY;
  borrowedIntegration.boot.status = DS_STORAGE_BOOT_READY;
  borrowedIntegration.owner.installed = true;
  borrowedIntegration.owner.status = DS_OWNER_ACTIVE;
  borrowedIntegration.owner.mode = &mode;
  borrowedIntegration.owner.boot = &borrowedIntegration.boot;
    borrowedIntegration.owner.scratch = &borrowedIntegration.scratch;
  borrowedIntegration.owner.imageWorkspace = &borrowedIntegration.images;
  borrowedIntegration.owner.image = &borrowedIntegration.images.image;
  borrowedIntegration.images.image.valid = true;
  CHECK(dsIntegrationRunnerBinding == NULL);
  dsIntegrationRunnerBinding = &borrowedIntegration;
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) {
      pendingSeen = true; CHECK(mode.engine->randomOwner == NULL);
      mode.engine->tracks[1].sequence.cursor.position = 5;
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(owner.background.session.scope, DS_GEN_FULL);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.queuedPattern, 255);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.position, 0);
  CHECK_EQ(owner.background.session.status, DS_GEN_DONE);
  CHECK(memcmp(mode.engine->chord.steps[0], owner.background.session.staged.chordRows, 16) == 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!borrowedIntegration.owner.generationScratchActive);
  CHECK(!borrowedIntegration.images.image.valid);
  CHECK(!borrowedIntegration.images.image.inUse);
  dsIntegrationRunnerBinding = NULL;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}





TEST(ds_surface_ordered_background_full_generator_restarts_midi_clock) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  linn::drainMidi(); host::clearSerialOutput();
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
      if (mode.directGeneratorPending) { pendingSeen = true; CHECK(mode.engine->randomOwner == NULL); }
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(owner.background.session.scope, DS_GEN_FULL);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.queuedPattern, 255);
  CHECK_EQ(owner.background.session.status, DS_GEN_DONE);
  CHECK(memcmp(mode.engine->chord.steps[0], owner.background.session.staged.chordRows, 16) == 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  for (int i = 0; i < 2000 && async.midiTransportPending != DS_MIDI_TRANSPORT_NONE && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (!midiQueueIsEmpty()) handlePendingMidi(micros());
  }
  linn::drainMidi();
  std::vector<uint8_t> midi = host::serialOutput();
  size_t stop = midi.size(), start = midi.size();
  for (size_t i = 0; i < midi.size(); ++i) {
    if (midi[i] == 0xfc && stop == midi.size()) stop = i;
    if (midi[i] == 0xfa && stop < i && start == midi.size()) start = i;
  }
  CHECK(stop < start); CHECK(start < midi.size()); CHECK(!owner.fault);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}






struct DsAtomicBusyLookup { DsSurfaceOrderedOwner* owner; bool busy; unsigned calls; };
static DsCustomChordStatus dsAtomicBusyLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicBusyLookup& lookup = *(DsAtomicBusyLookup*)raw;
  if (lookup.owner->background.servicing && lookup.owner->background.status == DS_BG_READY) {
    ++lookup.calls; if (lookup.busy && (lookup.calls % 2 == 0)) return DS_CUSTOM_BUSY;
  }
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_atomic_full_waits_without_publication) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  linn::drainMidi(); host::clearSerialOutput();
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  DsAtomicBusyLookup busy = {&owner, true, 0};
  mode.engine->chord.hasCurrentChord = true;
  mode.engine->chordLookup = dsAtomicBusyLookup; mode.engine->chordLookupContext = &busy;
  byte beforeScale = mode.engine->harmony.scale;
  byte beforeRows[16]; memcpy(beforeRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool waiting = false;
  for (int tick = 0; tick < 5000 && !owner.fault && !waiting; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
      if (busy.calls) { waiting = true; break; }
    }
  }
  CHECK(waiting); CHECK(!owner.fault); CHECK(mode.directGeneratorPending);
  CHECK(mode.midiTransportActive); CHECK(!mode.directGeneratorMidiStopped);
  CHECK_EQ(mode.engine->harmony.scale, beforeScale);
  CHECK(memcmp(beforeRows, mode.engine->chord.steps[0], 16) == 0);
  for (int tick = 0; tick < 40 && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(busy.calls > 1); CHECK(mode.directGeneratorPending); CHECK(mode.midiTransportActive);
  CHECK_EQ(mode.engine->harmony.scale, beforeScale);
  CHECK(memcmp(beforeRows, mode.engine->chord.steps[0], 16) == 0);
  linn::drainMidi();
  std::vector<uint8_t> before = host::serialOutput(); size_t stops = 0;
  for (size_t i = 0; i < before.size(); ++i) if (before[i] == 0xfc) ++stops;
  CHECK_EQ(stops, 0u);
  busy.busy = false;
  for (int tick = 0; tick < 5000 && mode.directGeneratorPending && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(!owner.fault); CHECK(!mode.directGeneratorPending);
  CHECK(!mode.directGeneratorMidiStopped); CHECK(mode.midiTransportActive);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  linn::drainMidi();
  std::vector<uint8_t> after = host::serialOutput(); size_t afterStops = 0;
  for (size_t i = 0; i < after.size(); ++i) if (after[i] == 0xfc) ++afterStops;
  CHECK_EQ(afterStops, 1u);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}






TEST(ds_surface_ordered_atomic_full_stop_while_waiting) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  linn::drainMidi(); host::clearSerialOutput();
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  DsAtomicBusyLookup busy = {&owner, true, 0};
  mode.engine->chord.hasCurrentChord = true;
  mode.engine->chordLookup = dsAtomicBusyLookup; mode.engine->chordLookupContext = &busy;
  byte beforeScale = mode.engine->harmony.scale;
  byte beforeRows[16]; memcpy(beforeRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool waiting = false;
  for (int tick = 0; tick < 5000 && !owner.fault && !waiting; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
      if (busy.calls) { waiting = true; break; }
    }
  }
  CHECK(waiting); CHECK(!owner.fault); CHECK(mode.directGeneratorPending);
  CHECK(mode.midiTransportActive); CHECK(!mode.directGeneratorMidiStopped);
  CHECK_EQ(mode.engine->harmony.scale, beforeScale);
  CHECK(memcmp(beforeRows, mode.engine->chord.steps[0], 16) == 0);
  for (int tick = 0; tick < 40 && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(busy.calls > 1); CHECK(mode.directGeneratorPending); CHECK(mode.midiTransportActive);
  CHECK_EQ(mode.engine->harmony.scale, beforeScale);
  CHECK(memcmp(beforeRows, mode.engine->chord.steps[0], 16) == 0);
  linn::drainMidi();
  std::vector<uint8_t> before = host::serialOutput(); size_t stops = 0;
  for (size_t i = 0; i < before.size(); ++i) if (before[i] == 0xfc) ++stops;
  CHECK_EQ(stops, 0u);
  host::advanceMicros(10); CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 5000 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.directGeneratorPending); CHECK(!owner.background.active);
  CHECK(!mode.directGeneratorMidiStopped); CHECK(!mode.midiTransportActive);
  CHECK_EQ(async.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}







struct DsAtomicMidiBlock { DsSurfaceOrderedOwner* owner; bool filled; };
static DsCustomChordStatus dsAtomicFillMidiQueue(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicMidiBlock& block = *(DsAtomicMidiBlock*)raw;
  if (!block.filled && block.owner->background.servicing && block.owner->background.status == DS_BG_READY) {
    for (int i = 0; i < 2048 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
    block.filled = true;
  }
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_atomic_full_waits_for_midi_stop_room) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  linn::drainMidi(); host::clearSerialOutput();
  DsAtomicMidiBlock block = {&owner, false};
  mode.engine->chord.hasCurrentChord = true;
  mode.engine->chordLookup = dsAtomicFillMidiQueue; mode.engine->chordLookupContext = &block;
  byte beforeScale = mode.engine->harmony.scale;
  byte beforeRows[16]; memcpy(beforeRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int tick = 0; tick < 5000 && !owner.fault && !block.filled; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (block.filled) break;
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(block.filled); CHECK(!owner.fault); CHECK(!midiQueueHasRoom(4));
  CHECK(mode.directGeneratorPending); CHECK(mode.midiTransportActive); CHECK(!mode.directGeneratorMidiStopped);
  CHECK_EQ(owner.background.status, DS_BG_READY);
  CHECK_EQ(mode.engine->harmony.scale, beforeScale);
  CHECK(memcmp(beforeRows, mode.engine->chord.steps[0], 16) == 0);
  for (int i = 0; i < 20000 && !midiQueueIsEmpty(); ++i) {
    host::advanceMicros(100); handlePendingMidi(micros());
  }
  CHECK(midiQueueIsEmpty());
  for (int tick = 0; tick < 5000 && mode.directGeneratorPending && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(!owner.fault); CHECK(!mode.directGeneratorPending); CHECK(mode.midiTransportActive);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) handlePendingMidi(micros());
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}







struct DsAtomicOtherTrackEdit { DsSurfaceOrderedOwner* owner; bool changed; };
static DsCustomChordStatus dsAtomicEditOtherTrack(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicOtherTrackEdit& edit = *(DsAtomicOtherTrackEdit*)raw;
  if (!edit.changed && edit.owner->background.servicing && edit.owner->background.status == DS_BG_READY) {
    edit.owner->mode->engine->tracks[2].sequence.rows[0][0] ^= 1;
    edit.changed = true;
  }
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_atomic_full_rejects_current_chord_lookup_edit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chord.hasCurrentChord = true;
  DsAtomicOtherTrackEdit edit = {&owner, false};
  mode.engine->chordLookup = dsAtomicEditOtherTrack; mode.engine->chordLookupContext = &edit;
  byte originalScale = mode.engine->harmony.scale;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int tick = 0; tick < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(edit.changed); CHECK_EQ(mode.engine->tracks[2].sequence.rows[0][0], 1);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  CHECK(owner.fault || (!mode.directGeneratorPending && mode.rotationFeedback == DS_PANEL_ERROR));
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}






struct DsAtomicSecondLookupEdit { DsSurfaceOrderedOwner* owner; bool changed; unsigned calls; byte editKind; bool borrowed, releaseAccepted; };
static DsCustomChordStatus dsAtomicEditSecondLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicSecondLookupEdit& edit = *(DsAtomicSecondLookupEdit*)raw;
  if (edit.owner->background.servicing && edit.owner->background.status == DS_BG_READY && ++edit.calls == 2) {
    if (dsIntegrationRunnerBinding && dsIntegrationRunnerBinding->owner.generationScratchActive) edit.borrowed = true;
    if (edit.editKind == 4) {
      DsModeOwner& modeOwner = dsIntegrationRunnerBinding->owner;
      edit.releaseAccepted = dsModeOwnerReleaseGenerationScratch(modeOwner, modeOwner.imageWorkspace->generation.bytes);
      modeOwner.scratch->generationHarmony.prepared.raw[0] ^= 1;
    }
    else if (edit.editKind == 1) edit.owner->mode->engine->harmony.raw[0] ^= 1;
    else if (edit.editKind == 2) edit.owner->mode->engine->arranger.raw[7] ^= 1;
    else if (edit.editKind == 3) edit.owner->replay.backgroundSong->sequence.algorithm ^= 1;
    else edit.owner->mode->engine->tracks[2].sequence.rows[0][0] ^= 1;
    edit.changed = true;
  }
  return DS_CUSTOM_DEFAULT;
}
static void dsAtomicResetLookupEditTest(byte editKind, bool borrow = false) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chord.hasCurrentChord = true;
  DsIntegration borrowedIntegration = {};
  if (borrow) {
    borrowedIntegration.status = DS_INTEGRATION_READY;
    borrowedIntegration.boot.status = DS_STORAGE_BOOT_READY;
    borrowedIntegration.owner.installed = true;
    borrowedIntegration.owner.status = DS_OWNER_ACTIVE;
    borrowedIntegration.owner.mode = &mode;
    borrowedIntegration.owner.boot = &borrowedIntegration.boot;
    borrowedIntegration.owner.scratch = &borrowedIntegration.scratch;
    borrowedIntegration.owner.imageWorkspace = &borrowedIntegration.images;
    borrowedIntegration.owner.image = &borrowedIntegration.images.image;
    CHECK(dsIntegrationRunnerBinding == NULL);
    dsIntegrationRunnerBinding = &borrowedIntegration;
  }
  DsAtomicSecondLookupEdit edit = {&owner, false, 0, editKind, false, false};
  mode.engine->chordLookup = dsAtomicEditSecondLookup; mode.engine->chordLookupContext = &edit;
  byte originalScale = mode.engine->harmony.scale;
  int16_t originalHarmony = mode.engine->harmony.raw[0];
  byte originalArranger = mode.engine->arranger.raw[7];
  byte originalAlgorithm = song.sequence.algorithm;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int tick = 0; tick < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(edit.changed);
  if (borrow) {
    CHECK(edit.borrowed);
    CHECK(!edit.releaseAccepted);
    CHECK(!borrowedIntegration.owner.generationScratchActive);
    CHECK(!borrowedIntegration.images.image.inUse);
    dsIntegrationRunnerBinding = NULL;
  }
  if (editKind == 1) CHECK_EQ(mode.engine->harmony.raw[0], originalHarmony ^ 1);
  else if (editKind == 2) CHECK_EQ(mode.engine->arranger.raw[7], originalArranger ^ 1);
  else if (editKind == 3) CHECK_EQ(song.sequence.algorithm, originalAlgorithm ^ 1);
  else if (editKind == 4) CHECK_EQ(mode.engine->tracks[2].sequence.rows[0][0], 0);
  else CHECK_EQ(mode.engine->tracks[2].sequence.rows[0][0], 1);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  CHECK(owner.fault || (!mode.directGeneratorPending && mode.rotationFeedback == DS_PANEL_ERROR));
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_surface_ordered_atomic_full_rejects_borrowed_harmony_change) {
  dsAtomicResetLookupEditTest(4, true);
}

TEST(ds_surface_ordered_atomic_full_uses_borrowed_image_scratch) {
  dsAtomicResetLookupEditTest(0, true);
}

TEST(ds_surface_ordered_atomic_full_rejects_reset_lookup_edit) {
  dsAtomicResetLookupEditTest(0);
}

TEST(ds_surface_ordered_atomic_full_rejects_reset_lookup_harmony_edit) {
  dsAtomicResetLookupEditTest(1);
}

TEST(ds_surface_ordered_atomic_full_rejects_reset_lookup_arranger_edit) {
  dsAtomicResetLookupEditTest(2);
}

TEST(ds_surface_ordered_atomic_full_rejects_reset_lookup_song_edit) {
  dsAtomicResetLookupEditTest(3);
}







static DsCustomChordStatus dsAtomicCustomChord(void*, byte, byte, byte, byte, uint32_t& intervals) {
  intervals = (1u << 0) | (1u << 7) | (1u << 12);
  return DS_CUSTOM_PRESENT;
}
TEST(ds_surface_ordered_atomic_full_uses_custom_first_chord) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  mode.engine->chordLookup = dsAtomicCustomChord; mode.engine->chordLookupContext = NULL;
  mode.engine->chord.hasCurrentChord = true;
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  bool pendingSeen = false;
  for (int i = 0; i < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
    if (mode.directGeneratorPending) {
      pendingSeen = true; CHECK(mode.engine->randomOwner == NULL);
      mode.engine->tracks[1].sequence.cursor.position = 5;
    }
    if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) break;
  }
  CHECK(pendingSeen); CHECK(!owner.fault); CHECK_EQ(owner.queue.count, 0);
  CHECK(!mode.directGeneratorPending); CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(owner.background.session.scope, DS_GEN_FULL);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.queuedPattern, 255);
  CHECK_EQ(mode.engine->tracks[1].sequence.cursor.position, 0);
  CHECK_EQ(owner.background.session.status, DS_GEN_DONE);
  CHECK(memcmp(mode.engine->chord.steps[0], owner.background.session.staged.chordRows, 16) == 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(mode.engine->harmony.rawCount, 3);
  CHECK_EQ(mode.engine->harmony.raw[1] - mode.engine->harmony.raw[0], 7);
  CHECK_EQ(mode.engine->harmony.raw[2] - mode.engine->harmony.raw[0], 12);
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}






struct DsAtomicMidiClockEdit { DsSurfaceOrderedOwner* owner; bool changed; };
static DsCustomChordStatus dsAtomicEditMidiClock(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicMidiClockEdit& edit = *(DsAtomicMidiClockEdit*)raw;
  if (!edit.changed && edit.owner->background.servicing && edit.owner->background.status == DS_BG_READY) {
    edit.changed = dsAsyncEngineSetMidiClockOutput(*edit.owner->mode->asyncEngine, false);
  }
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_atomic_full_rejects_midi_clock_lookup_edit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chord.hasCurrentChord = true;
  DsAtomicMidiClockEdit edit = {&owner, false};
  mode.engine->chordLookup = dsAtomicEditMidiClock; mode.engine->chordLookupContext = &edit;
  byte originalScale = mode.engine->harmony.scale;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int tick = 0; tick < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(edit.changed); CHECK(!async.midiClockEnabled);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  CHECK(owner.fault || (!mode.directGeneratorPending && mode.rotationFeedback == DS_PANEL_ERROR));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}







struct DsAtomicMidiClockResetEdit { DsSurfaceOrderedOwner* owner; bool changed; unsigned calls; };
static DsCustomChordStatus dsAtomicEditMidiClockReset(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsAtomicMidiClockResetEdit& edit = *(DsAtomicMidiClockResetEdit*)raw;
  if (!edit.changed && edit.owner->background.servicing && edit.owner->background.status == DS_BG_READY && ++edit.calls == 2) {
    edit.changed = dsAsyncEngineSetMidiClockOutput(*edit.owner->mode->asyncEngine, false);
  }
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_atomic_full_rejects_midi_clock_reset_lookup_edit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsGenEngineDraw; mode.engine->randomContext = &generatorRandom;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = true;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  host::advanceMicros(1000);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chord.hasCurrentChord = true;
  DsAtomicMidiClockResetEdit edit = {&owner, false, 0};
  mode.engine->chordLookup = dsAtomicEditMidiClockReset; mode.engine->chordLookupContext = &edit;
  byte originalScale = mode.engine->harmony.scale;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  mode.engine->tracks[1].sequence.cursor.queuedPattern = 2;
  DsTouchEvent seqview = {micros(), millis(), 0, 16, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, seqview));
  host::advanceMicros(1);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int tick = 0; tick < 5000 && (owner.queue.count || mode.directGeneratorPending) && !owner.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int work = 0; work < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++work) {
      result = dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
      if (!midiQueueIsEmpty()) handlePendingMidi(micros());
    }
  }
  CHECK(edit.changed); CHECK(!async.midiClockEnabled);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  CHECK(owner.fault || (!mode.directGeneratorPending && mode.rotationFeedback == DS_PANEL_ERROR));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  dsSurfaceTestFinish(mode, transfer);
}







static DsCustomChordStatus dsBgDetachTimelineLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  if (owner.background.servicing && owner.background.status == DS_BG_READY) owner.mode->asyncEngine->runtime.timelineOwned = false;
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_surface_ordered_background_chord_detached_timeline_does_not_commit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsGeneratorRandom generatorRandom; CHECK(dsGeneratorRandomInit(generatorRandom, 12));
  mode.engine->randomDraw = dsChordAlwaysFirst; mode.engine->randomContext = NULL;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsRegistryEventRead, &source));
  DsGeneratorEvent generator; DsGeneratorSession session = {}; DsGeneratorSong song = {};
  song.chordAlgorithm = 4; song.sequenceAlgorithm = 2; song.internalClock = false;
  dsGeneratorEventInitState(generator);
  CHECK(dsEngineEventBindGenerator(adapter, generator, song, session, 4096, 32));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 1));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSeqTrack& track = mode.engine->tracks[0].sequence;
  track.lengths[0] = 3; track.rows[0][0] = 1; track.rows[0][1] = 2; track.rows[0][2] = 4;
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SEQ2] = 24;
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 4, 1, 1));
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i)
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.fault); CHECK(!owner.run.active);
  mode.engine->randomDraw = dsBgDrawMaximum; mode.engine->randomContext = NULL;
  mode.engine->chordLookup = dsBgDetachTimelineLookup; mode.engine->chordLookupContext = &owner;
  mode.engine->chord.hasCurrentChord = true;
  byte originalScale = mode.engine->harmony.scale;
  byte originalRows[16]; memcpy(originalRows, mode.engine->chord.steps[0], 16);
  host::advanceMicros(1000);
  DsTouchEvent view = {micros(), millis(), 0, 16, 1, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, view));
  host::advanceMicros(1);
  DsTouchEvent down = {micros(), millis(), 0, 23, 0, DS_TOUCH_DOWN};
  CHECK(dsTouchQueuePush(owner.queue, down));
  host::advanceMicros(1);
  DsTouchEvent up = {micros(), millis(), 0, 23, 0, DS_TOUCH_UP};
  CHECK(dsTouchQueuePush(owner.queue, up));
  CHECK(dsTouchCaptureSealScanner());
  uint32_t horizon = owner.capture.scannerWatermark;
  for (int i = 0; i < 1000 && !owner.fault && async.runtime.timelineOwned; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsSurfaceOrderedOwnerService(owner, owner.capture.scannerWatermark, true);
  }
  CHECK(!async.runtime.timelineOwned);
  CHECK_EQ(mode.engine->harmony.scale, originalScale);
  CHECK(memcmp(originalRows, mode.engine->chord.steps[0], 16) == 0);
  async.runtime.timelineOwned = true;
  dsSurfaceOrderedOwnerFault(owner);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active);
  CHECK(!owner.background.active); CHECK(!mode.directGeneratorPending);
  dsSurfaceTestFinish(mode, transfer);
}








TEST(ds_surface_ordered_owner_router_stop_drains_both_players_audit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  c.physicalRef = &mode.engine->runtime.notes; dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, c.bank));
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, c.virtualNotes));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner surface = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(surface, mode, clocks, 1, touches, 2, 1, 1));
  mode.engine->serviceMicros = surface.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(surface.start, mode, surface.quarter, 2, surface.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !surface.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = surface.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(surface, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && surface.run.active && !surface.fault; ++i) {
    dsSurfaceOrderedOwnerService(surface, surface.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!surface.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!surface.run.active);
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed, dsIndexedLiveAge,
                                       dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype noteOwner = {};
  CHECK(noteOwner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, mode.engine->runtime.notes.active,
                       c.virtualNotes.active, callbacks));
  DsIndexedRuntimeBridgeAudit bridgeContext = {&noteOwner, 0, 0, 0, 0}; DsAsyncNoteBridge bridge = {};
  CHECK(dsAsyncNoteBridgeAttach(async.runtime, bridge, dsIndexedRuntimeBridgeBegin, dsIndexedRuntimeBridgeService,
                                dsIndexedRuntimeBridgePump, dsIndexedRuntimeBridgeQuiescent, dsIndexedRuntimeBridgeAbort, &bridgeContext));
  DsIndexedRequestRouterAudit routerContext = {&noteOwner}; DsNoteRequestRouter router = {};
  CHECK(dsNoteRouterAttach(router, mode.engine->runtime.notes, c.virtualNotes, c.bank, &routerContext,
                           dsIndexedRequestRouterRequest, dsIndexedRequestRouterQuiet,
                           dsIndexedRequestRouterDrain, dsIndexedRequestRouterResume));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 90, 1, 1536, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(c.virtualNotes, c.bank, 0, 64, 90, 1536, 0, micros()), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 67, 90, 1, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput(); CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !surface.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = surface.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(surface, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!surface.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(c.offOrder.size(), 3u);
  if (c.offOrder.size() == 3) { CHECK_EQ(c.offOrder[0], 67); CHECK_EQ(c.offOrder[1], 2112); CHECK_EQ(c.offOrder[2], 60); }
  CHECK(!router.draining && !router.drained); CHECK(!noteOwner.stopped);
  const std::vector<byte>& output = host::serialOutput();
  size_t stopAt = output.size(), firstOffAt = output.size(); unsigned stops = 0;
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) { if (stopAt == output.size()) stopAt = i; ++stops; }
    if (i + 2 < output.size() && output[i] == 0x80 && firstOffAt == output.size()) firstOffAt = i;
  }
  CHECK_EQ(stops, 1u); CHECK(stopAt < firstOffAt); CHECK(firstOffAt < output.size());
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 70, 90, 1, 12, 0), DS_MIDI_ACCEPTED);
  if (!noteOwner.stopped) {
    DsNoteDrainResult result = DS_NOTE_DRAIN_WAIT;
    for (int i = 0; i < 1000 && result == DS_NOTE_DRAIN_WAIT; ++i) result = dsNoteRouterDrain(router, micros());
    CHECK_EQ(result, DS_NOTE_DRAIN_READY);
  }
  if (mode.engine->runtime.notes.panic) CHECK(dsMidiEndPanic(mode.engine->runtime.notes));
  if (c.virtualNotes.panic) CHECK(dsMidiEndPanic(c.virtualNotes));
  CHECK(dsNoteRouterDetach(router)); CHECK(dsAsyncNoteBridgeDetach(bridge)); CHECK(noteOwner.close());
  if (!surface.fault && dsSurfacePlayback == DS_SURFACE_STOPPED) CHECK(dsSurfaceOrderedOwnerClose(surface));
  else {
    if (!surface.fault) dsSurfaceOrderedOwnerFault(surface);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(surface, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

static bool dsIndexedSurfaceBridgeAbort(void* raw) {
  return ((DsIndexedRuntimeBridgeAudit*)raw)->owner->requestStop(micros(), 2);
}
TEST(ds_surface_ordered_owner_router_fault_drains_both_players_audit) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  c.physicalRef = &mode.engine->runtime.notes; dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, c.bank));
  CHECK(dsEngineAttachVirtualNotes(*mode.engine, c.virtualNotes));
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsAsyncEngineSetMidiClockOutput(async, true)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsSurfaceOrderedOwner surface = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(surface, mode, clocks, 1, touches, 2, 1, 1));
  mode.engine->serviceMicros = surface.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(surface.start, mode, surface.quarter, 2, surface.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !surface.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = surface.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(surface, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && surface.run.active && !surface.fault; ++i) {
    dsSurfaceOrderedOwnerService(surface, surface.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!surface.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!surface.run.active);
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed, dsIndexedLiveAge,
                                       dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype noteOwner = {};
  CHECK(noteOwner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, mode.engine->runtime.notes.active,
                       c.virtualNotes.active, callbacks));
  DsIndexedRuntimeBridgeAudit bridgeContext = {&noteOwner, 0, 0, 0, 0}; DsAsyncNoteBridge bridge = {};
  CHECK(dsAsyncNoteBridgeAttach(async.runtime, bridge, dsIndexedRuntimeBridgeBegin, dsIndexedRuntimeBridgeService,
                                dsIndexedRuntimeBridgePump, dsIndexedRuntimeBridgeQuiescent, dsIndexedSurfaceBridgeAbort, &bridgeContext));
  DsIndexedRequestRouterAudit routerContext = {&noteOwner}; DsNoteRequestRouter router = {};
  CHECK(dsNoteRouterAttach(router, mode.engine->runtime.notes, c.virtualNotes, c.bank, &routerContext,
                           dsIndexedRequestRouterRequest, dsIndexedRequestRouterQuiet,
                           dsIndexedRequestRouterDrain, dsIndexedRequestRouterResume));
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 60, 90, 1, 1536, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(c.virtualNotes, c.bank, 0, 64, 90, 1536, 0, micros()), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 67, 90, 1, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  dsSurfaceOrderedOwnerFault(surface); c.failAfterOff = true;
  DsTimelineResult result = DS_TIMELINE_MORE; bool retried = false;
  for (int i = 0; i < 1000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(surface, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    if (c.memory.failWrite) {
      size_t before = c.offOrder.size();
      CHECK_EQ(dsSurfaceOrderedOwnerAbort(surface, true), DS_TIMELINE_WAIT);
      CHECK_EQ(c.offOrder.size(), before);
      c.memory.failWrite = false; retried = true;
    }
  }
  CHECK(retried); CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!surface.active); CHECK(router.drained);
  CHECK_EQ(c.offOrder.size(), 3u);
  if (c.offOrder.size() == 3) { CHECK_EQ(c.offOrder[0], 67); CHECK_EQ(c.offOrder[1], 2112); CHECK_EQ(c.offOrder[2], 60); }
  if (bridge.abortPending) {
    DsLatticeAsyncResult cleanup = DS_LATTICE_ASYNC_PENDING;
    for (int i = 0; i < 1000 && cleanup == DS_LATTICE_ASYNC_PENDING; ++i) {
      cleanup = dsAsyncNoteBridgeAbortService(bridge); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(cleanup, DS_LATTICE_ASYNC_READY);
  }
  if (mode.engine->runtime.notes.panic) CHECK(dsMidiEndPanic(mode.engine->runtime.notes));
  if (c.virtualNotes.panic) CHECK(dsMidiEndPanic(c.virtualNotes));
  CHECK(dsNoteRouterDetach(router)); CHECK(dsAsyncNoteBridgeDetach(bridge)); CHECK(noteOwner.close());
  if (surface.active) {
    result = DS_TIMELINE_MORE;
    for (int i = 0; i < 1000 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(surface, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

struct DsOrderedStopRebindAudit { DsSurfaceOrderedOwner* owner; unsigned calls, quietCalls; };
static DsMidiResult dsOrderedStopRebindRequest(void*, uint16_t, byte, uint16_t, byte, uint32_t) { return DS_MIDI_INVALID; }
static bool dsOrderedStopRebindQuiet(void* raw) { ++((DsOrderedStopRebindAudit*)raw)->quietCalls; return true; }
static bool dsOrderedStopRebindResume(void*) { return true; }
static DsNoteDrainResult dsOrderedStopRebindDrain(void* raw, uint32_t) {
  DsOrderedStopRebindAudit& c = *(DsOrderedStopRebindAudit*)raw;
  ++c.calls; ++c.owner->endTimestamp; return DS_NOTE_DRAIN_READY;
}
TEST(ds_surface_ordered_owner_router_stop_rejects_callback_timestamp_change_audit) {
  linn::reset();
  DsMode mode = {}; DsEngine engine = {}; DsAsyncEngine async = {};
  DsMidiNotes virtualNotes = {}; DsVirtualCvBank bank = {};
  CHECK(dsVirtualCvBankInit(bank, 0)); bank.owner = &engine;
  mode.engine = &engine; mode.asyncEngine = &async; engine.virtualNotes = &virtualNotes; engine.virtualCv = &bank;
  DsSurfaceOrderedOwner owner = {}; owner.mode = &mode; owner.servicing = true;
  owner.run.active = true; owner.timeline.fenced = true; owner.timeline.last = 100;
  owner.endStage = 2; owner.endTimestamp = 100; owner.explicitStop = true;
  DsOrderedStopRebindAudit context = {&owner, 0, 0}; DsNoteRequestRouter router = {};
  CHECK(dsNoteRouterAttach(router, engine.runtime.notes, virtualNotes, bank, &context,
                           dsOrderedStopRebindRequest, dsOrderedStopRebindQuiet,
                           dsOrderedStopRebindDrain, dsOrderedStopRebindResume));
  engine.runtime.notes.panic = true; dsSurfacePlayback = DS_SURFACE_STOPPING;
  CHECK_EQ(dsSurfaceOrderedOwnerEnd(owner), DS_TIMELINE_FAULT); CHECK_EQ(context.calls, 1u); CHECK_EQ(context.quietCalls, 1u);
  CHECK(engine.runtime.notes.panic); CHECK_EQ(owner.endStage, 2);
  router.draining = false; engine.runtime.notes.panic = false;
  CHECK(dsNoteRouterDetach(router)); dsSurfacePlayback = DS_SURFACE_STOPPED;
}

struct DsOrderedAbortRebindAudit { DsSurfaceOrderedOwner* owner; bool mutate; unsigned pumps; };
static bool dsOrderedAbortRebindBegin(void*) { return true; }
static DsLatticeAsyncResult dsOrderedAbortRebindService(void*) { return DS_LATTICE_ASYNC_READY; }
static DsLatticeAsyncResult dsOrderedAbortRebindPump(void* raw) {
  ++((DsOrderedAbortRebindAudit*)raw)->pumps; return DS_LATTICE_ASYNC_READY;
}
static bool dsOrderedAbortRebindQuiet(void*) { return true; }
static bool dsOrderedAbortRebindAbort(void* raw) {
  DsOrderedAbortRebindAudit& c = *(DsOrderedAbortRebindAudit*)raw;
  if (c.mutate) ++c.owner->abortMicros;
  return true;
}
TEST(ds_surface_ordered_owner_router_abort_rejects_callback_timestamp_change_audit) {
  linn::reset();
  DsMode mode = {}; DsEngine engine = {}; DsAsyncEngine async = {};
  DsMidiNotes virtualNotes = {}; DsVirtualCvBank bank = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsRuntimeInit(engine.runtime, 0, 120, divisions, swings));
  CHECK(dsVirtualCvBankInit(bank, 0)); bank.owner = &engine;
  mode.engine = &engine; mode.asyncEngine = &async; engine.virtualNotes = &virtualNotes; engine.virtualCv = &bank;
  DsSurfaceOrderedOwner owner = {}; owner.mode = &mode; owner.servicing = true;
  owner.fault = true; owner.abortStage = 3; owner.abortMicros = 100;
  DsOrderedStopRebindAudit routerContext = {&owner, 0, 0}; DsNoteRequestRouter router = {};
  CHECK(dsNoteRouterAttach(router, engine.runtime.notes, virtualNotes, bank, &routerContext,
                           dsOrderedStopRebindRequest, dsOrderedStopRebindQuiet,
                           dsOrderedStopRebindDrain, dsOrderedStopRebindResume));
  DsOrderedAbortRebindAudit context = {&owner, true, 0}; DsAsyncNoteBridge bridge = {};
  CHECK(dsAsyncRuntimeInit(async.runtime, engine.runtime, dsNoteAbortRebindDownstream, dsNoteAbortRebindCancel, &context));
  CHECK(dsAsyncNoteBridgeAttach(async.runtime, bridge, dsOrderedAbortRebindBegin, dsOrderedAbortRebindService,
                                dsOrderedAbortRebindPump, dsOrderedAbortRebindQuiet, dsOrderedAbortRebindAbort, &context));
  dsAsyncRuntimeAbort(async.runtime);
  DsSurfaceOrderedNotePin pin = {&owner, &mode, &engine, &async, &router, &bridge, &virtualNotes, &bank, 100, 3, true};
  CHECK_EQ(dsAsyncNoteBridgeAbortServiceGuarded(bridge, dsSurfaceOrderedNoteGuard, &pin), DS_LATTICE_ASYNC_ERROR);
  CHECK_EQ(context.pumps, 0u); CHECK(bridge.abortPending);
  owner.abortMicros = 100; context.mutate = false;
  if (bridge.abortPending) CHECK_EQ(dsAsyncNoteBridgeAbortService(bridge), DS_LATTICE_ASYNC_READY);
  CHECK(dsAsyncNoteBridgeDetach(bridge)); CHECK(dsAsyncRuntimeRelease(async.runtime)); CHECK(dsNoteRouterDetach(router));
}
