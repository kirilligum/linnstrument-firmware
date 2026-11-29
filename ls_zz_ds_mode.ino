/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsModeQuarantineSurfaceTouches();

void dsModeInit(DsMode& mode) {
  mode.phase = DS_MODE_INACTIVE;
  dsOrdinaryCleanupInit(mode.ordinaryCleanup);
  dsSequencerCleanupInit(mode.sequencerCleanup);
  mode.engine = NULL;
  mode.grid = NULL;
  mode.panel = NULL;
  mode.deferredPanel = NULL;
  mode.asyncEngine = NULL;
  mode.stockRecords = NULL;
  mode.liveShift = NULL;
  mode.liveChord = NULL;
  mode.chordEditor = NULL;
  mode.mappedShift = NULL;
  mode.mappedPhase = NULL;
  mode.mappedEvent = NULL;
  mode.mappedEditor = NULL;
  mode.mappedEventGrid = NULL;
  mode.maskTransfer = NULL;
  mode.storageFence = NULL;
  mode.storageBoot = NULL;
  mode.maskStore = NULL;
  mode.chordStore = NULL;
  mode.shiftStore = NULL;
  mode.chordPatternOffset = mode.chordDataOffset = 0;
  mode.shiftArrangerOffset = mode.shiftEventOffset = 0;
  mode.rotationFeedback = DS_PANEL_IGNORED;
  mode.rotationFeedbackColumn = 0;
  mode.rotationFeedbackRow = 0;
  mode.liveShiftLastService = 0;
  mode.copyQueueHead = mode.copyQueueCount = mode.copySource = 0;
  mode.copyQueueFailed = false;
  mode.liveShiftServicing = false;
  mode.directGeneratorPending = false;
  mode.directGeneratorReset = false;
  mode.directGeneratorMidiStopped = false;
  mode.directGeneratorQueued = false;
  mode.directGeneratorTarget = 0;
  mode.midiStopPending = false;
  mode.midiTransportStarted = false;
  mode.midiTransportActive = false;
  mode.midiResumePending = false;
  mode.surfaceStartFromPause = false;
  mode.transportResetReady = false;
  mode.transportStartAfterReset = false;
  mode.midiInputSelected = false;
  mode.midiTimelineServicing = false;
  memset(&mode.midiInputClock, 0, sizeof(mode.midiInputClock));
  memset(&mode.midiInputQueue, 0, sizeof(mode.midiInputQueue));
  memset(&mode.midiInputDriver, 0, sizeof(mode.midiInputDriver));
}

boolean dsModeBeginOrdinaryCleanup(DsMode& mode, boolean ordinaryStopped) {
  if (mode.phase != DS_MODE_ENTERING || dsOrdinarySequencerServicing ||
      userFirmwareActive || controlModeActive ||
      guitarTuningPreviewNote != -1 || guitarTuningPreviewChannel != -1 ||
      !dsOrdinaryCleanupBegin(mode.ordinaryCleanup, ordinaryStopped)) return false;
  dsWorkspaceOwner = DS_WORKSPACE_RESERVED;
  if (!dsSequencerCleanupBegin(mode.sequencerCleanup)) {
    dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
    dsOrdinaryCleanupInit(mode.ordinaryCleanup);
    return false;
  }
  // The sequencer freeze changed Split[].sequencer. Reconstruct the split
  // used by the ordinary touch before clearing its musical ownership.
  bool sequencerWasEnabled = (mode.sequencerCleanup.enabledMask & (1u << Global.currentPerSplit)) != 0;
  for (byte col = 1; col < NUMCOLS; ++col) {
    byte split = Global.splitActive && !sequencerWasEnabled ?
      (col < Global.splitPoint ? LEFT : RIGHT) : Global.currentPerSplit;
    for (byte row = 0; row < NUMROWS; ++row) {
      TouchInfo& touch = cell(col, row);
      if (touch.touched == touchedCell && touch.hasNote() && touch.channel >= 1 && touch.channel <= 16)
        releaseChannel(split, touch.channel);
    }
  }
  dsModeQuarantineSurfaceTouches();
  return true;
}

boolean dsModeServiceOrdinaryCleanup(DsMode& mode, uint16_t budget) {
  if ((mode.phase != DS_MODE_ENTERING && mode.phase != DS_MODE_CANCEL_ENTER) ||
      dsWorkspaceOwner != DS_WORKSPACE_RESERVED) return false;
  if (mode.sequencerCleanup.phase == DS_SEQ_CLEANUP_RUNNING)
    return dsSequencerCleanupService(mode.sequencerCleanup, budget);
  if (mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE) return false;
  if (!dsOrdinaryCleanupService(mode.ordinaryCleanup, budget)) return false;
  if (mode.phase == DS_MODE_CANCEL_ENTER && mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_DONE) {
    dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
    dsSequencerCleanupRestore(mode.sequencerCleanup);
    dsModeInit(mode);
  }
  return true;
}

// Ordinary touch notes must be released before this is used on entry.
void dsModeQuarantineSurfaceTouches() {
  for (byte col = 1; col < NUMCOLS; ++col) {
    for (byte row = 0; row < NUMROWS; ++row) {
      TouchInfo& touch = cell(col, row);
      if (touch.touched == untouchedCell) continue;
      touch.clearMusicalData();
      cellTouched(col, row, ignoredCell);
    }
  }
}

boolean dsModeRequestEnter(DsMode& mode, uint16_t model, boolean storageReady) {
  if (mode.phase != DS_MODE_INACTIVE || model != 200 || !storageReady || !dsOrdinaryMappingsAvailable()) return false;
  mode.phase = DS_MODE_ENTERING;
  return true;
}

static void dsModeRememberMasks(DsMode& mode) {
  memcpy(mode.maskBaseline, mode.engine->scaleMasks, sizeof(mode.maskBaseline));
  memcpy(mode.maskPresetBaseline, mode.engine->scaleMaskPresets, sizeof(mode.maskPresetBaseline));
}

// The caller prepares the engine only after ordinary note ownership is released.
boolean dsModeActivate(DsMode& mode, boolean ordinaryReleased, DsEngine& engine,
                       DsGridState& grid, DsPanelState& panel) {
  if (mode.phase != DS_MODE_ENTERING || dsWorkspaceOwner != DS_WORKSPACE_RESERVED || !ordinaryReleased ||
      mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE || mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE || engine.runtime.fault ||
      engine.runtime.notes.panic || engine.runtime.notes.activeCount) return false;
  dsModeQuarantineSurfaceTouches();
  dsGridCancel(grid);
  dsPanelInit(panel);
  mode.engine = &engine;
  mode.grid = &grid;
  mode.panel = &panel;
  dsModeRememberMasks(mode);
  mode.phase = DS_MODE_ACTIVE;
  return true;
}

boolean dsModeMasksDirty(const DsMode& mode) {
  if (!mode.engine) return false;
  const DsEngine& engine = *mode.engine;
  if (memcmp(mode.maskBaseline, engine.scaleMasks, sizeof(mode.maskBaseline)) ||
      memcmp(mode.maskPresetBaseline, engine.scaleMaskPresets, sizeof(mode.maskPresetBaseline))) return true;
  if (engine.harmony.scale < 1 || engine.harmony.scale > 9) return false;
  return memcmp(engine.harmony.masks, engine.scaleMasks[engine.harmony.scale - 1], sizeof(engine.harmony.masks)) ||
    memcmp(engine.harmony.maskPresets, engine.scaleMaskPresets[engine.harmony.scale - 1], sizeof(engine.harmony.maskPresets));
}

DsPanelResult dsModeDiscardMaskEdits(DsMode& mode) {
  if ((mode.phase != DS_MODE_ACTIVE && mode.phase != DS_MODE_FAULT) || !mode.engine ||
      mode.engine->harmony.scale < 1 || mode.engine->harmony.scale > 9)
    return DS_PANEL_UNSUPPORTED;
  if (dsModeMaskTransferBusy(mode) || mode.engine->runtime.lattice.enabled || mode.engine->runtime.lattice.pulsing ||
      dsSurfaceRuntimeBusy()) return DS_PANEL_BUSY;
  memcpy(mode.engine->scaleMasks, mode.maskBaseline, sizeof(mode.maskBaseline));
  memcpy(mode.engine->scaleMaskPresets, mode.maskPresetBaseline, sizeof(mode.maskPresetBaseline));
  memcpy(mode.engine->harmony.masks, mode.engine->scaleMasks[mode.engine->harmony.scale - 1], sizeof(mode.engine->harmony.masks));
  memcpy(mode.engine->harmony.maskPresets, mode.engine->scaleMaskPresets[mode.engine->harmony.scale - 1], sizeof(mode.engine->harmony.maskPresets));
  return DS_PANEL_APPLIED;
}

boolean dsModeAttachAsyncEngine(DsMode& mode, DsAsyncEngine& task) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.asyncEngine || task.engine != mode.engine ||
      task.runtime.runtime != &mode.engine->runtime || task.runtime.servicing ||
      task.runtime.continuation.active || task.runtime.cancelled || task.awaitingEvents || task.awaitingChord || task.modeAttached) return false;
  mode.asyncEngine = &task;
  task.modeAttached = true;
  return true;
}

static void dsModeBindDeferredPanel(DsMode& mode, DsPanelDeferredSession& session) {
  mode.deferredPanel = &session;
  session.boundEngine = mode.engine;
}

// This binding owns no storage. The caller must keep the session and its
// backing alive and fence competing engine and route edits during a commit.
boolean dsModeAttachDeferredPanel(DsMode& mode, DsPanelDeferredSession& session) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.grid || !mode.panel || mode.deferredPanel ||
      session.state != DS_DEFER_SESSION_IDLE || session.engine || session.boundEngine || session.pending.owner || session.pending.count ||
      session.commit.servicing || session.preview.valid ||
      (!!session.pending.values == !!session.pending.scratch) ||
      dsStoreOverlaps(&session, sizeof(session), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&session, sizeof(session), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(&session, sizeof(session), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(&session, sizeof(session), mode.panel, sizeof(*mode.panel))) return false;
  void* backing = session.pending.scratch ? (void*)session.pending.scratch : (void*)session.pending.values;
  size_t size = session.pending.scratch ? sizeof(*session.pending.scratch) : sizeof(double) * DS_PANEL_DEFERRED_SLOTS;
  if (dsStoreOverlaps(backing, size, &mode, sizeof(mode)) ||
      dsStoreOverlaps(backing, size, mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(backing, size, mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(backing, size, mode.panel, sizeof(*mode.panel)) ||
      (session.pending.scratch && (session.pending.scratch->busy || session.pending.scratch->count))) return false;
  dsModeBindDeferredPanel(mode, session);
  return true;
}

boolean dsModeDetachDeferredPanel(DsMode& mode, DsPanelDeferredSession& session) {
  if (mode.deferredPanel != &session || session.state == DS_DEFER_SESSION_EDITING ||
      session.state == DS_DEFER_SESSION_COMMITTING || session.commit.servicing || session.pending.owner) return false;
  mode.deferredPanel = NULL;
  session.boundEngine = NULL;
  return true;
}

boolean dsModeCancelEntry(DsMode& mode) {
  if (mode.storageFence || mode.phase != DS_MODE_ENTERING ||
      (mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_IDLE &&
       dsWorkspaceOwner != DS_WORKSPACE_RESERVED)) return false;
  if (mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_RUNNING) mode.phase = DS_MODE_CANCEL_ENTER;
  else {
    if (mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_DONE) {
      dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
      dsSequencerCleanupRestore(mode.sequencerCleanup);
    }
    dsModeInit(mode);
  }
  return true;
}

boolean dsModeRequestExit(DsMode& mode) {
  if (mode.storageFence) return false;
  if (dsStockFileSurfaceBusy(mode)) return false;
  if (mode.midiInputQueue.servicing || mode.midiTimelineServicing) return false;
  if (mode.phase == DS_MODE_ENTERING) return dsModeCancelEntry(mode);
  if (mode.phase != DS_MODE_ACTIVE && mode.phase != DS_MODE_FAULT) return false;
  if (!mode.engine || !mode.grid || !mode.panel) return false;
  if (mode.panel->songExit != DS_SONG_EXIT_LEAVE && !dsStockFileSongLocked(mode) && dsModeMasksDirty(mode)) {
    mode.grid->maskEditing = false;
    mode.panel->page = DS_PAGE_FILE;
    mode.panel->selection[DS_PAGE_FILE] = 0;
    mode.panel->fileConfirm = false;
    mode.panel->fileResult = DS_PANEL_PARTIAL;
    dsSurfaceDirty = true;
    return false;
  }
  if (mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned) return false;
  if (mode.liveShiftServicing) return false;
  if (mode.engine->runtime.asyncOwned && !mode.asyncEngine) return false;
  if (mode.deferredPanel) {
    DsPanelDeferredSession& session = *mode.deferredPanel;
    if (session.state == DS_DEFER_SESSION_COMMITTING && mode.phase != DS_MODE_FAULT) return false;
    if ((session.state == DS_DEFER_SESSION_EDITING || session.state == DS_DEFER_SESSION_COMMITTING) &&
        !dsPanelDeferredSessionCancel(session)) return false;
    if (!dsModeDetachDeferredPanel(mode, session)) return false;
  }
  if (!dsStockFileSurfaceDetach(mode)) return false;
  if (mode.midiTransportActive) mode.midiStopPending = true;
  mode.midiInputSelected = false;
  mode.midiInputQueue.active = false;
  mode.midiInputQueue.count = 0;
  dsSurfaceUnbind(mode);
  dsModeQuarantineSurfaceTouches();
  dsGridCancel(*mode.grid);
  memset(mode.panel, 0, sizeof(*mode.panel));
  mode.engine->chord.pendingCount = 0;
  mode.engine->chord.pendingNext = 0;
  dsStrumCancel(mode.engine->chord.strum);
  mode.engine->cvPending.active = false;
  mode.engine->midiPendingHead = mode.engine->midiPendingCount = 0;
  for (byte i = 0; i < 3; ++i) {
    mode.engine->tracks[i].pending.count = 0;
    mode.engine->tracks[i].pending.next = 0;
  }
  if (mode.asyncEngine) dsAsyncRuntimeAbort(mode.asyncEngine->runtime);
  else dsRuntimeBeginPanic(mode.engine->runtime);
  mode.phase = DS_MODE_LEAVING;
  return true;
}

boolean dsModeServiceExit(DsMode& mode, uint16_t scanBudget) {
  if (mode.phase != DS_MODE_LEAVING ||
      (dsWorkspaceOwner != DS_WORKSPACE_RESERVED && dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE) ||
      !mode.engine || !scanBudget || scanBudget > 2048) return false;
  if (dsWorkspaceOwner == DS_WORKSPACE_DREAMSEQUENCE &&
      (!dsWorkspaceOutsideArena(&mode, sizeof(mode)) || mode.engine != &dsWorkspaceArena.dreamsequence.engine))
    return false;
  if (dsSurfaceRuntimeBusy() || mode.engine->runtime.lattice.pulsing) return false;
  if (mode.asyncEngine && (mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.active ||
      !mode.asyncEngine->runtime.cancelled)) return false;
  if (mode.midiStopPending) {
    if (!mode.asyncEngine || dsAsyncEngineStopMidiTransport(*mode.asyncEngine) != DS_MIDI_ACCEPTED) return false;
    mode.midiStopPending = false;
    mode.midiTransportActive = false;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!dsModeDrainLiveShift(mode)) return false;
#endif
  const uint32_t now = micros();
  if (!dsMidiDrainNotes(mode.engine->runtime.notes, scanBudget, now)) return false;
  if (mode.engine->runtime.notes.activeCount) return false;
  if (mode.engine->virtualCv) {
    if (!dsEngineShutdownVirtual(*mode.engine, now, scanBudget, true) ||
        !dsEngineDetachVirtualCv(*mode.engine)) return false;
  }
  if (mode.asyncEngine && mode.asyncEngine->runtime.midiClock) {
    if (!dsMidiOutputDrained() || !dsMidiEndPanic(mode.engine->runtime.notes) ||
        !dsAsyncEngineDetachMidiClock(*mode.asyncEngine, micros())) return false;
  }
  if (mode.asyncEngine) {
    mode.asyncEngine->modeAttached = false;
    if (!dsAsyncEngineRelease(*mode.asyncEngine)) {
      mode.asyncEngine->modeAttached = true;
      return false;
    }
  }
  if (dsWorkspaceOwner == DS_WORKSPACE_DREAMSEQUENCE) {
    mode.phase = DS_MODE_RESTORE_READY;
    return true;
  }
  dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
  dsSequencerCleanupRestore(mode.sequencerCleanup);
  dsModeInit(mode);
  return true;
}

boolean dsModeMarkFault(DsMode& mode) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine) return false;
  if (dsModeMasksDirty(mode)) {
    mode.engine->runtime.fault = true;
    if (mode.asyncEngine) dsAsyncRuntimeAbort(mode.asyncEngine->runtime);
    else dsRuntimeBeginPanic(mode.engine->runtime);
    if (dsSurfaceActive() && dsSurfaceMode == &mode) {
      dsSurfacePlayback = DS_SURFACE_FAULT;
      dsSurfaceDirty = true;
    }
    return true;
  }
  mode.phase = DS_MODE_FAULT;
  if (dsModeRequestExit(mode)) return true;
  // A reentrant deferred operation can postpone exit, but must not postpone
  // silencing the engine after a fault.
  mode.engine->runtime.fault = true;
  if (mode.asyncEngine) dsAsyncRuntimeAbort(mode.asyncEngine->runtime);
  else dsRuntimeBeginPanic(mode.engine->runtime);
  return false;
}
