/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The caller must have stopped all ordinary producers before binding.
boolean dsSurfaceSequencersIdle() {
  for (byte split = 0; split < NUMSPLITS; ++split) {
    if (seqState[split].running || seqState[split].previewEvent.isActive()) return false;
    for (byte step = 0; step < MAX_SEQUENCER_STEPS; ++step)
      for (byte event = 0; event < MAX_SEQUENCER_STEP_EVENTS; ++event)
        if (seqState[split].steps[step].events[event].isActive()) return false;
  }
  return true;
}

void dsSurfaceRebaseStoppedClock(DsEngine& engine, uint32_t now) {
  engine.runtime.clock.lastMicros = now;
  engine.serviceMicros = now;
  for (byte i = 0; i < 4; ++i) engine.lfos[i].lastMicros = now;
  dsSurfaceLastService = now;
}

static uint8_t dsSurfaceCaptured[MAXCOLS];

boolean dsSurfaceBind(DsMode& mode) {
#ifndef LINN_DESKTOP
  if (!mode.asyncEngine) return false;
#endif
  if (dsSurfaceMode || !dsWorkspaceOutsideArena(&mode, sizeof(mode)) ||
      LINNMODEL != 200 || NUMCOLS != MAXCOLS || displayMode != displayNormal ||
      Device.serialMode || userFirmwareActive || controlModeActive ||
      Split[LEFT].sequencer || Split[RIGHT].sequencer ||
      !dsSurfaceSequencersIdle() ||
      dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE || mode.phase != DS_MODE_ACTIVE ||
      mode.engine != &dsWorkspaceArena.dreamsequence.engine ||
      mode.grid != &dsWorkspaceArena.dreamsequence.grid || mode.panel != &dsWorkspaceArena.dreamsequence.panel ||
      mode.engine->runtime.lattice.pulsing || mode.engine->runtime.notes.activeCount ||
      (mode.engine->virtualNotes && (mode.engine->virtualNotes->activeCount || mode.engine->virtualNotes->panic)) ||
      mode.engine->runtime.notes.panic || mode.engine->runtime.fault ||
      (mode.asyncEngine && (mode.asyncEngine->runtime.timelineOwned || mode.asyncEngine->runtime.servicing ||
                            mode.asyncEngine->runtime.continuation.active)))
    return false;
  boolean wasEnabled = mode.engine->runtime.lattice.enabled;
  mode.engine->runtime.lattice.enabled = false;
  if (dsEngineSetMeter(*mode.engine, mode.engine->meterNumerator, mode.engine->meterDenominator) != DS_PARAM_READY) {
    mode.engine->runtime.lattice.enabled = wasEnabled;
    return false;
  }
  dsSurfaceRebaseStoppedClock(*mode.engine, micros());
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  dsSurfaceMode = &mode;
  memset(dsSurfaceCaptured, 0, sizeof(dsSurfaceCaptured));
  dsSurfaceDirty = true;
  dsSurfaceLastPaint = 0;
  return true;
}

void dsSurfaceUnbind(DsMode& mode) {
  if (dsSurfaceMode == &mode) {
    if (mode.directGeneratorPending) {
      if (mode.engine->generator && mode.engine->generator->adapter && !mode.directGeneratorReset && !mode.directGeneratorQueued)
        dsEngineEventCancel(mode.engine->generator->adapter);
      mode.directGeneratorPending = false;
      mode.directGeneratorReset = false;
      mode.directGeneratorMidiStopped = false;
      mode.directGeneratorQueued = false;
    }
    dsSurfaceMode = NULL;
    dsSurfaceDirty = false;
    dsSurfacePlayback = DS_SURFACE_STOPPED;
  }
}

boolean dsSurfaceActive() {
  return dsSurfaceMode && dsWorkspaceOwner == DS_WORKSPACE_DREAMSEQUENCE &&
    dsSurfaceMode->phase == DS_MODE_ACTIVE && dsSurfaceMode->engine == &dsWorkspaceArena.dreamsequence.engine &&
    dsSurfaceMode->grid == &dsWorkspaceArena.dreamsequence.grid &&
    dsSurfaceMode->panel == &dsWorkspaceArena.dreamsequence.panel;
}

boolean dsSurfaceOwns(byte column, byte row) {
  if (!dsSurfaceActive() || column >= NUMCOLS || row >= 8) return false;
  if (dsSurfaceCaptured[column] & (1u << row)) return true;
  if (column >= 1 && column <= 16) return dsSurfaceMode->grid->owner[(column - 1) * 8 + row] != 0;
  if (column >= 17 && column <= 25 && row < 4)
    return (dsSurfaceMode->panel->held[row] & (1u << (column - 17))) != 0;
  return false;
}

int16_t dsSurfaceX() {
  int position = sensorCell->calibratedX();
  return constrain(position, 0, 4095);
}

boolean dsSurfaceCaptureTouch(DsTouchQueue& queue, byte kind, uint32_t nowMicros, uint32_t nowMillis) {
  if (!dsSurfaceActive() || !sensorCell || sensorCol == 0 || sensorCol >= NUMCOLS || sensorRow >= 8 ||
      kind < DS_TOUCH_DOWN || kind > DS_TOUCH_UP) return false;
  if (kind == DS_TOUCH_DOWN) sensorCell->clearMusicalData();
  uint16_t x = kind != DS_TOUCH_UP && dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow) == DS_PANEL_STRIP ?
    dsSurfaceX() : 0;
  DsTouchEvent touch = {nowMicros, nowMillis, x, sensorCol, sensorRow, kind};
  return dsTouchQueuePush(queue, touch);
}

boolean dsSurfaceShuffleTarget(uint16_t target) {
  if (target < DS_TARGET_SEQ_SHUFFLE_1 ||
      target > DS_TARGET_SEQ_SHUFFLE_LOOP_1 + 2 * DS_TARGET_SEQ_STRIDE) return false;
  return (target - DS_TARGET_SEQ_SHUFFLE_1) % DS_TARGET_SEQ_STRIDE <= 1;
}

DsPanelResult dsSurfaceSequenceTrigger(DsMode& mode, uint16_t target) {
  byte track = 0;
  DsSeqSignal signal = DS_SEQ_TRIGGER_START;
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.engine ||
      !dsEngineTriggerTarget(target, track, signal)) return DS_PANEL_UNSUPPORTED;
  if (mode.engine->randomOwner || mode.engine->runtime.lattice.pulsing ||
      (mode.asyncEngine && mode.asyncEngine->runtime.continuation.active) || dsSurfaceRuntimeBusy() ||
      (mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned && !dsSurfaceOrderedShuffleAllowed(mode)))
    return DS_PANEL_BUSY;
  return dsEngineSeqApplySignal(mode.engine->tracks[track], signal) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

DsPanelResult dsSurfaceBeginGenerator(DsMode& mode, uint16_t target) {
  DsEngineEventAdapter* adapter = mode.engine->generator->adapter;
  DsEventRecord record = {};
  record.target = target;
  record.operation = DS_EVENT_INVOKE;
  DsEventOperationResult result = dsEngineEventBegin(adapter, *mode.engine, record);
  if (result == DS_EVENT_OP_BUSY) return DS_PANEL_BUSY;
  if (result != DS_EVENT_OP_ACCEPTED) return DS_PANEL_ERROR;
  mode.engine->generator->resetPosition = false;
  mode.directGeneratorReset = false;
  mode.directGeneratorMidiStopped = false;
  mode.directGeneratorQueued = false;
  mode.directGeneratorTarget = target;
  mode.directGeneratorPending = true;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsSurfaceRequestAction(DsMode& mode, uint16_t target) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.engine->generator ||
      !mode.engine->generator->bound || !mode.engine->generator->adapter ||
      !((target >= DS_TARGET_CHORD_GENERATE && target <= DS_TARGET_GENERATE) || dsSurfaceShuffleTarget(target)))
    return DS_PANEL_UNSUPPORTED;
  boolean ordered = mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned;
  if (ordered && (target == DS_TARGET_CHORD_GENERATE || target == DS_TARGET_GENERATE) && !mode.directGeneratorPending && !dsSurfaceRuntimeBusy() &&
      dsSurfacePlayback != DS_SURFACE_START_REQUESTED && dsSurfacePlayback != DS_SURFACE_RESET_REQUESTED)
    return dsSurfaceOrderedBackground(mode, target);
  if (mode.directGeneratorPending || dsSurfaceRuntimeBusy() ||
      (ordered && (!(dsSurfaceShuffleTarget(target) || target == DS_TARGET_SEQ_GENERATE) || !dsSurfaceOrderedShuffleAllowed(mode))) ||
      dsSurfacePlayback == DS_SURFACE_START_REQUESTED ||
      dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) return DS_PANEL_BUSY;
  if (mode.engine->randomOwner || mode.engine->runtime.lattice.pulsing ||
      (mode.asyncEngine && mode.asyncEngine->runtime.continuation.active)) {
    if (ordered) return DS_PANEL_BUSY;
    mode.directGeneratorPending = true;
    mode.directGeneratorQueued = true;
    mode.directGeneratorTarget = target;
    return DS_PANEL_APPLIED;
  }
  return dsSurfaceBeginGenerator(mode, target);
}

DsPanelResult dsSurfaceRequestGenerator(DsMode& mode, uint16_t target) {
  if (target < DS_TARGET_CHORD_GENERATE || target > DS_TARGET_GENERATE) return DS_PANEL_UNSUPPORTED;
  return dsSurfaceRequestAction(mode, target);
}

DsPanelResult dsSurfaceStageArrangerShift(DsMode& mode, int8_t delta) {
  DsGridState& grid = *mode.grid;
  if (!grid.timelineHeld || (delta != -1 && delta != 1) || !dsModeArrangerShiftAvailable(mode))
    return DS_PANEL_UNSUPPORTED;
  if (dsModeArrangerShiftBusy(mode)) return DS_PANEL_BUSY;
  int value = (int)grid.timelineShift + delta;
  grid.timelineShift = value < -64 ? -64 : value > 64 ? 64 : value;
  grid.timelineShiftMode = true;
  return DS_PANEL_APPLIED;
}

static void dsSurfaceCommitArrangerShift(DsMode& mode) {
  if (!mode.grid->timelinePending || mode.grid->timelineHeld) return;
  DsPanelResult result = dsModeRequestArrangerShift(mode, mode.grid->timelineSegment, mode.grid->timelineShift);
  if (result == DS_PANEL_APPLIED) {
    mode.grid->timelinePending = false;
    mode.grid->timelineShiftMode = false;
    mode.grid->timelineShift = 0;
    mode.grid->timelineSegment = 0;
    dsSurfaceDirty = true;
  }
}

DsPanelResult dsSurfaceMaskDelta(DsMode& mode, int16_t delta) {
  DsGridState& grid = *mode.grid;
  if (!grid.maskEditing || !delta || grid.maskSelected < 1 || grid.maskSelected > 8 ||
      mode.engine->harmony.scale < 1 || mode.engine->harmony.scale > 9) return DS_PANEL_INVALID;
  byte scale = mode.engine->harmony.scale;
  if (grid.maskPresetFocus) {
    byte selected = constrain((int)grid.maskPreset + delta, 1, dsMaskPresetCount());
    if (!dsEngineSetMaskPreset(*mode.engine, scale, grid.maskSelected, selected)) return DS_PANEL_ERROR;
    grid.maskPreset = selected;
  }
  else {
    grid.maskSelected = constrain((int)grid.maskSelected + delta, 1, 8);
    grid.maskPreset = mode.engine->scaleMaskPresets[scale - 1][grid.maskSelected - 1];
  }
  return DS_PANEL_APPLIED;
}

boolean dsSurfaceFractionalField(const DsMode& mode) {
  if (!mode.engine || !mode.panel || !mode.grid || mode.grid->maskEditing || mode.grid->timelineHeld || mode.grid->viewHeld)
    return false;
  if (mode.mappedEventGrid && mode.mappedEventGrid->active) {
    const DsMappedEventGrid& view = *mode.mappedEventGrid;
    return mode.mappedEditor == &view.editor && view.fieldReady && view.editor.draftPresent &&
      (view.field == DS_EVENT_FIELD_VALUE || view.field == DS_EVENT_FIELD_MINIMUM || view.field == DS_EVENT_FIELD_MAXIMUM) &&
      dsEventDraftTarget(*mode.engine, view.editor.draft.target, dsEventViewGeneratorAvailable(mode)).fractional;
  }
  uint16_t target = 0;
  DsEngineNumberRef numeric;
  return dsPanelCurrentTarget(*mode.panel, target) && dsEngineNumberTarget(*mode.engine, target, numeric) && numeric.floatingValue;
}

static byte dsSurfaceHeldChord(DsMode& mode, byte& foundColumn, byte& foundRow) {
  foundColumn = foundRow = 0;
  if (!mode.grid || !mode.engine || mode.grid->view != DS_GRID_CHORD || mode.grid->viewHeld ||
      mode.grid->timelineHeld || mode.grid->maskEditing || (mode.mappedEventGrid && mode.mappedEventGrid->active)) return 0;
  byte count = 0;
  for (byte column = 1; column <= 14; ++column) for (byte row = 0; row < 8; ++row) {
    uint16_t held = mode.grid->owner[(column - 1) * 8 + row];
    byte kind = held & 7u, pattern = (held >> 3) & 3u, step = (held >> 5) & 15u;
    if ((kind == 1 || kind == 2) && mode.engine->chord.steps[pattern][step] == column) {
      foundColumn = column;
      foundRow = row;
      ++count;
    }
  }
  return count;
}

boolean dsSurfaceDeferredReady(const DsMode& mode) {
  for (byte i = 0; i < 128; ++i) if (mode.grid->owner[i]) return false;
  return !mode.storageFence && !dsModeStoragePending(mode) && !mode.directGeneratorPending &&
    !mode.copySource && !mode.copyQueueCount && !mode.engine->randomOwner &&
    !dsModeArrangerShiftBusy(mode) && !dsModeMaskTransferBusy(mode) &&
    (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active);
}

static DsPanelResult dsSurfaceDeferredDelta(DsMode& mode, int16_t delta) {
  DsPanelDeferredSession* session = mode.deferredPanel;
  dsPanelUseAlt(*mode.panel);
  if (!session) return DS_PANEL_UNSUPPORTED;
  if (mode.panel->page >= DS_PAGE_COUNT) return DS_PANEL_INVALID;
  if (session->state == DS_DEFER_SESSION_COMMITTING) return DS_PANEL_BUSY;
  DsPanelResult result = DS_PANEL_APPLIED;
  if (session->state != DS_DEFER_SESSION_EDITING) {
    dsStockFileBeginDeferred(mode);
    result = dsPanelDeferredSessionBegin(*session, *mode.panel, *mode.engine);
  }
  else if (!session->preview.valid || session->preview.page != mode.panel->page ||
           session->preview.selection != mode.panel->selection[mode.panel->page])
    result = dsPanelDeferredSessionSelect(*session, *mode.panel);
  if (result == DS_PANEL_APPLIED) {
    result = dsPanelDeferredSessionStage(*session, *mode.panel, delta);
    if (result == DS_PANEL_APPLIED) mode.panel->alt = DS_ALT_EDITING;
  }
  return result;
}

static void dsSurfaceRaiseNotice(DsPanelState& panel, DsPanelNotice kind, const DsTouchEvent& touch) {
  if (panel.notifications < 2) return;
  panel.noticeKind = kind;
  panel.noticeCell = (touch.column << 3) | touch.row;
}

static void dsSurfacePreviewNote(DsMode& mode, byte column, byte row, uint32_t now) {
  if (!mode.panel->previewNotes ||
      (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PAUSED)) return;
  DsEngine& engine = *mode.engine;
  if (dsEngineMidiClockOnsetsBlocked(engine) || engine.runtime.fault || engine.runtime.notes.panic) return;
  if (mode.grid->view == DS_GRID_SEQUENCE && column <= 12) {
    DsEngineTrack& track = engine.tracks[mode.grid->track];
    DsSeqPending& pending = track.pending;
    int32_t note;
    byte velocity;
    if (pending.count || !dsMapNote(engine.harmony, track.sequence.noteMap, column, track.sequence.octave, note) ||
        note < -36 || note > 91 || !dsVelocityUnramped(track.dynamics, velocity) || !velocity) return;
    pending = {{(byte)(note + 36)}, 1, 0, velocity, track.channel, engine.dedupeTicks, track.voice, track.duration};
    mode.panel->previewActive = true;
  }
  else if (mode.grid->view == DS_GRID_CHORD && column <= 14) {
    DsEngineChord& chord = engine.chord;
    if (chord.pendingCount && !chord.strum.active) return;
    uint32_t intervals = 0;
    byte scale = engine.harmony.scale;
    byte step = 7 - row + mode.grid->offset;
    DsCustomChordStatus custom = engine.chordLookup ?
      engine.chordLookup(engine.chordLookupContext, scale, chord.activePattern, column, step, intervals) : DS_CUSTOM_DEFAULT;
    if (custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) return;
    DsNoteMapContext previous = engine.harmony;
    if (!dsSetChord(engine.harmony, scale, column, custom == DS_CUSTOM_PRESENT, intervals)) return;
    engine.serviceMicros = now;
    if (dsEngineScheduleChord(engine) != DS_SEQ_INVALID) mode.panel->previewActive = true;
    engine.harmony = previous;
  }
}

static byte dsPanelEncoderNumber(DsPanelKey key) {
  if (key == DS_PANEL_GRID_UP || key == DS_PANEL_GRID_DOWN) return 1;
  if (key == DS_PANEL_PREVIOUS || key == DS_PANEL_NEXT) return 2;
  return key == DS_PANEL_MINUS || key == DS_PANEL_PLUS ? 3 : 0;
}

static byte dsPanelEncoderUnits(byte choice) { return 5 - (choice + 1) / 2; }

static DsPanelResult dsSurfaceCopyPattern(DsMode& mode, byte kind, uint16_t source, uint16_t destination) {
  if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
  byte from = (source >> 3) & 3, to = (destination >> 3) & 3;
  if (kind == 3) {
    DsStockEditResult copied = dsStockSongCopyChordPattern(*mode.stockRecords, from, to);
    if (copied == DS_STOCK_EDIT_FULL || copied == DS_STOCK_EDIT_INVALID)
      return dsStockEditPanelResult(copied, DS_PANEL_CHORD_POOL_FULL);
    DsEngineChord& chord = mode.engine->chord;
    memcpy(chord.steps[to], chord.steps[from], sizeof(chord.steps[to]));
    chord.lengths[to] = chord.lengths[from];
  }
  else {
    const DsSeqTrack& src = mode.engine->tracks[source >> 9].sequence;
    DsSeqTrack& dst = mode.engine->tracks[destination >> 9].sequence;
    memcpy(dst.rows[to], src.rows[from], sizeof(dst.rows[to]));
    dst.lengths[to] = src.lengths[from];
  }
  return DS_PANEL_APPLIED;
}

static void dsSurfacePatternPress(DsMode& mode, const DsTouchEvent& touch, byte previousHeld) {
  DsGridState& grid = *mode.grid;
  uint16_t& destination = grid.owner[(touch.column - 1) * 8 + touch.row];
  if (!previousHeld) {
    grid.patternSource = destination;
    grid.patternStarted = touch.micros;
    if ((destination & 7u) == 4) {
      memset(grid.patternChoices, 255, sizeof(grid.patternChoices));
      grid.patternChoices[destination >> 9] = (destination >> 3) & 3;
    }
    return;
  }
  const uint16_t source = grid.patternSource;
  const byte kind = source & 7u;
  if (kind == 4 && grid.view == DS_GRID_SEQUENCE) {
    const byte sourceTrack = source >> 9;
    const byte destinationTrack = destination >> 9;
    if (grid.patternLinked || (sourceTrack != destinationTrack &&
        (uint32_t)(touch.micros - grid.patternStarted) < 100000)) {
      grid.patternLinked = true;
      grid.patternChoices[destinationTrack] = (destination >> 3) & 3;
      destination = (destination & ~7u) | 4u;
      return;
    }
    grid.patternChoices[sourceTrack] = 255;
  }
  else if (kind != 3 || grid.view != DS_GRID_CHORD) return;

  mode.rotationFeedback = dsSurfaceCopyPattern(mode, kind, source, destination);
  if (mode.rotationFeedback == DS_PANEL_APPLIED) dsSurfaceRaiseNotice(*mode.panel, DS_NOTICE_COPY, touch);
}

void dsSurfaceDownSnapshot(const DsTouchEvent& touch) {
  const bool repeat = touch.kind == DS_TOUCH_MOVE;
  if (!dsSurfaceActive() || touch.column == 0 || touch.column >= NUMCOLS || touch.row >= 8 || touch.x > 4095 ||
      (touch.kind != DS_TOUCH_DOWN && !repeat)) return;
  DsMode& mode = *dsSurfaceMode;
  if (repeat && (!mode.panel->repeatKey || mode.panel->repeatKey != dsPanelKeyAt(LINNMODEL, touch.column, touch.row))) return;
  if (mode.engine->transportSeeking) {
    if (dsPanelKeyAt(LINNMODEL, touch.column, touch.row) == DS_PANEL_K2) dsSurfacePlayback = DS_SURFACE_STOP_REQUESTED;
    return;
  }
  if (dsIntegrationRunnerGenerationScratchActive(mode)) return;
  if (dsIntegrationRunnerFaulted(mode)) {
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, touch.column, touch.row);
    if (key == DS_PANEL_INFO || key == DS_PANEL_K2 || key == DS_PANEL_K3) {
      DsPanelEvent event = {};
      if (dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, true, event) && event.valid) {
        if (key == DS_PANEL_INFO)
          dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
        else if (key == DS_PANEL_K2) { mode.faultExitConfirm = false; mode.rotationFeedback = DS_PANEL_IGNORED; }
        else if (!mode.faultExitConfirm) { mode.faultExitConfirm = true; mode.rotationFeedback = DS_PANEL_IGNORED; }
        else if (!dsIntegrationRunnerDiscardFault(mode)) { mode.faultExitConfirm = false; mode.rotationFeedback = DS_PANEL_BUSY; }
        dsSurfaceDirty = true;
      }
    }
    return;
  }
  DsFileProgress fileProgress = dsFileActionsProgress(mode);
  if (mode.panel->songExit || fileProgress == DS_FILE_WORKING || fileProgress == DS_FILE_RECOVERY) {
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, touch.column, touch.row);
    if (key == DS_PANEL_INFO || (fileProgress == DS_FILE_WORKING && key == DS_PANEL_K2 &&
                                  (mode.panel->page == DS_PAGE_FILE || mode.panel->songExit))) {
      DsPanelEvent event = {};
      if (dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, true, event) && event.valid) {
        if (key == DS_PANEL_INFO) dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
        else dsFileActionsCancel(mode);
        dsSurfaceDirty = true;
      }
    }
    else if (mode.panel->songExit && fileProgress != DS_FILE_WORKING) dsStockFileExitKey(mode, key);
    return;
  }
  if (mode.deferredPanel && (mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING ||
      (mode.deferredPanel->state == DS_DEFER_SESSION_EDITING && !(mode.panel->held[0] & 7u)))) {
    DsPanelDeferredSession& session = *mode.deferredPanel;
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, touch.column, touch.row);
    boolean waiting = session.state == DS_DEFER_SESSION_EDITING;
    boolean failed = session.state == DS_DEFER_SESSION_COMMITTING &&
      (session.commit.status == DS_DEFER_COMMIT_ERROR || session.commit.status == DS_DEFER_COMMIT_UNSUPPORTED);
    if (key == DS_PANEL_INFO) {
      DsPanelEvent event = {};
      if (dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, true, event)) {
        dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
        dsSurfaceDirty = true;
      }
    }
    else if ((waiting && key == DS_PANEL_K2) || (failed && (key == DS_PANEL_K2 || key == DS_PANEL_K3)) ||
        (!waiting && !failed && key == DS_PANEL_K2)) {
      DsPanelEvent event = {};
      if (dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, true, event) && event.valid) {
        boolean ok = waiting || failed ? (key == DS_PANEL_K2 ? dsPanelDeferredSessionCancel(session) :
                                         dsPanelDeferredSessionRetry(session)) :
                                        (key == DS_PANEL_K2 && dsSurfaceRequestPause());
        mode.rotationFeedback = ok ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
        dsSurfaceDirty = true;
      }
    }
    return;
  }
  if (dsModeMaskLoadBusy(mode)) return;
  if (touch.column <= 16) {
    if (mode.chordEditor && !mode.chordEditor->quick && !mode.panel->infoHeld) {
      dsChordEditorGridDown(mode, touch.column, touch.row);
      dsSurfaceDirty = true;
      return;
    }
    if (mode.grid->maskEditing) {
      uint16_t& owner = mode.grid->owner[(touch.column - 1) * 8 + touch.row];
      if (!mode.panel->infoHeld && !owner && (touch.column <= 12 || touch.column == 16)) {
        byte mask = 8 - touch.row;
        if (touch.column == 16 || dsEngineSetScaleMask(*mode.engine, mode.engine->harmony.scale, mask,
            mode.engine->scaleMasks[mode.engine->harmony.scale - 1][mask - 1] ^ (1u << (touch.column - 1)))) {
          mode.grid->maskSelected = mask;
          mode.grid->maskPreset = mode.engine->scaleMaskPresets[mode.engine->harmony.scale - 1][mask - 1];
          owner = 1;
        }
      }
      dsSurfaceDirty = true;
      return;
    }
    byte x = 0, y = 0;
    if (mode.mappedEventGrid && mode.mappedEventGrid->active && !mode.panel->infoHeld) {
      dsEventViewGridDown(mode, touch.column, touch.row);
      dsSurfaceDirty = true;
      return;
    }
    boolean arrangerCoordinates = !mode.panel->infoHeld && mode.grid->view == DS_GRID_ARRANGER &&
      dsGridCoordinates(LINNMODEL, touch.column, touch.row, x, y);
    boolean copyEvents = arrangerCoordinates && y == 5;
    boolean copyPattern = arrangerCoordinates && y <= 4 && mode.stockRecords;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    boolean mappedPattern = mode.mappedShift && arrangerCoordinates && y <= 4;
    copyPattern |= mappedPattern;
#endif
    if (mode.grid->timelineHeld && (copyEvents || copyPattern)) {
      uint16_t& owner = mode.grid->owner[(touch.column - 1) * 8 + touch.row];
      if (!owner) {
        mode.rotationFeedback = DS_PANEL_UNSUPPORTED;
        if (!mode.grid->timelineShiftMode) {
          byte source = mode.grid->timelineSegment, destination = x + mode.grid->arrangerOffset;
          byte pattern = y == 5 ? 0 : y;
          if (mode.stockRecords) mode.rotationFeedback = dsStockSurfaceCopySegment(mode, source, destination, pattern);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
          else mode.rotationFeedback = dsModeRequestMappedSegmentCopy(mode, source, destination, pattern);
#endif
          if (mode.rotationFeedback == DS_PANEL_APPLIED) dsSurfaceRaiseNotice(*mode.panel, DS_NOTICE_COPY, touch);
        }
        mode.rotationFeedbackColumn = touch.column;
        mode.rotationFeedbackRow = touch.row;
        owner = 1;
      }
      dsSurfaceDirty = true;
      return;
    }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (mappedPattern) {
      uint16_t& owner = mode.grid->owner[(touch.column - 1) * 8 + touch.row];
      if (!owner && dsModeRequestMappedArrangerPattern(mode, x + mode.grid->arrangerOffset, y) == DS_PANEL_APPLIED)
        owner = 1;
      dsSurfaceDirty = true;
      return;
    }
#endif
    const byte patternHeld = mode.grid->patternHeld;
    DsGridResult applied = dsPanelGridTouch(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, touch.column, touch.row, true);
    if (mode.stockRecords && patternHeld != mode.grid->patternHeld) dsSurfacePatternPress(mode, touch, patternHeld);
    else if (applied == DS_GRID_APPLIED)
      dsSurfacePreviewNote(mode, touch.column, touch.row, touch.micros);
  }
  else {
    DsPanelEvent event = {};
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, touch.column, touch.row);
    if (repeat) event = {key, touch.column, true, true};
    else {
      if (!dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, true, event)) return;
      if (event.valid && mode.stockRecords && dsPanelEncoderNumber(key)) {
        mode.panel->repeatKey = key;
        mode.panel->repeatCount = 0;
        mode.panel->repeatDue = touch.millis + 320;
      }
    }
    if (key == DS_PANEL_STRIP) {
      int16_t position = touch.x;
      if (!mode.panel->stripActive) dsPanelStripBegin(*mode.panel, touch.column, position);
    }
    if (event.valid && event.down && mode.panel->infoHeld &&
        (event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_GRID_DOWN) && dsSurfaceFractionalField(mode)) {
      mode.panel->decimalPlaces = constrain((int)mode.panel->decimalPlaces +
        (event.key == DS_PANEL_GRID_UP ? 1 : -1), 0, 6);
      mode.panel->infoStartMillis = touch.millis;
    }
    else if (event.valid && event.down && mode.grid->maskEditing && event.key != DS_PANEL_INFO) {
      if (event.key == DS_PANEL_K2 || event.key == DS_PANEL_K3) mode.grid->maskEditing = false;
      else if (event.key == DS_PANEL_K1) dsPanelUseAlt(*mode.panel);
      else if (event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT)
        mode.grid->maskPresetFocus = event.key == DS_PANEL_NEXT;
      else if (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)
        dsSurfaceMaskDelta(mode, event.key == DS_PANEL_MINUS ? -1 : 1);
    }
    else if (event.valid && event.down && mode.chordEditor && event.key != DS_PANEL_INFO) {
      if (event.key == DS_PANEL_K1) dsPanelUseAlt(*mode.panel);
      if (mode.chordEditor->quick && (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS))
        mode.rotationFeedback = dsChordQuickDelta(mode, event.key == DS_PANEL_MINUS ? -1 : 1);
      else if (mode.chordEditor->quick && event.key == DS_PANEL_K3) {
        if (mode.chordEditor->status != DS_CHORD_EDITOR_READY || mode.chordEditor->quickCount || mode.chordEditor->quickReleased)
          mode.rotationFeedback = DS_PANEL_BUSY;
        else {
          mode.rotationFeedback = dsChordQuickRestorePreload(mode);
          if (mode.rotationFeedback == DS_PANEL_APPLIED) dsChordQuickUnbind(mode);
        }
      }
      else if (mode.chordEditor->quick && event.key == DS_PANEL_K2) mode.rotationFeedback = dsChordQuickPropagate(mode);
      else mode.rotationFeedback = dsChordEditorKey(mode, event.key);
    }
    else if (event.valid && event.down && mode.panel->page == DS_PAGE_FILE &&
             !(mode.panel->held[0] & 7u) && (event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT ||
              event.key == DS_PANEL_K2 || event.key == DS_PANEL_K3 ||
              (dsPanelFileHasDestination(mode.panel->selection[DS_PAGE_FILE]) &&
               (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)))) {
      byte& selected = mode.panel->selection[DS_PAGE_FILE];
      const bool fileAction = selected >= DS_FILE_ACTION_START;
      const bool preference = dsPanelFileIsPreference(selected);
      const byte destination = preference ? dsStockFileChoice(mode, selected) : mode.panel->fileSlot;
      DsFileProgress fileProgress = dsFileActionsProgress(mode);
      if (fileAction && event.key != DS_PANEL_K2 &&
          (fileProgress == DS_FILE_PENDING || fileProgress == DS_FILE_WORKING)) {
        mode.panel->fileResult = DS_PANEL_BUSY;
      }
      else if (event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT) {
        const int last = dsPanelFileLastSelection(mode);
        byte next = constrain((int)selected + (event.key == DS_PANEL_NEXT ? 1 : -1), 0, last);
        if (selected != next) mode.panel->fileChoice = 0;
        selected = next;
        mode.panel->fileConfirm = false;
        mode.panel->fileResult = DS_PANEL_IGNORED;
      }
      else if (selected >= DS_FILE_DIAGNOSTICS_SELECTION && !preference) {
        mode.panel->fileConfirm = false;
      }
      else if (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS) {
        int delta = event.key == DS_PANEL_PLUS ? 1 : -1;
        if (preference) mode.panel->fileChoice = constrain((int)destination + delta, 1, (int)dsPanelFileChoiceLimit(selected));
        else {
          const byte lastSlot = dsStockFileSurfaceAttached(mode) ? DS_STOCK_TEMPLATE_SLOT : 15;
          mode.panel->fileSlot = constrain((int)destination + delta, 0, lastSlot);
        }
        mode.panel->fileConfirm = false;
        mode.panel->fileResult = DS_PANEL_IGNORED;
      }
      else if (event.key == DS_PANEL_K2) {
        if (fileAction && !mode.panel->fileConfirm)
          dsFileActionsCancel(mode);
        mode.panel->fileChoice = 0;
        mode.panel->fileConfirm = false;
        mode.panel->fileResult = DS_PANEL_IGNORED;
      }
      else if (fileAction && !dsFileActionsAvailable(mode, selected - DS_FILE_ACTION_START)) {
        mode.panel->fileResult = DS_PANEL_UNSUPPORTED;
        mode.panel->fileConfirm = false;
      }
      else if (selected && !mode.panel->fileConfirm) mode.panel->fileConfirm = true;
      else {
        mode.rotationFeedback = fileAction ? dsFileActionsStart(mode, selected - DS_FILE_ACTION_START, destination) :
          selected == 2 ? dsModeDiscardMaskEdits(mode) : dsModeRequestMaskTransfer(mode, selected == 1);
        mode.panel->fileResult = mode.rotationFeedback;
        mode.panel->fileConfirm = false;
      }
    }
    else if (event.valid && event.down && mode.grid->viewHeld && mode.grid->view == DS_GRID_SEQUENCE &&
             event.key == DS_PANEL_K2 && !mode.grid->timelineHeld && !(mode.panel->held[0] & 7u) &&
             !(mode.mappedEventGrid && mode.mappedEventGrid->active)) {
      mode.grid->maskEditing = true;
      if (mode.grid->maskSelected < 1 || mode.grid->maskSelected > 8) mode.grid->maskSelected = 1;
      mode.grid->maskPresetFocus = false;
      mode.grid->maskPreset = mode.engine->scaleMaskPresets[mode.engine->harmony.scale - 1][mode.grid->maskSelected - 1];
    }
    else if (event.valid && event.down && mode.grid->viewHeld && event.key == DS_PANEL_K3 &&
             !mode.grid->timelineHeld && !(mode.panel->held[0] & 7u) &&
             !(mode.mappedEventGrid && mode.mappedEventGrid->active)) {
      byte target = (mode.grid->viewHeld & (1u << DS_GRID_CHORD)) &&
        (mode.grid->viewHeld & (1u << DS_GRID_SEQUENCE)) ? DS_TARGET_GENERATE :
        mode.grid->view == DS_GRID_CHORD ? DS_TARGET_CHORD_GENERATE :
        mode.grid->view == DS_GRID_SEQUENCE ? DS_TARGET_SEQ_GENERATE : 0;
      mode.rotationFeedback = target ? dsSurfaceRequestGenerator(mode, target) : DS_PANEL_UNSUPPORTED;
      mode.rotationFeedbackColumn = event.column;
      mode.rotationFeedbackRow = 0;
    }
    else if (event.valid && event.down && mode.grid->timelineHeld && !mode.grid->viewHeld &&
        (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)) {
      mode.rotationFeedback = dsSurfaceStageArrangerShift(mode, event.key == DS_PANEL_MINUS ? -1 : 1);
      mode.rotationFeedbackColumn = event.column;
      mode.rotationFeedbackRow = 1;
    }
    else if (event.valid && event.down && mode.grid->timelineHeld && !mode.grid->viewHeld &&
             event.key == DS_PANEL_K2 && !(mode.panel->held[0] & 7u)) {
      if (!mode.grid->timelineShiftMode && !mode.engine->runtime.lattice.pulsing)
        dsArrangerCue(mode.engine->arranger, mode.grid->timelineSegment);
    }
    else if (event.valid && event.down && mode.grid->timelineHeld && !mode.grid->viewHeld &&
             event.key == DS_PANEL_K3 && !(mode.panel->held[0] & 7u)) {
      if (!mode.grid->timelineShiftMode) dsEventViewBegin(mode, mode.grid->timelineSegment);
    }
    else if (event.valid && event.down && mode.mappedEventGrid && mode.mappedEventGrid->active &&
             (event.key == DS_PANEL_K1 || event.key == DS_PANEL_K2 || event.key == DS_PANEL_K3 ||
              event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_GRID_DOWN || event.key == DS_PANEL_PREVIOUS ||
              event.key == DS_PANEL_NEXT || event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)) {
      if (event.key == DS_PANEL_K1) {
        dsPanelUseAlt(*mode.panel);
        if (mode.mappedEventGrid->quickState == DS_EVENT_QUICK_OFF) {
          mode.mappedEventGrid->quickClear = mode.mappedEventGrid->quickCancel = false;
          mode.mappedEventGrid->quickState = DS_EVENT_QUICK_MENU;
        }
      }
      else if (mode.mappedEventGrid->quickState != DS_EVENT_QUICK_OFF || !(mode.panel->held[0] & 7u)) {
        DsPanelResult result = dsEventViewKey(mode, event.key);
        if (mode.stockRecords && result != DS_PANEL_IGNORED && result != DS_PANEL_APPLIED)
          mode.rotationFeedback = result;
      }
    }
    else if (event.valid && event.down && mode.stockRecords && mode.mappedEventGrid && mode.mappedEventGrid->active &&
             event.key >= DS_PANEL_SONG && event.key <= DS_PANEL_FILE) {
      // The event view owns its draft until the slot or view is closed.
    }
    else if (event.valid && event.down && mode.grid->viewHeld && mode.grid->view == DS_GRID_CHORD &&
        (event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_GRID_DOWN || event.key == DS_PANEL_MINUS ||
         event.key == DS_PANEL_PLUS || event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT)) {
      boolean transpose = event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS;
      int8_t delta = event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_MINUS ? -1 : 1;
      mode.rotationFeedback = transpose ? dsModeRequestChordTranspose(mode, delta) :
        dsModeRequestChordRotation(mode, delta, event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT);
      mode.rotationFeedbackColumn = event.column;
      mode.rotationFeedbackRow = transpose ? 1 : 2;
    }
    else if (event.valid && event.down && !mode.grid->viewHeld && !mode.grid->timelineHeld &&
             (mode.panel->held[0] & 7u) && (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)) {
      mode.rotationFeedback = dsSurfaceDeferredDelta(mode, event.key == DS_PANEL_MINUS ? -1 : 1);
      mode.rotationFeedbackColumn = event.column;
      mode.rotationFeedbackRow = 1;
    }
    else if (event.valid && event.down && !(mode.panel->held[0] & 7u) &&
             (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)) {
      byte column, row;
      byte count = dsSurfaceHeldChord(mode, column, row);
      if (count == 1) {
        if (!dsChordQuickBegin(mode, column, row)) mode.rotationFeedback = DS_PANEL_BUSY;
        else mode.rotationFeedback = dsChordQuickDelta(mode, event.key == DS_PANEL_MINUS ? -1 : 1);
      }
      else if (count > 1) mode.rotationFeedback = DS_PANEL_UNSUPPORTED;
      else {
        uint16_t target = 0;
        byte track = 0; DsSeqSignal signal = DS_SEQ_TRIGGER_START;
        if (!mode.grid->viewHeld && !mode.grid->timelineHeld &&
            dsPanelCurrentTarget(*mode.panel, target) &&
            (dsSurfaceShuffleTarget(target) || dsEngineTriggerTarget(target, track, signal))) {
          mode.rotationFeedback = dsSurfaceShuffleTarget(target) ? dsSurfaceRequestAction(mode, target) :
            dsSurfaceSequenceTrigger(mode, target);
          mode.rotationFeedbackColumn = event.column;
          mode.rotationFeedbackRow = 1;
        }
        else dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
      }
    }
    else if (event.valid && event.down && !mode.grid->viewHeld && !mode.grid->timelineHeld &&
             !(mode.panel->held[0] & 7u) && event.key == DS_PANEL_K2) {
      byte foundColumn, foundRow;
      byte count = dsSurfaceHeldChord(mode, foundColumn, foundRow);
      if (count == 1) mode.rotationFeedback = dsChordPropagationStart(mode, foundColumn, foundRow);
      else if (!count) dsSurfaceRequestPause();
      else mode.rotationFeedback = DS_PANEL_UNSUPPORTED;
    }
    else if (event.valid && event.down && !mode.grid->viewHeld && !mode.grid->timelineHeld &&
             !(mode.panel->held[0] & 7u) && event.key == DS_PANEL_K3) {
      byte foundColumn, foundRow;
      byte count = dsSurfaceHeldChord(mode, foundColumn, foundRow);
      if (count == 1) mode.rotationFeedback = dsChordEditorBegin(mode, foundColumn, foundRow) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
      else if (!count) dsSurfaceRequestStart(touch.micros);
      else mode.rotationFeedback = DS_PANEL_UNSUPPORTED;
    }
    else dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
  }
  dsSurfaceDirty = true;
}

DsPanelResult dsSurfaceEditStripAt(DsMode& mode, uint16_t owner, int16_t position, uint32_t nowMicros, uint32_t nowMillis) {
  if (mode.engine->transportSeeking) return DS_PANEL_BUSY;
  DsFileProgress fileProgress = dsFileActionsProgress(mode);
  if (fileProgress == DS_FILE_WORKING || fileProgress == DS_FILE_RECOVERY) return DS_PANEL_BUSY;
  if (mode.deferredPanel && (mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING ||
      (mode.deferredPanel->state == DS_DEFER_SESSION_EDITING && !(mode.panel->held[0] & 7u)))) return DS_PANEL_BUSY;
  DsPanelState& panel = *mode.panel;
  DsGridState& grid = *mode.grid;
  const bool alt = panel.held[0] & 7u;
  byte chordColumn = 0, chordRow = 0;
  const byte chordCount = !mode.chordEditor && !alt ? dsSurfaceHeldChord(mode, chordColumn, chordRow) : 0;
  if (chordCount > 1) return DS_PANEL_UNSUPPORTED;

  const int16_t oldPosition = panel.stripPosition;
  const int16_t oldRemainder = panel.stripRemainder;
  const uint16_t sensitivity = mode.stockRecords ? 32 * dsPanelEncoderUnits(panel.encoders[2]) : 64;
  int16_t delta;
  if (!dsPanelStripMove(panel, owner, position, sensitivity, delta)) return DS_PANEL_INVALID;
  if (!delta) return DS_PANEL_IGNORED;

  DsPanelResult result;
  bool restore = true;
  bool feedback = false;
  if (mode.chordEditor) {
    result = mode.chordEditor->quick ? dsChordQuickDelta(mode, delta) : dsChordEditorDelta(mode, delta);
  }
  else if (chordCount) {
    result = dsChordQuickBegin(mode, chordColumn, chordRow) ? dsChordQuickDelta(mode, delta) : DS_PANEL_BUSY;
  }
  else if (grid.maskEditing) {
    result = dsSurfaceMaskDelta(mode, delta);
    restore = false;
  }
  else if (grid.timelineHeld && !grid.viewHeld) {
    result = dsSurfaceStageArrangerShift(mode, delta < 0 ? -1 : 1);
    feedback = true;
  }
  else if (mode.mappedEventGrid && mode.mappedEventGrid->active) {
    result = dsEventViewDelta(mode, delta);
  }
  else if (!grid.viewHeld && alt) {
    result = dsSurfaceDeferredDelta(mode, delta);
    feedback = true;
  }
  else if (grid.viewHeld && grid.view == DS_GRID_CHORD) {
    result = dsModeRequestChordTranspose(mode, delta < 0 ? -1 : 1);
    feedback = true;
  }
  else result = dsPanelEditContextDeltaAt(panel, grid, *mode.engine, LINNMODEL, delta, nowMicros, nowMillis);

  if (restore && result != DS_PANEL_APPLIED) {
    panel.stripPosition = oldPosition;
    panel.stripRemainder = oldRemainder;
  }
  if (feedback) {
    mode.rotationFeedback = result;
    mode.rotationFeedbackColumn = owner;
    mode.rotationFeedbackRow = 1;
  }
  dsSurfaceDirty = true;
  return result;
}

DsPanelResult dsSurfaceEditStrip(DsMode& mode, uint16_t owner, int16_t position) {
  return dsSurfaceEditStripAt(mode, owner, position, micros(), millis());
}

void dsSurfaceMoveSnapshot(const DsTouchEvent& touch) {
  if (!dsSurfaceActive() || touch.kind != DS_TOUCH_MOVE || touch.x > 4095) return;
  if (dsPanelKeyAt(LINNMODEL, touch.column, touch.row) != DS_PANEL_STRIP) {
    dsSurfaceDownSnapshot(touch);
    return;
  }
  DsMode& mode = *dsSurfaceMode;
  int16_t position = touch.x;
  if (mode.panel->stripActive && mode.panel->stripOwner == touch.column) {
    DsPanelResult result = dsSurfaceEditStripAt(mode, touch.column, position, touch.micros, touch.millis);
    if (result == DS_PANEL_APPLIED) dsSurfaceDirty = true;
  }
}

void dsSurfaceReleaseSnapshot(const DsTouchEvent& touch, const uint16_t* stripPositions) {
  if (!dsSurfaceActive() || touch.column == 0 || touch.column >= NUMCOLS || touch.row >= 8 || touch.x > 4095 || touch.kind != DS_TOUCH_UP) return;
  DsMode& mode = *dsSurfaceMode;
  if (dsIntegrationRunnerGenerationScratchActive(mode)) return;
  if (touch.column <= 16) {
    if (dsStockFileSongLocked(mode)) return;
    dsChordQuickRelease(mode, touch.column, touch.row);
    boolean timeline = (mode.grid->owner[(touch.column - 1) * 8 + touch.row] & 7u) == 7;
    dsEventViewGridUp(mode, touch.column, touch.row);
    dsPanelGridTouch(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, touch.column, touch.row, false);
    if (timeline) dsSurfaceCommitArrangerShift(mode);
  }
  else {
    DsPanelEvent event = {};
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, touch.column, touch.row);
    if (!dsPanelTouch(*mode.panel, LINNMODEL, touch.column, touch.row, false, event)) return;
    if (event.valid && mode.panel->repeatKey == event.key) mode.panel->repeatKey = DS_PANEL_NONE;
    if (key == DS_PANEL_STRIP && mode.panel->stripActive && mode.panel->stripOwner == touch.column) {
      byte next = 0;
      for (byte col = 18; col <= 24; ++col) {
        if (mode.panel->held[1] & (1u << (col - 17))) {
          if (!next || abs((int)col - touch.column) < abs((int)next - touch.column)) next = col;
        }
      }
      if (!next) dsPanelStripEnd(*mode.panel, touch.column);
      else {
        mode.panel->stripOwner = next;
        int16_t position = stripPositions ? constrain(stripPositions[next - 17], 0, 4095) :
          constrain(cell(next, 1).currentCalibratedX, 0, 4095);
        if (abs((int)next - touch.column) == 1 && abs((int)position - mode.panel->stripPosition) <= 171)
          dsSurfaceEditStripAt(mode, next, position, touch.micros, touch.millis);
        else mode.panel->stripPosition = position;
      }
    }
    if (event.valid && !event.down && event.key == DS_PANEL_K1 && mode.mappedEventGrid &&
        mode.mappedEventGrid->active && mode.mappedEventGrid->quickState == DS_EVENT_QUICK_MENU)
      mode.mappedEventGrid->quickState = mode.mappedEventGrid->quickClear ? DS_EVENT_QUICK_WAIT : DS_EVENT_QUICK_OFF;
    if (event.valid && !event.down && event.key == DS_PANEL_K1 && mode.deferredPanel &&
        mode.deferredPanel->state == DS_DEFER_SESSION_EDITING &&
        (!dsSurfaceDeferredReady(mode) || !dsPanelDeferredSessionRelease(*mode.deferredPanel)))
      mode.rotationFeedback = DS_PANEL_BUSY;
    if (!(mode.grid->maskEditing && event.key == DS_PANEL_K1) &&
        !(mode.mappedEventGrid && mode.mappedEventGrid->active && event.key == DS_PANEL_K1))
      dsPanelHandleEventAt(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, event, touch.micros, touch.millis);
  }
  dsSurfaceDirty = true;
}

static byte dsSurfaceNoticeFlags(const DsMode& mode) {
  return mode.panel->syncViews | (mode.engine->arrangerEnabled << 1) | (mode.engine->arranger.loop << 2);
}

static void dsSurfaceDispatchTouch(const DsTouchEvent& touch) {
  DsMode& mode = *dsSurfaceMode;
  DsPanelState& panel = *mode.panel;
  const byte dashboard = dsPanelDashboardPad(touch.column, touch.row);
  if (dashboard) {
    if (touch.kind == DS_TOUCH_DOWN) panel.dashboardHeld = dashboard;
    else if (touch.kind == DS_TOUCH_UP && panel.dashboardHeld == dashboard) panel.dashboardHeld = 0;
    dsSurfaceDirty = true;
    return;
  }
  uint16_t* positions = mode.stockRecords ? mode.stockStripPositions : NULL;
  if (positions && touch.kind != DS_TOUCH_UP &&
      dsPanelKeyAt(LINNMODEL, touch.column, touch.row) == DS_PANEL_STRIP)
    positions[touch.column - 17] = touch.x;
  if (touch.kind == DS_TOUCH_DOWN) {
    const byte before = dsSurfaceNoticeFlags(mode);
    dsSurfaceDownSnapshot(touch);
    if (panel.notifications >= 2 && dsSurfaceMode == &mode) {
      const byte changed = before ^ dsSurfaceNoticeFlags(mode);
      if (changed) dsSurfaceRaiseNotice(panel, changed & 1 ? DS_NOTICE_SYNC : changed & 2 ? DS_NOTICE_ARRANGER : DS_NOTICE_LOOP, touch);
    }
  }
  else if (touch.kind == DS_TOUCH_MOVE) dsSurfaceMoveSnapshot(touch);
  else {
    dsSurfaceReleaseSnapshot(touch, positions);
    if (panel.noticeCell == ((touch.column << 3) | touch.row)) {
      panel.noticeCell = 0;
      if (panel.notifications < 3) panel.noticeKind = DS_NOTICE_NONE;
      else panel.noticeExpiry = touch.millis + (panel.notifications == 3 ? 700 : 1500);
    }
  }
}

static void dsSurfaceTouch(byte kind) {
  if (!dsSurfaceActive() || sensorCol == 0 || sensorCol >= NUMCOLS || sensorRow >= 8) return;
  const DsPanelKey key = dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow);
  const bool strip = key == DS_PANEL_STRIP;
  const bool repeat = kind == DS_TOUCH_MOVE && !strip;
  DsMode& mode = *dsSurfaceMode;
  DsPanelState& panel = *mode.panel;
  if (repeat && (!key || key != panel.repeatKey || mode.midiInputQueue.count)) return;
  const uint32_t at = millis();
  if (repeat) {
    if ((int32_t)(at - panel.repeatDue) < 0) return;
    byte choice = panel.encoders[dsPanelEncoderNumber(key) - 1];
    uint16_t period = 60 * dsPanelEncoderUnits(choice);
    if (!(choice & 1) && panel.repeatCount == 3) period /= 2;
    else if (panel.repeatCount < 3) ++panel.repeatCount;
    panel.repeatDue = at + period;
  }
  if (kind == DS_TOUCH_DOWN) sensorCell->clearMusicalData();
  uint16_t x = strip && kind != DS_TOUCH_UP ? dsSurfaceX() : 0;
  DsTouchEvent touch = {micros(), at, x, sensorCol, sensorRow, kind};
  if (kind == DS_TOUCH_UP) dsSurfaceCaptured[sensorCol] &= ~(1u << sensorRow);
  if (dsStockCaptureTouch(touch)) {
    if (kind == DS_TOUCH_DOWN) dsSurfaceCaptured[sensorCol] |= 1u << sensorRow;
  }
  else dsSurfaceDispatchTouch(touch);
}

void dsSurfaceDown() { dsSurfaceTouch(DS_TOUCH_DOWN); }
void dsSurfaceMove() { dsSurfaceTouch(DS_TOUCH_MOVE); }
void dsSurfaceRelease() { dsSurfaceTouch(DS_TOUCH_UP); }

// Refresh playback at 20 frames/s; input can request an earlier repaint.
// Never paint over a settings or serial screen.
void dsSurfaceService(uint32_t now) {
  if (!dsSurfaceActive() || displayMode != displayNormal || Device.serialMode || userFirmwareActive || controlModeActive)
    return;
  if (!dsSurfaceDirty && (uint32_t)(now - dsSurfaceLastPaint) < 50) return;
  DsMode& mode = *dsSurfaceMode;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!mode.stockRecords && mode.mappedEventGrid && mode.mappedEventGrid->active && !mode.mappedEditor &&
      mode.mappedEventGrid->quickState != DS_EVENT_QUICK_WAIT && mode.mappedEventGrid->quickState != DS_EVENT_QUICK_RUNNING &&
      mode.mappedEventGrid->quickState != DS_EVENT_QUICK_FAILED &&
      mode.mappedEventGrid->status != DS_MAPPED_GRID_SCANNING && mode.mappedEventGrid->status != DS_MAPPED_GRID_FAILED &&
      !dsMappedEventGridFresh(*mode.mappedEventGrid))
    dsMappedEventGridBegin(*mode.mappedEventGrid, mode, mode.mappedEventGrid->segment);
#endif
  if (dsPanelPaintControls(*mode.panel, *mode.grid, *mode.engine, LINNMODEL) &&
      dsPanelPaintReadout(*mode.panel, *mode.engine, LINNMODEL)) {
    if (dsPanelNoticeVisible(*mode.panel, now)) setLed(17, 4, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
    else mode.panel->noticeKind = DS_NOTICE_NONE;
    for (byte slot = 0; slot < 4; ++slot) if (mode.panel->dashboards[slot] > DS_DASH_OFF)
      setLed(17 + (slot & 1), 7 - slot / 2, slot + 1 == mode.panel->dashboardHeld ? COLOR_GREEN : COLOR_BLUE,
             cellOn, LED_LAYER_MAIN);
    if (mode.panel->songExit) {
      dsPanelPaintGridTimed(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, now);
      dsSurfaceDirty = false;
      dsSurfaceLastPaint = now;
      return;
    }
    if (dsStockFileSongLocked(mode)) {
      dsSurfaceDirty = false;
      dsSurfaceLastPaint = now;
      return;
    }
    if (!dsPanelPaintGridTimed(*mode.panel, *mode.grid, *mode.engine, LINNMODEL, now)) return;
    dsEventViewPaint(mode);
    dsChordEditorPaint(mode);
    if (mode.grid->maskEditing && !mode.panel->infoHeld) {
      uint16_t base = dsBaseScaleMask(mode.engine->harmony.scale);
      for (byte row = 0; row < 8; ++row) {
        byte mask = 8 - row;
        uint16_t selected = mode.engine->scaleMasks[mode.engine->harmony.scale - 1][mask - 1];
        for (byte column = 1; column <= 16; ++column) {
          byte color = COLOR_OFF;
          CellDisplay display = cellOn;
          if (column <= 12) {
            uint16_t bit = 1u << (column - 1);
            color = selected & bit ? (base & bit ? COLOR_GREEN : COLOR_YELLOW) : (base & bit ? COLOR_BLUE : COLOR_OFF);
            if (mask == mode.grid->maskSelected && (selected & bit) && !(base & bit)) display = cellSlowPulse;
          }
          else if (column == 16) {
            color = mask == mode.grid->maskSelected ? COLOR_WHITE : COLOR_BLUE;
            if (mask == mode.grid->maskSelected) display = cellSlowPulse;
          }
          setLed(column, row, color, display, LED_LAYER_MAIN);
        }
      }
    }
    if (mode.mappedEventGrid && mode.mappedEventGrid->active && mode.mappedEditor == &mode.mappedEventGrid->editor &&
        mode.mappedEventGrid->fieldReady) {
      setLed(17, 1, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
      setLed(25, 1, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
      for (byte col = 17; col <= 19; ++col) setLed(col, 2, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
      for (byte col = 23; col <= 25; ++col) setLed(col, 2, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
    }
    if (mode.deferredPanel && mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING) {
      boolean failed = mode.deferredPanel->commit.status == DS_DEFER_COMMIT_ERROR ||
        mode.deferredPanel->commit.status == DS_DEFER_COMMIT_UNSUPPORTED;
      for (byte col = 17; col <= 19; ++col) setLed(col, 0, failed ? COLOR_RED : COLOR_YELLOW, cellSlowPulse, LED_LAYER_MAIN);
      if (failed) {
        for (byte col = 20; col <= 22; ++col) setLed(col, 0, COLOR_RED, cellOn, LED_LAYER_MAIN);
        for (byte col = 23; col <= 25; ++col) setLed(col, 0, COLOR_YELLOW, cellOn, LED_LAYER_MAIN);
      }
      else for (byte col = 20; col <= 22; ++col) setLed(col, 0, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
    }
    else if (mode.deferredPanel && mode.deferredPanel->state == DS_DEFER_SESSION_EDITING) {
      for (byte col = 17; col <= 19; ++col) setLed(col, 0, COLOR_YELLOW, cellOn, LED_LAYER_MAIN);
      if (!(mode.panel->held[0] & 7u))
        for (byte col = 20; col <= 22; ++col) setLed(col, 0, COLOR_RED, cellOn, LED_LAYER_MAIN);
    }
    if (!(mode.panel->held[0] & 7u) && (!mode.deferredPanel ||
        (mode.deferredPanel->state != DS_DEFER_SESSION_COMMITTING && mode.deferredPanel->state != DS_DEFER_SESSION_EDITING))) {
      byte color = dsSurfacePlayback == DS_SURFACE_FAULT ? COLOR_RED : (mode.midiInputSelected && (mode.midiInputClock.status == DS_MIDI_CLOCK_INPUT_LOST || (mode.asyncEngine && mode.asyncEngine->runtime.midiRestartRequired))) ? COLOR_YELLOW : (mode.engine->transportSeeking || dsSurfacePlayback == DS_SURFACE_START_REQUESTED || dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) ? COLOR_YELLOW :
        dsSurfacePlayback == DS_SURFACE_PLAYING ? COLOR_GREEN : COLOR_CYAN;
      for (byte col = 23; col <= 25; ++col) setLed(col, 0, color, cellOn, LED_LAYER_MAIN);
      for (byte col = 20; col <= 22; ++col) setLed(col, 0, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
    }
    if (((mode.grid->viewHeld && mode.grid->view == DS_GRID_CHORD) || mode.grid->timelineHeld) && mode.rotationFeedbackColumn >= 17 &&
        mode.rotationFeedbackColumn <= 25 && mode.rotationFeedback != DS_PANEL_IGNORED) {
      byte color = mode.rotationFeedback == DS_PANEL_APPLIED ? COLOR_GREEN :
        mode.rotationFeedback == DS_PANEL_BUSY ? COLOR_YELLOW : COLOR_RED;
      CellDisplay state = cellOn;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
      if (mode.rotationFeedback == DS_PANEL_APPLIED && mode.liveChord && mode.liveChord->status == DS_LIVE_CHORD_RUNNING) {
        color = COLOR_YELLOW;
        state = cellSlowPulse;
      }
      else if (mode.rotationFeedback == DS_PANEL_APPLIED && mode.liveChord &&
               (mode.liveChord->status == DS_LIVE_CHORD_FAILED || mode.liveChord->status == DS_LIVE_CHORD_CONFLICT))
        color = COLOR_RED;
#endif
      setLed(mode.rotationFeedbackColumn, mode.rotationFeedbackRow, color, state, LED_LAYER_MAIN);
    }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (!(mode.mappedEventGrid && mode.mappedEventGrid->active) && mode.grid->view == DS_GRID_ARRANGER &&
        mode.liveShift && mode.liveShift->status != DS_LIVE_SHIFT_IDLE &&
        !(mode.grid->timelinePending && mode.grid->timelineSegment == mode.liveShift->edit.shiftPosition) &&
        mode.liveShift->edit.shiftPosition > mode.grid->arrangerOffset &&
        mode.liveShift->edit.shiftPosition <= mode.grid->arrangerOffset + 16) {
      byte column = mode.liveShift->edit.shiftPosition - mode.grid->arrangerOffset;
      DsLiveShiftStatus status = mode.liveShift->status;
      byte color = status == DS_LIVE_SHIFT_DONE ? COLOR_GREEN :
        status == DS_LIVE_SHIFT_RUNNING || status == DS_LIVE_SHIFT_CANCELLING ||
        status == DS_LIVE_SHIFT_CONFLICT_CANCELLING ? COLOR_YELLOW : COLOR_RED;
      CellDisplay state = color == COLOR_YELLOW ? cellSlowPulse : cellOn;
      setLed(column, 3, color, state, LED_LAYER_MAIN);
    }
    if (!(mode.mappedEventGrid && mode.mappedEventGrid->active) && mode.grid->view == DS_GRID_ARRANGER) {
      for (byte i = 0; i < mode.copyQueueCount; ++i) {
        uint16_t entry = mode.copyQueue[(mode.copyQueueHead + i) & 127];
        byte segment = (entry & 63) + 1, pattern = (entry >> 6) & 7;
        if (segment > mode.grid->arrangerOffset && segment <= mode.grid->arrangerOffset + 16)
          setLed(segment - mode.grid->arrangerOffset, pattern ? 8 - pattern : 3, COLOR_YELLOW, cellSlowPulse, LED_LAYER_MAIN);
      }
    }
    if (!(mode.mappedEventGrid && mode.mappedEventGrid->active) && mode.grid->view == DS_GRID_ARRANGER &&
        mode.mappedEvent && mode.mappedEvent->copySegment && mode.mappedEvent->status != DS_MAPPED_EVENT_IDLE &&
        mode.mappedEvent->logicalSegment > mode.grid->arrangerOffset &&
        mode.mappedEvent->logicalSegment <= mode.grid->arrangerOffset + 16) {
      DsMappedEventEditStatus status = mode.mappedEvent->status;
      byte color = status == DS_MAPPED_EVENT_DONE ? COLOR_GREEN :
        status >= DS_MAPPED_EVENT_CHECKING && status <= DS_MAPPED_EVENT_CANCELLING ? COLOR_YELLOW : COLOR_RED;
      setLed(mode.mappedEvent->logicalSegment - mode.grid->arrangerOffset, 3, color,
             color == COLOR_YELLOW ? cellSlowPulse : cellOn, LED_LAYER_MAIN);
    }
#endif
    if (mode.grid->timelineHeld && mode.rotationFeedbackColumn >= 1 && mode.rotationFeedbackColumn <= 16 &&
        mode.rotationFeedbackRow >= 3 && mode.rotationFeedbackRow <= 7 && mode.rotationFeedback != DS_PANEL_IGNORED &&
        mode.rotationFeedback != DS_PANEL_APPLIED)
      setLed(mode.rotationFeedbackColumn, mode.rotationFeedbackRow, mode.rotationFeedback == DS_PANEL_BUSY ? COLOR_YELLOW : COLOR_RED,
             cellOn, LED_LAYER_MAIN);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (mode.copyQueueFailed && mode.mappedEvent && mode.mappedEvent->copySegment &&
        mode.mappedEvent->logicalSegment > mode.grid->arrangerOffset &&
        mode.mappedEvent->logicalSegment <= mode.grid->arrangerOffset + 16 && mode.grid->view == DS_GRID_ARRANGER)
      setLed(mode.mappedEvent->logicalSegment - mode.grid->arrangerOffset, 3, COLOR_RED, cellOn, LED_LAYER_MAIN);
    if (!(mode.mappedEventGrid && mode.mappedEventGrid->active) && mode.grid->view == DS_GRID_ARRANGER &&
        mode.mappedShift && mode.mappedShift->shiftOperation &&
        mode.mappedShift->status != DS_MAPPED_SHIFT_IDLE &&
        !(mode.grid->timelinePending && mode.grid->timelineSegment == mode.mappedShift->position) &&
        mode.mappedShift->position > mode.grid->arrangerOffset &&
        mode.mappedShift->position <= mode.grid->arrangerOffset + 16) {
      byte column = mode.mappedShift->position - mode.grid->arrangerOffset;
      DsMappedShiftStatus status = mode.mappedShift->status;
      byte color = status == DS_MAPPED_SHIFT_DONE ? COLOR_GREEN :
        status == DS_MAPPED_SHIFT_CHECKING || status == DS_MAPPED_SHIFT_WRITING ||
        status == DS_MAPPED_SHIFT_VERIFYING || status == DS_MAPPED_SHIFT_WAITING ||
        status == DS_MAPPED_SHIFT_CANCELLING || status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING ? COLOR_YELLOW : COLOR_RED;
      CellDisplay state = color == COLOR_YELLOW ? cellSlowPulse : cellOn;
      setLed(column, 3, color, state, LED_LAYER_MAIN);
    }
    if (!(mode.mappedEventGrid && mode.mappedEventGrid->active) && mode.grid->view == DS_GRID_ARRANGER &&
        mode.mappedShift && !mode.mappedShift->shiftOperation &&
        mode.mappedShift->status != DS_MAPPED_SHIFT_IDLE && mode.mappedShift->status != DS_MAPPED_SHIFT_DONE &&
        mode.mappedShift->pattern >= 1 && mode.mappedShift->pattern <= 4 &&
        mode.mappedShift->position > mode.grid->arrangerOffset &&
        mode.mappedShift->position <= mode.grid->arrangerOffset + 16) {
      DsMappedShiftStatus status = mode.mappedShift->status;
      byte color = status == DS_MAPPED_SHIFT_CHECKING || status == DS_MAPPED_SHIFT_WRITING ||
        status == DS_MAPPED_SHIFT_VERIFYING || status == DS_MAPPED_SHIFT_WAITING ||
        status == DS_MAPPED_SHIFT_CANCELLING || status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING ? COLOR_YELLOW : COLOR_RED;
      setLed(mode.mappedShift->position - mode.grid->arrangerOffset, 8 - mode.mappedShift->pattern,
             color, color == COLOR_YELLOW ? cellSlowPulse : cellOn, LED_LAYER_MAIN);
    }
#endif
    dsSurfaceDirty = false;
    dsSurfaceLastPaint = now;
  }
}
