/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsSurfaceRuntimeBusy() { return dsSurfaceRuntimeServicing; }

// Set only while replaying one ordered touch; never retained across a call.
static DsSurfaceOrderedPause* dsSurfacePauseContext = NULL;
static DsSurfaceOrderedResume* dsSurfaceResumeContext = NULL;
static DsTimelineDispatch dsSurfaceResumeOutcome = DS_TIMELINE_ACCEPTED;

boolean dsSurfaceOrderedShuffleAllowed(const DsMode& mode) {
  if (!dsSurfaceResumeContext || dsSurfaceResumeContext->mode != &mode || !dsSurfaceResumeContext->dependent) return false;
  const DsTouchReplay& replay = *(const DsTouchReplay*)dsSurfaceResumeContext->dependent;
  const DsTouchCapture* capture = (const DsTouchCapture*)replay.capture;
  return replay.active && replay.servicing && !replay.fault && replay.mode == &mode && capture &&
    capture->active && !capture->fault && capture->replay == &replay && capture->timeline && capture->timeline->servicing;
}

DsPanelResult dsSurfaceOrderedBackground(DsMode& mode, uint16_t target) {
  if (!dsSurfaceOrderedShuffleAllowed(mode) || (target != DS_TARGET_CHORD_GENERATE && target != DS_TARGET_GENERATE)) return DS_PANEL_BUSY;
  DsTouchReplay& replay = *(DsTouchReplay*)dsSurfaceResumeContext->dependent;
  DsGeneratorEvent* event = mode.engine ? mode.engine->generator : NULL;
  if (!replay.background || replay.background->active || replay.backgroundEvent || replay.backgroundSong ||
      !event || !event->bound || event->pending || !event->song || !event->adapter ||
      mode.engine->randomOwner || mode.engine->runtime.lattice.pulsing ||
      (mode.asyncEngine && mode.asyncEngine->runtime.continuation.active)) return DS_PANEL_BUSY;
  if (!dsBackgroundGeneratorBegin(*replay.background, *mode.engine, *event->song,
      target == DS_TARGET_GENERATE ? DS_GEN_FULL : DS_GEN_CHORD_LITE, event->watchdog))
    return DS_PANEL_ERROR;
  *event->song = replay.background->song;
  replay.backgroundEvent = event;
  replay.backgroundSong = event->song;
  mode.directGeneratorPending = true;
  mode.directGeneratorQueued = false;
  mode.directGeneratorReset = false;
  mode.directGeneratorMidiStopped = false;
  mode.directGeneratorTarget = target;
  return DS_PANEL_APPLIED;
}

static boolean dsSurfaceCanStartCommon(DsMode& mode, boolean allowPausedPulse, boolean allowTimeline) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || Device.serialMode || userFirmwareActive ||
      controlModeActive || dsModeMaskTransferBusy(mode) || mode.directGeneratorPending) return false;
  if (mode.asyncEngine && ((!allowTimeline && mode.asyncEngine->runtime.timelineOwned) || mode.asyncEngine->runtime.servicing)) return false;
  if (mode.stockRecords && mode.asyncEngine) {
    const DsAsyncRuntime& clockOwner = mode.asyncEngine->runtime;
    if (clockOwner.midiSyncLost ||
        (clockOwner.midiClock && clockOwner.midiClock->status != DS_MIDI_CLOCK_INPUT_RUNNING)) return false;
  }
  if (mode.midiInputSelected && !mode.stockRecords && (!mode.asyncEngine || mode.asyncEngine->runtime.midiClock != &mode.midiInputClock ||
      mode.asyncEngine->runtime.midiRestartRequired || !mode.midiInputDriver.running || mode.midiInputDriver.failed ||
      mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_RUNNING)) return false;
  if (mode.engine->chord.pendingCount || (mode.chordEditor && (mode.chordEditor->auditionPending ||
      (mode.chordEditor->quick && (mode.chordEditor->quickPreloadPending || mode.chordEditor->quickCount))))) return false;
  DsRuntime& runtime = mode.engine->runtime;
  DsMidiNotes* virtualNotes = mode.engine->virtualNotes;
  boolean needsVirtual = (mode.engine->chord.voice > 1 && mode.engine->chord.voice < DS_VOICE_SILENT) ||
    (mode.engine->cvVoice > 1 && mode.engine->cvVoice < DS_VOICE_SILENT) ||
    (mode.engine->midiVoice > 1 && mode.engine->midiVoice < DS_VOICE_SILENT);
  for (byte i = 0; i < 3; ++i)
    if (mode.engine->tracks[i].voice > 1 && mode.engine->tracks[i].voice < DS_VOICE_SILENT) needsVirtual = true;
  if (needsVirtual && (!mode.engine->virtualCv || mode.engine->virtualCv->owner != mode.engine || !virtualNotes)) return false;
  boolean pausedPulse = mode.asyncEngine && mode.asyncEngine->runtime.continuation.active &&
    mode.asyncEngine->runtime.continuation.paused;
  if (runtime.fault || runtime.lattice.fault || runtime.notes.panic || (virtualNotes && virtualNotes->panic) ||
      ((runtime.notes.activeCount || (virtualNotes && virtualNotes->activeCount)) && !mode.engine->transportPaused && !mode.transportResetReady) ||
      !runtime.clock.started || runtime.clock.fault || (runtime.asyncOwned && !mode.asyncEngine) ||
      (runtime.lattice.pulsing && !(allowPausedPulse && (pausedPulse || mode.engine->transportPaused))) ||
      (mode.asyncEngine && mode.asyncEngine->runtime.continuation.active && !(allowPausedPulse && (pausedPulse || mode.engine->transportPaused)))) return false;
  DsEngine& engine = *mode.engine;
  for (byte i = 0; i < 3; ++i)
    if (!dsSeqValid(engine.tracks[i].sequence.cursor, engine.tracks[i].sequence.lengths)) return false;
  if ((mode.midiStopPending && !(allowPausedPulse && engine.transportPaused)) || (mode.asyncEngine && mode.asyncEngine->midiClockEnabled &&
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE &&
      !(allowPausedPulse && engine.transportPaused && mode.midiStopPending))) return false;
  return true;
}

boolean dsSurfaceCanStart(DsMode& mode, boolean allowPausedPulse) {
  return dsSurfaceCanStartCommon(mode, allowPausedPulse, false);
}

static boolean dsSurfaceOrderedResumeOwned(const DsSurfaceOrderedResume& task) {
  return task.active && task.mode && task.source && task.source->active &&
    task.source->dependent == &task && task.source->beat && task.source->beat->active &&
    task.source->beat->dependent == task.source && task.source->beat->clock &&
    task.source->beat->clock->beatOwner == task.source->beat;
}

static boolean dsSurfaceOrderedResumeValid(const DsSurfaceOrderedResume& task) {
  return dsSurfaceOrderedResumeOwned(task) && !task.source->fault &&
    task.source->beat->clock && task.source->beat->clock->active && !task.source->beat->clock->fault &&
    dsTimedClockValid(*task.source->beat->clock) &&
    task.source->beat->clock->clock && task.source->beat->clock->beatOwner == task.source->beat &&
    dsSurfaceActive() && dsSurfaceMode == task.mode && task.mode->engine && task.mode->asyncEngine &&
    task.mode->engine->asyncEngine == task.mode->asyncEngine &&
    task.mode->asyncEngine->engine == task.mode->engine && task.mode->asyncEngine->runtime.timelineOwned &&
    task.mode->asyncEngine->runtime.timelineClock == task.source->beat->clock &&
    !task.mode->asyncEngine->runtime.midiClock && !task.mode->asyncEngine->runtime.cancelled &&
    (task.completed || task.sendMidi == task.mode->asyncEngine->midiClockEnabled);
}

boolean dsSurfaceOrderedResumeAttach(DsSurfaceOrderedResume& task, DsMode& mode,
    DsQuarterResume& source, byte sourceIndex) {
  if (task.active || task.dependent || sourceIndex >= 8 || !dsSurfaceActive() || dsSurfaceMode != &mode ||
      !mode.engine || !mode.asyncEngine || mode.engine->asyncEngine != mode.asyncEngine ||
      mode.asyncEngine->engine != mode.engine || dsSurfaceRuntimeServicing ||
      !mode.asyncEngine->runtime.timelineOwned || mode.asyncEngine->runtime.midiClock ||
      mode.asyncEngine->runtime.cancelled || mode.asyncEngine->runtime.servicing ||
      mode.asyncEngine->runtime.continuation.active ||
      !source.active || source.dependent || source.fault || source.scheduled || source.held || !source.beat ||
      !source.beat->active || source.beat->dependent != &source || !source.beat->clock ||
      source.beat->clock != mode.asyncEngine->runtime.timelineClock ||
      source.beat->clock->beatOwner != source.beat || !source.beat->clock->clock ||
      source.beat->clock->clock != &mode.engine->runtime.clock ||
      !dsTimedClockValid(*source.beat->clock) || source.beat->clock->fault ||
      dsStoreOverlaps(&task, sizeof(task), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.asyncEngine, sizeof(*mode.asyncEngine)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(&task, sizeof(task), &source, sizeof(source)) ||
      dsStoreOverlaps(&task, sizeof(task), source.beat, sizeof(*source.beat)) ||
      dsStoreOverlaps(&task, sizeof(task), source.beat->clock, sizeof(*source.beat->clock)) ||
      dsStoreOverlaps(&task, sizeof(task), source.beat->clock->queue.slots,
        (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots)) ||
      dsStoreOverlaps(&source, sizeof(source), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&source, sizeof(source), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(&source, sizeof(source), mode.asyncEngine, sizeof(*mode.asyncEngine)) ||
      dsStoreOverlaps(&source, sizeof(source), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(&source, sizeof(source), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(source.beat, sizeof(*source.beat), &mode, sizeof(mode)) ||
      dsStoreOverlaps(source.beat, sizeof(*source.beat), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(source.beat, sizeof(*source.beat), mode.asyncEngine, sizeof(*mode.asyncEngine)) ||
      dsStoreOverlaps(source.beat, sizeof(*source.beat), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(source.beat, sizeof(*source.beat), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(source.beat->clock, sizeof(*source.beat->clock), &mode, sizeof(mode)) ||
      dsStoreOverlaps(source.beat->clock, sizeof(*source.beat->clock), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(source.beat->clock, sizeof(*source.beat->clock), mode.asyncEngine, sizeof(*mode.asyncEngine)) ||
      dsStoreOverlaps(source.beat->clock, sizeof(*source.beat->clock), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(source.beat->clock, sizeof(*source.beat->clock), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(source.beat->clock->queue.slots, (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots), &mode, sizeof(mode)) ||
      dsStoreOverlaps(source.beat->clock->queue.slots, (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(source.beat->clock->queue.slots, (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots), mode.asyncEngine, sizeof(*mode.asyncEngine)) ||
      dsStoreOverlaps(source.beat->clock->queue.slots, (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(source.beat->clock->queue.slots, (size_t)source.beat->clock->queue.capacity * sizeof(*source.beat->clock->queue.slots), mode.panel, sizeof(*mode.panel))) return false;
  task.mode = &mode; task.source = &source; task.sourceIndex = sourceIndex;
  task.stopTimestamp = 0; task.dispatched = task.stopRequested = task.stopPending = false;
  task.resetStage = 0; task.restartAsStart = dsSurfacePlayback == DS_SURFACE_STOPPED; task.startedStopped = false;
  task.sendMidi = mode.asyncEngine->midiClockEnabled; task.completed = task.active = true; source.dependent = &task;
  return true;
}

boolean dsSurfaceOrderedResumeSetStartMethod(DsSurfaceOrderedResume& task, boolean start) {
  if (!dsSurfaceOrderedResumeValid(task) || !task.completed || task.dispatched || task.stopPending || task.resetStage ||
      task.source->scheduled || task.source->held || dsSurfaceRuntimeServicing ||
      task.mode->asyncEngine->runtime.servicing || task.mode->asyncEngine->runtime.continuation.active) return false;
  task.restartAsStart = start; return true;
}

boolean dsSurfaceOrderedResumeBegin(DsSurfaceOrderedResume& task, DsMode& mode,
    DsQuarterResume& source, byte sourceIndex, uint32_t timestamp) {
  boolean stopped = dsSurfacePlayback == DS_SURFACE_STOPPED;
  if (!dsSurfaceOrderedResumeValid(task) || !task.completed || task.dispatched || task.stopPending || task.resetStage ||
      task.mode != &mode || task.source != &source || task.sourceIndex != sourceIndex ||
      dsSurfaceRuntimeServicing || (!stopped && dsSurfacePlayback != DS_SURFACE_PAUSED) ||
      mode.asyncEngine->runtime.continuation.active ||
      (mode.midiTransportActive && !mode.asyncEngine->midiClockEnabled) ||
      (stopped ? mode.engine->transportPaused : !mode.engine->transportPaused) || mode.engine->runtime.lattice.enabled ||
      mode.engine->transportPauseRequested || mode.engine->serviceMicros != timestamp ||
      source.fault || source.scheduled || source.held || source.beat->clock->clock->lastMicros != timestamp ||
      !dsSurfaceCanStartCommon(mode, true, true)) return false;
  if (stopped) {
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
      const DsSprocket& part = mode.engine->runtime.lattice.parts[i];
      if (!part.division || part.division > 19008 || part.queuedDivision > 19008 ||
          part.pulsePending) return false;
    }
  }
  for (byte i = 0; i < 4; ++i) {
    DsLfo candidate = mode.engine->lfos[i];
    if (!dsLfoApplySignal(candidate, timestamp, DS_LFO_SIGNAL_START)) return false;
  }
  for (byte i = 0; i < 3; ++i) {
    DsSeqCursor candidate = mode.engine->tracks[i].sequence.cursor;
    if (!dsSeqApplySignal(candidate, mode.engine->tracks[i].sequence.lengths, DS_SEQ_TRANSPORT_START)) return false;
  }
  if (!dsQuarterResumeSchedule(source, timestamp)) return false;
  if (!dsEngineLfoSignal(*mode.engine, timestamp, DS_LFO_SIGNAL_START)) {
    dsQuarterResumeCancel(source); mode.engine->runtime.fault = true; return false;
  }
  for (byte i = 0; i < 3; ++i) {
    if (!dsEngineSeqApplySignal(mode.engine->tracks[i], DS_SEQ_TRANSPORT_START)) {
      dsQuarterResumeCancel(source); mode.engine->runtime.fault = true; return false;
    }
  }
  if (stopped) {
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
      DsSprocket& part = mode.engine->runtime.lattice.parts[i];
      if (i != DS_LATTICE_SIXTEENTH && part.queuedDivision) part.division = part.queuedDivision;
      part.phase = part.division; part.downbeat = false;
    }
    mode.engine->transportPaused = true;
  }
  task.stopTimestamp = 0; task.dispatched = task.completed = task.stopRequested = task.stopPending = false;
  task.startedStopped = stopped;
  task.sendMidi = mode.asyncEngine->midiClockEnabled;
  mode.surfaceStartFromPause = true; mode.midiResumePending = false;
  dsSurfacePlayback = DS_SURFACE_START_REQUESTED; dsSurfaceDirty = true;
  return true;
}

DsTimelineProbe dsSurfaceOrderedResumePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsSurfaceOrderedResume& task = *(DsSurfaceOrderedResume*)context;
  if (!dsSurfaceOrderedResumeValid(task) || task.dispatched || task.stopPending || task.resetStage ||
      (task.completed && (task.source->scheduled || task.source->held)) ||
      dsStoreOverlaps(&task, sizeof(task), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&task, sizeof(task), &token, sizeof(token)) ||
      dsStoreOverlaps(task.mode, sizeof(*task.mode), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(task.mode, sizeof(*task.mode), &token, sizeof(token)) ||
      dsStoreOverlaps(task.mode->engine, sizeof(*task.mode->engine), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(task.mode->engine, sizeof(*task.mode->engine), &token, sizeof(token)) ||
      dsStoreOverlaps(task.mode->asyncEngine, sizeof(*task.mode->asyncEngine), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(task.mode->asyncEngine, sizeof(*task.mode->asyncEngine), &token, sizeof(token)) ||
      dsStoreOverlaps(task.mode->grid, sizeof(*task.mode->grid), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(task.mode->grid, sizeof(*task.mode->grid), &token, sizeof(token)) ||
      dsStoreOverlaps(task.mode->panel, sizeof(*task.mode->panel), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(task.mode->panel, sizeof(*task.mode->panel), &token, sizeof(token)))
    return DS_TIMELINE_SOURCE_ERROR;
  return dsQuarterResumePeek(task.source, timestamp, token);
}

boolean dsSurfaceOrderedResumeRelease(void* context, uint64_t token) {
  if (!context) return false;
  DsSurfaceOrderedResume& task = *(DsSurfaceOrderedResume*)context;
  return dsSurfaceOrderedResumeValid(task) && !task.dispatched && !task.stopPending && !task.resetStage &&
    dsQuarterResumeRelease(task.source, token);
}

DsTimelineDispatch dsSurfaceOrderedResumeDispatch(void* context, byte sourceIndex,
    uint32_t timestamp, uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsSurfaceOrderedResume& task = *(DsSurfaceOrderedResume*)context;
  if (!dsSurfaceOrderedResumeValid(task) || task.dispatched || task.completed || task.stopPending || task.resetStage || resume ||
      sourceIndex != task.sourceIndex || !task.source->scheduled || !task.source->held ||
      task.source->serial != token || task.source->deadline != timestamp ||
      task.mode->engine->serviceMicros != timestamp ||
      task.source->beat->clock->tempoPending ||
      task.source->beat->clock->clock->lastMicros != timestamp ||
      dsSurfaceRuntimeServicing || !task.mode->engine->transportPaused ||
      task.mode->asyncEngine->runtime.continuation.active ||
      task.mode->engine->transportPauseRequested ||
      dsSurfacePlayback != (task.stopRequested ? DS_SURFACE_PAUSE_REQUESTED : DS_SURFACE_START_REQUESTED) ||
      !dsSurfaceCanStartCommon(*task.mode, true, true)) return DS_TIMELINE_DISPATCH_ERROR;
  DsMode& mode = *task.mode;
  if (!task.stopRequested && task.sendMidi) {
    // A normal K2 pause uses Continue even if clock output was enabled later;
    // a reset during the wait selects Start at the next measure instead.
    if (!dsAsyncEngineScheduleMidiTransport(*mode.asyncEngine, !task.restartAsStart,
                                             mode.engine->midiSongContinue)) return DS_TIMELINE_DISPATCH_ERROR;
    mode.midiTransportStarted = mode.midiTransportActive = true;
  }
  if (!dsEngineResumePause(*mode.engine) || (task.stopRequested && !dsEngineRequestPause(*mode.engine))) {
    mode.engine->runtime.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
  }
  if (task.startedStopped) { mode.engine->arrangementEnded = false; mode.transportResetReady = false; }
  task.dispatched = true;
  return DS_TIMELINE_ACCEPTED;
}

boolean dsSurfaceOrderedResumeCommit(void* context, uint64_t token) {
  if (!context) return false;
  DsSurfaceOrderedResume& task = *(DsSurfaceOrderedResume*)context;
  if (!dsSurfaceOrderedResumeValid(task) || !task.dispatched || task.completed || task.stopPending || task.resetStage ||
      !dsQuarterResumeCommit(task.source, token)) return false;
  dsSurfacePlayback = task.stopRequested ? DS_SURFACE_PAUSE_REQUESTED : DS_SURFACE_PLAYING;
  task.mode->surfaceStartFromPause = false; dsSurfaceDirty = true;
  task.dispatched = false; task.completed = true;
  return true;
}

DsTimelineDispatch dsSurfaceOrderedResumePause(DsSurfaceOrderedResume& task, uint32_t timestamp, boolean resume) {
  if (!dsSurfaceOrderedResumeValid(task) || task.dispatched || task.completed || task.stopRequested || task.resetStage || resume != task.stopPending ||
      !task.source->scheduled || task.source->held || task.mode->engine->serviceMicros != timestamp ||
      task.source->beat->clock->tempoPending ||
      task.source->beat->clock->clock->lastMicros != timestamp ||
      (resume && timestamp != task.stopTimestamp) || dsSurfaceRuntimeServicing ||
      task.mode->asyncEngine->runtime.servicing || task.mode->asyncEngine->runtime.continuation.active ||
      !task.mode->engine->transportPaused || task.mode->engine->runtime.lattice.enabled ||
      task.mode->engine->runtime.fault || task.mode->engine->runtime.lattice.fault ||
      dsSurfacePlayback != DS_SURFACE_START_REQUESTED) return DS_TIMELINE_DISPATCH_ERROR;
  if (!resume) task.stopTimestamp = timestamp;
  if (task.sendMidi) {
    DsMidiResult result = dsAsyncEngineStopMidiTransport(*task.mode->asyncEngine);
    if (result == DS_MIDI_BUSY) { task.stopPending = true; return DS_TIMELINE_PENDING; }
    if (result != DS_MIDI_ACCEPTED) return DS_TIMELINE_DISPATCH_ERROR;
    task.mode->midiTransportActive = false;
  }
  task.stopPending = false; task.stopRequested = true; task.restartAsStart = false;
  dsSurfacePlayback = DS_SURFACE_PAUSE_REQUESTED; dsSurfaceDirty = true;
  return DS_TIMELINE_ACCEPTED;
}

DsTimelineDispatch dsSurfaceOrderedResumeReset(DsSurfaceOrderedResume& task, uint32_t timestamp, boolean resume) {
  if (!dsSurfaceOrderedResumeValid(task) || task.dispatched || task.completed || task.stopPending ||
      !task.stopRequested || resume != (task.resetStage != 0) || task.resetStage > 2 ||
      !task.source->scheduled || task.source->held || task.mode->engine->serviceMicros != timestamp ||
      task.source->beat->clock->tempoPending || task.source->beat->clock->clock->lastMicros != timestamp ||
      (resume && timestamp != task.stopTimestamp) || dsSurfaceRuntimeServicing ||
      task.mode->asyncEngine->runtime.servicing || task.mode->asyncEngine->runtime.continuation.active ||
      !task.mode->engine->transportPaused || task.mode->engine->runtime.lattice.enabled ||
      task.mode->engine->runtime.fault || task.mode->engine->runtime.lattice.fault ||
      dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED) return DS_TIMELINE_DISPATCH_ERROR;
  // The prior reset moved upstream to stopped. Further K2 presses only
  // clear the arranger playhead and cue; they do not send another Stop.
  if (!resume && task.restartAsStart) {
    task.mode->engine->arranger.position = 0; task.mode->engine->arranger.queued = 0;
    dsSurfaceDirty = true; return DS_TIMELINE_ACCEPTED;
  }
  if (!resume) { task.stopTimestamp = timestamp; task.resetStage = 1; }
  if (task.resetStage == 1) {
    if (task.sendMidi) {
      DsMidiResult result = dsAsyncEngineStopMidiTransport(*task.mode->asyncEngine);
      if (result == DS_MIDI_BUSY) return DS_TIMELINE_PENDING;
      if (result != DS_MIDI_ACCEPTED) return DS_TIMELINE_DISPATCH_ERROR;
      task.mode->midiTransportActive = false;
    }
    task.resetStage = 2;
  }
  DsEngine& engine = *task.mode->engine;
  byte previousPattern = engine.chord.activePattern;
  if (engine.arrangerEnabled) {
    if (engine.arranger.raw[0] > 4) return DS_TIMELINE_DISPATCH_ERROR;
    if (engine.arranger.raw[0]) engine.chord.activePattern = engine.arranger.raw[0] - 1;
  }
  task.resetStage = 3; // Guard against a reentrant backing-store callback.
  DsParamCall result = dsGeneratorResetPattern(engine);
  if (task.resetStage != 3) return DS_TIMELINE_DISPATCH_ERROR;
  task.resetStage = 2;
  if (result != DS_PARAM_READY) engine.chord.activePattern = previousPattern;
  if (!dsSurfaceOrderedResumeValid(task)) return DS_TIMELINE_DISPATCH_ERROR;
  if (result != DS_PARAM_READY) {
    return result == DS_PARAM_BUSY ? DS_TIMELINE_PENDING : DS_TIMELINE_DISPATCH_ERROR;
  }
  if (engine.arrangerEnabled) { engine.arranger.position = 0; engine.arranger.queued = 0; }
  task.mode->midiTransportStarted = false;
  task.restartAsStart = true; task.resetStage = 0; dsSurfaceDirty = true;
  return DS_TIMELINE_ACCEPTED;
}

boolean dsSurfaceOrderedResumeCancelPause(DsSurfaceOrderedResume& task, uint32_t timestamp) {
  if (!dsSurfaceOrderedResumeValid(task) || task.dispatched || task.completed || task.stopPending || task.resetStage ||
      !task.source->scheduled || task.source->held || task.mode->engine->serviceMicros != timestamp ||
      task.source->beat->clock->tempoPending ||
      task.source->beat->clock->clock->lastMicros != timestamp ||
      dsSurfaceRuntimeServicing || task.mode->asyncEngine->runtime.servicing ||
      task.mode->asyncEngine->runtime.continuation.active ||
      !task.mode->engine->transportPaused || task.mode->engine->runtime.lattice.enabled ||
      task.mode->engine->runtime.fault || task.mode->engine->runtime.lattice.fault ||
      dsSurfacePlayback != (task.stopRequested ? DS_SURFACE_PAUSE_REQUESTED : DS_SURFACE_START_REQUESTED)) return false;
  task.stopRequested = false; dsSurfacePlayback = DS_SURFACE_START_REQUESTED; dsSurfaceDirty = true;
  return true;
}

boolean dsSurfaceOrderedResumeCancelPendingPause(DsSurfaceOrderedResume& task, uint32_t timestamp) {
  if (!dsSurfaceOrderedResumeOwned(task) || task.dispatched || task.completed || !task.stopPending ||
      task.stopRequested || task.stopTimestamp != timestamp || dsSurfaceRuntimeServicing ||
      !task.mode->asyncEngine || task.mode->asyncEngine->runtime.servicing ||
      task.mode->asyncEngine->runtime.continuation.active) return false;
  task.stopPending = false; return true;
}

boolean dsSurfaceOrderedResumeCancelPendingReset(DsSurfaceOrderedResume& task, uint32_t timestamp) {
  if (!dsSurfaceOrderedResumeOwned(task) || task.dispatched || task.completed || task.stopPending ||
      !task.stopRequested || task.resetStage < 1 || task.resetStage > 2 || task.stopTimestamp != timestamp ||
      dsSurfaceRuntimeServicing || !task.mode->asyncEngine || task.mode->asyncEngine->runtime.servicing ||
      task.mode->asyncEngine->runtime.continuation.active) return false;
  task.resetStage = 0; return true;
}

boolean dsSurfaceOrderedResumeClose(DsSurfaceOrderedResume& task) {
  if (!dsSurfaceOrderedResumeValid(task) || task.dependent || !task.completed || task.dispatched || task.stopPending || task.resetStage ||
      task.source->scheduled || task.source->held || dsSurfaceRuntimeServicing ||
      task.mode->asyncEngine->runtime.servicing || task.mode->asyncEngine->runtime.continuation.active) return false;
  task.source->dependent = NULL; task.active = false; task.mode = NULL; task.source = NULL; return true;
}

boolean dsSurfaceOrderedResumeAbort(DsSurfaceOrderedResume& task) {
  if (!dsSurfaceOrderedResumeOwned(task) || task.dependent || task.resetStage || dsSurfaceRuntimeServicing ||
      (task.mode->asyncEngine && (task.mode->asyncEngine->runtime.servicing ||
                                  task.mode->asyncEngine->runtime.continuation.active))) return false;
  task.source->dependent = NULL;
  if (!dsQuarterResumeAbort(*task.source)) { task.source->dependent = &task; return false; }
  task.active = task.dispatched = task.stopPending = false;
  return true;
}

boolean dsSurfaceStartNow(DsMode& mode, uint32_t now) {
  if (!dsSurfaceCanStart(mode, false)) return false;
  DsEngine& engine = *mode.engine;
  DsRuntime& runtime = engine.runtime;
  boolean resuming = engine.transportPaused;
  if (!dsEngineLfoSignal(engine, now, DS_LFO_SIGNAL_START)) return false;
  for (byte i = 0; i < 3; ++i)
    if (!dsEngineSeqApplySignal(engine.tracks[i], DS_SEQ_TRANSPORT_START)) return false;
  boolean fresh = engine.arrangementEnded || mode.transportResetReady;
  if (fresh) {
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
      DsSprocket& part = runtime.lattice.parts[i];
      part.enabled = true;
      part.phase = part.division;
      part.downbeat = false;
    }
    runtime.lattice.transport = 0;
    runtime.clock.phase = 0;
    runtime.clock.phaseFraction = 0;
    engine.arrangementEnded = false;
    mode.transportResetReady = false;
  }
  if (mode.asyncEngine && mode.asyncEngine->midiClockEnabled && (!mode.stockRecords || !mode.asyncEngine->runtime.midiClock)) {
    if (!dsAsyncEngineScheduleMidiTransport(*mode.asyncEngine, mode.midiTransportStarted && !fresh,
                                             engine.midiSongContinue)) return false;
    mode.midiTransportStarted = true;
    mode.midiTransportActive = true;
  }
  if (resuming && !dsEngineResumePause(engine)) return false;
  if (!resuming) {
    mode.panel->metroElapsed = 0;
    mode.panel->metroPlaying = false;
  }
  if (mode.stockRecords && mode.asyncEngine) mode.asyncEngine->runtime.midiRestartRequired = false;
  runtime.clock.lastMicros = now;
  dsSurfaceLastService = now;
  runtime.lattice.enabled = true;
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  mode.surfaceStartFromPause = false;
  dsSurfaceDirty = true;
  return true;
}

boolean dsSurfaceRequestStart(uint32_t now) {
  if (!dsSurfaceActive() || dsSurfaceRuntimeServicing) return false;
  DsMode& mode = *dsSurfaceMode;
  if (mode.engine->transportSeeking || dsStockFileSongLocked(mode)) return false;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned) {
    if (dsSurfaceResumeContext && (dsSurfacePlayback == DS_SURFACE_STOPPED ||
        dsSurfacePlayback == DS_SURFACE_PAUSED || mode.surfaceStartFromPause)) {
      if (!dsSurfaceResumeContext->source) { dsSurfaceResumeOutcome = DS_TIMELINE_DISPATCH_ERROR; return false; }
      boolean accepted = (dsSurfacePlayback == DS_SURFACE_STOPPED || dsSurfacePlayback == DS_SURFACE_PAUSED) ?
        dsSurfaceOrderedResumeBegin(*dsSurfaceResumeContext, mode, *dsSurfaceResumeContext->source,
                                    dsSurfaceResumeContext->sourceIndex, now) :
        dsSurfaceOrderedResumeCancelPause(*dsSurfaceResumeContext, now);
      dsSurfaceResumeOutcome = accepted ? DS_TIMELINE_ACCEPTED : DS_TIMELINE_DISPATCH_ERROR;
      return accepted;
    }
    if (!dsSurfacePauseContext || dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED ||
        mode.engine->serviceMicros != now || mode.asyncEngine->runtime.servicing ||
        mode.asyncEngine->runtime.continuation.active || !mode.engine->transportPauseRequested ||
        !dsEngineCancelPause(*mode.engine)) return false;
    // The pinned upstream key handler cancels pause without an immediate
    // MIDI Continue. A later K2 still sends Stop on every enabled clock port.
    mode.midiResumePending = false;
    dsSurfacePlayback = DS_SURFACE_PLAYING;
    dsSurfaceDirty = true;
    return true;
  }
#endif
  if (dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) {
    if (Device.serialMode || userFirmwareActive || controlModeActive || dsModeMaskTransferBusy(mode)) return false;
    mode.transportStartAfterReset = true;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED && mode.engine->transportPauseRequested) {
    if (!dsEngineCancelPause(*mode.engine)) return false;
    dsSurfacePlayback = DS_SURFACE_PLAYING;
    if (mode.midiStopPending && mode.midiTransportActive) mode.midiStopPending = false;
    else if (mode.asyncEngine && mode.asyncEngine->midiClockEnabled && !mode.midiTransportActive)
      mode.midiResumePending = true;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PAUSED &&
      !(dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED && mode.engine->transportPaused)) return false;
  if (!dsSurfaceEndPreview(mode, now) || !dsSurfaceCanStart(mode, true)) return false;
  mode.surfaceStartFromPause = mode.engine->transportPaused;
  if (mode.midiStopPending || (mode.asyncEngine && mode.asyncEngine->runtime.continuation.active)) {
    dsSurfacePlayback = DS_SURFACE_START_REQUESTED;
    dsSurfaceDirty = true;
    return true;
  }
  return dsSurfaceStartNow(mode, now);
}

static boolean dsSurfaceStoppedOutputsPending(const DsMode& mode) {
  if (!mode.engine) return true;
  const DsEngine& engine = *mode.engine;
  if (engine.runtime.notes.activeCount || engine.runtime.notes.panic || engine.chord.pendingCount ||
      engine.chord.strum.active || engine.cvPending.active || engine.midiPendingCount ||
      (engine.virtualNotes && (engine.virtualNotes->activeCount || engine.virtualNotes->panic))) return true;
  for (byte i = 0; i < 3; ++i) if (engine.tracks[i].pending.count) return true;
  if (engine.virtualCv) {
    if (engine.virtualCv->owner != &engine) return true;
    for (byte i = 0; i < 4; ++i) {
      const DsVirtualCvBank& bank = *engine.virtualCv;
      if (bank.buses[i].voltage || bank.buses[i].pulseActive || bank.envelopeActive[i] || bank.slews[i].active) return true;
      if (bank.ccRoutes[i].enabled && bank.ccRoutes[i].sent) {
        byte low = 0;
        if (!dsVirtualCvCcValue(bank.ccRoutes[i], 0, low) || bank.ccRoutes[i].lastValue != low) return true;
      }
    }
  }
  if (mode.asyncEngine && mode.asyncEngine->virtualClock) {
    const DsVirtualClockBus& clock = *mode.asyncEngine->virtualClock;
    if (!clock.deadline || !clock.deadline->queue || clock.operation.queue || clock.highEdgePending ||
        clock.deadline->queue->count || (clock.ccSink && (clock.ccSink->high || clock.ccSink->pending))) return true;
  }
  return false;
}

boolean dsSurfaceRequestStop() {
  if (!dsSurfaceActive() || dsSurfaceRuntimeServicing) return false;
  // The timeline owner must cancel its pending action and clean up outputs
  // before legacy transport can touch chord or MIDI state.
  if (dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.timelineOwned) {
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
    if (!dsTouchCaptureBound()) return false;
    if (dsSurfacePlayback == DS_SURFACE_STOPPING ||
        (dsSurfacePlayback == DS_SURFACE_STOPPED && !dsSurfaceStoppedOutputsPending(*dsSurfaceMode))) return true;
    return (dsSurfacePlayback == DS_SURFACE_STOPPED || dsSurfacePlayback == DS_SURFACE_PLAYING || dsSurfacePlayback == DS_SURFACE_PAUSED ||
      dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_START_REQUESTED) &&
      dsTouchCaptureRequestStop(micros(), millis());
#else
    return false;
#endif
  }
  if (dsSurfaceMode->chordEditor)
    dsSurfaceMode->chordEditor->auditionPending = false;
  if (dsSurfaceMode->engine->chord.pendingCount) {
    dsStrumCancel(dsSurfaceMode->engine->chord.strum);
    dsSurfaceMode->engine->chord.pendingCount = dsSurfaceMode->engine->chord.pendingNext = 0;
  }
  if (dsSurfacePlayback == DS_SURFACE_STOPPED) dsSurfaceEndPreview(*dsSurfaceMode, micros());
  if (dsSurfacePlayback == DS_SURFACE_STOPPED || dsSurfacePlayback == DS_SURFACE_STOPPING ||
      dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED || dsSurfacePlayback == DS_SURFACE_FAULT) return true;
  if (dsSurfacePlayback == DS_SURFACE_START_REQUESTED) {
    dsSurfacePlayback = dsSurfaceMode->surfaceStartFromPause ? DS_SURFACE_PAUSED : DS_SURFACE_STOPPED;
    dsSurfaceMode->surfaceStartFromPause = false;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback != DS_SURFACE_PLAYING && dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED &&
      dsSurfacePlayback != DS_SURFACE_PAUSED && dsSurfacePlayback != DS_SURFACE_RESET_REQUESTED) return false;
  DsMode& mode = *dsSurfaceMode;
  mode.transportStartAfterReset = false;
  if (mode.engine->transportPauseRequested) dsEngineCancelPause(*mode.engine);
  mode.midiResumePending = false;
  if (mode.asyncEngine && mode.asyncEngine->midiClockEnabled && mode.midiTransportActive) {
    mode.midiStopPending = dsAsyncEngineStopMidiTransport(*mode.asyncEngine) != DS_MIDI_ACCEPTED;
    if (!mode.midiStopPending) mode.midiTransportActive = false;
  }
  dsSurfacePlayback = DS_SURFACE_STOP_REQUESTED;
  dsSurfaceDirty = true;
  return true;
}

boolean dsSurfaceRequestPause() {
  if (!dsSurfaceActive() || dsSurfaceRuntimeServicing) return false;
  if (dsSurfaceMode->stockRecords && dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.midiClock)
    return dsSurfaceRequestStop();
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.timelineOwned) {
    if (dsSurfaceResumeContext && dsSurfaceMode->surfaceStartFromPause) {
      dsSurfaceResumeOutcome = dsSurfaceResumeContext->stopRequested ?
        dsSurfaceOrderedResumeReset(*dsSurfaceResumeContext, dsSurfaceMode->engine->serviceMicros, false) :
        dsSurfaceOrderedResumePause(*dsSurfaceResumeContext, dsSurfaceMode->engine->serviceMicros, false);
      return dsSurfaceResumeOutcome == DS_TIMELINE_ACCEPTED;
    }
    if (!dsSurfacePauseContext || !dsSurfaceOrderedPauseBegin(*dsSurfacePauseContext, *dsSurfaceMode,
        dsSurfaceMode->engine->serviceMicros)) return false;
    return dsSurfaceOrderedPauseService(*dsSurfacePauseContext, false) == DS_TIMELINE_ACCEPTED;
  }
#endif
  if (dsSurfacePlayback == DS_SURFACE_START_REQUESTED) return dsSurfaceRequestStop();
  if (dsSurfacePlayback == DS_SURFACE_STOPPED) {
    dsSurfaceEndPreview(*dsSurfaceMode, micros());
    dsSurfaceMode->engine->arranger.position = 0;
    dsSurfaceMode->engine->arranger.queued = 0;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_PAUSED) {
    DsMode& mode = *dsSurfaceMode;
    if (mode.engine->transportPauseRequested) dsEngineCancelPause(*mode.engine);
    mode.midiResumePending = false;
    mode.engine->runtime.lattice.enabled = false;
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) mode.engine->runtime.lattice.parts[i].enabled = false;
    dsSurfacePlayback = DS_SURFACE_RESET_REQUESTED;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) {
    dsSurfaceMode->transportStartAfterReset = false;
    dsSurfaceDirty = true;
    return true;
  }
  if (dsSurfacePlayback != DS_SURFACE_PLAYING) return false;
  DsMode& mode = *dsSurfaceMode;
  if (!dsEngineRequestPause(*mode.engine)) return false;
  mode.midiResumePending = false;
  if (mode.asyncEngine && mode.asyncEngine->midiClockEnabled && mode.midiTransportActive) {
    mode.midiStopPending = dsAsyncEngineStopMidiTransport(*mode.asyncEngine) != DS_MIDI_ACCEPTED;
    if (!mode.midiStopPending) mode.midiTransportActive = false;
  }
  dsSurfacePlayback = DS_SURFACE_PAUSE_REQUESTED;
  dsSurfaceDirty = true;
  return true;
}

boolean dsSurfaceOrderedPauseBegin(DsSurfaceOrderedPause& task, DsMode& mode, uint32_t timestamp) {
  if (task.active || !dsSurfaceActive() || dsSurfaceMode != &mode || dsSurfaceRuntimeServicing ||
      !mode.engine || !mode.asyncEngine || mode.engine->asyncEngine != mode.asyncEngine ||
      mode.asyncEngine->engine != mode.engine || !mode.asyncEngine->runtime.timelineOwned ||
      mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.active ||
      mode.asyncEngine->runtime.midiClock || mode.asyncEngine->runtime.cancelled ||
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE || mode.midiStopPending ||
      (mode.midiTransportActive && !mode.asyncEngine->midiClockEnabled) ||
      dsSurfacePlayback != DS_SURFACE_PLAYING || mode.engine->serviceMicros != timestamp ||
      !mode.engine->runtime.lattice.enabled || mode.engine->runtime.lattice.pulsing ||
      mode.engine->runtime.fault || mode.engine->runtime.lattice.fault ||
      mode.engine->transportPauseRequested || mode.engine->transportPaused ||
      dsStoreOverlaps(&task, sizeof(task), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(&task, sizeof(task), mode.asyncEngine, sizeof(*mode.asyncEngine))) return false;
  task.mode = &mode; task.timestamp = timestamp; task.pending = false;
  task.sendMidi = mode.asyncEngine->midiClockEnabled;
  task.active = true; return true;
}

DsTimelineDispatch dsSurfaceOrderedPauseService(DsSurfaceOrderedPause& task, boolean resume) {
  if (!task.active || resume != task.pending || !task.mode || !dsSurfaceActive() || dsSurfaceMode != task.mode ||
      dsSurfaceRuntimeServicing || !task.mode->engine || !task.mode->asyncEngine ||
      task.mode->engine->asyncEngine != task.mode->asyncEngine || task.mode->asyncEngine->engine != task.mode->engine ||
      !task.mode->asyncEngine->runtime.timelineOwned || task.mode->asyncEngine->runtime.servicing ||
      task.mode->asyncEngine->runtime.continuation.active || task.mode->asyncEngine->runtime.midiClock ||
      task.mode->asyncEngine->runtime.cancelled || task.mode->asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE ||
      task.mode->midiStopPending || dsSurfacePlayback != DS_SURFACE_PLAYING ||
      task.mode->engine->serviceMicros != task.timestamp || !task.mode->engine->runtime.lattice.enabled ||
      task.mode->engine->runtime.lattice.pulsing || task.mode->engine->runtime.fault ||
      task.mode->engine->runtime.lattice.fault || task.mode->engine->transportPauseRequested ||
      task.mode->engine->transportPaused || task.sendMidi != task.mode->asyncEngine->midiClockEnabled)
    return DS_TIMELINE_DISPATCH_ERROR;
  if (task.sendMidi) {
    DsMidiResult result = dsAsyncEngineStopMidiTransport(*task.mode->asyncEngine);
    if (result == DS_MIDI_BUSY) { task.pending = true; return DS_TIMELINE_PENDING; }
    if (result != DS_MIDI_ACCEPTED) return DS_TIMELINE_DISPATCH_ERROR;
    task.mode->midiTransportActive = false;
  }
  if (!dsEngineRequestPause(*task.mode->engine)) return DS_TIMELINE_DISPATCH_ERROR;
  task.mode->midiResumePending = false;
  dsSurfacePlayback = DS_SURFACE_PAUSE_REQUESTED;
  dsSurfaceDirty = true;
  task.active = task.pending = false;
  return DS_TIMELINE_ACCEPTED;
}

boolean dsSurfaceOrderedPauseCancel(DsSurfaceOrderedPause& task) {
  if (!task.active) return false;
  task.active = task.pending = false; return true;
}

boolean dsSurfaceOrderedPauseObserve(DsMode& mode) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.engine || !mode.asyncEngine ||
      !mode.asyncEngine->runtime.timelineOwned || mode.asyncEngine->runtime.servicing ||
      mode.asyncEngine->runtime.continuation.active || dsSurfacePlayback != DS_SURFACE_PAUSE_REQUESTED ||
      mode.surfaceStartFromPause || !mode.engine->transportPaused || mode.engine->runtime.lattice.pulsing) return false;
  dsSurfacePlayback = DS_SURFACE_PAUSED;
  dsSurfaceDirty = true;
  return true;
}

DsParamCall dsSurfaceResetTransport(DsMode& mode) {
  DsEngine& engine = *mode.engine;
  if (mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned) return DS_PARAM_BUSY;
  if (engine.runtime.lattice.pulsing) return DS_PARAM_BUSY;
  byte previousPattern = engine.chord.activePattern;
  if (engine.arrangerEnabled) {
    if (engine.arranger.raw[0] > 4) return DS_PARAM_ERROR;
    if (engine.arranger.raw[0]) engine.chord.activePattern = engine.arranger.raw[0] - 1;
  }
  DsParamCall result = dsGeneratorResetPattern(engine);
  if (result != DS_PARAM_READY) {
    engine.chord.activePattern = previousPattern;
    return result;
  }
  if (engine.arrangerEnabled) {
    engine.arranger.position = 0;
    engine.arranger.queued = 0;
  }
  engine.transportPauseRequested = false;
  engine.transportPaused = false;
  engine.runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) engine.runtime.lattice.parts[i].enabled = false;
  mode.transportResetReady = true;
  mode.midiTransportStarted = false;
  return DS_PARAM_READY;
}

DsParamCall dsSurfaceGeneratorReset(DsMode& mode) {
  if (mode.midiTransportActive && mode.asyncEngine && mode.asyncEngine->midiClockEnabled) {
    DsMidiResult stop = dsAsyncEngineStopMidiTransport(*mode.asyncEngine);
    if (stop == DS_MIDI_BUSY) return DS_PARAM_BUSY;
    if (stop != DS_MIDI_ACCEPTED) return DS_PARAM_ERROR;
    mode.midiTransportActive = false;
    mode.directGeneratorMidiStopped = true;
  }
  DsParamCall result = dsGeneratorResetPattern(*mode.engine);
  if (result != DS_PARAM_READY) return result;
  if (mode.directGeneratorMidiStopped) {
    if (!mode.asyncEngine || !dsAsyncEngineScheduleMidiTransport(*mode.asyncEngine, false, false)) return DS_PARAM_ERROR;
    mode.midiTransportActive = true;
    mode.directGeneratorMidiStopped = false;
  }
  return DS_PARAM_READY;
}

static bool dsSurfaceDrainOutputs(DsEngine& engine, uint32_t now) {
  const bool drained = dsMidiDrainNotes(engine.runtime.notes, 256, now);
  const bool virtualStopped = !engine.virtualCv ||
    ((!engine.runtime.notes.order || drained) && dsEngineShutdownVirtual(engine, now, 256, false));
  return virtualStopped && !engine.runtime.notes.activeCount;
}

static bool dsSurfaceEndPreview(DsMode& mode, uint32_t now) {
  if (!mode.panel->previewActive) return true;
  DsEngine& engine = *mode.engine;
  if (engine.runtime.notes.panic || engine.runtime.lattice.pulsing) return false;
  mode.panel->previewActive = false;
  if (!engine.chord.pendingCount && !engine.runtime.notes.activeCount &&
      (!engine.virtualNotes || !engine.virtualNotes->activeCount) &&
      !engine.tracks[0].pending.count && !engine.tracks[1].pending.count && !engine.tracks[2].pending.count) return true;
  dsEngineDiscardPendingOnsets(engine);
  dsMidiBeginPanic(engine.runtime.notes);
  if (dsSurfaceDrainOutputs(engine, now) && dsMidiEndPanic(engine.runtime.notes)) return true;
  dsSurfaceBeginStop(mode);
  return false;
}

void dsSurfaceBeginStop(DsMode& mode) {
  DsEngine& engine = *mode.engine;
  dsRuntimeBeginPanic(engine.runtime);
  if (engine.transportPaused) {
    engine.transportPaused = false;
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) engine.runtime.lattice.parts[i].enabled = true;
  }
  engine.transportPauseRequested = false;
  mode.panel->previewActive = false;
  dsEngineDiscardPendingOnsets(engine);
  dsSurfacePlayback = DS_SURFACE_STOPPING;
  dsSurfaceDirty = true;
}

// One invocation performs at most one lattice pulse or sixteen async stages,
// plus bounded note-off work. It must not be re-entered through a MIDI callback.
// Resume a stock pulse on the next cell instead of waiting a millisecond per stage.
static boolean dsSurfaceServiceEngine(DsMode& mode, uint32_t now) {
#ifdef LINN_DESKTOP
  if (!mode.asyncEngine) return dsEngineService(*mode.engine, now, 1, 32);
#endif
  return dsAsyncEngineService(*mode.asyncEngine, now, 1, 16, 32);
}

void dsSurfaceRuntimeService(uint32_t now) {
  if (!dsSurfaceActive() || dsSurfaceRuntimeServicing ||
      (dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.timelineOwned) || dsSurfaceMode->midiTimelineServicing ||
      dsSurfaceMode->midiInputQueue.servicing) return;
  DsMode& mode = *dsSurfaceMode;
  if ((uint32_t)(now - dsSurfaceLastService) < 1000 &&
      (!mode.stockRecords || !mode.asyncEngine || mode.asyncEngine->runtime.midiClock ||
       !mode.asyncEngine->runtime.continuation.active)) return;
  if (mode.engine->transportSeeking || dsStockFileSongLocked(mode)) return;
  dsSurfaceRuntimeServicing = true;
  dsSurfaceLastService = now;
  boolean asyncServiced = false;
  DsEngine& engine = *mode.engine;
  boolean externalClock = mode.asyncEngine && mode.asyncEngine->runtime.midiClock;
  if (mode.directGeneratorPending && dsSurfacePlayback != DS_SURFACE_FAULT) {
    DsEngineEventAdapter* adapter = engine.generator ? engine.generator->adapter : NULL;
    if (!adapter) {
      mode.directGeneratorPending = false;
      mode.directGeneratorQueued = false;
      mode.directGeneratorReset = false;
      mode.directGeneratorMidiStopped = false;
      mode.rotationFeedback = DS_PANEL_ERROR;
    }
    else if (Device.serialMode || userFirmwareActive || controlModeActive || dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED ||
             dsSurfacePlayback == DS_SURFACE_STOPPING ||
             dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) {
      if (!mode.directGeneratorReset && !mode.directGeneratorQueued) dsEngineEventCancel(adapter);
      mode.directGeneratorPending = false;
      mode.directGeneratorReset = false;
      mode.directGeneratorMidiStopped = false;
      mode.directGeneratorQueued = false;
      mode.rotationFeedback = DS_PANEL_IGNORED;
    }
    else if (mode.directGeneratorQueued) {
      if (!engine.randomOwner && !engine.runtime.lattice.pulsing &&
          (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active)) {
        DsPanelResult result = dsSurfaceBeginGenerator(mode, mode.directGeneratorTarget);
        if (result != DS_PANEL_APPLIED && result != DS_PANEL_BUSY) {
          mode.directGeneratorPending = false;
          mode.directGeneratorQueued = false;
          mode.rotationFeedback = result;
          dsSurfaceDirty = true;
        }
      }
    }
    else if (mode.directGeneratorReset) {
      if (!externalClock) {
        DsParamCall result = dsSurfaceGeneratorReset(mode);
        if (result != DS_PARAM_BUSY) {
          mode.directGeneratorPending = false;
          mode.directGeneratorReset = false;
          mode.directGeneratorMidiStopped = false;
          mode.rotationFeedback = result == DS_PARAM_READY ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
          dsSurfaceDirty = true;
        }
      }
    }
    else {
      DsEventOperationProgress progress = dsEngineEventPoll(adapter, engine);
      if (progress != DS_EVENT_OP_PENDING) {
        if (progress == DS_EVENT_OP_DONE && !dsSurfaceShuffleTarget(mode.directGeneratorTarget) &&
            adapter->generator->session->scope == DS_GEN_FULL &&
            adapter->generator->song->internalClock) mode.directGeneratorReset = true;
        else {
          mode.directGeneratorPending = false;
          mode.rotationFeedback = progress == DS_EVENT_OP_DONE ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
        }
        dsSurfaceDirty = true;
      }
    }
  }
  if (mode.asyncEngine && mode.asyncEngine->midiClockEnabled && mode.midiStopPending &&
      (dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_PAUSED ||
       dsSurfacePlayback == DS_SURFACE_START_REQUESTED || dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED ||
       dsSurfacePlayback == DS_SURFACE_STOPPED) &&
      dsAsyncEngineStopMidiTransport(*mode.asyncEngine) == DS_MIDI_ACCEPTED) {
    mode.midiStopPending = false;
    mode.midiTransportActive = false;
  }
  if (mode.midiResumePending && dsSurfacePlayback == DS_SURFACE_PLAYING && mode.asyncEngine &&
      dsAsyncEngineScheduleMidiTransport(*mode.asyncEngine, true, engine.midiSongContinue)) {
    mode.midiResumePending = false;
    mode.midiTransportActive = true;
  }
  if ((Device.serialMode || userFirmwareActive || controlModeActive) &&
      (dsSurfacePlayback == DS_SURFACE_PLAYING || dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED ||
       dsSurfacePlayback == DS_SURFACE_PAUSED || dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED)) {
    if (engine.transportPauseRequested) dsEngineCancelPause(engine);
    mode.midiResumePending = false;
    mode.transportStartAfterReset = false;
    mode.midiStopPending = mode.midiTransportActive;
    dsSurfacePlayback = DS_SURFACE_STOP_REQUESTED;
  }
  if (dsSurfacePlayback == DS_SURFACE_START_REQUESTED) {
    if (Device.serialMode || userFirmwareActive || controlModeActive) {
      dsSurfacePlayback = (mode.surfaceStartFromPause || mode.engine->runtime.notes.activeCount ||
                          (mode.engine->virtualNotes && mode.engine->virtualNotes->activeCount)) ?
                          DS_SURFACE_STOP_REQUESTED : DS_SURFACE_STOPPED;
      mode.surfaceStartFromPause = false;
      dsSurfaceDirty = true;
    }
    else {
      if (mode.asyncEngine && !externalClock && (mode.asyncEngine->runtime.continuation.active || mode.midiStopPending)) {
        asyncServiced = true;
        if (!dsAsyncEngineService(*mode.asyncEngine, now, 1, 16, 32)) dsSurfacePlayback = DS_SURFACE_FAULT;
      }
      if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_START_REQUESTED &&
          !mode.midiStopPending && (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active) && !dsSurfaceStartNow(mode, now)) {
        dsSurfacePlayback = mode.surfaceStartFromPause ? DS_SURFACE_PAUSED : DS_SURFACE_STOPPED;
        mode.surfaceStartFromPause = false;
        mode.rotationFeedback = DS_PANEL_ERROR;
        dsSurfaceDirty = true;
      }
    }
  }
  else if (dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED) {
    if (mode.asyncEngine && !externalClock && mode.asyncEngine->runtime.continuation.active) {
      asyncServiced = true;
      if (!dsAsyncEngineService(*mode.asyncEngine, now, 1, 16, 32)) dsSurfacePlayback = DS_SURFACE_FAULT;
    }
    if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED && !externalClock && !engine.runtime.lattice.pulsing &&
        !mode.directGeneratorPending) {
      DsParamCall result = dsSurfaceResetTransport(mode);
      if (result == DS_PARAM_READY) {
        dsEngineDiscardPendingOnsets(engine);
        if (engine.virtualCv && engine.crowOutputMode[3] == 5)
          dsVirtualCvBusSet(engine.virtualCv->buses[3], 0);
        dsSurfacePlayback = DS_SURFACE_STOPPED;
        if (mode.transportStartAfterReset) {
          mode.transportStartAfterReset = false;
          mode.surfaceStartFromPause = false;
          if (mode.midiStopPending) dsSurfacePlayback = DS_SURFACE_START_REQUESTED;
          else if (!dsSurfaceStartNow(mode, now)) mode.rotationFeedback = DS_PANEL_ERROR;
        }
        dsSurfaceDirty = true;
      }
      else if (result == DS_PARAM_ERROR) {
        engine.runtime.fault = true;
        dsRuntimeBeginPanic(engine.runtime);
        dsSurfacePlayback = DS_SURFACE_FAULT;
        dsSurfaceDirty = true;
      }
    }
    if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_RESET_REQUESTED && !asyncServiced && !externalClock) {
      boolean ok = dsSurfaceServiceEngine(mode, now);
      if (!ok) {
        engine.runtime.fault = true;
        dsRuntimeBeginPanic(engine.runtime);
        dsSurfacePlayback = DS_SURFACE_FAULT;
        dsSurfaceDirty = true;
      }
    }
  }
  else if (dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED) {
    if (mode.asyncEngine && !externalClock && mode.asyncEngine->runtime.continuation.active) {
      asyncServiced = true;
      if (mode.asyncEngine->runtime.continuation.paused) engine.runtime.lattice.enabled = false;
      if (!dsAsyncEngineService(*mode.asyncEngine, now, 1, 16, 32)) dsSurfacePlayback = DS_SURFACE_FAULT;
    }
    if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED &&
        (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active)) dsSurfaceBeginStop(mode);
  }
  else if (dsSurfacePlayback == DS_SURFACE_PLAYING || dsSurfacePlayback == DS_SURFACE_STOPPED ||
           dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED || dsSurfacePlayback == DS_SURFACE_PAUSED) {
    if (!Device.serialMode && !userFirmwareActive && !controlModeActive) {
      boolean holdPattern = mode.directGeneratorReset && engine.runtime.lattice.enabled &&
        (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active ||
         mode.asyncEngine->runtime.continuation.paused);
      if (holdPattern) engine.runtime.lattice.enabled = false;
      if (mode.asyncEngine) asyncServiced = true;
      boolean clockCommandQueued = mode.stockRecords && mode.asyncEngine &&
        (mode.midiInputQueue.count || engine.midiPendingCount) && !mode.asyncEngine->runtime.midiSyncLost;
      boolean ok = externalClock || clockCommandQueued || dsSurfaceServiceEngine(mode, now);
      if (holdPattern && dsSurfaceActive() && !engine.runtime.fault && !engine.runtime.notes.panic)
        engine.runtime.lattice.enabled = true;
      if (dsSurfaceActive() && !ok) {
        engine.runtime.fault = true;
        dsRuntimeBeginPanic(engine.runtime);
        dsSurfacePlayback = DS_SURFACE_FAULT;
        dsSurfaceDirty = true;
      }
      else if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED &&
               engine.transportPaused && !engine.runtime.lattice.pulsing) {
        dsSurfacePlayback = DS_SURFACE_PAUSED;
        dsSurfaceDirty = true;
      }
      else if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_PLAYING && engine.arrangementEnded) {
        mode.midiStopPending = mode.midiTransportActive;
        dsSurfacePlayback = DS_SURFACE_STOPPING;
        dsSurfaceDirty = true;
      }
    }
  }
  if (dsSurfaceActive() && dsSurfacePlayback == DS_SURFACE_STOPPING && mode.asyncEngine && !asyncServiced &&
      !externalClock && mode.asyncEngine->runtime.continuation.active &&
      !dsAsyncEngineService(*mode.asyncEngine, now, 1, 16, 32)) {
    dsSurfacePlayback = DS_SURFACE_FAULT;
    dsSurfaceDirty = true;
  }
  if (dsSurfaceActive() && (dsSurfacePlayback == DS_SURFACE_STOPPING || dsSurfacePlayback == DS_SURFACE_FAULT)) {
    if (dsSurfacePlayback == DS_SURFACE_FAULT && mode.midiTransportActive) mode.midiStopPending = true;
    if (mode.midiStopPending && mode.asyncEngine && dsAsyncEngineStopMidiTransport(*mode.asyncEngine) == DS_MIDI_ACCEPTED) {
      mode.midiStopPending = false;
      mode.midiTransportActive = false;
    }
    const bool drained = dsSurfaceDrainOutputs(engine, now);
    if (dsSurfacePlayback == DS_SURFACE_STOPPING && !mode.midiStopPending && drained &&
        (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active) &&
        dsMidiEndPanic(engine.runtime.notes)) {
      DsParamCall reset = !engine.arrangementEnded ? DS_PARAM_READY :
        (mode.directGeneratorPending || engine.randomOwner) ? DS_PARAM_BUSY : dsGeneratorResetPattern(engine);
      if (dsSurfaceActive() && dsSurfaceMode == &mode && mode.engine == &engine && reset == DS_PARAM_ERROR) {
        engine.runtime.fault = true;
        dsSurfacePlayback = DS_SURFACE_FAULT;
        dsSurfaceDirty = true;
      }
      else if (dsSurfaceActive() && dsSurfaceMode == &mode && mode.engine == &engine && reset == DS_PARAM_READY) {
        dsSurfacePlayback = DS_SURFACE_STOPPED;
        engine.runtime.clock.lastMicros = now;
        dsSurfaceDirty = true;
      }
    }
  }
  if (dsSurfaceActive() && dsSurfacePlayback != DS_SURFACE_FAULT && mode.deferredPanel &&
      !Device.serialMode && !userFirmwareActive && !controlModeActive) {
    DsPanelDeferredSession& session = *mode.deferredPanel;
    if (session.state == DS_DEFER_SESSION_EDITING && !(mode.panel->held[0] & 7u) && dsSurfaceDeferredReady(mode))
      dsPanelDeferredSessionRelease(session);
    if (session.state == DS_DEFER_SESSION_COMMITTING && !mode.storageFence &&
        !mode.directGeneratorPending && !mode.copySource && !mode.copyQueueCount && !engine.randomOwner &&
        !dsModeArrangerShiftBusy(mode) && !dsModeMaskTransferBusy(mode) && (!mode.asyncEngine || !mode.asyncEngine->runtime.continuation.active)) {
      DsPanelDeferredCommitStatus status = dsPanelDeferredSessionService(session, now, 8);
      if (status == DS_DEFER_COMMIT_DONE || status == DS_DEFER_COMMIT_ERROR || status == DS_DEFER_COMMIT_UNSUPPORTED)
        dsSurfaceDirty = true;
    }
  }
  dsDiagnosticsService(now);
  dsSurfaceRuntimeServicing = false;
}
