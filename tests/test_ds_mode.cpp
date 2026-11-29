/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static void dsModeTestFinishOrdinaryCleanup(DsMode& mode) {
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  for (int i = 0; i < 3 && mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_RUNNING; ++i)
    CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
}

TEST(ds_mode_init_clears_midi_input_workspace) {
  DsMode mode;
  std::memset(&mode, 0xa5, sizeof(mode));
  dsModeInit(mode);
  CHECK_EQ(mode.midiInputClock.status, DS_MIDI_CLOCK_INPUT_STOPPED);
  CHECK_EQ(mode.midiInputClock.pending, 0);
  CHECK(!mode.midiInputQueue.active);
  CHECK(!mode.midiInputQueue.fault);
  CHECK(!mode.midiInputQueue.servicing);
  CHECK(mode.midiInputDriver.clock == NULL);
  CHECK(!mode.midiInputDriver.running);
  CHECK(!mode.midiInputDriver.failed);
  CHECK(!mode.midiInputSelected);
  CHECK(!mode.midiTimelineServicing);
}

TEST(ds_mode_entry_releases_held_touch_channel_on_original_split) {
  linn::reset();
  Global.splitActive = true;
  Global.splitPoint = 10;
  Global.currentPerSplit = LEFT;
  Split[LEFT].sequencer = true;
  for (byte split = 0; split < NUMSPLITS; ++split) {
    Split[split].midiMode = channelPerNote;
    splitChannels[split].clear();
    for (byte channel = 1; channel <= 3; ++channel) splitChannels[split].add(channel);
    for (byte channel = 1; channel <= 3; ++channel) CHECK_EQ(splitChannels[split].take(), channel);
  }
  cellTouched(20, 3, touchedCell);
  cell(20, 3).note = 60;
  cell(20, 3).channel = 2;
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK_EQ(splitChannels[LEFT].take(), 2);
  CHECK_EQ(splitChannels[RIGHT].take(), 1);
  CHECK_EQ(cell(20, 3).touched, ignoredCell);
  CHECK(!cell(20, 3).hasNote());
}

TEST(ds_mode_entry_rejects_other_surface_owners) {
  linn::reset();
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  userFirmwareActive = true;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  userFirmwareActive = false;
  controlModeActive = true;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  controlModeActive = false;
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
}

TEST(ds_mode_entry_waits_for_tuning_preview_release) {
  linn::reset();
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  guitarTuningPreviewNote = 60;
  guitarTuningPreviewChannel = 2;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  CHECK_EQ(guitarTuningPreviewNote, 60);
  CHECK_EQ(guitarTuningPreviewChannel, 2);
  guitarTuningPreviewNote = -1;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  guitarTuningPreviewChannel = -1;
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
}

TEST(ds_mode_entry_waits_for_ordinary_note_cleanup) {
  linn::reset();
  midiSendNoteOn(LEFT, 0, 100, 1);
  linn::drainMidi();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(!dsModeBeginOrdinaryCleanup(mode, false));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(!dsModeServiceOrdinaryCleanup(mode, 1));
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 1);
  CHECK(!dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  linn::drainMidi();
  CHECK(dsModeServiceOrdinaryCleanup(mode, 1));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
}

TEST(ds_mode_entry_requires_model_storage_and_released_notes) {
  linn::reset();
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(!dsModeRequestEnter(mode, 128, true));
  CHECK(!dsModeRequestEnter(mode, 200, false));
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(!dsModeActivate(mode, false, engine, grid, panel));
  CHECK(!dsModeActivate(mode, true, engine, grid, panel));
  dsModeTestFinishOrdinaryCleanup(mode);
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  engine.runtime.notes.activeCount = 1;
  CHECK(!dsModeActivate(mode, true, engine, grid, panel));
  engine.runtime.notes.activeCount = 0;
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(mode.phase, DS_MODE_ACTIVE);
}

TEST(ds_mode_exit_preserves_ownership_until_note_off_is_queued) {
  linn::reset();
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  dsModeTestFinishOrdinaryCleanup(mode);
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 24, 0), DS_MIDI_ACCEPTED);
  grid.owner[0] = 123;
  panel.held[0] = 1;
  engine.chord.pendingCount = 2;
  CHECK(dsStrumStart(engine.chord.strum, 2, 1, 15, 0, 48, 0));
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(grid.owner[0], 0);
  CHECK_EQ(panel.held[0], 0);
  CHECK_EQ(engine.chord.pendingCount, 0);
  CHECK(!engine.chord.strum.active);
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(mode.engine == &engine);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  CHECK(!dsModeRequestEnter(mode, 200, true));
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK(mode.engine == NULL);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) {
    CHECK_EQ(out[0], 0x80);
    CHECK_EQ(out[1], 60);
    CHECK_EQ(out[2], 0);
  }
}

TEST(ds_mode_fault_and_cancel_entry_are_recoverable) {
  linn::reset();
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK(dsModeRequestEnter(mode, 200, true));
  dsModeTestFinishOrdinaryCleanup(mode);
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 127, 100, 16, 24, 0), DS_MIDI_ACCEPTED);
  CHECK(dsModeMarkFault(mode));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(!dsModeServiceExit(mode, 1));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
}

TEST(ds_mode_quarantines_held_surface_releases_on_both_transitions) {
  linn::reset();
  linn::press(5, 3, 2000, 2000, 600);
  CHECK(cell(5, 3).hasNote());
  linn::drainMidi();
  host::clearSerialOutput();
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(!dsModeActivate(mode, false, engine, grid, panel));
  CHECK_EQ(cell(5, 3).touched, touchedCell);
  CHECK(cell(5, 3).hasNote());
  resetAllTouches();
  linn::drainMidi();
  host::clearSerialOutput();
  dsModeTestFinishOrdinaryCleanup(mode);
  cellTouched(0, 1, touchedCell);
  int touchedBefore = cellsTouched;
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(cell(5, 3).touched, ignoredCell);
  CHECK(!cell(5, 3).hasNote());
  CHECK_EQ(cell(0, 1).touched, touchedCell);
  CHECK_EQ(cellsTouched, touchedBefore);
  linn::release(5, 3);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  CHECK_EQ(cell(5, 3).touched, untouchedCell);
  linn::touch(8, 2, 600);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(cell(8, 2).touched, ignoredCell);
  CHECK_EQ(cell(0, 1).touched, touchedCell);
  linn::release(8, 2);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  CHECK(dsModeServiceExit(mode, 1));
}

TEST(ds_mode_quarantined_touch_cannot_start_slide_transfer) {
  for (byte model : {128, 200}) {
    linn::reset(model);
    linn::touch(5, 0, 600);
    linn::select(6, 0);
    Split[sensorSplit].lowRowMode = lowRowBend;
    sensorCell->currentCalibratedX = 0;
    cell(5, 0).currentCalibratedX = 0;
    CHECK(potentialSlideTransferCandidate(5));
    dsModeQuarantineSurfaceTouches();
    CHECK_EQ(cell(5, 0).touched, ignoredCell);
    CHECK(!potentialSlideTransferCandidate(5));
    CHECK(!potentialSlideTransferCandidate(NUMCOLS));
  }
}

TEST(ds_mode_slide_candidate_respects_model_right_edge) {
  linn::reset(128);
  byte outside = NUMCOLS;
  linn::touch(outside, 0, 600);
  linn::select(outside - 1, 0);
  Split[sensorSplit].lowRowMode = lowRowBend;
  sensorCell->currentCalibratedX = 0;
  cell(outside, 0).currentCalibratedX = 0;
  CHECK(!potentialSlideTransferCandidate(outside));
}

TEST(ds_mode_cancel_entry_finishes_cleanup_before_releasing_ownership) {
  linn::reset();
  linn::press(5, 3, 2000, 2000, 600);
  byte note = cell(5, 3).note;
  byte channel = cell(5, 3).channel;
  CHECK(noteTouchMapping[LEFT].hasTouch(note, channel));
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(!dsModeBeginOrdinaryCleanup(mode, false));
  CHECK_EQ(cell(5, 3).touched, touchedCell);
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK_EQ(cell(5, 3).touched, ignoredCell);
  CHECK(!dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(mode.phase, DS_MODE_CANCEL_ENTER);
  CHECK(!dsModeRequestEnter(mode, 200, true));
  CHECK(!dsModeActivate(mode, true, engine, grid, panel));
  linn::release(5, 3);
  linn::drainMidi();
  host::clearSerialOutput();
  for (byte i = 0; i < 3 && mode.phase == DS_MODE_CANCEL_ENTER; ++i)
    CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK(!noteTouchMapping[LEFT].hasTouch(note, channel));
  CHECK_EQ(noteTouchMapping[LEFT].noteCount, 0);
  CHECK_EQ(cell(5, 3).touched, untouchedCell);
  linn::drainMidi();
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 3);
  if (output.size() == 3) {
    CHECK_EQ(output[0], 0x80 + channel - 1);
    CHECK_EQ(output[1], note);
    CHECK_EQ(output[2], 64);
  }
}
static void dsStockModeTap(byte col, byte row) {
  linn::press(col, row, 2000, 2000, 600);
  linn::release(col, row);
}

static void dsStockModeSelect() {
  setDisplayMode(displayPerSplit);
  updateDisplay();
  CHECK_EQ(getLedColor(14, 3, LED_LAYER_MAIN), COLOR_CYAN);
  dsStockModeTap(14, 3);
}

static void dsStockModeScan(uint16_t count, uint32_t interval = 1000) {
  for (uint16_t i = 0; i < count; ++i) {
    linn::select(1, 0);
    loop();
    handlePendingMidi(micros());
    host::advanceMicros(interval);
  }
}

// TEST-010
TEST(ds_stock_surface_visits_every_registered_parameter_with_info) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  const byte rows[] = {18, 16, 25, 25, 25, 9, 121};
  const uint16_t first[] = {1, 16, 32, 57, 82, 107, 114};
  const uint16_t last[] = {15, 31, 56, 81, 106, 113, 122};
  bool opened[560] = {};
  for (byte page = 0; page < sizeof(rows); ++page) {
    dsStockModeTap(17 + page, 3);
    dsStockModeScan(16);
    CHECK_EQ(mode.panel->page, page);
    CHECK_EQ(getLedColor(17 + page, 3, LED_LAYER_MAIN), COLOR_GREEN);
    if (page >= 2 && page <= 4) CHECK_EQ(mode.engine->selectedTrack, page - 2);
    linn::press(22, 2, 2000, 2000, 600);
    dsStockModeScan(16);
    CHECK(mode.panel->infoHeld);
    for (byte index = 0; index < rows[page]; ++index) {
      CHECK_EQ(mode.panel->selection[page], index);
      uint16_t target = 0;
      CHECK(dsPanelCurrentTarget(*mode.panel, target));
      const bool songSetting = page == 0 && target >= 242 && target <= 244;
      const bool midiSetting = page == 5 && (target == 240 || target == 241);
      const bool modulation = page == 6 && ((target >= 256 && target <= 303) ||
        (target >= 400 && target <= 403) || (target >= 500 && target <= 559));
      CHECK((target >= first[page] && target <= last[page]) || songSetting || midiSetting || modulation);
      if (target < sizeof(opened)) {
        CHECK(!opened[target]);
        opened[target] = true;
      }
      DsPanelReadout readout;
      const bool described = dsPanelDescribe(*mode.panel, *mode.engine, readout);
      CHECK(described);
      if (described) {
        if (!readout.supported)
          std::printf("Unsupported stock control %u on page %u: %s\n", target, page, readout.label);
        CHECK(readout.supported);
        CHECK(readout.label[0] && readout.value[0]);
      }
      dsStockModeTap(23, 2);
      dsStockModeScan(16);
    }
    CHECK_EQ(mode.panel->selection[page], rows[page] - 1);
    CHECK_EQ(getLedColor(23, 2, LED_LAYER_MAIN), COLOR_OFF);
    linn::release(22, 2);
    dsStockModeScan(16);
    CHECK(!mode.panel->infoHeld);
  }
}

static void dsStockModeDiscardAndLeave() {
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  CHECK_EQ(dsSurfaceMode->panel->songExit, DS_SONG_EXIT_CHOOSE);
  dsStockModeTap(20, 0);
  dsStockModeScan(180);
}

// TEST-010
TEST(ds_stock_surface_commits_two_pages_on_last_deferred_release) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 0), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_CHANNEL, false, 2), DS_PARAM_READY);

  linn::press(17, 0, 2000, 2000, 600);
  linn::press(18, 0, 2000, 2000, 600);
  dsStockModeTap(25, 1);
  dsStockModeScan(24);
  CHECK_EQ(engine.harmony.tonic, 0);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, engine, readout));
  CHECK_EQ(readout.integer, 1);
  dsStockModeTap(18, 3);
  dsStockModeTap(23, 2);
  dsStockModeTap(25, 1);
  dsStockModeScan(24);
  CHECK_EQ(engine.chord.channel, 2);
  CHECK(dsPanelDescribe(*mode.panel, engine, readout));
  CHECK_EQ(readout.integer, 3);
  CHECK_EQ(dsFileActionsStart(mode, DS_FILE_SAVE, 0), DS_PANEL_BUSY);
  CHECK(!dsStockProduct.library.busy);

  linn::release(17, 0);
  dsStockModeScan(48);
  CHECK_EQ(engine.harmony.tonic, 0);
  CHECK_EQ(engine.chord.channel, 2);
  linn::release(18, 0);
  dsStockModeScan(100);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK_EQ(engine.chord.channel, 3);
  CHECK(mode.deferredPanel && mode.deferredPanel->state == DS_DEFER_SESSION_FINISHED);

  CHECK_EQ(dsFileActionsStart(mode, DS_FILE_SAVE, 0), DS_PANEL_APPLIED);
  dsStockModeScan(500);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, -2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_CHANNEL, false, 4), DS_PARAM_READY);
  CHECK_EQ(dsFileActionsStart(mode, DS_FILE_LOAD, 0), DS_PANEL_APPLIED);
  dsStockModeScan(500);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK_EQ(engine.chord.channel, 3);
}

// TEST-010
TEST(ds_stock_surface_sync_views_preference_commits_and_survives_reboot) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  CHECK_EQ(dsFileActionsStart(mode, DS_FILE_SAVE, 0), DS_PANEL_APPLIED);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  dsStockModeTap(18, 3);
  dsStockModeTap(25, 3);
  for (byte action = 0; action < 10; ++action) dsStockModeTap(23, 2);
  DsPanelReadout setting;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, setting));
  const bool onPreference = !strcmp(setting.label, "SYNC VIEWS");
  CHECK(onPreference);
  if (!onPreference) return;
  CHECK_EQ(strcmp(setting.value, "ON"), 0);
  CHECK(mode.panel->syncViews);
  CHECK_EQ(mode.grid->view, DS_GRID_CHORD);

  dsStockModeTap(17, 1);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, setting));
  CHECK_EQ(strcmp(setting.value, "OFF"), 0);
  CHECK(mode.panel->syncViews);
  dsStockModeTap(23, 0);
  CHECK(mode.panel->fileConfirm);
  CHECK(mode.panel->syncViews);
  dueFlashStorage.failWriteAfter(0, 3);
  dsStockModeTap(23, 0);
  dsStockModeScan(24);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_FAILED);
  CHECK(mode.panel->syncViews);

  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(24);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK(!mode.panel->syncViews);
  dsStockModeTap(19, 3);
  CHECK_EQ(mode.panel->page, DS_PAGE_SEQ1);
  CHECK_EQ(mode.grid->view, DS_GRID_CHORD);

  const std::vector<byte> saved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, saved.data(), saved.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& recalled = *dsSurfaceMode;
  CHECK(!recalled.panel->syncViews);
  dsStockModeTap(19, 3);
  CHECK_EQ(recalled.panel->page, DS_PAGE_SEQ1);
  CHECK_EQ(recalled.grid->view, DS_GRID_CHORD);
  linn::press(17, 0, 2000, 2000, 600);
  dsStockModeTap(23, 0);
  linn::release(17, 0);
  dsStockModeScan(24);
  CHECK(recalled.panel->syncViews);
  CHECK_EQ(recalled.grid->view, DS_GRID_SEQUENCE);
  DsStockLibraryPreferences persisted;
  DsMemorySource masks = {};
  CHECK(dsStockLibraryGlobals(dsStockProduct.library, persisted, masks));
  CHECK_EQ(persisted.syncViews, 1);
}

// TEST-010
TEST(ds_stock_surface_previews_chord_and_sequence_pads_while_stopped) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  dsStockModeTap(18, 3);
  host::clearSerialOutput();
  dsStockModeTap(1, 7);
  dsStockModeScan(900);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.chord.steps[0][0], 1);
  CHECK_EQ(engine.chord.position, 0);
  const std::vector<byte> chord = {0x90, 48, 88, 0x90, 52, 88, 0x90, 55, 88,
                                   0x80, 55, 0, 0x80, 52, 0, 0x80, 48, 0};
  CHECK(host::serialOutput() == chord);

  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1, false, 7), DS_PARAM_READY);
  dsStockModeTap(19, 3);
  CHECK_EQ(mode.grid->view, DS_GRID_SEQUENCE);
  DsSeqTrack& track = engine.tracks[0].sequence;
  const std::vector<byte> note = {0x90, 38, 88, 0x80, 38, 0};
  for (byte edit = 0; edit < 2; ++edit) {
    host::clearSerialOutput();
    dsStockModeTap(3, 7);
    dsStockModeScan(900);
    CHECK_EQ(track.rows[0][0], edit ? 0 : 4);
    CHECK_EQ(track.cursor.position, 0);
    CHECK(host::serialOutput() == note);
  }

  dsStockModeTap(23, 0);
  dsStockModeScan(60);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  host::clearSerialOutput();
  dsStockModeTap(3, 0);
  dsStockModeScan(40);
  const auto& playingWire = host::serialOutput();
  CHECK(std::search(playingWire.begin(), playingWire.end(), note.begin(), note.begin() + 3) == playingWire.end());
  dsStockModeTap(20, 0);
  dsStockModeScan(700);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  host::clearSerialOutput();
  dsStockModeTap(3, 7);
  dsStockModeScan(900);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK(host::serialOutput() == note);
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  dsStockModeTap(25, 3);
  for (byte action = 0; action < 11; ++action) dsStockModeTap(23, 2);
  DsPanelReadout setting;
  CHECK(dsPanelDescribe(*mode.panel, engine, setting));
  CHECK_EQ(strcmp(setting.label, "PREVIEW NOTES"), 0);
  CHECK_EQ(strcmp(setting.value, "ON"), 0);
  dsStockModeTap(17, 1);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  const std::vector<byte> saved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, saved.data(), saved.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeTap(19, 3);
  host::clearSerialOutput();
  dsStockModeTap(3, 7);
  dsStockModeScan(900);
  CHECK_EQ(dsSurfaceMode->engine->tracks[0].sequence.rows[0][0], 4);
  CHECK(host::serialOutput().empty());
}

// TEST-010
TEST(ds_stock_surface_preview_hands_off_to_start_and_file) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;

  dsStockModeTap(18, 3);
  dsStockModeTap(1, 7);
  dsStockModeScan(20);
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  host::clearSerialOutput();
  dsStockModeTap(23, 0);
  dsStockModeScan(30);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  const std::vector<byte> release = {0x80, 55, 0, 0x80, 52, 0, 0x80, 48, 0};
  const auto& startWire = host::serialOutput();
  CHECK(startWire.size() >= release.size() && std::equal(release.begin(), release.end(), startWire.begin()));
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(50);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  dsStockModeTap(25, 3);
  for (byte action = 0; action < 3; ++action) dsStockModeTap(23, 2);
  dsStockModeTap(3, 7);
  dsStockModeScan(20);
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  host::clearSerialOutput();
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  const std::vector<byte> savedRelease = {0x80, 59, 0, 0x80, 55, 0, 0x80, 52, 0};
  CHECK(host::serialOutput() == savedRelease);
  CHECK_EQ(engine.chord.steps[0][0], 3);
  DsMemorySource song;
  CHECK(dsStockLibrarySong(dsStockProduct.library, 0, song));
  CHECK(song.bytes && song.length);
}

// TEST-010
TEST(ds_stock_surface_notification_modes_follow_the_trigger_release) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  dsStockModeTap(25, 3);
  for (byte row = 0; row < 12; ++row) dsStockModeTap(23, 2);
  DsPanelReadout setting;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, setting));
  const bool onSetting = !strcmp(setting.label, "NOTIFICATIONS");
  CHECK(onSetting);
  if (!onSetting) return;
  CHECK_EQ(strcmp(setting.value, "BRIEF"), 0);

  auto exercise = [&](byte heldColor, uint16_t afterRelease) {
    dsStockModeTap(18, 3);
    const bool wasSynced = mode.panel->syncViews;
    linn::press(17, 0, 2000, 2000, 600);
    linn::press(23, 0, 2000, 2000, 600);
    dsStockModeScan(600);
    CHECK_EQ(mode.panel->syncViews, !wasSynced);
    CHECK_EQ(getLedColor(17, 4, LED_LAYER_MAIN), heldColor);
    linn::release(23, 0);
    linn::release(17, 0);
    dsStockModeScan(afterRelease);
    CHECK_EQ(getLedColor(17, 4, LED_LAYER_MAIN), afterRelease < 100 ? COLOR_OFF : heldColor);
    dsStockModeScan(900);
    CHECK_EQ(getLedColor(17, 4, LED_LAYER_MAIN), COLOR_OFF);
  };
  auto save = [&](byte key, byte steps) {
    dsStockModeTap(25, 3);
    for (byte i = 0; i < steps; ++i) dsStockModeTap(key, 1);
    dsStockModeTap(23, 0);
    dsStockModeTap(23, 0);
    dsStockModeScan(250);
    CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  };
  exercise(COLOR_CYAN, 300);
  save(25, 1);
  exercise(COLOR_CYAN, 1000);
  save(17, 2);
  exercise(COLOR_CYAN, 80);
  save(17, 1);
  exercise(COLOR_OFF, 80);

  const std::vector<byte> saved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, saved.data(), saved.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  exercise(COLOR_OFF, 80);
}

// TEST-010
TEST(ds_stock_surface_held_navigation_groups_repeat_and_release) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  const DsPanelState& panel = *dsSurfaceMode->panel;
  dsStockModeTap(18, 3);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 0);

  linn::press(23, 2, 2000, 2000, 600);
  dsStockModeScan(10);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 1);
  linn::press(24, 2, 2000, 2000, 600);
  dsStockModeScan(10);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 1);
  linn::release(23, 2);
  dsStockModeScan(350);
  linn::select(24, 2);
  handleXYZupdate();
  dsStockModeScan(10);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 2);
  linn::release(24, 2);
  dsStockModeScan(350);
  linn::select(24, 2);
  handleXYZupdate();
  dsStockModeScan(10);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 2);
}

// TEST-010
TEST(ds_stock_surface_encoder_preferences_control_repeat_and_strip) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsPanelState& panel = *mode.panel;

  auto save = [&](byte row, int8_t delta, const char* label, const char* value) {
    dsStockModeTap(25, 3);
    for (byte i = 0; i < 15; ++i) dsStockModeTap(17, 2);
    for (byte i = 0; i < row; ++i) dsStockModeTap(23, 2);
    DsPanelReadout setting;
    CHECK(dsPanelDescribe(panel, *mode.engine, setting));
    CHECK_EQ(strcmp(setting.label, label), 0);
    for (byte i = 0; i < abs(delta); ++i) dsStockModeTap(delta < 0 ? 17 : 25, 1);
    CHECK(dsPanelDescribe(panel, *mode.engine, setting));
    CHECK_EQ(strcmp(setting.value, value), 0);
    dsStockModeTap(23, 0);
    dsStockModeTap(23, 0);
    dsStockModeScan(250);
    CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  };
  auto heldStep = [&](byte col, uint16_t wait) {
    dsStockModeScan(wait);
    linn::select(col, 2);
    handleXYZupdate();
    dsStockModeScan(6);
  };

  save(14, -5, "ENCODER 2", "SLOWER -ACCEL");
  dsStockModeTap(18, 3);
  linn::press(23, 2, 2000, 2000, 600);
  heldStep(23, 350);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 2);
  heldStep(23, 100);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 2);
  heldStep(23, 160);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 3);
  linn::release(23, 2);

  save(14, 7, "ENCODER 2", "FAST +ACCEL");
  dsStockModeTap(18, 3);
  linn::press(23, 2, 2000, 2000, 600);
  heldStep(23, 350);
  for (byte i = 0; i < 3; ++i) heldStep(23, 65);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 8);
  heldStep(23, 35);
  CHECK_EQ(panel.selection[DS_PAGE_CHORD], 9);
  linn::release(23, 2);

  save(13, 1, "ENCODER 1", "FAST -ACCEL");
  dsStockModeTap(19, 3);
  linn::press(21, 2, 2000, 2000, 600);
  heldStep(21, 350);
  heldStep(21, 65);
  CHECK_EQ(mode.grid->offset, 3);
  linn::release(21, 2);

  save(15, -5, "ENCODER 3", "SLOWER -ACCEL");
  dsStockModeTap(17, 3);
  linn::press(18, 1, 2000, 2000, 600);
  dsStockModeScan(20);
  const int16_t position = panel.stripPosition;
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, position + 64), DS_PANEL_IGNORED);
  CHECK_EQ(mode.engine->harmony.tonic, 0);
  CHECK_EQ(dsSurfaceEditStrip(mode, 18, position + 128), DS_PANEL_APPLIED);
  CHECK_EQ(mode.engine->harmony.tonic, 1);
  linn::release(18, 1);
}

// TEST-010
TEST(ds_stock_surface_metro_dashboard_pauses_resumes_and_restarts) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  auto elapsed = [&]() {
    linn::press(17, 7, 2000, 2000, 600);
    dsStockModeScan(12);
    DsPanelReadout readout;
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
    const bool found = !strcmp(readout.label, "METRO T+");
    CHECK(found);
    linn::release(17, 7);
    dsStockModeScan(12);
    return found ? std::string(readout.value) : std::string();
  };
  const std::string initial = elapsed();
  CHECK_EQ(strcmp(initial.c_str(), "00:00"), 0);
  if (initial.empty()) return;

  dsStockModeTap(23, 0);
  dsStockModeScan(1200);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(elapsed() == "00:01");
  dsStockModeTap(20, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  const std::string paused = elapsed();
  dsStockModeScan(1900);
  CHECK(elapsed() == paused);
  dsStockModeTap(23, 0);
  dsStockModeScan(1100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(elapsed() == "00:02");
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(320);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsStockModeTap(23, 0);
  dsStockModeScan(100);
  CHECK(elapsed() == "00:00");
}

// TEST-010
TEST(ds_stock_surface_dashboard_slots_show_chart_voicing_progress_and_estimate) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  DsPanelReadout readout;
  dsStockModeTap(18, 3);
  engine.arrangerEnabled = true;
  engine.arranger = {};
  CHECK(dsArrangerTogglePattern(engine.arranger, 1, 1, 1));
  CHECK(dsArrangerTogglePattern(engine.arranger, 1, 2, 1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_LENGTH, false, 4), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 120), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, dsDivisionIndex(48)), DS_PARAM_READY);

  linn::press(18, 7, 2000, 2000, 600);
  linn::press(22, 2, 2000, 2000, 600);
  dsStockModeScan(40);
  CHECK(dsPanelDescribe(*mode.panel, engine, readout));
  CHECK_EQ(strcmp(readout.label, "ARRANGER CHART"), 0);
  CHECK_EQ(strcmp(readout.value, "0/2 Q0"), 0);
  CHECK_EQ(mode.grid->view, DS_GRID_CHORD);
  CHECK_EQ(getLedColor(1, 7, LED_LAYER_MAIN), COLOR_GREEN);
  linn::release(22, 2);
  linn::release(18, 7);

  auto expect = [&](byte column, byte row, const char* label, const char* value) {
    linn::press(column, row, 2000, 2000, 600);
    dsStockModeScan(22);
    CHECK(dsPanelDescribe(*mode.panel, engine, readout));
    CHECK_EQ(strcmp(readout.label, label), 0);
    CHECK_EQ(strcmp(readout.value, value), 0);
    linn::release(column, row);
  };
  expect(17, 6, "CHORD PROGRESS", "A 0/4");
  expect(18, 6, "CHORD NAME", "C");

  auto reassign = [&](int delta, const char* value) {
    dsStockModeTap(25, 3);
    for (byte row = mode.panel->selection[DS_PAGE_FILE]; row < DS_FILE_DASHBOARD_LAST; ++row)
      dsStockModeTap(23, 2);
    CHECK(dsPanelDescribe(*mode.panel, engine, readout));
    CHECK_EQ(strcmp(readout.label, "DASHBOARD 4"), 0);
    for (byte step = 0; step < abs(delta); ++step) dsStockModeTap(delta < 0 ? 17 : 25, 1);
    CHECK(dsPanelDescribe(*mode.panel, engine, readout));
    CHECK_EQ(strcmp(readout.value, value), 0);
    dsStockModeTap(23, 0);
    dsStockModeTap(23, 0);
    dsStockModeScan(300);
    CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
    dsStockModeTap(18, 3);
  };
  reassign(1, "CHORD KEYS");
  linn::press(18, 6, 2000, 2000, 600);
  linn::press(22, 2, 2000, 2000, 600);
  dsStockModeScan(40);
  CHECK_EQ(getLedColor(1, 3, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(5, 3, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(8, 3, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(2, 3, LED_LAYER_MAIN), COLOR_BLUE);
  linn::release(22, 2);
  linn::release(18, 6);

  reassign(2, "METRO T- EST");
  expect(18, 6, "METRO T- EST", "00:04");
  reassign(-5, "OFF");
  dsStockModeScan(55);
  CHECK_EQ(getLedColor(18, 6, LED_LAYER_MAIN), COLOR_OFF);
  CHECK_EQ(mode.panel->dashboards[0], DS_DASH_METRO_ELAPSED);
  CHECK_EQ(mode.panel->dashboards[3], DS_DASH_OFF);
}

// TEST-010
TEST(ds_stock_surface_pattern_copy_and_simultaneous_track_selection) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;

  dsStockModeTap(18, 3);
  engine.chord.steps[0][0] = 2;
  engine.chord.steps[0][15] = 7;
  engine.chord.lengths[0] = 13;
  CHECK_EQ(dsStockSongEditChord(dsStockProduct.records, 9, 0, 7, 15, 1, 0x91), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(dsStockProduct.records, 9, 1, 2, 0, 1, 0x11), DS_STOCK_EDIT_CHANGED);
  linn::press(16, 7, 2000, 2000, 600);
  dsStockModeTap(16, 6);
  linn::release(16, 7);
  dsStockModeScan(30);
  CHECK_EQ(engine.chord.steps[1][0], 2);
  CHECK_EQ(engine.chord.steps[1][15], 7);
  CHECK_EQ(engine.chord.lengths[1], 13);
  CHECK_EQ(engine.chord.queuedPattern, 255);
  byte tag;
  uint32_t mask;
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 9, 1, 7, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x91u);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 9, 1, 2, 0, tag, mask), DS_CUSTOM_DEFAULT);

  DsStockSongRecords& records = dsStockProduct.records;
  const uint16_t capacity = records.capacity.chords;
  records.capacity.chords = records.counts.chords;
  const byte length = engine.chord.lengths[2];
  linn::press(16, 6, 2000, 2000, 600);
  dsStockModeTap(16, 5);
  linn::release(16, 6);
  dsStockModeScan(30);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_CHORD_POOL_FULL);
  CHECK_EQ(engine.chord.steps[2][0], 0);
  CHECK_EQ(engine.chord.lengths[2], length);
  CHECK_EQ(engine.chord.queuedPattern, 255);
  CHECK_EQ(dsStockSongReadChord(records, 9, 2, 7, 15, tag, mask), DS_CUSTOM_DEFAULT);
  records.capacity.chords = capacity;

  dsStockModeTap(19, 3);
  DsSeqTrack& first = engine.tracks[0].sequence;
  DsSeqTrack& second = engine.tracks[1].sequence;
  first.rows[0][0] = 0x042;
  first.rows[0][15] = 0x204;
  first.lengths[0] = 11;
  auto pressPair = [](byte source, byte destination, uint32_t spacing) {
    const uint32_t start = micros();
    const uint32_t startMillis = millis();
    const uint32_t end = start + spacing;
    const uint32_t endMillis = startMillis + spacing / 1000;
    CHECK(dsStockCaptureTouch({start, startMillis, 0, 14, source, DS_TOUCH_DOWN}));
    CHECK(dsStockCaptureTouch({end, endMillis, 0, 15, destination, DS_TOUCH_DOWN}));
    CHECK(dsStockCaptureTouch({end + 1, endMillis, 0, 15, destination, DS_TOUCH_UP}));
    CHECK(dsStockCaptureTouch({end + 2, endMillis, 0, 14, source, DS_TOUCH_UP}));
    host::advanceMicros(spacing + 8);
    dsStockModeScan(32);
  };
  pressPair(7, 6, 100000);
  CHECK_EQ(second.rows[1][0], 0x042);
  CHECK_EQ(second.rows[1][15], 0x204);
  CHECK_EQ(second.lengths[1], 11);
  CHECK_EQ(first.cursor.activePattern, 0);
  CHECK_EQ(second.cursor.activePattern, 0);
  CHECK_EQ(second.cursor.queuedPattern, 255);

  first.cursor.changeMode = second.cursor.changeMode = 1;
  pressPair(5, 4, 99999);
  CHECK_EQ(first.cursor.activePattern, 2);
  CHECK_EQ(second.cursor.activePattern, 3);
  CHECK_EQ(mode.grid->track, 0);

  // The last pattern tapped on a linked track takes precedence even when
  // the older pad on that track is the last to be released.
  linn::press(14, 6, 2000, 2000, 600);
  linn::press(15, 7, 2000, 2000, 600);
  linn::press(15, 5, 2000, 2000, 600);
  linn::release(15, 5);
  linn::release(15, 7);
  linn::release(14, 6);
  dsStockModeScan(32);
  CHECK_EQ(first.cursor.activePattern, 1);
  CHECK_EQ(second.cursor.activePattern, 2);
}

// TEST-010
TEST(ds_stock_surface_file_controls_light_and_events_explain_entry) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  dsStockModeTap(25, 3);
  dsStockModeScan(16);
  const char* labels[] = {"SAVE MASKS", "LOAD MASKS", "DISCARD MASKS",
    "SAVE SONG 1", "LOAD SONG 1", "DELETE SONG 1", "STARTUP SONG",
    "NEW SONG", "SCAN ", "SCAN MAX ", "SYNC VIEWS", "PREVIEW NOTES", "NOTIFICATIONS", "ENCODER 1", "ENCODER 2", "ENCODER 3",
    "DASHBOARD 1", "DASHBOARD 2", "DASHBOARD 3", "DASHBOARD 4", "FREE EVENTS 512/512"};
  for (byte row = 0; row < 21; ++row) {
    CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
    CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], row);
    CHECK_EQ(getLedColor(25, 3, LED_LAYER_MAIN), COLOR_GREEN);
    CHECK_EQ(getLedColor(17, 2, LED_LAYER_MAIN), row ? COLOR_CYAN : COLOR_OFF);
    CHECK_EQ(getLedColor(23, 2, LED_LAYER_MAIN), row == 20 ? COLOR_OFF : COLOR_CYAN);
    CHECK_EQ(getLedColor(25, 1, LED_LAYER_MAIN), (row >= 3 && row <= 6) || (row >= 10 && row <= 19) ? COLOR_CYAN : COLOR_OFF);
    CHECK_EQ(getLedColor(24, 1, LED_LAYER_MAIN), COLOR_OFF);
    DsPanelReadout readout;
    CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
    CHECK(readout.supported);
    CHECK_EQ(strncmp(readout.label, labels[row], strlen(labels[row])), 0);
    dsStockModeTap(23, 2);
    dsStockModeScan(16);
  }
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 20);
  DsPanelReadout capacity;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, capacity));
  CHECK_EQ(strcmp(capacity.label, "FREE EVENTS 512/512"), 0);
  CHECK_EQ(strcmp(capacity.value, "FREE CHORDS 256/256"), 0);
  DsEventRecord event = {};
  event.target = DS_TARGET_TONIC;
  event.order = 1;
  event.probability = 100;
  event.value = 9;
  CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, *mode.engine, 64, 16, 15, &event), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(dsStockProduct.records, 9, 3, 14, 15, 2, 1), DS_STOCK_EDIT_CHANGED);
  dsStockModeTap(23, 0);
  dsStockModeScan(16);
  CHECK(!mode.panel->fileConfirm);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, capacity));
  CHECK_EQ(strcmp(capacity.label, "FREE EVENTS 511/512"), 0);
  CHECK_EQ(strcmp(capacity.value, "FREE CHORDS 255/256"), 0);
  dsStockModeTap(17, 2);
  dsStockModeScan(16);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 19);

  dsStockModeTap(24, 3);
  dsStockModeScan(16);
  CHECK_EQ(mode.panel->page, DS_PAGE_EVENTS);
  CHECK_EQ(getLedColor(24, 3, LED_LAYER_MAIN), COLOR_GREEN);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(readout.supported);
  CHECK_EQ(strcmp(readout.value, "HOLD SEGMENT + K3"), 0);
  dsStockModeTap(16, 2);
  dsStockModeScan(16);
  linn::press(1, 3, 2000, 2000, 600);
  dsStockModeTap(23, 0);
  linn::release(1, 3);
  dsStockModeScan(40);
  CHECK_EQ(mode.panel->page, DS_PAGE_EVENTS);
  CHECK(mode.mappedEventGrid && mode.mappedEventGrid->active);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strcmp(readout.value, "SELECT SLOT"), 0);
}

// TEST-006
TEST(ds_stock_music_clock_midi_transport_owns_the_stock_lattice) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 137), DS_PARAM_READY);
  CHECK(dsAsyncEngineSetMidiClockOutput(*dsSurfaceMode->asyncEngine, true));
  dsStockModeTap(3, 7);
  dsStockModeScan(40);
  linn::drainMidi();
  host::clearSerialOutput();

  const std::vector<byte> release = {0x80, 59, 0, 0x80, 55, 0, 0x80, 52, 0};
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  linn::midiIn({0xfa});
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  CHECK_EQ(midiClockStatus, midiClockOff);
  CHECK(host::serialOutput() == release);
  host::clearSerialOutput();

  linn::midiIn({0xf8});
  dsStockModeScan(24);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  const std::vector<byte> chord = {0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88};
  CHECK(host::serialOutput() == chord);
  linn::midiIn({0xf8});
  dsStockModeScan(8);
  CHECK_EQ(engine.runtime.lattice.transport, 3u);
  CHECK(host::serialOutput() == chord);

  linn::midiIn({0xfc});
  for (byte i = 0; i < 16 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) dsStockModeScan(1);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceMode->asyncEngine->runtime.midiClock != NULL);
  CHECK(!dsSurfaceRequestStart(micros()));
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.runtime.lattice.transport, 3u);
  CHECK_EQ(engine.runtime.clock.tempo, 137);
  const auto& wire = host::serialOutput();
  CHECK(std::search(wire.begin(), wire.end(), release.begin(), release.end()) != wire.end());

  for (byte i = 0; i < 40; ++i) linn::midiIn({0xf8});
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::midiIn({0xfb, 0xf8});
  dsStockModeScan(20);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 4u);

  linn::midiIn({0xf8});
  dsStockModeScan(560);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceMode->asyncEngine->runtime.midiRestartRequired);
  CHECK_EQ(engine.runtime.clock.tempo, 137);
  uint64_t stoppedTransport = engine.runtime.lattice.transport;
  linn::midiIn({0xf8});
  dsStockModeScan(24);
  CHECK_EQ(engine.runtime.lattice.transport, stoppedTransport);

  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(20);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
}

// TEST-006
TEST(ds_stock_music_clock_continues_from_nonzero_song_position) {
  auto openSong = [] {
    linn::reset(200);
    CHECK(dsStockProductBoot());
    dsStockModeSelect();
    dsStockModeScan(700);
    CHECK(dsSurfaceActive());
    if (!dsSurfaceActive()) return false;
    dsStockModeTap(2, 7);
    dsStockModeScan(40);
    dsStockModeTap(3, 6);
    dsStockModeScan(40);
    dsStockModeTap(15, 6);
    dsStockModeScan(40);
    DsEngine& engine = *dsSurfaceMode->engine;
    CHECK_EQ(engine.chord.steps[0][0], 2);
    CHECK_EQ(engine.chord.steps[0][1], 3);
    CHECK_EQ(engine.chord.lengths[0], 2);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 6), DS_PARAM_READY);
    engine.arrangerEnabled = true;
    engine.arranger.loop = true;
    DsEventRecord program;
    CHECK(dsEventDraftDefault(engine, DS_TARGET_MIDI_EVENT_BASE + 2, false, program));
    program.value = 3;
    CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 1, 1, 1, &program), DS_STOCK_EDIT_CHANGED);
    DsEventRecord pulse;
    CHECK(dsEventDraftDefault(engine, 123, false, pulse));
    CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 1, 1, 2, &pulse), DS_STOCK_EDIT_CHANGED);
    dsStockModeScan(80);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    host::clearSerialOutput();
    return true;
  };
  if (!openSong()) return;
  const std::vector<byte> secondChord = {0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88};
  linn::midiIn({0xfa});
  dsStockModeScan(24);
  for (byte i = 0; i < 7; ++i) {
    linn::midiIn({0xf8});
    dsStockModeScan(20);
  }
  dsStockModeScan(24);
  CHECK_EQ(dsSurfaceMode->engine->chord.position, 2);
  const auto& continuous = host::serialOutput();
  const byte program[] = {0xc0, 2};
  CHECK(std::search(continuous.begin(), continuous.end(), program, program + sizeof(program)) != continuous.end());
  const auto second = std::search(continuous.begin(), continuous.end(), secondChord.begin(), secondChord.end());
  if (second == continuous.end()) {
    printf("  Continuous MIDI");
    for (byte value : continuous) printf(" %02x", value);
    printf("\n");
  }
  CHECK(second != continuous.end());
  linn::midiIn({0xfc});
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());

  if (!openSong()) return;

  DsEngine& engine = *dsSurfaceMode->engine;
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  linn::midiIn({0xf2, 1, 0});  // A MIDI Song Position unit is one sixteenth.
  dsStockModeScan(40);
  CHECK_EQ(dsStockProduct.midiSeek, 12u);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.lattice.transport, 12u);
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.midiEventValues[0][2], 3);
  CHECK(!engine.virtualCv->buses[0].pulseActive);
  const std::vector<byte> releases = {0x80, 59, 0, 0x80, 55, 0, 0x80, 52, 0};
  CHECK(host::serialOutput() == releases);
  host::clearSerialOutput();

  linn::midiIn({0xfb});
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 12u);
  CHECK(host::serialOutput().empty());
  linn::midiIn({0xf8});
  dsStockModeScan(40);
  CHECK_EQ(engine.runtime.lattice.transport, 13u);
  CHECK_EQ(engine.chord.position, 2);
  CHECK(host::serialOutput() == secondChord);
}

// TEST-006
TEST(ds_stock_music_clock_counts_edges_arriving_during_a_long_locate) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;

  linn::midiIn({0xf2, 0x7f, 0x7f, 0xfb});
  dsStockModeScan(4);
  CHECK(engine.transportSeeking);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  const uint32_t target = 16383u * 12;
  uint32_t nextClock = micros();
  uint32_t edges = 0;
  for (uint32_t scans = 0; engine.transportSeeking && scans < target; ++scans) {
    if ((int32_t)(micros() - nextClock) >= 0) {
      ++edges;
      linn::midiIn({0xf8});
      nextClock += 20833;
    }
    dsStockModeScan(1, 24);
  }
  CHECK(edges > DS_MIDI_INPUT_QUEUE_CAPACITY);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!engine.transportSeeking);
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 0);
  const uint32_t elapsedPulses = edges * 2 - dsSurfaceMode->midiInputClock.halfPending;
  CHECK_EQ(engine.runtime.lattice.transport, target + elapsedPulses);
  CHECK(host::serialOutput().empty());
  linn::midiIn({0xfc});
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  dsStockModeTap(3, 7);
  dsStockModeScan(40);
  host::clearSerialOutput();
  linn::midiIn({0xf2, 0x7f, 0x7f, 0xfb});
  dsStockModeScan(24);
  CHECK(engine.transportSeeking);
  const std::vector<byte> release = {0x80, 59, 0, 0x80, 55, 0, 0x80, 52, 0};
  CHECK(host::serialOutput() == release);
  host::clearSerialOutput();
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!engine.transportSeeking);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  const std::vector<byte> restartingChord = {0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88};
  CHECK(host::serialOutput() == restartingChord);
}

// TEST-006
TEST(ds_stock_music_clock_locate_loss_waits_for_an_explicit_restart) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;

  linn::midiIn({0xf2, 0x7f, 0x7f, 0xfb, 0xf8});
  dsStockModeScan(20);
  linn::midiIn({0xf8});
  dsStockModeScan(20);
  CHECK(engine.transportSeeking);
  CHECK(dsSurfaceMode->midiInputClock.intervalMicros >= 20000);
  dsStockModeScan(540);
  CHECK(!engine.transportSeeking);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsSurfaceMode->asyncEngine->runtime.midiRestartRequired);
  CHECK(host::serialOutput().empty());
  const uint64_t position = engine.runtime.lattice.transport;
  linn::midiIn({0xf8});
  dsStockModeScan(24);
  CHECK_EQ(engine.runtime.lattice.transport, position);
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
}

static DsEngine* dsStockModeHarmonizerBoundarySong() {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return NULL;
  DsEngine& engine = *dsSurfaceMode->engine;
  engine.chord.steps[0][0] = 2;
  engine.chord.steps[0][1] = 3;
  engine.chord.lengths[0] = 2;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_CHANNEL, false, 2), DS_PARAM_READY);
  return &engine;
}

static void dsStockModeBeforeExternalChordBoundary() {
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(20);
  for (byte i = 0; i < 5; ++i) {
    linn::midiIn({0xf8});
    dsStockModeScan(20);
  }
  host::clearSerialOutput();
}

static std::vector<byte> dsStockModeMidiNotePitches(byte channel, byte kind) {
  const auto& wire = host::serialOutput();
  std::vector<byte> notes;
  CHECK_EQ(wire.size() % 3, 0u);
  for (size_t i = 0; i + 2 < wire.size(); i += 3)
    if (wire[i] == (kind | (channel - 1))) notes.push_back(wire[i + 1]);
  return notes;
}

static void dsStockModeRunToExternalPulse(DsEngine& engine, uint32_t pulse) {
  for (byte edges = 0; edges < 15 && engine.runtime.lattice.transport < pulse; ++edges) {
    linn::midiIn({0xf8});
    dsStockModeScan(20);
  }
  CHECK(engine.runtime.lattice.transport >= pulse);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  dsStockModeScan(48);
}

TEST(ds_stock_surface_deferred_commit_changes_only_later_midi_onsets) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  engine.chord.steps[0][0] = 1;
  engine.chord.lengths[0] = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_CHANNEL, false, 3), DS_PARAM_READY);
  linn::midiIn({0xfa});
  dsStockModeScan(20);
  dsStockModeRunToExternalPulse(engine, 1);
  const std::vector<byte> chord = {48, 52, 55};
  CHECK(dsStockModeMidiNotePitches(3, 0x90) == chord);
  host::clearSerialOutput();

  dsStockModeTap(18, 3);
  dsStockModeTap(23, 2);
  linn::press(17, 0, 2000, 2000, 600);
  dsStockModeTap(25, 1);
  dsStockModeScan(20);
  CHECK_EQ(engine.chord.channel, 3);
  dsStockModeRunToExternalPulse(engine, 13);
  CHECK_EQ(engine.chord.channel, 3);
  CHECK(dsStockModeMidiNotePitches(3, 0x90) == chord);
  CHECK(dsStockModeMidiNotePitches(4, 0x90).empty());
  host::clearSerialOutput();

  linn::release(17, 0);
  dsStockModeScan(64);
  CHECK_EQ(engine.chord.channel, 4);
  dsStockModeRunToExternalPulse(engine, 25);
  CHECK(dsStockModeMidiNotePitches(3, 0x90).empty());
  CHECK(dsStockModeMidiNotePitches(4, 0x90) == chord);
  linn::midiIn({0xfc});
  dsStockModeScan(80);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(dsStockModeMidiNotePitches(3, 0x80).size(), 3u);
  CHECK_EQ(dsStockModeMidiNotePitches(4, 0x80).size(), 3u);
}

// TEST-010
TEST(ds_stock_surface_deferred_mod_navigation_reaches_adjacent_fields) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  const byte waveform = engine.lfos[0].wave;
  const uint32_t rate = engine.lfos[0].rateMilliHz;
  const byte waveSelection = sizeof(dsPanelModTargets);
  dsStockModeTap(23, 3);
  linn::press(17, 0, 2000, 2000, 600);
  dsStockModeTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_MOD], waveSelection);
  dsStockModeTap(25, 1);
  dsStockModeTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_MOD], waveSelection + 1);
  dsStockModeTap(25, 1);
  dsStockModeScan(24);
  CHECK_EQ(engine.lfos[0].wave, waveform);
  CHECK_EQ(engine.lfos[0].rateMilliHz, rate);
  CHECK(mode.deferredPanel && dsPanelDeferredHas(mode.deferredPanel->pending, DS_PAGE_MOD, waveSelection + 1));

  linn::release(17, 0);
  dsStockModeScan(100);
  CHECK_EQ(engine.lfos[0].wave, waveform + 1);
  CHECK_EQ(engine.lfos[0].rateMilliHz, rate + 10);
  CHECK_EQ(mode.deferredPanel->state, DS_DEFER_SESSION_FINISHED);
}

// TEST-010
TEST(ds_stock_surface_deferred_dynamics_coexists_with_event_and_lfo) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  engine.chord.lengths[0] = 4;
  for (byte step = 0; step < 4; ++step) engine.chord.steps[0][step] = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, dsDivisionIndex(12)), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 50), DS_PARAM_READY);
  CHECK(dsArrangerTogglePattern(engine.arranger, 1, 1, 1));
  engine.arrangerEnabled = true;
  DsEventRecord event;
  CHECK(dsEventDraftDefault(engine, DS_TARGET_CHORD_DYNAMICS, false, event));
  event.order = 1;
  event.value = 70;
  CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 1, 2, 1, &event), DS_STOCK_EDIT_CHANGED);
  const uint32_t now = micros();
  CHECK(dsLfoInit(engine.lfos[0], now, 1000, DS_LFO_SQUARE, 1));
  CHECK(dsLfoSetSync(engine.lfos[0], now, 192));
  engine.lfos[0].resetPolicy = DS_LFO_RESET_START;
  CHECK(dsEngineSetRoute(engine, 0, {0, 10, 100, DS_MOD_CHORD_DYNAMICS, true}));

  dsStockModeTap(18, 3);
  for (byte index = 0; index < 12; ++index) dsStockModeTap(23, 2);
  uint16_t target = 0;
  CHECK(dsPanelCurrentTarget(*mode.panel, target));
  CHECK_EQ(target, DS_TARGET_CHORD_DYNAMICS);

  auto expectChord = [](byte velocity, bool retrigger) {
    std::vector<byte> expected;
    for (byte pitch : {48, 52, 55}) {
      if (retrigger) expected.insert(expected.end(), {0x80, pitch, 0});
      expected.insert(expected.end(), {0x90, pitch, velocity});
    }
    CHECK(host::serialOutput() == expected);
    host::clearSerialOutput();
  };
  host::clearSerialOutput();
  linn::midiIn({0xfa});
  dsStockModeScan(20);
  dsStockModeRunToExternalPulse(engine, 1);
  expectChord(50, false);

  linn::press(17, 0, 2000, 2000, 600);
  dsStockModeTap(25, 1);
  dsStockModeScan(20);
  CHECK_EQ(engine.chord.dynamics, 50);
  dsStockModeRunToExternalPulse(engine, 13);
  CHECK_EQ(engine.chord.dynamics, 70);
  expectChord(76, true);

  linn::release(17, 0);
  dsStockModeScan(80);
  CHECK_EQ(engine.chord.dynamics, 51);
  dsStockModeRunToExternalPulse(engine, 25);
  expectChord(52, true);
  linn::midiIn({0xfc});
  dsStockModeScan(100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
}

static byte dsStockDrawGeneratorFixture(void* context, byte maximum) {
  // Playback uses fixed draws outside the generator. Replay the fixture
  // seed and record the requested ranges only for the generation itself.
  return dsSurfaceMode->engine->generator->pending ? dsSessionReferenceDraw(context, maximum) : 1;
}

static DsMode* dsStockGeneratorFixture(DsSessionReferenceRandom& random) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return NULL;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsGeneratorSong setup = dsSessionTestSong(1, 1, 5, true);
  const struct { uint16_t id; double value; } settings[] = {
    {DS_TARGET_TEMPO, setup.tempo}, {DS_TARGET_SCALE, setup.scale}, {DS_TARGET_TONIC, setup.tonic},
    {DS_TARGET_CHORD_OCTAVE, setup.chordOctave}, {DS_TARGET_CHORD_LENGTH, setup.chordLength},
    {DS_TARGET_CHORD_DIVISION, setup.chordDivision}, {DS_TARGET_CHORD_DURATION, setup.chordDuration},
    {DS_TARGET_CHORD_ALGORITHM, setup.chordAlgorithm}, {DS_TARGET_SEQ_ALGORITHM, setup.sequenceAlgorithm},
    {DS_TARGET_SEQ_LENGTH_1, setup.sequence.length}, {DS_TARGET_SEQ_DIVISION_1, setup.sequence.division},
    {DS_TARGET_SEQ_DURATION_1, setup.sequence.duration}, {DS_TARGET_SEQ_NOTE_MAP_1, setup.sequence.noteMap},
    {DS_TARGET_SEQ_START_ON_1, setup.sequence.startMode}, {DS_TARGET_SEQ_RESET_ON_1, setup.sequence.resetMode},
    {DS_TARGET_SEQ_OCTAVE_1, setup.sequence.octave}, {DS_TARGET_SEQ_GRID_1, setup.sequence.poolMode}
  };
  for (const auto& setting : settings)
    CHECK_EQ(dsEngineParamSet(&engine, setting.id, false, setting.value), DS_PARAM_READY);
  memcpy(engine.chord.steps[0], setup.chordRows, sizeof(setup.chordRows));
  memcpy(engine.tracks[0].sequence.rows[0], setup.sequence.rows, sizeof(setup.sequence.rows));
  engine.tracks[0].sequence.rows[1][1] = 0x381;
  engine.tracks[1].sequence.rows[0][0] = 0xa31;
  engine.tracks[2].sequence.rows[0][0] = 0x124;
  random = {};
  CHECK(dsGeneratorRandomInit(random.random, 1));
  engine.randomDraw = dsStockDrawGeneratorFixture;
  engine.randomContext = &random;
  return dsSurfaceMode;
}

static void dsStockGeneratorPad(int scope) {
  const bool sequence = scope != DS_GEN_CHORD_LITE;
  const bool chord = scope != DS_GEN_SEQUENCE;
  if (sequence) linn::press(16, 0, 2000, 2000, 600);
  if (chord) linn::press(16, 1, 2000, 2000, 600);
  dsStockModeTap(23, 0);
  if (chord) linn::release(16, 1);
  if (sequence) linn::release(16, 0);
}

static void dsStockQueueFullGeneratorPad() {
  // Captured contacts exercise the stock queue without the mock finger's
  // release debounce advancing the generator to completion first.
  const uint32_t now = micros();
  const uint32_t at = millis();
  CHECK(dsStockCaptureTouch({now, at, 2000, 16, 0, DS_TOUCH_DOWN}));
  CHECK(dsStockCaptureTouch({now + 1, at, 2000, 16, 1, DS_TOUCH_DOWN}));
  CHECK(dsStockCaptureTouch({now + 2, at, 2000, 23, 0, DS_TOUCH_DOWN}));
  CHECK(dsStockCaptureTouch({now + 3, at, 0, 23, 0, DS_TOUCH_UP}));
  CHECK(dsStockCaptureTouch({now + 4, at, 0, 16, 1, DS_TOUCH_UP}));
  CHECK(dsStockCaptureTouch({now + 5, at, 0, 16, 0, DS_TOUCH_UP}));
}

static void dsStockCheckGeneratorFixture(DsEngine& engine, DsSessionFixture& fixture,
                                         const DsSessionReferenceRandom& random) {
  DsGeneratorSong result = *engine.generator->song;
  CHECK(dsGeneratorEngineCapture(engine, result));
  dsSessionCheckFixture(result, fixture, random);
  CHECK_EQ(engine.tracks[0].sequence.rows[1][1], 0x381);
  CHECK_EQ(engine.tracks[1].sequence.rows[0][0], 0xa31);
  CHECK_EQ(engine.tracks[2].sequence.rows[0][0], 0x124);
}

// TEST-008
TEST(ds_stock_music_arrange_generator_pad_actions_match_upstream) {
  FILE* file = std::fopen("tests/fixtures/dreamsequence/generator_sessions.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char heading[4096];
  CHECK(std::fgets(heading, sizeof(heading), file) != NULL);
  byte cases = 0;
  DsSessionFixture fixture;
  while (dsSessionReadFixture(file, fixture)) {
    const int* fields = fixture.fields;
    const int scope = fields[0];
    if (scope == DS_GEN_CHORD || fields[1] != 1 || fields[2] != 1 ||
        fields[3] != 1 || fields[4] != 1) continue;
    DsSessionReferenceRandom random;
    DsMode* mode = dsStockGeneratorFixture(random);
    if (!mode) break;
    ++cases;
    if (scope == DS_GEN_FULL) {
      dsStockModeTap(23, 0);
      dsStockModeScan(240);
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
      CHECK(mode->engine->runtime.lattice.transport > 12);
    }
    if (scope == DS_GEN_FULL) dsStockQueueFullGeneratorPad();
    else dsStockGeneratorPad(scope);
    dsStockModeScan(30);
    CHECK_EQ(mode->engine->generator->session->scope, scope);
    for (int scan = 0; scan < 150 && mode->directGeneratorPending; ++scan) dsStockModeScan(8);
    CHECK_EQ(mode->rotationFeedback, DS_PANEL_APPLIED);
    CHECK_EQ(mode->engine->generator->session->status, DS_GEN_DONE);
    CHECK(!mode->directGeneratorPending);
    CHECK_EQ(dsSurfacePlayback, scope == DS_GEN_FULL ? DS_SURFACE_PLAYING : DS_SURFACE_STOPPED);
    if (scope == DS_GEN_FULL) CHECK(mode->engine->runtime.lattice.transport < 12);
    dsStockCheckGeneratorFixture(*mode->engine, fixture, random);
  }
  std::fclose(file);
  CHECK_EQ(cases, 3);
}

// TEST-008
TEST(ds_stock_music_arrange_generator_events_follow_external_clock_and_commit_once) {
  FILE* file = std::fopen("tests/fixtures/dreamsequence/generator_sessions.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char heading[4096];
  CHECK(std::fgets(heading, sizeof(heading), file) != NULL);
  DsSessionFixture fixture;
  bool found = false;
  while (dsSessionReadFixture(file, fixture)) {
    const int* fields = fixture.fields;
    if (fields[0] == DS_GEN_FULL && fields[1] == 2 && fields[2] == 1 && fields[3] == 1 && fields[4] == 1) {
      found = true;
      break;
    }
  }
  std::fclose(file);
  CHECK(found);
  if (!found) return;
  for (byte order : {1, 2}) {
    DsSessionReferenceRandom random;
    DsMode* mode = dsStockGeneratorFixture(random);
    if (!mode) return;
    DsEngine& engine = *mode->engine;
    CHECK(dsArrangerTogglePattern(engine.arranger, 1, 1, 1));
    engine.arrangerEnabled = true;
    DsEventRecord event;
    CHECK(dsEventDraftDefault(engine, DS_TARGET_GENERATE, true, event));
    event.order = order;
    CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 1, 1, 1, &event), DS_STOCK_EDIT_CHANGED);
    linn::midiIn({0xfa, 0xf8});
    dsStockModeScan(95);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    CHECK_EQ(engine.runtime.lattice.transport, 1u);
    CHECK_EQ(engine.chord.position, 1);
    CHECK_EQ(engine.generator->session->status, DS_GEN_DONE);
    CHECK(!engine.generator->session->original.internalClock);
    DsSessionFixture expected = fixture;
    dsStockCheckGeneratorFixture(engine, expected, random);
    linn::midiIn({0xfc});
    dsStockModeScan(70);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    CHECK_EQ(engine.runtime.notes.activeCount, 0);
    CHECK(!mode->asyncEngine->runtime.midiClock);
  }
}

// TEST-008
TEST(ds_stock_music_arrange_stop_discards_inflight_pad_generation) {
  DsSessionReferenceRandom random;
  DsMode* mode = dsStockGeneratorFixture(random);
  if (!mode) return;
  DsEngine& engine = *mode->engine;
  dsStockModeTap(23, 0);
  dsStockModeScan(650);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(engine.runtime.lattice.transport > 12);
  for (int scan = 0; scan < 600 && !engine.runtime.notes.activeCount; ++scan) dsStockModeScan(1);
  CHECK(engine.runtime.notes.activeCount > 0);
  DsGeneratorSong original = *engine.generator->song;
  CHECK(dsGeneratorEngineCapture(engine, original));
  dsStockQueueFullGeneratorPad();
  for (byte scan = 0; scan < 20 && !random.count; ++scan) dsStockModeScan(1);
  CHECK(random.count > 0);
  CHECK(mode->directGeneratorPending);
  CHECK_EQ(engine.generator->session->status, DS_GEN_BUSY);
  dsStockModeTap(20, 0);
  dsStockModeScan(20);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  CHECK_EQ(engine.runtime.notes.activeCount, 5);
  host::clearSerialOutput();

  const uint32_t now = micros();
  const uint32_t at = millis();
  CHECK(dsStockCaptureTouch({now, at, 2000, 20, 0, DS_TOUCH_DOWN}));
  CHECK(dsStockCaptureTouch({now + 1, at, 2000, 20, 0, DS_TOUCH_UP}));
  dsStockModeScan(8);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(engine.runtime.notes.activeCount > 0);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  CHECK(!mode->directGeneratorPending);
  CHECK(!engine.randomOwner);
  CHECK(!engine.generator->pending);
  CHECK_EQ(engine.generator->session->status, DS_GEN_CANCELLED);
  dsStockModeScan(1200);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  const std::vector<byte> releases = {
    0x80, 46, 0, 0x80, 39, 0, 0x80, 34, 0, 0x80, 30, 0, 0x80, 27, 0
  };
  const auto& wire = host::serialOutput();
  CHECK_EQ(wire.size(), releases.size());
  for (size_t i = 0; i < wire.size() && i < releases.size(); ++i) CHECK_EQ(wire[i], releases[i]);
  DsGeneratorSong after = original;
  CHECK(dsGeneratorEngineCapture(engine, after));
  CHECK(dsGeneratorSongEqual(original, after));
}

// TEST-008
TEST(ds_stock_music_arrange_cues_occurrence_at_segment_boundary) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  engine.chord.steps[0][0] = 1;
  engine.chord.steps[1][0] = 3;
  engine.chord.lengths[0] = engine.chord.lengths[1] = 2;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 0), DS_PARAM_READY);
  DsEventRecord transpose;
  CHECK(dsEventDraftDefault(engine, DS_TARGET_TONIC, false, transpose));
  transpose.value = 1;
  CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 3, 1, 1, &transpose), DS_STOCK_EDIT_CHANGED);

  dsStockModeTap(16, 2);
  dsStockModeScan(20);
  CHECK_EQ(mode.grid->view, DS_GRID_ARRANGER);
  dsStockModeTap(2, 6);
  dsStockModeTap(3, 7);
  if (!engine.arrangerEnabled) dsStockModeTap(1, 0);
  dsStockModeScan(20);
  CHECK(engine.arrangerEnabled);
  CHECK_EQ(engine.arranger.length, 3);
  CHECK_EQ(engine.arranger.raw[0], 1);
  CHECK_EQ(engine.arranger.raw[1], 2);
  CHECK_EQ(engine.arranger.raw[2], 1);

  host::clearSerialOutput();
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(48);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  CHECK_EQ(engine.arranger.position, 1);
  CHECK(dsStockModeMidiNotePitches(1, 0x90) == std::vector<byte>({48, 52, 55}));
  host::clearSerialOutput();

  linn::press(3, 3, 2000, 2000, 600);
  dsStockModeTap(20, 0);
  linn::release(3, 3);
  dsStockModeScan(20);
  CHECK_EQ(engine.arranger.queued, 3);
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.harmony.tonic, 0);
  for (byte edges = 0; edges < 16 && engine.runtime.lattice.transport < 25; ++edges) {
    linn::midiIn({0xf8});
    dsStockModeScan(20);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    if (engine.runtime.lattice.transport < 25) {
      CHECK_EQ(engine.arranger.position, 1);
      CHECK_EQ(engine.arranger.queued, 3);
      CHECK_EQ(engine.harmony.tonic, 0);
    }
  }
  CHECK(engine.runtime.lattice.transport >= 25);
  CHECK_EQ(engine.arranger.position, 3);
  CHECK_EQ(engine.arranger.queued, 0);
  CHECK_EQ(engine.chord.activePattern, 0);
  CHECK_EQ(engine.harmony.tonic, 1);
  dsStockModeScan(48);
  CHECK(dsStockModeMidiNotePitches(1, 0x90) == std::vector<byte>({49, 53, 56}));
  linn::midiIn({0xfc});
  dsStockModeScan(48);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
}

// TEST-008
TEST(ds_stock_music_arrange_dispatches_fifteen_lanes_before_their_chord) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  engine.chord.steps[0][0] = 1;
  engine.chord.steps[0][1] = 4;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_LENGTH, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM_LENGTH, false, 1), DS_PARAM_READY);
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANNEL_1 + offset, false, track + 2), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + offset, false, 7), DS_PARAM_READY);
    engine.tracks[track].sequence.rows[0][0] = 1u << track;
  }
  dsStockModeTap(16, 2);
  dsStockModeScan(20);
  if (!engine.arrangerEnabled) dsStockModeTap(1, 0);
  dsStockModeScan(20);
  CHECK(engine.arrangerEnabled);

  std::vector<byte> patchWire;
  for (byte lane = 1; lane <= 15; ++lane) {
    const byte channel = lane - 1, kind = channel % 3;
    const uint16_t target = lane == 8 ? DS_TARGET_CHORD_DIVISION :
      DS_TARGET_MIDI_EVENT_BASE + channel * 3 + kind;
    DsEventRecord record = {};
    CHECK(dsEventDraftDefault(engine, target, true, record));
    if (lane == 8) {
      CHECK_EQ(record.order, 1);
      record.value = 8; // 24 pulses instead of 12.
    }
    else {
      CHECK_EQ(record.order, 2);
      record.value = 16 + lane;
      if (kind == 2) {
        patchWire.push_back(0xc0 | channel);
        patchWire.push_back(15 + lane);
      }
      else {
        patchWire.push_back(0xb0 | channel);
        patchWire.push_back(kind ? 32 : 0);
        patchWire.push_back(16 + lane);
      }
    }
    CHECK_EQ(dsStockSongEditEvent(dsStockProduct.records, engine, 1, 1, lane, &record), DS_STOCK_EDIT_CHANGED);
  }
  CHECK_EQ(dsStockProduct.records.counts.events, 15);
  host::clearSerialOutput();
  linn::midiIn({0xfa, 0xf8});
  const size_t expectedBytes = patchWire.size() + 18;
  for (uint16_t scan = 0; scan < 180 && host::serialOutput().size() < expectedBytes; ++scan)
    dsStockModeScan(1);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].division, 24);
  const auto wire = host::serialOutput();
  CHECK_EQ(wire.size(), expectedBytes);
  if (wire.size() < patchWire.size()) return;
  CHECK(std::equal(patchWire.begin(), patchWire.end(), wire.begin()));
  std::vector<byte> chord, notes[3];
  for (size_t i = patchWire.size(); i + 2 < wire.size(); i += 3) {
    CHECK(wire[i] >= 0x90 && wire[i] <= 0x93);
    const byte channel = wire[i] & 0x0f;
    if (channel == 0) chord.push_back(wire[i + 1]);
    else if (channel <= 3) notes[channel - 1].push_back(wire[i + 1]);
  }
  CHECK(chord == std::vector<byte>({48, 52, 55}));
  for (byte track = 0; track < 3; ++track)
    CHECK(notes[track] == std::vector<byte>({(byte)(36 + track)}));
  CHECK_EQ(engine.chord.position, 1);
  dsStockModeRunToExternalPulse(engine, 23);
  CHECK_EQ(engine.chord.position, 1);
  dsStockModeRunToExternalPulse(engine, 25);
  CHECK_EQ(engine.chord.position, 2);
  linn::midiIn({0xfc});
  dsStockModeScan(48);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
}

// TEST-006
TEST(ds_stock_music_clock_orders_harmonizer_after_an_earlier_clock_edge) {
  DsEngine* engine = dsStockModeHarmonizerBoundarySong();
  if (!engine) return;
  dsStockModeBeforeExternalChordBoundary();
  CHECK_EQ(engine->chord.position, 1);
  CHECK_EQ(engine->harmony.degree, 2);
  linn::midiIn({0xf8, 0x90, 36, 100});
  dsStockModeScan(48);
  CHECK_EQ(engine->chord.position, 2);
  CHECK_EQ(engine->harmony.degree, 3);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({40}));
}

// TEST-006
TEST(ds_stock_music_clock_orders_harmonizer_before_an_edge_between_note_messages) {
  DsEngine* engine = dsStockModeHarmonizerBoundarySong();
  if (!engine) return;
  dsStockModeBeforeExternalChordBoundary();
  CHECK_EQ(engine->chord.position, 1);
  linn::midiIn({0x90, 36, 100, 36, 0xf8, 100});
  dsStockModeScan(48);
  CHECK_EQ(engine->chord.position, 2);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({38, 40}));
}

// TEST-006
TEST(ds_stock_music_clock_orders_harmonizer_across_an_internal_boundary_before_scanner_catches_up) {
  DsEngine* engine = dsStockModeHarmonizerBoundarySong();
  if (!engine) return;
  CHECK(dsSurfaceRequestStart(micros()));
  for (uint16_t scan = 0; scan < 500 && engine->runtime.lattice.transport < 12; ++scan)
    dsStockModeScan(1, 500);
  CHECK_EQ(engine->runtime.lattice.transport, 12u);
  CHECK_EQ(engine->chord.position, 1);
  CHECK_EQ(engine->harmony.degree, 2);
  host::clearSerialOutput();
  // At 120 BPM an internal pulse consumes 60 million phase units.
  const DsInternalClock& clock = engine->runtime.clock;
  CHECK(clock.phase < 60000000u);
  const uint32_t due = clock.lastMicros + (60000000u - clock.phase + 5759u) / 5760u;
  const int32_t until = (int32_t)(due - micros());
  CHECK(until > 100);
  if (until <= 100) return;
  linn::midiIn({0x90, 36, 100});
  host::advanceMicros(until + 100);
  linn::midiIn({36, 100});
  dsStockModeScan(48);
  CHECK_EQ(engine->chord.position, 2);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({38, 40}));
}

// TEST-006
TEST(ds_stock_music_clock_harmonizer_waits_for_a_blocked_note_release) {
  DsEngine* engine = dsStockModeHarmonizerBoundarySong();
  if (!engine) return;
  dsStockModeBeforeExternalChordBoundary();
  CHECK_EQ(engine->chord.position, 1);
  for (uint16_t message = 0; message < 1023; ++message)
    queueMidiMessage(MIDIControlChange, 7, 0, 0);
  CHECK(!midiQueueHasRoom(4));
  linn::midiIn({0xf8, 0x90, 36, 100});
  for (byte i = 0; i < 32; ++i) dsStockProductService();
  CHECK_EQ(engine->chord.position, 1);
  CHECK_EQ(engine->midiPendingCount, 0);
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 1);
  CHECK(dsSurfaceMode->asyncEngine->runtime.continuation.active);
  for (uint16_t encoded = 0; encoded < 1023u * 4; ++encoded) midiOutQueue.pop();
  CHECK(midiQueueIsEmpty());

  dsStockModeScan(48);
  CHECK_EQ(engine->chord.position, 2);
  const std::vector<byte> transition = {
    0x80, 57, 0, 0x80, 53, 0, 0x80, 50, 0,
    0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88,
    0x91, 40, 88
  };
  CHECK(host::serialOutput() == transition);
  host::clearSerialOutput();
  linn::midiIn({0xfc});
  dsStockModeScan(48);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsStockModeMidiNotePitches(2, 0x80) == std::vector<byte>({40}));
}

// TEST-006
TEST(ds_stock_music_clock_preserves_midi_before_a_later_channel_pad) {
  DsEngine* engine = dsStockModeHarmonizerBoundarySong();
  if (!engine) return;
  dsStockModeTap(22, 3);
  dsStockModeTap(23, 2);
  uint16_t target;
  CHECK(dsPanelCurrentTarget(*dsSurfaceMode->panel, target));
  CHECK_EQ(target, DS_TARGET_MIDI_CHANNEL);
  CHECK_EQ(engine->midiHarmonizer.channel, 2);
  CHECK_EQ(dsEngineParamSet(engine, DS_TARGET_MIDI_MAP, false, 7), DS_PARAM_READY);

  // One receiver pass sees both completed Note Ons before sensing the pad.
  linn::midiIn({0x90, 36, 100, 38, 100});
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 2);
  dsStockProductService();
  CHECK(dsSurfaceMode->midiInputQueue.count > 0);
  // A cell already through velocity sampling is dispatched before the next main-loop pass.
  linn::select(25, 1);
  dsSurfaceDown();
  linn::midiIn({0x90, 40, 100});
  dsStockModeScan(40);
  CHECK_EQ(engine->midiHarmonizer.channel, 3);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({36, 38}));
  CHECK(dsStockModeMidiNotePitches(3, 0x90) == std::vector<byte>({40}));
}

// TEST-009
TEST(ds_stock_music_harmonizer_parses_all_pitches_and_releases_timed_notes) {
  const byte routes[] = {1, 0};
  for (byte route : routes) {
    linn::reset(200);
    changeMidiIO(route);
    CHECK_EQ(host::pinState(36), route ? HIGH : LOW);
    CHECK(!Device.midiThrough);
    CHECK(dsStockProductBoot());
    dsStockModeSelect();
    dsStockModeScan(700);
    CHECK(dsSurfaceActive());
    if (!dsSurfaceActive()) return;

    DsMode& mode = *dsSurfaceMode;
    DsEngine& engine = *mode.engine;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_MAP, false, 9), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_CHANNEL, false, 16), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DURATION, false, 3), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 70), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 5), DS_PARAM_READY);

    auto play = [&](byte pitch, int mapped) {
      host::clearSerialOutput();
      const byte channel = pitch & 15;
      const byte on = 0x90 | channel;
      const byte off = 0x80 | channel;
      const byte inputVelocity = pitch ? pitch : 127;
      linn::midiIn({on, pitch, 0xf8, inputVelocity});
      dsStockModeScan(24, 500);
      std::vector<byte> output;
      const bool sounding = mapped >= 0 && mapped <= 127;
      if (sounding) output = {0x9f, (byte)mapped, 88};
      CHECK(host::serialOutput() == output);
      CHECK_EQ(engine.runtime.notes.activeCount, sounding ? 1 : 0);

      // Running-status velocity zero and explicit Note Off preserve the authored duration.
      linn::midiIn({pitch, 0, off, pitch, 64});
      CHECK_EQ(mode.midiInputQueue.count, 0);
      dsStockModeScan(16, 500);
      CHECK(host::serialOutput() == output);
      CHECK_EQ(engine.runtime.notes.activeCount, sounding ? 1 : 0);
      dsStockModeScan(55);
      if (sounding) output.insert(output.end(), {0x8f, (byte)mapped, 0});
      CHECK(host::serialOutput() == output);
      CHECK_EQ(engine.runtime.notes.activeCount, 0);
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    };

    for (byte pitch = 0; pitch < 128; ++pitch) play(pitch, pitch);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_OCTAVE, false, -1), DS_PARAM_READY);
    play(11, -1);
    play(12, 0);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_OCTAVE, false, 1), DS_PARAM_READY);
    play(115, 127);
    play(116, 128);
  }
}

// TEST-010
TEST(ds_stock_mode_queued_release_is_captured_across_settings) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  linn::select(4, 7);
  cellTouched(touchedCell);
  dsSurfaceDown();
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 1);
  CHECK_EQ(dsSurfaceMode->grid->owner[3 * 8 + 7], 0);
  displayMode = displayPerSplit;
  handleTouchRelease();
  CHECK_EQ(dsSurfaceMode->midiInputQueue.count, 2);
  dsStockModeScan(16);
  CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 4);
  CHECK(!dsSurfaceOwns(4, 7));
}

// TEST-010
TEST(ds_stock_mode_queued_strip_handoff_uses_the_captured_position) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;

  uint32_t now = micros();
  uint32_t ms = millis();
  DsTouchEvent touch = {now, ms, 1000, 18, 1, DS_TOUCH_DOWN};
  CHECK(dsStockCaptureTouch(touch));
  touch = {now, ms, 1300, 19, 1, DS_TOUCH_DOWN};
  CHECK(dsStockCaptureTouch(touch));
  touch = {now, ms, 0, 18, 1, DS_TOUCH_UP};
  CHECK(dsStockCaptureTouch(touch));
  cell(19, 1).currentCalibratedX = 3500;
  dsStockModeScan(12);
  CHECK(mode.panel->stripActive);
  CHECK_EQ(mode.panel->stripOwner, 19);
  CHECK_EQ(mode.panel->stripPosition, 1300);
}

// TEST-007
TEST(ds_stock_music_notes_queues_four_full_patterns_and_plays_edited_step_49) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsSeqTrack& track = engine.tracks[0].sequence;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1, false, 7), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1, false, 5), DS_PARAM_READY);
  dsStockModeTap(16, 0);
  dsStockModeScan(40);
  CHECK_EQ(dsSurfaceMode->grid->view, DS_GRID_SEQUENCE);
  for (byte pattern = 0; pattern < 4; ++pattern) {
    dsStockModeTap(14, 7 - pattern);
    dsStockModeScan(40);
    CHECK_EQ(track.cursor.activePattern, pattern);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1, false, 16), DS_PARAM_READY);
    dsStockModeTap(1 + pattern, 7);
    dsStockModeScan(40);
    CHECK_EQ(track.rows[pattern][0], 1u << pattern);
  }
  dsStockModeTap(14, 7);
  dsStockModeScan(40);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANGE_1, false, 2), DS_PARAM_READY);

  auto playPhrase = [&](byte lastPitch) {
    host::clearSerialOutput();
    linn::midiIn({0xfa, 0xf8});
    dsStockModeScan(20);
    for (byte pattern = 0; pattern < 4; ++pattern) {
      for (byte step = 1; step <= 16; ++step) {
        if (pattern || step != 1)
          for (byte edge = 0; edge < 6; ++edge) {
            linn::midiIn({0xf8});
            dsStockModeScan(20);
          }
        CHECK_EQ(track.cursor.activePattern, pattern);
        CHECK_EQ(track.cursor.position, step);
        if (pattern < 3 && step == 4) {
          dsStockModeTap(14, 6 - pattern);
          dsStockModeScan(20);
          CHECK_EQ(track.cursor.activePattern, pattern);
          CHECK_EQ(track.cursor.queuedPattern, pattern + 1);
        }
      }
    }
    linn::midiIn({0xfc});
    dsStockModeScan(48);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    const auto& wire = host::serialOutput();
    std::vector<byte> noteOns;
    CHECK_EQ(wire.size(), 24u);
    for (size_t i = 0; i + 2 < wire.size(); i += 3)
      if (wire[i] == 0x90 && wire[i + 2]) noteOns.push_back(wire[i + 1]);
    const std::vector<byte> expected = {36, 37, 38, lastPitch};
    CHECK(noteOns == expected);
  };

  playPhrase(39);
  dsStockModeTap(5, 7);
  dsStockModeScan(40);
  CHECK_EQ(track.rows[3][0], 1u << 4);
  for (byte tap = 0; tap < 2; ++tap) {
    dsStockModeTap(14, 7);
    dsStockModeScan(40);
  }
  CHECK_EQ(track.cursor.activePattern, 0);
  playPhrase(40);
}

// TEST-007
TEST(ds_stock_music_notes_keeps_three_independent_tracks_in_time) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;

  const byte lengths[] = {3, 2, 4};
  const byte divisions[] = {6, 7, 8}; // 12, 16 and 24 pulses per step.
  const byte durations[] = {2, 3, 4}; // 3, 4 and 6 pulses per note.
  const uint16_t masks[][4] = {{1, 2, 4, 0}, {16, 0, 0, 0}, {256, 512, 1024, 2048}};
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + offset, false, 7), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1 + offset, false, lengths[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1 + offset, false, divisions[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1 + offset, false, durations[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1 + offset, false, 5), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANNEL_1 + offset, false, track + 2), DS_PARAM_READY);
    for (byte step = 0; step < lengths[track]; ++step)
      engine.tracks[track].sequence.rows[0][step] = masks[track][step];
  }

  host::clearSerialOutput();
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(20);
  for (byte edge = 1; edge <= 24; ++edge) {
    linn::midiIn({0xf8});
    dsStockModeScan(20);
  }
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 2);
  CHECK_EQ(engine.tracks[1].sequence.cursor.position, 2);
  CHECK_EQ(engine.tracks[2].sequence.cursor.position, 3);
  linn::midiIn({0xfc});
  dsStockModeScan(20);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  const std::vector<byte> expected = {
    0x91, 36, 88, 0x92, 40, 88, 0x93, 44, 88, // pulse 0
    0x81, 36, 0, 0x82, 40, 0, 0x83, 44, 0,    // pulses 3, 4, 6
    0x91, 37, 88, 0x81, 37, 0,                // pulses 12, 15
    0x91, 38, 88, 0x93, 45, 88,               // pulse 24
    0x81, 38, 0, 0x83, 45, 0,                 // pulses 27, 30
    0x92, 40, 88,                              // pulse 32
    0x82, 40, 0, 0x91, 36, 88,                // pulse 36
    0x81, 36, 0,                               // pulse 39
    0x91, 37, 88, 0x93, 46, 88,               // pulse 48
    0x83, 46, 0, 0x81, 37, 0                  // Stop
  };
  CHECK(host::serialOutput() == expected);
}

// TEST-007
TEST(ds_stock_music_notes_dispatches_all_four_pools_with_reference_draw_order) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + DS_TARGET_SEQ_STRIDE, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 2 * DS_TARGET_SEQ_STRIDE, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1, false, 9), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_POLYPHONY_1, false, 2), DS_PARAM_READY);
  engine.tracks[0].sequence.rows[0][0] = 0x889;

  struct Draws { byte probability; std::vector<byte> widths; } draws = {1, {}};
  engine.randomContext = &draws;
  engine.randomDraw = [](void* context, byte width) -> byte {
    Draws& draw = *(Draws*)context;
    draw.widths.push_back(width);
    // The pinned sequence fixture uses the maximum on odd shuffle ranges
    // and 1 on even ones, with a separate probability draw before the pool.
    return width == 100 ? draw.probability : width % 2 ? width : 1;
  };
  // Rows for mask 2185 and polyphony 2 in the pinned sequence fixture.
  const std::vector<byte> pitches[] = {{36}, {36, 39}, {47, 43}, {39, 47}};
  auto checkPool = [&](const std::vector<byte>& ons, const std::vector<byte>& widths) {
    host::clearSerialOutput();
    draws.widths.clear();
    linn::midiIn({0xfa, 0xf8});
    dsStockModeScan(20);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    CHECK(dsStockModeMidiNotePitches(1, 0x90) == ons);
    CHECK(draws.widths == widths);
    linn::midiIn({0xfc});
    dsStockModeScan(70);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    CHECK_EQ(engine.runtime.notes.activeCount, 0);
    const std::vector<byte> offs(ons.rbegin(), ons.rend());
    CHECK(dsStockModeMidiNotePitches(1, 0x80) == offs);
  };
  for (byte pool = 1; pool <= 4; ++pool) {
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1, false, pool), DS_PARAM_READY);
    if (pool < 4) checkPool(pitches[pool - 1], {100});
    else checkPool(pitches[pool - 1], {100, 4, 3, 2});
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_PROBABILITY_1, false, 75), DS_PARAM_READY);
  draws.probability = 93;
  checkPool({}, {100});
}

// TEST-007
TEST(ds_stock_music_notes_panel_triggers_only_the_selected_track) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + offset, false, 9), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1 + offset, false, 6), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1 + offset, false, 2), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1 + offset, false, 5), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANNEL_1 + offset, false, track + 2), DS_PARAM_READY);
    for (byte step = 0; step < 4; ++step)
      engine.tracks[track].sequence.rows[0][step] = 1u << (track * 4 + step);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_START_ON_1 + DS_TARGET_SEQ_STRIDE, false, 6), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_START_ON_1 + 2 * DS_TARGET_SEQ_STRIDE, false, 5), DS_PARAM_READY);
  dsStockModeTap(20, 3);
  CHECK_EQ(mode.panel->page, DS_PAGE_SEQ2);
  const uint16_t start = DS_TARGET_SEQ_START_1 + DS_TARGET_SEQ_STRIDE;
  for (byte index = 0; index < dsPanelTargetCount(mode.panel->page); ++index) {
    uint16_t target = 0;
    if (dsPanelTargetAt(mode.panel->page, index, target) && target == start) {
      mode.panel->selection[DS_PAGE_SEQ2] = index;
      break;
    }
  }
  uint16_t target = 0;
  CHECK(dsPanelCurrentTarget(*mode.panel, target));
  CHECK_EQ(target, start);
  host::clearSerialOutput();
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(20);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({36}));
  CHECK(dsStockModeMidiNotePitches(3, 0x90).empty());
  CHECK(dsStockModeMidiNotePitches(4, 0x90) == std::vector<byte>({44}));
  CHECK(!engine.tracks[1].sequence.cursor.playing);
  host::clearSerialOutput();

  dsStockModeTap(25, 1);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK(engine.tracks[1].sequence.cursor.playing);
  dsStockModeRunToExternalPulse(engine, 13);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({37}));
  CHECK(dsStockModeMidiNotePitches(3, 0x90) == std::vector<byte>({40}));
  CHECK(dsStockModeMidiNotePitches(4, 0x90) == std::vector<byte>({45}));
  CHECK_EQ(engine.tracks[1].sequence.cursor.position, 1);
  host::clearSerialOutput();

  dsStockModeTap(23, 2);
  CHECK(dsPanelCurrentTarget(*mode.panel, target));
  CHECK_EQ(target, DS_TARGET_SEQ_RESET_1 + DS_TARGET_SEQ_STRIDE);
  dsStockModeTap(25, 1);
  CHECK_EQ(mode.rotationFeedback, DS_PANEL_APPLIED);
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 2);
  CHECK_EQ(engine.tracks[1].sequence.cursor.position, 0);
  CHECK_EQ(engine.tracks[2].sequence.cursor.position, 2);
  dsStockModeRunToExternalPulse(engine, 25);
  CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({38}));
  CHECK(dsStockModeMidiNotePitches(3, 0x90) == std::vector<byte>({40}));
  CHECK(dsStockModeMidiNotePitches(4, 0x90) == std::vector<byte>({46}));
  linn::midiIn({0xfc});
  dsStockModeScan(70);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
}

static void dsStockModeFile(byte action) {
  dsStockModeTap(17, 0);
  for (byte i = 0; i < action; ++i) dsStockModeTap(23, 2);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
}

// TEST-007
TEST(ds_stock_music_notes_replays_mapped_swing_after_cold_reload) {
  constexpr byte scale = 2, degree = 4, tonic = 9, column = 7;
  byte pitches[26] = {};
  FILE* file = std::fopen("tests/fixtures/dreamsequence/maps.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  byte cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int s, d, t, custom, map, note, octave, pitch;
    if (std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d", &s, &d, &t, &custom, &map, &note, &octave, &pitch) != 8 ||
        s != scale || d != degree || t != tonic || custom != 1 || note != column || octave != 0) continue;
    CHECK(map >= 1 && map <= 25);
    CHECK(pitch >= -36 && pitch <= 91);
    if (map >= 1 && map <= 25) {
      pitches[map] = pitch + 36;
      ++cases;
    }
  }
  std::fclose(file);
  CHECK_EQ(cases, 25);
  if (cases != 25) return;

  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, scale), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, tonic), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_MUTE, false, 2), DS_PARAM_READY);
  engine.chord.steps[0][0] = degree;
  CHECK_EQ(dsStockSongEditChord(dsStockProduct.records, scale, 0, degree, 0, 1, 1ul | (1ul << 7) | (1ul << 16)),
           DS_STOCK_EDIT_CHANGED);
  for (byte i = 1; i <= 8; ++i)
    CHECK(dsEngineSetScaleMask(engine, scale, i, 1u | (1u << i)));
  const byte division[] = {6, 7, 8}; // 12, 16 and 24 pulses.
  const byte duration[] = {2, 3, 4}; // 3, 4 and 6 pulses.
  const byte swing[] = {75, 63, 50};
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1 + offset, false, 4), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1 + offset, false, division[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1 + offset, false, duration[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_SWING_1 + offset, false, swing[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1 + offset, false, 5), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANNEL_1 + offset, false, track + 2), DS_PARAM_READY);
    for (byte step = 0; step < 4; ++step)
      engine.tracks[track].sequence.rows[0][step] = 1u << (column - 1);
  }

  auto setMaps = [&](byte first, byte second, byte third) {
    const byte maps[] = {first, second, third};
    for (byte track = 0; track < 3; ++track)
      CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + track * DS_TARGET_SEQ_STRIDE,
                false, maps[track]), DS_PARAM_READY);
  };
  auto start = []() {
    host::clearSerialOutput();
    linn::midiIn({0xfa, 0xf8});
    dsStockModeScan(20);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  };
  auto stop = []() {
    linn::midiIn({0xfc});
    dsStockModeScan(70);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    CHECK(!dsSurfaceMode->asyncEngine->runtime.midiClock);
  };
  for (byte map = 1; map <= 25; map += 3) {
    const byte second = std::min<byte>(map + 1, 25);
    const byte third = std::min<byte>(map + 2, 25);
    setMaps(map, second, third);
    start();
    CHECK(dsStockModeMidiNotePitches(2, 0x90) == std::vector<byte>({pitches[map]}));
    CHECK(dsStockModeMidiNotePitches(3, 0x90) == std::vector<byte>({pitches[second]}));
    CHECK(dsStockModeMidiNotePitches(4, 0x90) == std::vector<byte>({pitches[third]}));
    stop();
  }

  // Extended chords, plain custom masks and transposed custom masks occur
  // on three separate channels, with distinct timing after the first onset.
  const byte a = pitches[3], b = pitches[16], c = pitches[25];
  const struct { byte pulse, status, pitch; } expected[] = {
    {0, 0x91, a}, {0, 0x92, b}, {0, 0x93, c},
    {3, 0x81, a}, {4, 0x82, b}, {6, 0x83, c},
    {18, 0x91, a}, {20, 0x92, b}, {21, 0x81, a},
    {24, 0x82, b}, {24, 0x91, a}, {24, 0x93, c},
    {27, 0x81, a}, {30, 0x83, c}, {32, 0x92, b}, {36, 0x82, b},
    {42, 0x91, a}, {45, 0x81, a}, {48, 0x91, a}, {48, 0x93, c},
    {255, 0x83, c}, {255, 0x81, a} // Stop
  };
  auto checkTrace = [&]() {
    size_t next = 0;
    auto checkThroughPulse = [&](byte pulse) {
      const auto& wire = host::serialOutput();
      while (next < sizeof(expected) / sizeof(expected[0]) && expected[next].pulse <= pulse) {
        const size_t offset = next * 3;
        if (offset + 3 <= wire.size()) {
          CHECK_EQ(wire[offset], expected[next].status);
          CHECK_EQ(wire[offset + 1], expected[next].pitch);
          CHECK_EQ(wire[offset + 2], expected[next].status >= 0x90 ? 88 : 0);
        }
        ++next;
      }
      CHECK_EQ(wire.size(), next * 3);
    };
    start();
    checkThroughPulse(1);
    for (byte edge = 1; edge <= 24; ++edge) {
      linn::midiIn({0xf8});
      dsStockModeScan(20);
      checkThroughPulse(2 * edge + 1);
    }
    stop();
    checkThroughPulse(255);
  };
  setMaps(3, 16, 25);
  checkTrace();
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeFile(4);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  checkTrace();
}

// TEST-010
TEST(ds_stock_surface_deferred_stages_every_editable_field_in_one_hold) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  if (!mode.deferredPanel) { CHECK(mode.deferredPanel); return; }
  DsPanelDeferredSession& session = *mode.deferredPanel;
  const double tempo = mode.engine->runtime.clock.tempo;
  const byte channel = mode.engine->chord.channel;
  const auto lfoRate = mode.engine->lfos[0].rateMilliHz;
  for (byte bus = 0; bus < 4; ++bus)
    CHECK_EQ(dsPanelBusApplyValue(*mode.engine, DS_PANEL_BUS_TARGET_BASE + bus * DS_PANEL_BUS_FIELDS + 2, 30 + 5 * bus),
             DS_PANEL_APPLIED);

  linn::press(17, 0, 2000, 2000, 600);
  for (byte page = DS_PAGE_SONG; page <= DS_PAGE_MOD; ++page) {
    dsStockModeTap(17 + page, 3);
    CHECK_EQ(mode.panel->page, page);
    for (byte index = 0, count = dsPanelTargetCount(page); index < count; ++index) {
      CHECK_EQ(mode.panel->selection[page], index);
      uint16_t target = 0;
      CHECK(dsPanelTargetAt(page, index, target));
      byte track = 0;
      DsSeqSignal signal = DS_SEQ_TRIGGER_START;
      bool generator = target == DS_TARGET_CHORD_GENERATE || target == DS_TARGET_SEQ_GENERATE ||
        target == DS_TARGET_GENERATE;
      bool editable = !generator && !dsEngineTriggerTarget(target, track, signal) && !dsSurfaceShuffleTarget(target);
      dsStockModeTap(25, 1);
      const bool staged = dsPanelDeferredHas(session.pending, page, index);
      if (staged != editable) std::printf("Deferred page %u field %u target %u\n", page, index, target);
      CHECK_EQ(staged, editable);
      if (index + 1 < count) dsStockModeTap(23, 2);
    }
  }
  CHECK_EQ(session.pending.count, 224);
  CHECK_EQ(mode.engine->runtime.clock.tempo, tempo);
  CHECK_EQ(mode.engine->chord.channel, channel);
  CHECK_EQ(mode.engine->lfos[0].rateMilliHz, lfoRate);
  CHECK_EQ(dsFileActionsStart(mode, DS_FILE_SAVE, 0), DS_PANEL_BUSY);

  linn::release(17, 0);
  dsStockModeScan(500);
  if (session.state != DS_DEFER_SESSION_FINISHED)
    std::printf("Deferred commit stopped at status %u, slot %u, applied %u\n",
                session.commit.status, session.commit.cursor, session.commit.applied);
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK_EQ(session.commit.applied, 224);
  CHECK_EQ(session.pending.count, 0);
  CHECK_EQ(mode.engine->runtime.clock.tempo, tempo + 1);
  CHECK_EQ(mode.engine->chord.channel, channel + 1);
  CHECK_EQ(mode.engine->lfos[0].rateMilliHz, lfoRate + 10);
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  DsMemorySource saved = {};
  CHECK(dsStockLibrarySong(dsStockProduct.library, 0, saved));
  CHECK(saved.bytes && saved.length);
}

static std::vector<byte> dsStockSerialExchange(const std::vector<byte>& input) {
  host::clearSerialOutput();
  host::feedSerial(input.data(), input.size());
  for (byte i = 0; i < 32; ++i) {
    host::advanceMicros(500);
    handleSerialIO();
  }
  return host::serialOutput();
}

// TEST-011
TEST(ds_stock_backup_serial_exports_committed_objects) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeTap(3, 7);
  dsStockModeFile(3);
  DsMemorySource slot;
  CHECK(dsStockLibrarySong(dsStockProduct.library, 0, slot));
  CHECK(slot.bytes && slot.length > 96);
  if (!slot.bytes) return;
  const std::vector<byte> song(slot.bytes, slot.bytes + slot.length);
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
  switchSerialMode(true);
  waitingForCommands = true;

  std::vector<byte> probe = {'d'};
  probe.insert(probe.end(), countDownCode, countDownCode + countDownLength);
  const char capability[] = "DSB-LDSQ-LIB\x01";
  std::vector<byte> hello(capability, capability + sizeof(capability) - 1);
  hello.insert(hello.end(), linnGoCode, linnGoCode + strlen(linnGoCode));
  const auto reported = dsStockSerialExchange(probe);
  CHECK(reported == hello);
  if (reported != hello) return;

  const std::vector<byte> ack = {'A', 'C', 'K', '\n'};
  std::vector<byte> sent = dsStockSerialExchange({'B', 0});
  CHECK_EQ(sent.size(), 100u);
  if (sent.size() != 100) return;
  CHECK_EQ(dsStoreGet32(sent.data()), song.size());
  sent.erase(sent.begin(), sent.begin() + 4);
  for (size_t offset = 0; offset < song.size();) {
    size_t n = min((size_t)96, song.size() - offset);
    CHECK(sent == std::vector<byte>(song.begin() + offset, song.begin() + offset + n));
    std::vector<byte> crc = dsStockSerialExchange({'c'});
    CHECK_EQ(crc.size(), 4u);
    if (crc.size() != 4) return;
    CHECK_EQ(dsStoreGet32(crc.data()), (uint32_t)~dsStoreCrc(0xffffffffu, sent.data(), n));
    if (!offset) {
      CHECK(dsStockSerialExchange({'w'}) == sent);
      CHECK(dsStockSerialExchange({'c'}) == crc);
    }
    sent = dsStockSerialExchange({'o'});
    offset += n;
  }
  CHECK(sent == ack);
  const std::vector<byte> empty = {0, 0, 0, 0, 'A', 'C', 'K', '\n'};
  CHECK(dsStockSerialExchange({'B', 4}) == empty);
  std::vector<byte> globals = dsStockSerialExchange({'B', 5});
  CHECK_EQ(globals.size(), sizeof(DsStockLibraryPreferences) + 4);
  if (globals.size() >= 4) CHECK_EQ(dsStoreGet32(globals.data()), sizeof(DsStockLibraryPreferences));
  CHECK_EQ(dsStockSerialExchange({'c'}).size(), 4u);
  CHECK(dsStockSerialExchange({'o'}) == ack);

  CHECK_EQ(dsStockSerialExchange({'B', 0}).size(), 100u);
  host::advanceMicros(2100000);
  const std::vector<byte> countdown(countDownCode, countDownCode + countDownLength);
  const std::vector<byte> banner(linnGoCode, linnGoCode + strlen(linnGoCode));
  CHECK(dsStockSerialExchange(countdown) == banner);
  CHECK(dsStockSerialExchange({'B', 4}) == empty);
  switchSerialMode(false);
}

// TEST-011
TEST(ds_stock_restore_serial_validates_before_replacing_slot) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  dsStockModeTap(3, 7);
  dsStockModeFile(3);
  DsStockProduct& product = dsStockProduct;
  DsMemorySource saved = {};
  CHECK(dsStockLibrarySong(product.library, 0, saved));
  CHECK(saved.bytes && saved.length > 96);
  if (!saved.bytes) return;
  const std::vector<byte> first(saved.bytes, saved.bytes + saved.length);
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
  switchSerialMode(true);
  waitingForCommands = true;

  const std::vector<byte> ack = {'A', 'C', 'K', '\n'};
  std::vector<byte> start = {'U', 0, 0, 0, 0, 0};
  dsStorePut32(start.data() + 2, first.size());
  const auto ready = dsStockSerialExchange(start);
  CHECK(ready == ack);
  if (ready != ack) return;

  std::vector<byte> bad = first;
  bad[DS_STOCK_HEADER_BYTES + 4] = 255;
  dsStorePut32(bad.data() + bad.size() - 4, ~dsStoreCrc(0xffffffffu, bad.data(), bad.size() - 4));
  for (size_t offset = 0; offset < bad.size();) {
    size_t n = min((size_t)96, bad.size() - offset);
    CHECK(dsStockSerialExchange({bad.begin() + offset, bad.begin() + offset + n}) == std::vector<byte>{'c'});
    std::vector<byte> checksum(4);
    dsStorePut32(checksum.data(), ~dsStoreCrc(0xffffffffu, bad.data() + offset, n));
    auto answer = dsStockSerialExchange(checksum);
    CHECK(!answer.empty() && answer[0] == 'o');
    offset += n;
  }
  const std::vector<byte> invalid = {'I', 'N', 'V', '\n'};
  std::vector<byte> outcome;
  for (uint16_t i = 0; i < 128 && outcome.empty(); ++i) outcome = dsStockSerialExchange({});
  CHECK(outcome == invalid);
  CHECK(dsStockLibrarySong(product.library, 0, saved));
  CHECK(saved.bytes && saved.length == first.size() && !memcmp(saved.bytes, first.data(), first.size()));
  CHECK(dsOrdinaryMappingsAvailable());
  switchSerialMode(false);
}

// TEST-011
TEST(ds_stock_restore_serial_replays_after_disconnect_or_lost_ack) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeTap(3, 7);
  dsStockModeFile(3);
  DsStockProduct& product = dsStockProduct;
  DsMemorySource slot = {};
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  if (!slot.bytes) return;
  const std::vector<byte> original(slot.bytes, slot.bytes + slot.length);
  std::vector<byte> replacement = original;
  replacement[DS_STOCK_HEADER_BYTES + 4] = 4;
  dsStorePut32(replacement.data() + replacement.size() - 4,
               ~dsStoreCrc(0xffffffffu, replacement.data(), replacement.size() - 4));
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
  switchSerialMode(true);
  waitingForCommands = true;

  std::vector<byte> start = {'U', 0, 0, 0, 0, 0};
  dsStorePut32(start.data() + 2, replacement.size());
  const std::vector<byte> ack = {'A', 'C', 'K', '\n'};
  auto sendBatch = [&](size_t offset) {
    size_t length = min((size_t)96, replacement.size() - offset);
    CHECK(dsStockSerialExchange({replacement.begin() + offset, replacement.begin() + offset + length}) ==
          std::vector<byte>{'c'});
    std::vector<byte> crc(4);
    dsStorePut32(crc.data(), ~dsStoreCrc(0xffffffffu, replacement.data() + offset, length));
    CHECK(dsStockSerialExchange(crc) == std::vector<byte>{'o'});
    return length;
  };
  CHECK(dsStockSerialExchange(start) == ack);
  for (size_t offset = 0; offset < 288;) offset += sendBatch(offset);
  CHECK(product.library.busy);
  host::advanceMicros(2100000);
  const std::vector<byte> countdown(countDownCode, countDownCode + countDownLength);
  const std::vector<byte> banner(linnGoCode, linnGoCode + strlen(linnGoCode));
  CHECK(dsStockSerialExchange(countdown) == banner);
  CHECK(!product.library.busy);
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  CHECK(slot.length == original.size() && !memcmp(slot.bytes, original.data(), original.size()));

  CHECK(dsStockSerialExchange(start) == ack);
  for (size_t offset = 0; offset < replacement.size();) offset += sendBatch(offset);
  for (uint16_t i = 0; i < 1024 && product.library.busy; ++i) {
    handleSerialIO();
    host::advanceMicros(500);
  }
  CHECK_EQ(product.files.file.status, DS_STOCK_FILE_DONE);
  CHECK_EQ(dsStockSerial.phase, DS_STOCK_SERIAL_RESTORE_RELEASE);
  const std::vector<byte> preserved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);

  linn::reset(200);
  memcpy(dueFlashStorage.storage, preserved.data(), preserved.size());
  CHECK(dsStockProductBoot());
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  CHECK(slot.length == replacement.size() && !memcmp(slot.bytes, replacement.data(), replacement.size()));
  switchSerialMode(true);
  CHECK(dsStockSerialExchange(countdown) == banner);
  CHECK(dsStockSerialExchange(start) == ack);
  for (size_t offset = 0; offset < replacement.size();) offset += sendBatch(offset);
  std::vector<byte> outcome;
  for (uint16_t i = 0; i < 128 && outcome.empty(); ++i) outcome = dsStockSerialExchange({});
  CHECK(outcome == ack);
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  CHECK(slot.length == replacement.size() && !memcmp(slot.bytes, replacement.data(), replacement.size()));
  CHECK(dsOrdinaryMappingsAvailable());

  dsStorePut32(start.data() + 2, 0);
  CHECK(dsStockSerialExchange(start) == ack);
  outcome.clear();
  for (uint16_t i = 0; i < 128 && outcome.empty(); ++i) outcome = dsStockSerialExchange({});
  CHECK(outcome == ack);
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  CHECK(!slot.bytes && !slot.length);
  CHECK(dsOrdinaryMappingsAvailable());
  switchSerialMode(false);
}

// TEST-010
TEST(ds_stock_mode_file_saves_and_loads_template_with_slot_controls) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  dsStockModeTap(3, 7);
  CHECK_EQ(engine.chord.steps[0][0], 3);
  dsStockModeTap(25, 3);
  for (byte action = 0; action < 3; ++action) dsStockModeTap(23, 2);
  for (byte slot = 0; slot < DS_STOCK_SONG_SLOTS; ++slot) dsStockModeTap(25, 1);
  CHECK_EQ(mode.panel->fileSlot, DS_STOCK_TEMPLATE_SLOT);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, engine, readout));
  CHECK_EQ(strcmp(readout.label, "SAVE TEMPLATE"), 0);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  DsMemorySource saved = {};
  CHECK(dsStockLibrarySong(dsStockProduct.library, DS_STOCK_TEMPLATE_SLOT, saved));
  CHECK(saved.bytes && saved.length);
  if (!saved.bytes) return;

  dsStockModeTap(4, 7);
  CHECK_EQ(engine.chord.steps[0][0], 4);
  dsStockModeTap(23, 2);
  CHECK(dsPanelDescribe(*mode.panel, engine, readout));
  CHECK_EQ(strcmp(readout.label, "LOAD TEMPLATE"), 0);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK_EQ(engine.chord.steps[0][0], 3);
}

// TEST-010
TEST(ds_stock_mode_file_startup_template_is_saved_and_recalled) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  DsStockProduct& product = dsStockProduct;
  dsStockModeTap(3, 7);
  dsStockModeTap(25, 3);
  for (byte action = 0; action < 3; ++action) dsStockModeTap(23, 2);
  for (byte slot = 0; slot < DS_STOCK_SONG_SLOTS; ++slot) dsStockModeTap(25, 1);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(product.mode), DS_FILE_DONE);

  for (byte action = 0; action < 3; ++action) dsStockModeTap(23, 2);
  DsPanelReadout setting;
  CHECK(dsPanelDescribe(*product.mode.panel, *product.mode.engine, setting));
  CHECK_EQ(strcmp(setting.label, "STARTUP SONG"), 0);
  if (strcmp(setting.label, "STARTUP SONG")) return;
  CHECK_EQ(strcmp(setting.value, "BLANK"), 0);
  dsStockModeTap(25, 1);
  CHECK(dsPanelDescribe(*product.mode.panel, *product.mode.engine, setting));
  CHECK_EQ(strcmp(setting.value, "LAST SAVED"), 0);
  dsStockModeTap(25, 1);
  CHECK(dsPanelDescribe(*product.mode.panel, *product.mode.engine, setting));
  CHECK_EQ(strcmp(setting.value, "TEMPLATE"), 0);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK_EQ(dsFileActionsProgress(product.mode), DS_FILE_DONE);

  DsStockLibraryPreferences preferences;
  DsMemorySource masks = {};
  CHECK(dsStockLibraryGlobals(product.library, preferences, masks));
  CHECK_EQ(preferences.startup, 3);

  const std::vector<byte> saved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, saved.data(), saved.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (dsSurfaceActive()) CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 3);
}

// TEST-005
TEST(ds_stock_mode_unsaved_song_stays_active_until_exit_is_resolved) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  dsStockModeTap(3, 7);
  dsStockModeFile(3);
  DsStockProduct& product = dsStockProduct;
  DsMemorySource original = {};
  CHECK(dsStockLibrarySong(product.library, 0, original));
  if (!original.bytes) return;
  const std::vector<byte> first(original.bytes, original.bytes + original.length);

  dsStockModeTap(4, 7);
  dsStockModeSelect();
  dsStockModeScan(340);
  CHECK(dsSurfaceActive());
  CHECK(!dsOrdinaryMappingsAvailable());
  if (!dsSurfaceActive()) return;
  DsMode& mode = product.mode;
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_CHOOSE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 4);

  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "UNSAVED SONG"));
  CHECK_EQ(getLedColor(17, 0, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(20, 0, LED_LAYER_MAIN), COLOR_RED);
  CHECK_EQ(getLedColor(23, 0, LED_LAYER_MAIN), COLOR_GREEN);

  dsStockModeTap(5, 7);  // A modal pad press must not edit the chord.
  dsStockModeTap(17, 0);
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_IDLE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 4);

  dsStockModeSelect();
  dsStockModeScan(200);
  dueFlashStorage.failWriteAfter(0, 13);
  dsStockModeTap(23, 0);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "SAVE SONG 1"));
  dsStockModeTap(23, 0);
  dsStockModeScan(300);
  CHECK(dsSurfaceActive());
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_CHOOSE);
  CHECK_EQ(mode.engine->chord.steps[0][0], 4);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "SAVE FAILED"));
  CHECK(dsStockLibrarySong(product.library, 0, original));
  CHECK(original.bytes && original.length == first.size() && !memcmp(original.bytes, first.data(), first.size()));

  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(350);
  CHECK(dsOrdinaryMappingsAvailable());
  if (!dsOrdinaryMappingsAvailable()) return;
  DsMemorySource saved = {};
  CHECK(dsStockLibrarySong(product.library, 0, saved));
  CHECK(saved.bytes && saved.length == first.size() && memcmp(saved.bytes, first.data(), first.size()));
  if (!saved.bytes) return;
  const std::vector<byte> second(saved.bytes, saved.bytes + saved.length);

  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeFile(4);
  CHECK_EQ(mode.engine->chord.steps[0][0], 4);
  dsStockModeTap(5, 7);
  dsStockModeSelect();
  dsStockModeScan(200);
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_CHOOSE);
  dsStockModeTap(20, 0);
  dsStockModeScan(200);
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(dsStockLibrarySong(product.library, 0, saved));
  CHECK(saved.bytes && saved.length == second.size() && !memcmp(saved.bytes, second.data(), second.size()));
}

// TEST-010
TEST(ds_stock_mode_file_new_keeps_library_and_resolves_dirty_song) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  DsStockProduct& product = dsStockProduct;
  DsMode& mode = product.mode;
  dsStockModeTap(4, 7);
  dsStockModeFile(3);
  DsMemorySource slot = {};
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  if (!slot.bytes) return;
  const std::vector<byte> saved(slot.bytes, slot.bytes + slot.length);

  // Set Last Saved first, so starting New must bypass the normal recall.
  for (byte i = 0; i < 3; ++i) dsStockModeTap(23, 2);
  dsStockModeTap(25, 1);
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(24);
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  CHECK(dsStockLibraryGlobals(product.library, preferences, masks));
  CHECK_EQ(preferences.startup, DS_STOCK_STARTUP_LAST);

  dsStockModeTap(3, 7);
  dsStockModeTap(23, 2);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.label, "NEW SONG"));
  if (strcmp(readout.label, "NEW SONG")) return;
  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(170);
  CHECK(dsSurfaceActive());
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_CHOOSE);
  dsStockModeTap(17, 0);
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK(!strcmp(readout.value, "CANCELLED"));

  dsStockModeTap(23, 0);
  dsStockModeTap(23, 0);
  dsStockModeScan(170);
  CHECK_EQ(mode.panel->songExit, DS_SONG_EXIT_CHOOSE);
  dsStockModeTap(20, 0);
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  CHECK(!dsOrdinaryMappingsAvailable());
  if (!dsSurfaceActive()) return;
  CHECK_EQ(mode.engine->chord.steps[0][0], 0);
  CHECK_EQ(product.records.counts.events, 0);
  CHECK_EQ(product.records.counts.chords, 0);
  CHECK(dsStockLibrarySong(product.library, 0, slot));
  CHECK(slot.bytes && slot.length == saved.size() && !memcmp(slot.bytes, saved.data(), saved.size()));
  CHECK(dsStockLibraryGlobals(product.library, preferences, masks));
  CHECK_EQ(preferences.startup, DS_STOCK_STARTUP_LAST);
}

static void dsStockModePlayChord() {
  CHECK(dsSurfaceRequestStart(micros()));
  host::clearSerialOutput();
  dsStockModeScan(600);
  linn::drainMidi();
  const auto& midi = host::serialOutput();
  // Scale 1 degree 3 is E minor. The default register starts at MIDI 48.
  const byte chord[] = {0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88};
  CHECK(std::search(midi.begin(), midi.end(), chord, chord + sizeof(chord)) != midi.end());
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
}

// TEST-005
TEST(ds_stock_mode_selector_boot_saves_and_reloads_after_reset) {
  linn::reset(200);
  CHECK(!isMidiUsingDIN());
  CHECK(dsStockProductBoot());
  CHECK(dsModeSelectorAvailable());
  CHECK(dsOrdinaryMappingsAvailable());
  linn::press(5, 4, 2000, 2000, 600);
  const byte note = cell(5, 4).note;
  const byte channel = cell(5, 4).channel;
  CHECK(cell(5, 4).hasNote());
  linn::drainMidi();
  host::clearSerialOutput();
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  CHECK(dsFileActionsOwnsMode(*dsSurfaceMode));
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  const byte off[] = {(byte)(0x80 | (channel - 1)), note, 64};
  const auto& transitionMidi = host::serialOutput();
  CHECK(std::search(transitionMidi.begin(), transitionMidi.end(), off, off + sizeof(off)) != transitionMidi.end());
  linn::release(5, 4);

  dsStockModeTap(3, 7);
  CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 3);
  dsStockModePlayChord();
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(!dsSurfaceActive());
  linn::press(5, 4, 2000, 2000, 600);
  CHECK(cell(5, 4).hasNote());
  linn::release(5, 4);

  const std::vector<byte> preserved(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, preserved.data(), preserved.size());
  Global.midiIO = 0;
  applyMidiIo();
  CHECK(isMidiUsingDIN());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  CHECK(dsSurfaceMode->engine->chord.steps[0][0] != 3);
  dsStockModeFile(4);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 3);
  dsStockModePlayChord();
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(!dsSurfaceActive());

  linn::reset(128);
  CHECK(!dsStockProductBoot());
  CHECK(!dsModeSelectorAvailable());
  CHECK(dsOrdinaryMappingsAvailable());
}

// TEST-005, TEST-009
TEST(ds_stock_music_route_fences_live_notes_and_reopens_on_the_other_output) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  const std::vector<byte> chord = {48, 52, 55};
  const std::vector<byte> releases(chord.rbegin(), chord.rend());
  const bool routes[] = {false, true};
  for (bool din : routes) {
    dsStockModeTap(0, GLOBAL_SETTINGS_ROW);
    CHECK_EQ(displayMode, displayGlobal);
    dsStockModeTap(15, din ? 1 : 0);
    CHECK_EQ(isMidiUsingDIN(), din);
    CHECK_EQ(host::pinState(36), din ? LOW : HIGH);
    dsStockModeSelect();
    dsStockModeScan(700);
    CHECK(dsSurfaceActive());
    if (!dsSurfaceActive()) return;

    DsEngine& engine = *dsSurfaceMode->engine;
    engine.chord.steps[0][0] = 1;
    engine.chord.lengths[0] = 1;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 10), DS_PARAM_READY);
    dsStockModeFile(3);
    CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
    dsStockModeTap(17, 3);
    host::clearSerialOutput();
    dsStockModeTap(23, 0);
    for (unsigned scan = 0; scan < 600 && engine.runtime.notes.activeCount < chord.size(); ++scan)
      dsStockModeScan(1);
    dsStockModeScan(20);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    CHECK(dsStockModeMidiNotePitches(1, 0x90) == chord);
    CHECK(dsStockModeMidiNotePitches(1, 0x80).empty());

    dsStockModeTap(0, GLOBAL_SETTINGS_ROW);
    CHECK_EQ(displayMode, displayGlobal);
    dsStockModeTap(15, din ? 0 : 1);
    CHECK_EQ(isMidiUsingDIN(), din);
    CHECK_EQ(host::pinState(36), din ? LOW : HIGH);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    CHECK(dsStockModeMidiNotePitches(1, 0x80).empty());

    host::setSerialTransmitterBusy(true);
    dsStockModeSelect();
    for (unsigned scan = 0; scan < 1500 && dsStockProduct.mode.phase != DS_MODE_RESTORE_READY; ++scan)
      dsStockModeScan(1);
    CHECK_EQ(dsStockProduct.mode.phase, DS_MODE_RESTORE_READY);
    CHECK(!dsOrdinaryMappingsAvailable());
    CHECK_EQ(host::pinState(36), din ? LOW : HIGH);
    CHECK(dsStockModeMidiNotePitches(1, 0x80) == releases);
    dsStockModeTap(0, GLOBAL_SETTINGS_ROW);
    CHECK_EQ(displayMode, displayGlobal);
    dsStockModeTap(15, din ? 0 : 1);
    CHECK_EQ(isMidiUsingDIN(), din);
    CHECK_EQ(host::pinState(36), din ? LOW : HIGH);
    host::setSerialTransmitterBusy(false);
    dsStockModeScan(180);
    CHECK(dsOrdinaryMappingsAvailable());
    CHECK(!dsSurfaceActive());
    if (!dsOrdinaryMappingsAvailable()) return;
    CHECK_EQ(host::pinState(36), din ? LOW : HIGH);
    CHECK(dsStockModeMidiNotePitches(1, 0x90) == chord);
    CHECK(dsStockModeMidiNotePitches(1, 0x80) == releases);
    setDisplayMode(displayNormal);
  }
}

// TEST-005
TEST(ds_stock_mode_cold_recall_accepts_clock_output_event) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  DsStockProduct& product = dsStockProduct;
  DsStockFileSurface& files = product.files;
  DsEngine& engine = *product.mode.engine;
  DsEventRecord event;
  CHECK(dsEventDraftDefault(engine, DS_TARGET_MIDI_CLOCK_OUTPUT, false, event));
  event.value = 2;
  CHECK_EQ(dsStockSongEditEvent(product.records, engine, 64, 16, 15, &event), DS_STOCK_EDIT_CHANGED);
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(product.mode), DS_FILE_DONE);

  DsStockLibraryPreferences preferences = dsStockLibraryDefaults();
  preferences.startup = 2;
  preferences.lastSlot = 0;
  CHECK(dsStockLibraryGlobalsBegin(product.library, files.file, preferences, {}, engine));
  for (byte i = 0; i < 8 && product.library.busy; ++i)
    dsStockFileService(files.file, engine, product.records, files.image, files.scratch);
  CHECK_EQ(files.file.status, DS_STOCK_FILE_DONE);
  const std::vector<byte> persisted(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);

  linn::reset(200);
  memcpy(dueFlashStorage.storage, persisted.data(), persisted.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEventRecord restored;
  CHECK_EQ(dsStockSongReadEvent(&product.records, 64, 16, 15, restored), DS_EVENT_READY);
  CHECK_EQ(restored.target, DS_TARGET_MIDI_CLOCK_OUTPUT);
  CHECK_EQ(restored.value, 2);
}

TEST(ds_stock_mode_arranger_copies_occurrence_and_rejects_full_pool) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsStockSongRecords& records = dsStockProduct.records;
  DsEventRecord source = {};
  source.target = DS_TARGET_TONIC;
  source.operation = DS_PARAM_SET;
  source.order = 1;
  source.probability = 100;
  source.value = -3;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 1, 16, 15, &source), DS_STOCK_EDIT_CHANGED);

  dsStockModeTap(16, 2);
  linn::press(1, 3, 2000, 2000, 600);
  dsStockModeTap(2, 7);
  dsStockModeTap(3, 3);
  linn::release(1, 3);
  CHECK_EQ(engine.arranger.raw[1], 1);
  CHECK_EQ(engine.arranger.raw[2], 0);
  CHECK_EQ(records.counts.events, 3);
  DsEventRecord copied = {};
  for (byte segment = 2; segment <= 3; ++segment) {
    CHECK_EQ(dsStockSongReadEvent(&records, segment, 16, 15, copied), DS_EVENT_READY);
    CHECK_EQ(copied.value, -3.0);
  }

  for (uint16_t key = 0; records.counts.events < records.capacity.events && key < records.capacity.events; ++key) {
    CHECK_EQ(dsStockSongEditEvent(records, engine, 10 + key / 240, 1 + key % 240 / 15,
                                  1 + key % 15, &source), DS_STOCK_EDIT_CHANGED);
  }
  CHECK_EQ(records.counts.events, records.capacity.events);
  CHECK(dsSurfaceRequestStart(micros()));
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  linn::press(1, 3, 2000, 2000, 600);
  dsStockModeTap(4, 7);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(dsSurfaceMode->rotationFeedback, DS_PANEL_EVENT_POOL_FULL);
  linn::press(22, 2, 2000, 2000, 600);
  DsPanelReadout readout = {};
  CHECK(dsPanelDescribe(*dsSurfaceMode->panel, engine, readout));
  CHECK_EQ(strcmp(readout.label, "EVENT POOL"), 0);
  CHECK_EQ(strcmp(readout.value, "FULL"), 0);
  linn::release(22, 2);
  linn::release(1, 3);
  CHECK_EQ(engine.arranger.raw[3], 0);
  CHECK_EQ(records.counts.events, records.capacity.events);
  CHECK_EQ(dsStockSongReadEvent(&records, 4, 16, 15, copied), DS_EVENT_ABSENT);

  // Replacing the destination's entire occurrence needs no additional slot.
  source.value = 8;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 1, 16, 15, &source), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongReadEvent(&records, 2, 16, 15, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, -3.0);
  linn::press(1, 3, 2000, 2000, 600);
  dsStockModeTap(2, 6);
  linn::release(1, 3);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(engine.arranger.raw[1], 2);
  CHECK_EQ(records.counts.events, records.capacity.events);
  CHECK_EQ(dsStockSongReadEvent(&records, 2, 16, 15, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 8.0);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(!dsSurfaceActive());
}

static void dsStockModeTapAndScan(byte col, byte row) {
  dsStockModeTap(col, row);
  dsStockModeScan(24);
}

static void dsStockModeEditOccurrence(byte segment) {
  linn::press(segment, 3, 2000, 2000, 600);
  dsStockModeTapAndScan(23, 0);
  linn::release(segment, 3);
  dsStockModeScan(24);
}

static void dsStockModePlayTwoOccurrences() {
  dsStockModeTapAndScan(17, 3);  // Leave the File page before starting.
  host::clearSerialOutput();
  dsStockModeTap(23, 0);
  dsStockModeScan(1300);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  linn::drainMidi();
  const auto& wire = host::serialOutput();
  std::vector<byte> noteOns, noteOffs;
  CHECK_EQ(wire.size() % 3, 0u);
  for (size_t i = 0; i + 2 < wire.size(); i += 3) {
    if (wire[i] == 0x90 && wire[i + 2]) noteOns.insert(noteOns.end(), wire.begin() + i, wire.begin() + i + 3);
    else if (wire[i] == 0x80) noteOffs.push_back(wire[i + 1]);
  }
  const std::vector<byte> expected = {
    0x90, 52, 88, 0x90, 55, 88, 0x90, 59, 88,
    0x90, 57, 88, 0x90, 60, 88, 0x90, 64, 88
  };
  CHECK(noteOns == expected);
  // TEST-006: simultaneous expirations release newest admissions first.
  const std::vector<byte> released = {59, 55, 52, 64, 60, 57};
  CHECK(noteOffs == released);
}

// TEST-006
TEST(ds_stock_music_clock_mixed_note_release_waits_for_queue) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsAsyncEngine& async = *dsSurfaceMode->asyncEngine;
  DsMidiNotes& physical = engine.runtime.notes;
  DsMidiNotes& virtualNotes = *engine.virtualNotes;
  DsVirtualCvBank& bank = *engine.virtualCv;
  const uint32_t now = micros();
  CHECK_EQ(dsMidiRequest(physical, 60, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 15, 127, 88, 2, 0, now), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(physical, 67, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(physical, 127, 88, 16, 4, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();

  CHECK(dsInternalClockStart(engine.runtime.clock, micros(), 120));
  host::advanceMicros(10417);
  CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  CHECK_EQ(dsMidiRemaining(virtualNotes, 2047), 1);

  uint16_t filler = 0;
  while (midiQueueHasRoom(4)) {
    queueMidiMessage(MIDIControlChange, 7, 1, 0);
    ++filler;
  }
  host::advanceMicros(10417);
  CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  CHECK(async.runtime.continuation.active);
  CHECK_EQ(physical.activeCount, 3);
  CHECK_EQ(bank.players[15].activeNotes, 1);

  for (byte i = 0; i < 4; ++i) midiOutQueue.pop();
  --filler;
  CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  CHECK(async.runtime.continuation.active);
  CHECK(physical.active[60 >> 3] & (1 << (60 & 7)));
  CHECK(!(physical.active[67 >> 3] & (1 << (67 & 7))));
  CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK_EQ(bank.players[15].activeNotes, 0);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 14, 65, 88, 1, 0, micros()), DS_MIDI_BUSY);

  for (uint16_t i = 0; i < filler * 4; ++i) midiOutQueue.pop();
  CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  CHECK(!async.runtime.continuation.active);
  CHECK_EQ(physical.activeCount, 1);
  CHECK_EQ(dsMidiRemaining(physical, 2047), 2);
  linn::drainMidi();
  const std::vector<byte> expected = {0x80, 67, 0, 0x80, 60, 0};
  CHECK(host::serialOutput() == expected);

  host::clearSerialOutput();
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(physical.activeCount, 0);
  linn::drainMidi();
  const std::vector<byte> stopped = {0x8f, 127, 0};
  CHECK(host::serialOutput() == stopped);
}

// TEST-005: all authored changes go through the normal touch handlers.
TEST(ds_stock_mode_pad_authored_occurrences_play_and_recall) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  dsStockModeTapAndScan(3, 7);  // Degree 3, step 1 of chord pattern A.
  dsStockModeTapAndScan(15, 7);  // Shorten pattern A to one step.
  dsStockModeTapAndScan(16, 2);  // Arranger view.
  dsStockModeTapAndScan(2, 7);  // Use A again in segment 2.
  dsStockModeTapAndScan(1, 0);  // Enable the one-shot arrangement.

  for (byte segment = 1; segment <= 2; ++segment) {
    dsStockModeEditOccurrence(segment);
    CHECK_EQ(dsSurfaceMode->panel->page, DS_PAGE_EVENTS);
    if (dsSurfaceMode->panel->page != DS_PAGE_EVENTS) break;
    dsStockModeTapAndScan(1, 7);  // Lane 1, step 1. New events start at Tonic.
    if (segment == 2) {
      for (byte field = 0; field < 4; ++field) dsStockModeTapAndScan(23, 2);
      for (byte semitone = 0; semitone < 5; ++semitone) dsStockModeTapAndScan(25, 1);
    }
    CHECK_EQ(dsSurfaceMode->engine->harmony.tonic, 0);
    DsEventRecord record = {};
    CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, segment, 1, 1, record), DS_EVENT_ABSENT);
    dsStockModeTapAndScan(23, 0);  // Commit the draft.
    CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, segment, 1, 1, record), DS_EVENT_READY);
    CHECK_EQ(record.target, DS_TARGET_TONIC);
    CHECK_EQ(record.value, segment == 1 ? 0.0 : 5.0);
    dsStockModeTapAndScan(23, 0);  // Return to the arranger.
    CHECK(dsSurfaceMode->panel->page != DS_PAGE_EVENTS);
  }
  dsStockModePlayTwoOccurrences();
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);

  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeFile(4);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  CHECK_EQ(dsStockProduct.records.counts.events, 2);
  dsStockModePlayTwoOccurrences();

  dsStockModeTapAndScan(16, 2);
  dsStockModeEditOccurrence(1);
  CHECK_EQ(dsSurfaceMode->panel->page, DS_PAGE_EVENTS);
  linn::press(1, 7, 2000, 2000, 600);
  dsStockModeTapAndScan(15, 7);
  linn::release(1, 7);
  dsStockModeScan(8);
  DsEventRecord copied = {};
  CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, 1, 1, 15, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 0.0);
  linn::press(17, 0, 2000, 2000, 600);
  dsStockModeTapAndScan(25, 1);
  linn::release(17, 0);
  dsStockModeScan(8);
  CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, 1, 1, 1, copied), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, 1, 1, 15, copied), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongReadEvent(&dsStockProduct.records, 2, 1, 1, copied), DS_EVENT_READY);
  CHECK_EQ(copied.value, 5.0);

  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(!dsSurfaceActive());
}

static void dsStockModeOpenChordEditor(byte degree, byte row) {
  linn::press(degree, row, 2000, 2000, 600);
  dsStockModeTapAndScan(23, 0);
  linn::release(degree, row);
  dsStockModeScan(24);
}

static void dsStockModeCheckCustomChordMidi() {
  linn::drainMidi();
  const auto wire = host::serialOutput();
  // C major plus the major second, in the default MIDI octave.
  const byte onset[] = {0x90, 48, 88, 0x90, 50, 88, 0x90, 52, 88, 0x90, 55, 88};
  CHECK(std::search(wire.begin(), wire.end(), onset, onset + sizeof(onset)) != wire.end());
}

TEST(ds_stock_mode_chord_editor_auditions_saves_and_reloads) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;

  dsStockModeTapAndScan(1, 7);
  dsStockModeOpenChordEditor(1, 7);
  CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 1);
  CHECK(dsSurfaceMode->chordEditor != NULL);
  if (!dsSurfaceMode->chordEditor) return;
  CHECK_EQ(dsSurfaceMode->chordEditor->status, DS_CHORD_EDITOR_READY);
  CHECK_EQ(getLedColor(3, 0, LED_LAYER_MAIN), COLOR_BLUE);
  dsStockModeTapAndScan(3, 0);
  CHECK_EQ(getLedColor(3, 0, LED_LAYER_MAIN), COLOR_GREEN);
  byte tag = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);

  host::clearSerialOutput();
  dsStockModeTapAndScan(20, 0);
  dsStockModeScan(540);
  dsStockModeCheckCustomChordMidi();
  dsStockModeTapAndScan(23, 0);
  CHECK(dsSurfaceMode->chordEditor == NULL);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 149u);
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);

  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeFile(4);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 149u);
  dsStockModeTapAndScan(17, 3);
  host::clearSerialOutput();
  dsStockModeTapAndScan(23, 0);
  dsStockModeScan(540);
  dsStockModeCheckCustomChordMidi();
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  dsStockModeTapAndScan(18, 3);
  linn::press(1, 7, 2000, 2000, 600);
  dsStockModeTapAndScan(20, 0);
  linn::release(1, 7);
  dsStockModeScan(24);
  CHECK_EQ(dsSurfaceMode->engine->chord.steps[0][0], 1);
  CHECK_EQ(dsStockProduct.records.counts.chords, 64);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 3, 1, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 149u);

  DsEngine& engine = *dsSurfaceMode->engine;
  DsCustomChordLookup originalLookup = engine.chordLookup;
  linn::press(1, 7, 2000, 2000, 600);
  dsStockModeTapAndScan(17, 1);
  CHECK_EQ(engine.chordLookup(engine.chordLookupContext, 1, 0, 1, 0, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  linn::release(1, 7);
  dsStockModeScan(24);
  CHECK(dsSurfaceMode->chordEditor == NULL);
  CHECK(engine.chordLookup == originalLookup);
  CHECK_EQ(dsStockSongReadChord(dsStockProduct.records, 1, 0, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsStockProduct.records.counts.chords, 63);

  linn::press(1, 7, 2000, 2000, 600);
  dsStockModeTapAndScan(20, 0);
  linn::release(1, 7);
  dsStockModeScan(24);
  CHECK_EQ(dsStockProduct.records.counts.chords, 0);
  CHECK_EQ(engine.chord.steps[0][0], 1);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
  CHECK(!dsSurfaceActive());
}

TEST(ds_stock_mode_chord_transforms_move_sparse_overrides) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  dsStockModeTapAndScan(1, 7);
  dsStockModeTapAndScan(3, 6);
  dsStockModeTapAndScan(15, 6);
  DsStockSongRecords& song = dsStockProduct.records;
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 1, 0, 1, 0x95), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 1, 1, 1, 0x91), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 3, 1, 1, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 0, 1, 15, 1, 0x31), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 3, 14, 15, 1, 0x41), DS_STOCK_EDIT_CHANGED);

  linn::press(16, 1, 2000, 2000, 600);
  dsStockModeTapAndScan(23, 2);
  const DsEngineChord& chord = dsSurfaceMode->engine->chord;
  CHECK_EQ(chord.steps[0][0], 3);
  CHECK_EQ(chord.steps[0][1], 1);
  byte tag = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 1, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x91u);
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 1, 1, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x95u);
  CHECK_EQ(dsStockSongReadChord(song, 9, 0, 1, 15, tag, mask), DS_CUSTOM_PRESENT);

  dsStockModeTapAndScan(25, 1);
  CHECK_EQ(chord.steps[0][0], 10);
  CHECK_EQ(chord.steps[0][1], 8);
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 10, 0, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0u);
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 8, 1, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x95u);
  CHECK_EQ(dsStockSongReadChord(song, 9, 0, 8, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x31u);

  dsStockModeTapAndScan(20, 2);
  CHECK_EQ(chord.steps[0][0], 8);
  CHECK_EQ(chord.steps[0][15], 10);
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 10, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0u);
  CHECK_EQ(dsStockSongReadChord(song, 9, 3, 14, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x41u);
  CHECK_EQ(song.counts.chords, 5);
  linn::release(16, 1);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
}

TEST(ds_stock_mode_arranger_shift_publishes_patterns_with_events) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsStockSongRecords& records = dsStockProduct.records;
  DsEventRecord source = {};
  source.target = DS_TARGET_TONIC;
  source.operation = DS_PARAM_SET;
  source.order = 1;
  source.probability = 100;
  source.value = -5;
  CHECK_EQ(dsStockSongEditEvent(records, *mode.engine, 1, 1, 1, &source), DS_STOCK_EDIT_CHANGED);
  source.value = 3;
  CHECK_EQ(dsStockSongEditEvent(records, *mode.engine, 2, 16, 15, &source), DS_STOCK_EDIT_CHANGED);
  source.value = 12;
  CHECK_EQ(dsStockSongEditEvent(records, *mode.engine, 64, 16, 15, &source), DS_STOCK_EDIT_CHANGED);
  dsStockModeTapAndScan(16, 2);
  dsStockModeTapAndScan(2, 6);
  dsStockModeTapAndScan(10, 0);
  dsStockModeTapAndScan(16, 4);
  dsStockModeTapAndScan(7, 0);

  linn::press(2, 3, 2000, 2000, 600);
  dsStockModeTapAndScan(25, 1);
  dsStockModeTapAndScan(25, 1);
  CHECK_EQ(mode.grid->timelineShift, 2);
  CHECK_EQ(mode.engine->arranger.raw[1], 2);
  CHECK_EQ(mode.engine->arranger.raw[63], 4);
  CHECK_EQ(records.counts.events, 3);
  linn::release(2, 3);
  dsStockModeScan(24);
  CHECK_EQ(mode.engine->arranger.raw[1], 0);
  CHECK_EQ(mode.engine->arranger.raw[2], 0);
  CHECK_EQ(mode.engine->arranger.raw[3], 2);
  CHECK_EQ(mode.engine->arranger.raw[63], 0);
  CHECK_EQ(mode.engine->arranger.length, 4);
  CHECK_EQ(records.counts.events, 2);
  CHECK_EQ(dsStockSongReadEvent(&records, 2, 16, 15, source), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongReadEvent(&records, 4, 16, 15, source), DS_EVENT_READY);
  CHECK_EQ(source.value, 3.0);
  CHECK_EQ(dsStockSongReadEvent(&records, 64, 16, 15, source), DS_EVENT_ABSENT);

  linn::press(4, 3, 2000, 2000, 600);
  dsStockModeTapAndScan(17, 1);
  dsStockModeTapAndScan(17, 1);
  CHECK_EQ(mode.grid->timelineShift, -2);
  linn::release(4, 3);
  dsStockModeScan(24);
  CHECK_EQ(mode.engine->arranger.raw[1], 2);
  CHECK_EQ(mode.engine->arranger.raw[3], 0);
  CHECK_EQ(mode.engine->arranger.length, 2);
  CHECK_EQ(dsStockSongReadEvent(&records, 1, 1, 1, source), DS_EVENT_READY);
  CHECK_EQ(source.value, -5.0);
  CHECK_EQ(dsStockSongReadEvent(&records, 2, 16, 15, source), DS_EVENT_READY);
  CHECK_EQ(source.value, 3.0);
  CHECK_EQ(records.counts.events, 2);
  dsStockModeDiscardAndLeave();
  CHECK(dsOrdinaryMappingsAvailable());
}

static void dsStockModeToggleFirstMaskInterval() {
  linn::press(16, 0, 2000, 2000, 600);
  dsStockModeTapAndScan(20, 0);
  linn::release(16, 0);
  dsStockModeScan(24);
  CHECK(dsSurfaceMode->grid->maskEditing);
  dsStockModeTapAndScan(1, 7);
  dsStockModeTapAndScan(23, 0);
  CHECK(!dsSurfaceMode->grid->maskEditing);
}

TEST(ds_stock_mode_global_masks_save_load_and_survive_reboot) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  const uint16_t original = mode.engine->scaleMasks[0][0];
  dsStockModeToggleFirstMaskInterval();
  const uint16_t saved = original ^ 1u;
  CHECK_EQ(mode.engine->scaleMasks[0][0], saved);
  CHECK(dsModeMasksDirty(mode));
  dsStockModeTapAndScan(17, 0);
  CHECK_EQ(mode.panel->page, DS_PAGE_FILE);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], 0);
  dsStockModeTapAndScan(23, 0);
  dsStockModeScan(100);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  CHECK(!dsModeMasksDirty(mode));
  DsPanelReadout readout = {};
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strcmp(readout.value, "DONE"), 0);

  dsStockModeTapAndScan(18, 3);
  dsStockModeToggleFirstMaskInterval();
  CHECK_EQ(mode.engine->scaleMasks[0][0], original);
  dsStockModeTapAndScan(17, 0);
  dsStockModeTapAndScan(23, 2);
  dsStockModeTapAndScan(23, 0);
  CHECK(mode.panel->fileConfirm);
  CHECK_EQ(mode.engine->scaleMasks[0][0], original);
  dsStockModeTapAndScan(23, 0);
  CHECK_EQ(mode.engine->scaleMasks[0][0], saved);
  CHECK(!dsModeMasksDirty(mode));
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strcmp(readout.value, "DONE"), 0);

  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  CHECK_EQ(dsSurfaceMode->engine->scaleMasks[0][0], saved);
  CHECK(!dsModeMasksDirty(*dsSurfaceMode));
  dsStockModeSelect();
  dsStockModeScan(180);
  CHECK(dsOrdinaryMappingsAvailable());
}

enum DsStockDemo { DS_DEMO_BASE, DS_DEMO_EVENTS, DS_DEMO_CHANCE, DS_DEMO_MODULATION };

static bool dsStockDemoHasEvents(DsStockDemo demo) {
  return demo == DS_DEMO_EVENTS || demo == DS_DEMO_CHANCE;
}

static int dsStockDemoTriangle(unsigned ticks) {
  const int phase = (ticks % 768) * 65536 / 768;
  return 2 * (phase < 32768 ? phase : 65535 - phase) - 32767;
}

static std::vector<byte> dsStockDemoCutoff() {
  std::vector<byte> values = {58};
  // The note-lifetime stage on the terminating pulse still advances the LFO.
  for (unsigned pulse = 0; pulse <= 3840; ++pulse) {
    const byte value = 70 + dsStockDemoTriangle(pulse + 1) * 12 / 32767;
    if (value != values.back()) values.push_back(value);
  }
  return values;
}

static std::vector<byte> dsStockDemoMidi(const std::vector<DsDemoBar>& bars, DsStockDemo demo) {
  struct Lifetime {
    byte pitch;
    unsigned release;
  };
  std::vector<Lifetime> active;
  std::vector<byte> wire;
  auto noteOff = [&](byte pitch) {
    wire.insert(wire.end(), {0x80, pitch, 0});
  };
  auto noteOn = [&](byte pitch, unsigned release, byte velocity = 88) {
    auto held = std::find_if(active.begin(), active.end(), [pitch](const Lifetime& note) {
      return note.pitch == pitch;
    });
    if (held == active.end()) active.push_back({pitch, release});
    else {
      noteOff(pitch);  // Same-channel retrigger keeps the longer lifetime.
      if (release > held->release) held->release = release;
    }
    wire.insert(wire.end(), {0x90, pitch, velocity});
  };
  const unsigned end = bars.size() * 192;
  uint32_t random = 3;
  const bool modulation = demo == DS_DEMO_MODULATION;
  const bool events = dsStockDemoHasEvents(demo);
  for (unsigned pulse = 0; pulse <= end; ++pulse) {
    for (size_t i = active.size(); i; --i) {
      if (active[i - 1].release != pulse) continue;
      noteOff(active[i - 1].pitch);
      active.erase(active.begin() + i - 1);
    }
    if (pulse == end) continue;
    const unsigned barIndex = pulse / 192;
    const DsDemoBar& bar = bars[barIndex];
    const bool inverted = events && barIndex >= 4 && (barIndex < 8 || demo == DS_DEMO_CHANCE);
    const unsigned beat = (pulse % 192) / 48;
    const unsigned offset = pulse % 48;
    if (!beat && !offset) {
      for (unsigned i = 0; i < 3; ++i) {
        const unsigned tone = i + inverted;
        noteOn(bar.chord[tone % 3] + (tone / 3) * 12, pulse + 192);
      }
    }
    if (!offset) {
      const int dynamics = modulation ? 70 + dsStockDemoTriangle(pulse + 1) * 8 / 32767 : 70;
      noteOn(bar.bass, pulse + 24, dynamics * 127 / 100);
      noteOn(bar.arpeggio[beat * 2], pulse + 12);
      if (!modulation) {
        const bool lowerMelody = events && barIndex >= 12 && barIndex < 16;
        noteOn(bar.melody[beat] - (lowerMelody ? 12 : 0), pulse + 24);
      }
      else if (!beat) {
        const int32_t sample = static_cast<int32_t>(random >> 16) - 32768;
        const int degree = (7500000 + 4000000LL * sample / 32767) / 1000000;
        const byte minor[] = {0, 2, 3, 5, 7, 8, 10};
        noteOn(57 + 12 * (degree / 7) + minor[degree % 7], pulse + 24);
        random = random * 1664525u + 1013904223u;
      }
    }
    // Upstream swing 60 delays the second eighth of each quarter by four pulses.
    if (offset == (events && barIndex >= 8 && barIndex < 12 ? 28u : 24u))
      noteOn(bar.arpeggio[beat * 2 + 1], pulse + 12);
    if (!offset || offset == 24 || offset == 28) CHECK(active.size() <= 6);
  }
  CHECK(active.empty());
  return wire;
}

static bool dsStockDemoEnter() {
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  return dsSurfaceActive();
}

static void dsStockDemoArrange(DsMode& mode) {
  DsEngine& engine = *mode.engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 9), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 15), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 0), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_OCTAVE, false, -1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, 0), DS_PARAM_READY);
  const byte patterns[][4] = {{1, 6, 3, 7}, {1, 4, 6, 7}, {6, 3, 4, 7}, {1, 7, 6, 1}};
  const byte arrangement[] = {1, 2, 1, 3, 4};
  memcpy(engine.arranger.raw, arrangement, sizeof(arrangement));
  for (byte pattern = 0; pattern < 4; ++pattern) {
    memcpy(engine.chord.steps[pattern], patterns[pattern], sizeof(patterns[pattern]));
    engine.chord.lengths[pattern] = 4;
  }
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  engine.arranger.loop = false;
  CHECK(dsAsyncEngineSetArranger(*mode.asyncEngine, true));

  const byte divisions[] = {10, 8, 10};
  const byte durations[] = {8, 6, 8};
  const byte maps[] = {1, 1, 5};
  const signed char octaves[] = {-1, 1, 2};
  const byte lengths[] = {1, 4, 4};
  const uint16_t masks[][4] = {{1, 0, 0, 0}, {1, 2, 4, 2}, {1, 2, 4, 8}};
  for (byte track = 0; track < 3; ++track) {
    const uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_START_ON_1 + offset, false, 1), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1 + offset, false, 5), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1 + offset, false, divisions[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1 + offset, false, durations[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + offset, false, maps[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_OCTAVE_1 + offset, false, octaves[track]), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANNEL_1 + offset, false, 1), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1 + offset, false, lengths[track]), DS_PARAM_READY);
    memcpy(engine.tracks[track].sequence.rows[0], masks[track], sizeof(masks[track]));
  }

}

static void dsStockDemoSave(DsMode& mode, const char* outputVariable) {
  dsStockModeFile(3);
  CHECK_EQ(dsFileActionsProgress(mode), DS_FILE_DONE);
  DsMemorySource nativeSong = {};
  CHECK(dsStockLibrarySong(dsStockProduct.library, 0, nativeSong));
  CHECK(nativeSong.bytes && nativeSong.length > 96);
  if (!nativeSong.bytes) return;
  if (const char* path = outputVariable ? std::getenv(outputVariable) : NULL) {
    FILE* native = std::fopen(path, "wb");
    CHECK(native != NULL);
    if (native) {
      CHECK_EQ(std::fwrite(nativeSong.bytes, 1, nativeSong.length, native), nativeSong.length);
      CHECK_EQ(std::fclose(native), 0);
    }
  }

}

static std::vector<byte> dsStockDemoPlay(DsStockDemo demo) {
  dsStockModeTap(17, 3);
  const DsEngine& engine = *dsSurfaceMode->engine;
  if (demo == DS_DEMO_MODULATION) {
    CHECK(engine.ccState[1].sent);
    CHECK_EQ(engine.ccState[1].lastValue, 58);
    dsStockModeScan(64);
  }
  host::clearSerialOutput();
  dsStockModeTap(23, 0);
  const DsSprocket& arpeggio = engine.runtime.lattice.parts[DS_LATTICE_SEQ_2];
  const unsigned beforeSwungNote = 8 * 192 + 25;
  const unsigned afterSwungNote = 8 * 192 + 29;
  unsigned checkedSwing = 0;
  for (uint16_t scan = 0; scan < 16500 && dsSurfacePlayback == DS_SURFACE_PLAYING; ++scan) {
    const uint64_t before = engine.runtime.lattice.transport;
    dsStockModeScan(1, 2500);
    const uint64_t after = engine.runtime.lattice.transport;
    if (!dsStockDemoHasEvents(demo) || before == after) continue;
    if (after == beforeSwungNote || after == afterSwungNote) {
      CHECK_EQ(arpeggio.swing, 60);
      CHECK_EQ(engine.tracks[1].sequence.cursor.position, after == beforeSwungNote ? 1 : 2);
      ++checkedSwing;
    }
    if (demo == DS_DEMO_CHANCE && after == 4 * 192 + 1) {
      // Draw 65 is 20, then three sequencer draws consume the rest of the boundary.
      CHECK_EQ(dsWorkspaceArena.dreamsequence.random.state, 3760640330u);
      CHECK_EQ(engine.chord.inversion, 1);
    }
    if (demo == DS_DEMO_CHANCE && after == 8 * 192 + 1) {
      // Draw 130 is 93. Inversion stays at 1 until the arrangement ends.
      CHECK_EQ(dsWorkspaceArena.dreamsequence.random.state, 1740906088u);
      CHECK_EQ(engine.chord.inversion, 1);
    }
    if (after == 12 * 192 + 1) {
      CHECK_EQ(arpeggio.swing, 50);
      CHECK_EQ(engine.tracks[2].sequence.octave, 1);
    }
  }
  if (dsStockDemoHasEvents(demo)) CHECK_EQ(checkedSwing, 2u);
  dsStockModeScan(32);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  return host::serialOutput();
}

static void dsStockDemoCheckMidi(const std::vector<byte>& wire, const std::vector<byte>& expected) {
  CHECK_EQ(wire.size(), expected.size());
  for (size_t i = 0; i < wire.size() && i < expected.size(); ++i) {
    if (wire[i] == expected[i]) continue;
    std::printf("first mismatched MIDI byte %zu. Actual %u, expected %u.\n", i, wire[i], expected[i]);
    break;
  }
  CHECK(wire == expected);
}

static bool dsStockDemoRecall() {
  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  linn::reset(200);
  memcpy(dueFlashStorage.storage, flash.data(), flash.size());
  if (!dsStockDemoEnter()) return false;
  dsStockModeFile(4);
  CHECK_EQ(dsFileActionsProgress(*dsSurfaceMode), DS_FILE_DONE);
  return true;
}

static void dsStockDemoAuthorEvents(DsMode& mode, DsStockDemo demo) {
  const uint16_t seq2Swing = DS_TARGET_SEQ_SWING_1 + DS_TARGET_SEQ_STRIDE;
  const uint16_t seq3Octave = DS_TARGET_SEQ_OCTAVE_1 + 2 * DS_TARGET_SEQ_STRIDE;
  struct Change { byte segment, lane; uint16_t target; byte value; };
  const Change changes[] = {
    {2, 1, DS_TARGET_CHORD_INVERSION, 1}, {3, 1, DS_TARGET_CHORD_INVERSION, 0},
    {3, 2, seq2Swing, 60}, {4, 1, seq2Swing, 50},
    {4, 2, seq3Octave, 1}, {5, 1, seq3Octave, 2},
  };
  for (const Change& change : changes) {
    DsEventRecord event = {};
    CHECK(dsEventDraftDefault(*mode.engine, change.target, false, event));
    event.value = change.value;
    if (demo == DS_DEMO_CHANCE && change.target == DS_TARGET_CHORD_INVERSION) event.probability = 75;
    CHECK_EQ(dsStockSongEditEvent(*mode.stockRecords, *mode.engine, change.segment, 1, change.lane, &event),
             DS_STOCK_EDIT_CHANGED);
  }
}

static void dsStockDemoAuthorModulation(DsEngine& engine) {
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 2 * DS_TARGET_SEQ_STRIDE, false, 2), DS_PARAM_READY);
  for (byte i = 0; i < 3; ++i) {
    const uint32_t now = micros();
    CHECK(dsLfoInit(engine.lfos[i], now, 1000, i < 2 ? DS_LFO_TRIANGLE : DS_LFO_RANDOM_STEP, i + 1));
    CHECK(dsLfoSetSync(engine.lfos[i], now, i < 2 ? 768 : 192));
    engine.lfos[i].resetPolicy = DS_LFO_RESET_START;
  }
  const DsModRoute dynamics = {0, 8, 100, DS_MOD_SEQ1_DYNAMICS, true};
  const DsCcRoute cutoff = {0, 12, 100, 1, 74, 70, true};
  CHECK(dsEngineSetRoute(engine, 0, dynamics));
  CHECK(dsEngineSetCcRoute(engine, 1, cutoff));
  CHECK(dsEngineSetCvSource(engine, 3, 7000000, 4000000));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DURATION, false, 8), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_MAP, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_OCTAVE, false, 1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_AUTO_REST, false, 2), DS_PARAM_READY);
  engine.cvHarmonizer.config.enabled = true;
}

static void dsStockDemoCheckPlayback(DsStockDemo demo, const std::vector<byte>& expected) {
  const auto wire = dsStockDemoPlay(demo);
  if (demo != DS_DEMO_MODULATION) {
    dsStockDemoCheckMidi(wire, expected);
    return;
  }

  std::vector<byte> notes;
  std::vector<byte> cutoff = {58}; // The stopped oscillator already emitted its first value.
  CHECK_EQ(wire.size() % 3, 0u);
  for (size_t i = 0; i + 2 < wire.size(); i += 3) {
    if (wire[i] == 0xb0 && wire[i + 1] == 74) cutoff.push_back(wire[i + 2]);
    else notes.insert(notes.end(), wire.begin() + i, wire.begin() + i + 3);
  }
  dsStockDemoCheckMidi(notes, expected);
  dsStockDemoCheckMidi(cutoff, dsStockDemoCutoff());
  CHECK_EQ(dsSurfaceMode->engine->tracks[0].dynamics, 70.0);
  CHECK_EQ(dsSurfaceMode->engine->lfos[1].phase, (1ull << 32) / 768);
}

static void dsStockDemoCheckSong(DsStockDemo demo, const char* outputVariable) {
  linn::reset(200);
  if (!dsStockDemoEnter()) return;
  DsMode& mode = *dsSurfaceMode;
  dsStockDemoArrange(mode);
  if (dsStockDemoHasEvents(demo)) dsStockDemoAuthorEvents(mode, demo);
  if (demo == DS_DEMO_MODULATION) dsStockDemoAuthorModulation(*mode.engine);

  const std::vector<byte> expected = dsStockDemoMidi(dsDemoAnchors(), demo);
  CHECK_EQ(expected.size(), (demo == DS_DEMO_MODULATION ? 320u : 380u) * 6);
  dsStockDemoSave(mode, outputVariable);
  dsStockDemoCheckPlayback(demo, expected);
  if (demo == DS_DEMO_CHANCE)
    CHECK_EQ(dsWorkspaceArena.dreamsequence.random.state, 702667583u); // 320 sequencer draws plus two event draws.
  if (!dsStockDemoRecall()) return;
  dsStockDemoCheckPlayback(demo, expected);
  if (demo == DS_DEMO_CHANCE) CHECK_EQ(dsWorkspaceArena.dreamsequence.random.state, 702667583u);
}

// TEST-012
TEST(ds_stock_demo_internal_pulse_continues_between_idle_ticks) {
  linn::reset(200);
  if (!dsStockDemoEnter()) return;
  DsMode& mode = *dsSurfaceMode;
  dsStockDemoArrange(mode);
  linn::press(23, 0, 2000, 2000, 600);
  host::setSensor(23, 0, 0, 0, 0);
  DsAsyncRuntime& runtime = mode.asyncEngine->runtime;
  for (uint16_t i = 0; i < 2000 && !runtime.continuation.active; ++i) {
    loop();
    host::advanceMicros(27);
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(runtime.continuation.active);
  if (!runtime.continuation.active) return;
  const uint32_t dispatch = dsSurfaceLastService;
  while (runtime.continuation.active && (uint32_t)(micros() - dispatch) < 900) {
    loop();
    host::advanceMicros(27);
  }
  CHECK(!runtime.continuation.active);
  CHECK_EQ(mode.engine->runtime.lattice.transport, 1u);
  const uint32_t completed = dsSurfaceLastService;
  dsSurfaceRuntimeService(completed + 500);
  CHECK_EQ(dsSurfaceLastService, completed);
}

// TEST-012
TEST(ds_stock_demo_base_matches_full_midi_trace_before_and_after_save) {
  dsStockDemoCheckSong(DS_DEMO_BASE, "DS_STOCK_DEMO_OUTPUT");
}

// TEST-008, TEST-012
TEST(ds_stock_demo_events_match_swing_inversion_and_octave_after_recall) {
  dsStockDemoCheckSong(DS_DEMO_EVENTS, "DS_STOCK_EVENT_DEMO_OUTPUT");
}

// TEST-008, TEST-012
TEST(ds_stock_demo_probability_applies_draw_20_and_skips_93_at_75_percent) {
  dsStockDemoCheckSong(DS_DEMO_CHANCE, NULL);
}

// TEST-009, TEST-012
TEST(ds_stock_demo_modulation_matches_notes_and_cutoff_after_recall) {
  dsStockDemoCheckSong(DS_DEMO_MODULATION, "DS_STOCK_MOD_DEMO_OUTPUT");
}

// TEST-009
TEST(ds_stock_music_mod_routes_four_synced_sources_in_order) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  const uint16_t periods[] = {12, 16, 24, 32};
  for (byte index = 0; index < 4; ++index) {
    const uint32_t now = micros();
    DsLfo& lfo = engine.lfos[index];
    const byte wave = index == 3 ? DS_LFO_RANDOM_STEP : DS_LFO_SQUARE;
    CHECK(dsLfoInit(lfo, now, 1000, wave, 0x12345678));
    CHECK(dsLfoSetSync(lfo, now, periods[index]));
    lfo.resetPolicy = DS_LFO_RESET_START;
    const DsCcRoute route = {0, 63, 100, (byte)(2 + index), (byte)(19 + index), 64, true};
    CHECK(dsEngineSetCcRoute(engine, index, route));
  }
  host::clearSerialOutput();
  CHECK(dsSurfaceRequestStart(micros()));
  for (unsigned scan = 0; scan < 420 && engine.runtime.lattice.transport < 33; ++scan)
    dsStockModeScan(1, 1000);
  dsStockModeScan(8, 200);
  CHECK_EQ(engine.runtime.lattice.transport, 33u);
  const std::vector<byte> expected = {
    0xb1, 19, 1, 0xb2, 20, 1, 0xb3, 21, 1, 0xb4, 22, 10, // startup
    0xb1, 19, 127,                                         // pulse 6
    0xb2, 20, 127,                                         // pulse 8
    0xb1, 19, 1, 0xb3, 21, 127,                            // pulse 12
    0xb2, 20, 1,                                           // pulse 16
    0xb1, 19, 127,                                         // pulse 18
    0xb1, 19, 1, 0xb2, 20, 127, 0xb3, 21, 1,               // pulse 24
    0xb1, 19, 127,                                         // pulse 30
    0xb2, 20, 1, 0xb4, 22, 59                              // pulse 32
  };
  const auto& wire = host::serialOutput();
  CHECK_EQ(wire.size(), expected.size());
  for (size_t i = 0; i < wire.size() && i < expected.size(); ++i) {
    if (wire[i] == expected[i]) continue;
    std::printf("first mismatched MIDI byte %zu. Actual %u, expected %u.\n", i, wire[i], expected[i]);
    break;
  }
  CHECK(wire == expected);
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(80);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
}

// TEST-009
TEST(ds_stock_music_mod_free_running_rates_survive_transport_changes) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  const uint32_t now = micros();
  CHECK(dsLfoInit(engine.lfos[0], now, 1000, DS_LFO_SQUARE, 1));
  CHECK(dsLfoInit(engine.lfos[1], now, 2000, DS_LFO_SQUARE, 2));
  CHECK(dsEngineSetCcRoute(engine, 0, {0, 63, 100, 2, 19, 64, true}));
  CHECK(dsEngineSetCcRoute(engine, 1, {0, 63, 100, 3, 20, 64, true}));
  host::clearSerialOutput();

  dsStockModeScan(325);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  const std::vector<byte> stoppedBefore = {0xb1, 19, 1, 0xb2, 20, 1, 0xb2, 20, 127};
  CHECK(host::serialOutput() == stoppedBefore);
  host::clearSerialOutput();

  CHECK(dsSurfaceRequestStart(micros()));
  CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SONG), DS_PANEL_APPLIED);
  mode.panel->selection[DS_PAGE_SONG] = 2;
  uint16_t target = 0;
  CHECK(dsPanelCurrentTarget(*mode.panel, target));
  CHECK_EQ(target, DS_TARGET_TEMPO);
  CHECK_EQ(dsPanelEditDelta(*mode.panel, engine, -40), DS_PANEL_APPLIED);
  CHECK_EQ(engine.runtime.clock.tempo, 80);
  dsStockModeScan(260);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(engine.runtime.lattice.transport > 0);
  const std::vector<byte> playing = {0xb1, 19, 127, 0xb2, 20, 1};
  CHECK(host::serialOutput() == playing);
  host::clearSerialOutput();

  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(220);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  const std::vector<byte> stoppedAfter = {0xb2, 20, 127};
  CHECK(host::serialOutput() == stoppedAfter);
}

// TEST-009
TEST(ds_stock_music_mod_virtual_clock_outputs_both_edges_and_stops_low) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 16), DS_PARAM_READY);
  CHECK(dsVirtualCvBankSetCcRoute(*engine.virtualCv, 3, {0, 655360, 0, 1, 109, 0, true, false}));
  dsStockModeScan(60);
  const std::vector<byte> low = {0xb0, 109, 0};
  CHECK(host::serialOutput() == low);
  host::clearSerialOutput();

  CHECK(dsSurfaceRequestStart(micros()));
  for (uint16_t scan = 0; scan < 50 && host::serialOutput().empty(); ++scan) dsStockModeScan(1);
  const std::vector<byte> high = {0xb0, 109, 127};
  CHECK(host::serialOutput() == high);
  CHECK(engine.virtualCv->buses[3].pulseActive);
  const uint32_t first = micros();
  for (uint16_t scan = 0; scan < 1200 && host::serialOutput().size() < 6; ++scan) dsStockModeScan(1);
  const std::vector<byte> cycle = {0xb0, 109, 127, 0xb0, 109, 0};
  CHECK(host::serialOutput() == cycle);
  CHECK_NEAR(micros() - first, 1000000u, 2400u);
  CHECK(!engine.virtualCv->buses[3].pulseActive);
  host::clearSerialOutput();

  for (uint16_t scan = 0; scan < 1200 && host::serialOutput().empty(); ++scan) dsStockModeScan(1);
  CHECK(host::serialOutput() == high);
  CHECK(engine.virtualCv->buses[3].pulseActive);
  dsStockModeTap(20, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  dsStockModeTap(20, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(host::serialOutput() == cycle);
  CHECK(!engine.virtualCv->buses[3].pulseActive);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  dsStockModeScan(1100);
  CHECK(host::serialOutput() == cycle);
}

// TEST-009
TEST(ds_stock_music_mod_virtual_clock_retries_edges_under_queue_pressure) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  DsEngine& engine = *mode.engine;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 4), DS_PARAM_READY);
  CHECK(dsVirtualCvBankSetCcRoute(*engine.virtualCv, 3, {0, 655360, 0, 1, 109, 0, true, false}));
  dsStockModeScan(60);
  host::clearSerialOutput();
  CHECK(dsSurfaceRequestStart(micros()));

  auto fillQueue = [] {
    CHECK(midiQueueIsEmpty());
    for (uint16_t message = 0; message < 1023; ++message)
      queueMidiMessage(MIDIControlChange, 7, 0, 0);
    CHECK(!midiQueueHasRoom(4));
  };
  auto removeFiller = [] {
    for (uint16_t encoded = 0; encoded < 1023u * 4; ++encoded) midiOutQueue.pop();
  };
  auto serviceWithoutMIDI = [] {
    for (byte step = 0; step < 5; ++step) {
      host::advanceMicros(1001);
      dsSurfaceRuntimeService(micros());
    }
  };
  fillQueue();
  host::advanceMicros(11000);
  serviceWithoutMIDI();
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(mode.asyncEngine->runtime.continuation.active);
  CHECK_EQ(mode.asyncEngine->runtime.continuation.part, DS_LATTICE_CROW_CLOCK);
  CHECK(!engine.virtualCv->buses[3].pulseActive);
  removeFiller();
  dsStockModeScan(5);
  CHECK(!mode.asyncEngine->runtime.continuation.active);
  const std::vector<byte> high = {0xb0, 109, 127};
  CHECK(host::serialOutput() == high);

  fillQueue();
  host::advanceMicros(42000);
  serviceWithoutMIDI();
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!engine.virtualCv->buses[3].pulseActive);
  CHECK_EQ(engine.virtualCv->buses[3].voltage, 0);
  CHECK(mode.asyncEngine->runtime.continuation.active);
  CHECK_EQ(mode.asyncEngine->runtime.continuation.part, DS_LATTICE_CROW_CLOCK);
  removeFiller();
  const std::vector<byte> retriggered = {0xb0, 109, 127, 0xb0, 109, 0, 0xb0, 109, 127};
  for (byte scan = 0; scan < 30 && host::serialOutput().size() < retriggered.size(); ++scan)
    dsStockModeScan(1);
  CHECK_EQ(host::serialOutput().size(), retriggered.size());
  CHECK(host::serialOutput() == retriggered);
  CHECK(engine.virtualCv->buses[3].pulseActive);

  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(8);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  std::vector<byte> ended = retriggered;
  ended.insert(ended.end(), {0xb0, 109, 0});
  CHECK(host::serialOutput() == ended);
}

// TEST-009
TEST(ds_stock_music_mod_virtual_clock_lowers_former_cc_before_route_edits) {
  for (boolean deferred : {false, true}) {
    linn::reset(200);
    CHECK(dsStockProductBoot());
    dsStockModeSelect();
    dsStockModeScan(700);
    CHECK(dsSurfaceActive());
    if (!dsSurfaceActive()) return;
    DsMode& mode = *dsSurfaceMode;
    DsEngine& engine = *mode.engine;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 5), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 16), DS_PARAM_READY);
    CHECK(dsVirtualCvBankSetCcRoute(*engine.virtualCv, 3, {0, 655360, 0, 1, 109, 0, true, false}));
    dsStockModeScan(60);
    host::clearSerialOutput();
    CHECK(dsSurfaceRequestStart(micros()));
    for (byte scan = 0; scan < 50 && host::serialOutput().empty(); ++scan) dsStockModeScan(1);
    const std::vector<byte> high = {0xb0, 109, 127};
    CHECK(host::serialOutput() == high);

    const byte selection = sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS +
      DS_PANEL_CV_FIELDS + 3 * DS_PANEL_BUS_FIELDS + 2;
    dsStockModeTap(23, 3);
    mode.panel->selection[DS_PAGE_MOD] = selection;
    if (deferred) linn::press(17, 0, 2000, 2000, 600);
    dsStockModeTap(25, 1);
    if (deferred) {
      CHECK_EQ(engine.virtualCv->ccRoutes[3].control, 109);
      CHECK(host::serialOutput() == high);
      linn::release(17, 0);
    }
    dsStockModeScan(150);
    CHECK_EQ(engine.virtualCv->ccRoutes[3].control, 110);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
    CHECK(!engine.virtualCv->buses[3].pulseActive);
    const std::vector<byte> changedRoute = {0xb0, 109, 127, 0xb0, 109, 0, 0xb0, 110, 0};
    CHECK(host::serialOutput() == changedRoute);
  }
}

// TEST-009
TEST(ds_stock_music_mod_virtual_clock_leaves_clock_mode_after_low_is_queued) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsVirtualCvBank& bank = *engine.virtualCv;
  const uint16_t clockMode = DS_TARGET_CROW_OUTPUT_1 + 3;
  CHECK_EQ(dsEngineParamSet(&engine, clockMode, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 16), DS_PARAM_READY);
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, {0, 655360, 0, 1, 109, 0, true, false}));
  dsStockModeScan(60);
  host::clearSerialOutput();
  CHECK(dsSurfaceRequestStart(micros()));
  for (byte scan = 0; scan < 50 && host::serialOutput().empty(); ++scan) dsStockModeScan(1);
  const std::vector<byte> high = {0xb0, 109, 127};
  CHECK(host::serialOutput() == high);
  CHECK(midiQueueIsEmpty());
  for (uint16_t message = 0; message < 1023; ++message)
    queueMidiMessage(MIDIControlChange, 7, 0, 0);
  CHECK(!midiQueueHasRoom(4));
  CHECK_EQ(dsEngineParamSet(&engine, clockMode, false, 1), DS_PARAM_BUSY);
  CHECK_EQ(engine.crowOutputMode[3], 5);
  CHECK(bank.buses[3].pulseActive);
  for (uint16_t encoded = 0; encoded < 1023u * 4; ++encoded) midiOutQueue.pop();
  CHECK_EQ(dsEngineParamSet(&engine, clockMode, false, 1), DS_PARAM_READY);
  CHECK_EQ(engine.crowOutputMode[3], 1);
  CHECK(!bank.buses[3].pulseActive);
  dsStockModeScan(120);
  const std::vector<byte> cycle = {0xb0, 109, 127, 0xb0, 109, 0};
  CHECK(host::serialOutput() == cycle);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
}

// TEST-009
TEST(ds_stock_music_mod_virtual_clock_overlaps_use_first_low_across_rollover) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  DsVirtualCvBank& bank = *engine.virtualCv;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 5), DS_PARAM_READY);
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, {0, 655360, 0, 1, 109, 0, true, false}));
  dsStockModeScan(60);
  host::clearSerialOutput();

  const uint32_t start = UINT32_MAX - 40000;
  CHECK_EQ(dsVirtualCvClockPulse(bank, start, 90000), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvClockPulse(bank, start + 30000, 120000), DS_MIDI_ACCEPTED);
  CHECK_EQ(bank.buses[3].pulseDuration, 90000u);
  CHECK_EQ(dsVirtualCvClockPulse(bank, start + 50000, 15000), DS_MIDI_ACCEPTED);
  CHECK_EQ(bank.buses[3].pulseStart, start);
  CHECK_EQ(bank.buses[3].pulseDuration, 65000u);
  CHECK(dsVirtualCvBankServiceCc(bank, start + 64999));
  linn::drainMidi();
  const std::vector<byte> high = {0xb0, 109, 127};
  CHECK(host::serialOutput() == high);
  CHECK(dsVirtualCvBankServiceCc(bank, start + 65000));
  CHECK(!bank.buses[3].pulseActive);
  linn::drainMidi();
  CHECK_EQ(dsVirtualCvClockPulse(bank, start + 70000, 100000), DS_MIDI_ACCEPTED);
  CHECK(dsVirtualCvBankServiceCc(bank, start + 150000));
  CHECK(bank.buses[3].pulseActive);
  linn::drainMidi();
  CHECK(dsVirtualCvBankServiceCc(bank, start + 170000));
  CHECK(!bank.buses[3].pulseActive);
  linn::drainMidi();
  const std::vector<byte> edges = {0xb0, 109, 127, 0xb0, 109, 0, 0xb0, 109, 127, 0xb0, 109, 0};
  CHECK(host::serialOutput() == edges);
}

// TEST-007
TEST(ds_stock_music_chord_strums_reference_voicing_and_tempo) {
  for (byte direction : {2, 3}) {
    linn::reset(200);
    CHECK(dsStockProductBoot());
    dsStockModeSelect();
    dsStockModeScan(700);
    CHECK(dsSurfaceActive());
    if (!dsSurfaceActive()) return;
    DsMode& mode = *dsSurfaceMode;
    DsEngine& engine = *mode.engine;
    const struct { uint16_t target; double value; } settings[] = {
      {DS_TARGET_CHORD_RANGE, 8}, {DS_TARGET_CHORD_NOTES, 3}, {DS_TARGET_CHORD_INVERSION, 1},
      {DS_TARGET_CHORD_DYNAMICS, 69.5}, {DS_TARGET_CHORD_RAMP, -50.25},
      {DS_TARGET_CHORD_DIVISION, 10}, {DS_TARGET_CHORD_DURATION, 12},
      {DS_TARGET_CHORD_STRUM, direction}, {DS_TARGET_CHORD_STRUM_LENGTH, 15},
      {DS_TARGET_CHORD_STRUM_CURVE, 60}
    };
    engine.chord.steps[0][0] = 1;
    for (const auto& setting : settings)
      CHECK_EQ(dsEngineParamSet(&engine, setting.target, false, setting.value), DS_PARAM_READY);

    host::clearSerialOutput();
    CHECK(dsSurfaceRequestStart(micros()));
    uint32_t onsets[3] = {};
    for (byte ordinal = 0; ordinal < 3; ++ordinal) {
      for (uint16_t scan = 0; scan < 420 && host::serialOutput().size() < 3u * (ordinal + 1); ++scan)
        dsStockModeScan(1);
      CHECK_EQ(host::serialOutput().size(), 3u * (ordinal + 1));
      onsets[ordinal] = micros();
      if (ordinal == 0) {
        CHECK_EQ(dsPanelSelectPage(*mode.panel, *mode.grid, DS_PAGE_SONG), DS_PANEL_APPLIED);
        mode.panel->selection[DS_PAGE_SONG] = 2;
        CHECK_EQ(dsPanelEditDelta(*mode.panel, engine, -40), DS_PANEL_APPLIED);
        CHECK_EQ(engine.runtime.clock.tempo, 80);
      }
    }
    // Pinned voicing (scale 1, degree 1, range 8, max notes 3, inversion 1).
    // For curve 60 the first sleep uses 120 BPM, the second uses 80 BPM.
    CHECK_NEAR(onsets[1] - onsets[0], 118115u, 2400u);
    CHECK_NEAR(onsets[2] - onsets[1], 322828u, 2400u);
    const byte outer[] = {52, 79};
    const bool descending = direction == 3;
    const std::vector<byte> played = {0x90, outer[descending], 88, 0x90, 67, 66, 0x90, outer[!descending], 43};
    CHECK(host::serialOutput() == played);

    CHECK(dsSurfaceRequestStop());
    dsStockModeScan(60);
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    std::vector<byte> expected = played;
    expected.insert(expected.end(), {0x80, outer[!descending], 0, 0x80, 67, 0, 0x80, outer[descending], 0});
    CHECK(host::serialOutput() == expected);
  }
}

// TEST-007
TEST(ds_stock_music_chord_stop_cancels_strum_but_preserves_note_tail) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsEngine& engine = *dsSurfaceMode->engine;
  engine.chord.steps[0][0] = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 15), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 12), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM_LENGTH, false, 15), DS_PARAM_READY);

  host::clearSerialOutput();
  dsStockModeTap(23, 0);
  dsStockModeScan(40);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(engine.chord.strum.active);
  const std::vector<byte> firstNote = {0x90, 48, 88};
  CHECK(host::serialOutput() == firstNote);

  dsStockModeTap(20, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED);
  dsStockModeTap(20, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  CHECK(host::serialOutput() == firstNote);
  CHECK(!engine.chord.strum.active);
  CHECK_EQ(engine.chord.pendingCount, 0);

  dsStockModeScan(2300);
  const std::vector<byte> oneTail = {0x90, 48, 88, 0x80, 48, 0};
  CHECK(host::serialOutput() == oneTail);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
}

// TEST-012 Diagnostic counters use the production clock dispatch and File readout.
TEST(ds_stock_diagnostics_report_measured_scan_and_pulse_data) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsDiagnosticsInitialize();
  for (unsigned frame = 0; frame <= 20; ++frame) {
    host::setMicros(0xffff0000u + frame * 5500u + (frame == 20 ? 1000 : 0));
    dsDiagnosticsScan();
  }
  CHECK_EQ(dsDiagnosticsP95(0), 5504u);
  CHECK_EQ(dsDiagnosticsP95(1), 0u);
  CHECK_EQ(dsDiagnosticsP95(2), 0u);

  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  CHECK(dsSurfaceRequestStart(micros()));
  dsStockModeScan(450);
  CHECK(dsDiagnosticsP95(1) != 0);
  CHECK(dsDiagnosticsP95(2) != 0);
  CHECK(dsDiagnostics.maximum[2] != 0);
  CHECK(dsMidiQueueCc(5, 74, 64));
  CHECK(dsDiagnostics.queued >= 4);
  dsStockModeTap(25, 3);
  for (byte index = 0; index < DS_FILE_DIAGNOSTICS_SELECTION; ++index) dsStockModeTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], DS_FILE_DIAGNOSTICS_SELECTION);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strcmp(readout.value, "STOP TO READ"), 0);

  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strncmp(readout.label, "SCAN 5504 ", 10), 0);
  CHECK_EQ(readout.value[0], 'P');
  dsStockModeTap(23, 0);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(!mode.panel->fileConfirm);
}

TEST(ds_stock_diagnostics_reports_maxima_and_clock_loss_through_file) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsDiagnosticsInitialize();
  for (uint32_t now : {100u, 5600u, 12100u}) {
    host::setMicros(now);
    dsDiagnosticsScan();
  }
  CHECK_EQ(dsDiagnostics.maximum[0], 6500u);
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  DsMode& mode = *dsSurfaceMode;
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_TEMPO, false, 120), DS_PARAM_READY);
  CHECK(dsSurfaceRequestStart(micros()));
  dsStockModeScan(450);
  host::advanceMicros(42000);
  dsStockModeScan(100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(dsDiagnostics.backlog, 4u);
  CHECK(dsDiagnostics.maximum[1] >= 42000u);
  CHECK(dsDiagnostics.serviceMaximum > 0);

  dsStockModeTap(25, 3);
  for (byte index = 0; index < DS_FILE_DIAGNOSTICS_MAXIMA; ++index) dsStockModeTap(23, 2);
  CHECK_EQ(mode.panel->selection[DS_PAGE_FILE], DS_FILE_DIAGNOSTICS_MAXIMA);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strcmp(readout.value, "STOP TO READ"), 0);
  CHECK(dsSurfaceRequestStop());
  dsStockModeScan(100);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);

  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK_EQ(dsDiagnostics.syncLosses, 0u);
  linn::midiIn({0xf8});
  dsStockModeScan(540);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK(mode.asyncEngine->runtime.midiRestartRequired);
  CHECK_EQ(dsDiagnostics.syncLosses, 1u);
  CHECK(dsPanelDescribe(*mode.panel, *mode.engine, readout));
  CHECK_EQ(strncmp(readout.label, "SCAN MAX 6500/", 14), 0);
  CHECK_EQ(strncmp(readout.value, "SVC", 3), 0);
  CHECK(strstr(readout.value, " B4 L1"));
  dsStockModeTap(23, 0);
  CHECK(!mode.panel->fileConfirm);
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(24);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  CHECK(!mode.asyncEngine->runtime.midiRestartRequired);
  CHECK_EQ(dsDiagnostics.syncLosses, 1u);
}

TEST(ds_stock_diagnostics_counts_real_external_pulse_backlog) {
  linn::reset(200);
  CHECK(dsStockProductBoot());
  dsDiagnosticsInitialize();
  dsStockModeSelect();
  dsStockModeScan(700);
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  linn::midiIn({0xfa, 0xf8});
  dsStockModeScan(24);
  CHECK_EQ(dsDiagnostics.backlog, 1u);
  linn::midiIn({0xf8});
  dsStockModeScan(24);
  CHECK_EQ(dsDiagnostics.backlog, 2u);
  CHECK_EQ(dsSurfaceMode->engine->runtime.lattice.transport, 4u);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
}
