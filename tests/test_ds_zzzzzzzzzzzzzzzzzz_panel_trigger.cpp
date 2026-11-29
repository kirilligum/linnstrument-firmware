/* Dreamsequence panel trigger tests, GPL-3.0. */

static void dsPanelTriggerTouches(DsMode& mode, DsSurfaceOrderedOwner* ordered, byte keyColumn) {
  for (byte kind = DS_TOUCH_DOWN; kind <= DS_TOUCH_UP; kind += DS_TOUCH_UP - DS_TOUCH_DOWN) {
    host::advanceMicros(1000);
    DsTouchEvent touch = {micros(), millis(), 0, keyColumn, 1, kind};
    if (!ordered) {
      if (kind == DS_TOUCH_DOWN) dsSurfaceDownSnapshot(touch);
      else dsSurfaceReleaseSnapshot(touch, NULL);
    } else {
      CHECK(dsTouchQueuePush(ordered->queue, touch));
      for (int i = 0; i < 200 && ordered->queue.count && !ordered->fault; ++i) {
        host::advanceMicros(1000);
        CHECK(dsTouchCaptureSealScanner());
        DsTimelineResult status = dsSurfaceOrderedOwnerService(*ordered, ordered->capture.scannerWatermark, true);
        CHECK(status != DS_TIMELINE_FAULT && status != DS_TIMELINE_INVALID);
        if (!midiQueueIsEmpty()) linn::drainMidi();
      }
      CHECK(!ordered->fault); CHECK_EQ(ordered->queue.count, 0);
    }
  }
}

static void dsPanelTriggerCase(boolean orderedMode) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[16] = {}; DsTouchEvent touches[4] = {};
  if (orderedMode) {
    CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 16, touches, 4, 16, 8));
    CHECK_EQ(dsSurfaceSequenceTrigger(mode, DS_TARGET_SEQ_START_1), DS_PANEL_BUSY);
  }
  for (byte track = 0; track < 3; ++track) {
    mode.panel->page = DS_PAGE_SEQ1 + track;
    mode.panel->selection[mode.panel->page] = 21;
    DsPanelReadout readout; CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
    CHECK(readout.supported); CHECK(std::strcmp(readout.value, "+/- TRIGGER") == 0);
    DsSeqCursor& cursor = mode.engine->tracks[track].sequence.cursor;
    cursor.playing = false; cursor.position = 2;
    dsPanelTriggerTouches(mode, orderedMode ? &ordered : NULL, 25);
    CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED); CHECK(cursor.playing);
    cursor.queuedPattern = 1;
    mode.engine->tracks[track].sequence.rows[1][0] = 1;
    mode.engine->tracks[track].transforms.patternRotation[0] = 1;
    mode.panel->selection[mode.panel->page] = 22;
    dsPanelTriggerTouches(mode, orderedMode ? &ordered : NULL, 17);
    CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED); CHECK_EQ(cursor.position, 0);
    CHECK_EQ(cursor.activePattern, 1); CHECK_EQ(cursor.queuedPattern, 255);
    CHECK_EQ(mode.engine->tracks[track].sequence.rows[1][1], 1);
  }
  if (ordered.active) {
    dsSurfaceOrderedOwnerFault(ordered);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(ordered, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_panel_sequence_triggers_apply_on_direct_surface) { dsPanelTriggerCase(false); }
TEST(ds_panel_sequence_triggers_apply_in_ordered_touch_replay) { dsPanelTriggerCase(true); }

TEST(ds_panel_sequence_start_trigger_produces_midi_during_ordered_playback) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  mode.engine->chord.muted = true;
  for (byte i = 1; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  DsEngineTrack& track = mode.engine->tracks[0];
  track.sequence.muted = false; track.sequence.cursor.startMode = 6;
  track.sequence.rows[0][0] = 1; track.dynamics = 100;
  DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clocks[16] = {}; DsTouchEvent touches[4] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, clocks, 16, touches, 4, 16, 8));
  CHECK(dsSurfaceOrderedResumeBegin(ordered.start, mode, ordered.quarter, 2, ordered.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !ordered.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = ordered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(ordered, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!ordered.fault);
  CHECK(!track.sequence.cursor.playing);
  linn::drainMidi(); host::clearSerialOutput();
  mode.panel->page = DS_PAGE_SEQ1; mode.panel->selection[DS_PAGE_SEQ1] = 21;
  dsPanelTriggerTouches(mode, &ordered, 25);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED); CHECK(track.sequence.cursor.playing);
  for (int tick = 0; tick < 500 && !ordered.fault && mode.engine->runtime.notes.activeCount == 0; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = ordered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(ordered, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!ordered.fault); CHECK(mode.engine->runtime.notes.activeCount > 0);
  linn::drainMidi();
  bool noteOn = false;
  for (byte value : host::serialOutput()) if ((value & 0xf0) == MIDINoteOn) noteOn = true;
  CHECK(noteOn);
  if (ordered.active) {
    dsSurfaceOrderedOwnerFault(ordered); DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 200 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(ordered, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}
