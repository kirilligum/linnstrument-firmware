/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsTouchReplayInit(DsTouchReplay& replay, DsMode& mode, DsTouchQueue& queue, byte source) {
  if (replay.active || replay.servicing || source >= 8 || !dsSurfaceActive() || dsSurfaceMode != &mode ||
      !mode.panel || !mode.grid || mode.panel->stripActive || mode.panel->infoHeld || !queue.active || queue.fault || !dsTouchQueueValid(queue) || queue.count || queue.stopPending ||
      dsStoreOverlaps(&replay, sizeof(replay), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&replay, sizeof(replay), &queue, sizeof(queue)) ||
      dsStoreOverlaps(&replay, sizeof(replay), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(&replay, sizeof(replay), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(&replay, sizeof(replay), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(&replay, sizeof(replay), queue.slots, (size_t)queue.capacity * sizeof(*queue.slots)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&queue, sizeof(queue), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(&queue, sizeof(queue), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(&queue, sizeof(queue), mode.engine, sizeof(*mode.engine)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), &mode, sizeof(mode)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), mode.panel, sizeof(*mode.panel)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), mode.grid, sizeof(*mode.grid)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), mode.engine, sizeof(*mode.engine))) return false;
  for (byte i = 0; i < 4; ++i) if (mode.panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (mode.grid->owner[i]) return false;
  memset(replay.stripPositions, 0, sizeof(replay.stripPositions));
  memset(&replay.pause, 0, sizeof(replay.pause));
  replay.mode = &mode; replay.queue = &queue; replay.start = NULL; replay.capture = NULL; replay.shuffleAdapter = NULL;
  replay.background = NULL; replay.backgroundEvent = NULL; replay.backgroundSong = NULL;
  replay.source = source; replay.shuffleTarget = 0;
  replay.fault = false; replay.shufflePending = false; replay.midiPending = false; replay.active = true; return true;
}

static boolean dsTouchReplayResumeSeparate(const DsTouchReplay& replay, const DsSurfaceOrderedResume& start) {
  const void* a[] = {&start, start.source, start.source->beat, start.source->beat->clock,
                     start.source->beat->clock->queue.slots};
  const size_t as[] = {sizeof(start), sizeof(*start.source), sizeof(*start.source->beat),
                       sizeof(*start.source->beat->clock),
                       (size_t)start.source->beat->clock->queue.capacity *
                         sizeof(*start.source->beat->clock->queue.slots)};
  const void* b[] = {&replay, replay.queue, replay.queue->slots};
  const size_t bs[] = {sizeof(replay), sizeof(*replay.queue),
                       (size_t)replay.queue->capacity * sizeof(*replay.queue->slots)};
  for (byte i = 0; i < 5; ++i)
    for (byte j = 0; j < 3; ++j)
      if (dsStoreOverlaps(a[i], as[i], b[j], bs[j])) return false;
  return true;
}

boolean dsTouchReplayBindResume(DsTouchReplay& replay, DsSurfaceOrderedResume& start) {
  if (!replay.active || replay.servicing || replay.fault || replay.start || replay.capture || replay.pause.active ||
      !replay.mode || !replay.mode->panel || !replay.mode->grid || !replay.queue ||
      !replay.queue->active || replay.queue->fault ||
      !dsTouchQueueValid(*replay.queue) || replay.queue->count || replay.queue->stopPending || !dsSurfaceOrderedResumeValid(start) ||
      start.dependent || !start.completed || start.dispatched || start.stopPending ||
      start.mode != replay.mode || start.sourceIndex == replay.source ||
      !dsTouchReplayResumeSeparate(replay, start)) return false;
  for (byte i = 0; i < 4; ++i) if (replay.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (replay.mode->grid->owner[i]) return false;
  replay.start = &start; start.dependent = &replay; return true;
}

boolean dsTouchReplayUnbindResume(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || replay.fault || replay.pause.active || replay.capture || !replay.start ||
      !replay.mode || !replay.mode->panel || !replay.mode->grid || !replay.queue ||
      !replay.queue->active || replay.queue->fault ||
      !dsTouchQueueValid(*replay.queue) || replay.queue->count || replay.queue->stopPending ||
      !dsSurfaceOrderedResumeValid(*replay.start) || replay.start->dependent != &replay ||
      !replay.start->completed || replay.start->dispatched || replay.start->stopPending ||
      replay.start->source->scheduled || replay.start->source->held || replay.mode->panel->stripActive ||
      replay.mode->panel->infoHeld) return false;
  for (byte i = 0; i < 4; ++i) if (replay.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (replay.mode->grid->owner[i]) return false;
  replay.start->dependent = NULL; replay.start = NULL; return true;
}

// Chord and full generation need a scheduler that can advance the clock while they retry.
static boolean dsTouchReplaySimpleTarget(byte target) {
  return dsSurfaceShuffleTarget(target) || target == DS_TARGET_SEQ_GENERATE;
}

static boolean dsTouchReplaySimplePending(const DsEngineEventAdapter& adapter, byte target) {
  if (dsSurfaceShuffleTarget(target))
    return adapter.shufflePending && (!adapter.generator || !adapter.generator->pending);
  return target == DS_TARGET_SEQ_GENERATE &&
    !adapter.shufflePending && adapter.generator && adapter.generator->pending &&
    adapter.generator->session && adapter.generator->session->scope == DS_GEN_SEQUENCE;
}

boolean dsTouchReplayClose(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || replay.fault || replay.pause.active || replay.shufflePending || replay.midiPending || replay.start || replay.capture || !replay.mode || !replay.queue ||
      !dsSurfaceActive() || dsSurfaceMode != replay.mode || !replay.queue->active || replay.queue->fault ||
      !dsTouchQueueValid(*replay.queue) || replay.queue->count || replay.queue->stopPending || replay.mode->panel->stripActive ||
      replay.mode->panel->infoHeld) return false;
  for (byte i = 0; i < 4; ++i) if (replay.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (replay.mode->grid->owner[i]) return false;
  replay.active = false; return true;
}

boolean dsTouchReplayAbort(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || replay.pause.active || replay.start || replay.capture || !replay.mode || !replay.mode->panel || !replay.mode->grid ||
      !replay.queue || replay.queue->active || replay.mode->panel->stripActive || replay.mode->panel->infoHeld) return false;
  for (byte i = 0; i < 4; ++i) if (replay.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (replay.mode->grid->owner[i]) return false;
  if (replay.midiPending) {
    DsEngine* engine = replay.mode->engine;
    if (!engine || engine->midiPendingCount > 1 ||
        (engine->midiPendingCount && (engine->midiPendingHead != replay.midiPendingHead ||
         !engine->midiPending[engine->midiPendingHead].active))) return false;
    if (engine->midiPendingCount) {
      engine->midiPending[engine->midiPendingHead].active = false;
      engine->midiPendingHead = (engine->midiPendingHead + 1) % 8;
      engine->midiPendingCount = 0;
    }
    replay.midiPending = false;
  }
  if (replay.shufflePending) {
    DsEngine* engine = replay.mode->engine;
    DsEngineEventAdapter* adapter = engine && engine->generator ? engine->generator->adapter : NULL;
    if (!adapter || adapter != replay.shuffleAdapter || adapter->engine != engine || !dsTouchReplaySimpleTarget(replay.shuffleTarget) ||
        (engine->randomOwner && engine->randomOwner != adapter) ||
        ((adapter->shufflePending || (adapter->generator && adapter->generator->pending) || adapter->standaloneLease || engine->randomOwner == adapter) &&
         (!dsTouchReplaySimplePending(*adapter, replay.shuffleTarget) || !adapter->standaloneLease || engine->randomOwner != adapter)) ||
        adapter->triggerPending || adapter->randomPending || adapter->midiActionPending ||
        adapter->parameter.task.status == DS_PARAM_EVENT_RUNNING) return false;
    dsEngineEventCancel(adapter);
    if (engine->randomOwner == adapter || adapter->shufflePending || (adapter->generator && adapter->generator->pending) || adapter->standaloneLease) return false;
    replay.mode->directGeneratorPending = false;
    replay.mode->directGeneratorQueued = false;
    replay.shuffleAdapter = NULL; replay.shuffleTarget = 0;
    replay.shufflePending = false;
  }
  replay.active = false; return true;
}

// A failed push leaves the previously queued head and serial unchanged. During
// stopped-broker cleanup, inspect that head even if overflow faulted the queue.
static boolean dsTouchReplayPeekForCleanup(const DsTouchQueue& queue, DsTouchEvent& event, uint64_t& token) {
  if (!queue.active || !dsTouchQueueValid(queue) || !queue.count) return false;
  const DsTouchEvent& head = queue.slots[queue.head];
  if (head.column < 1 || head.column > 25 || head.row > 7 || head.x > 4095 ||
      head.kind < DS_TOUCH_DOWN || head.kind > DS_TOUCH_UP) return false;
  event = head; token = queue.serial; return true;
}

static boolean dsTouchReplayReleaseHeldK2(DsTouchReplay& replay, DsTouchEvent& event, boolean active) {
  event.kind = DS_TOUCH_UP;
  if (active) {
    dsSurfaceReleaseSnapshot(event, replay.stripPositions);
    return true;
  }
  DsPanelEvent released = {};
  return dsPanelTouch(*replay.mode->panel, LINNMODEL, event.column, event.row, false, released);
}

boolean dsTouchReplayCancelPendingPause(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || !replay.mode || !replay.queue ||
      !replay.pause.active || !replay.pause.pending || replay.pause.mode != replay.mode ||
      dsSurfaceMode != replay.mode || !replay.mode->panel || dsSurfacePauseContext || dsSurfaceResumeContext)
    return false;
  boolean active = dsSurfaceActive();
  boolean faulted = replay.mode->phase == DS_MODE_FAULT && dsWorkspaceOwner == DS_WORKSPACE_DREAMSEQUENCE &&
    replay.mode->panel == &dsWorkspaceArena.dreamsequence.panel &&
    replay.mode->grid == &dsWorkspaceArena.dreamsequence.grid;
  if (!active && !faulted) return false;
  DsTouchEvent event = {}; uint64_t token = 0;
  if (!dsTouchReplayPeekForCleanup(*replay.queue, event, token) || event.kind != DS_TOUCH_DOWN ||
      event.micros != replay.pause.timestamp || dsPanelKeyAt(LINNMODEL, event.column, event.row) != DS_PANEL_K2 ||
      !(replay.mode->panel->held[event.row] & (1u << (event.column - 17)))) return false;
  if (!dsSurfaceOrderedPauseCancel(replay.pause)) return false;
  replay.servicing = true; replay.fault = true;
  boolean released = dsTouchReplayReleaseHeldK2(replay, event, active);
  replay.servicing = false;
  if (!released) return false;
  DsTouchEvent after = {}; uint64_t afterToken = 0;
  return dsSurfaceMode == replay.mode && (dsSurfaceActive() || (faulted && replay.mode->phase == DS_MODE_FAULT)) &&
    !(replay.mode->panel->held[event.row] & (1u << (event.column - 17))) &&
    dsTouchReplayPeekForCleanup(*replay.queue, after, afterToken) && afterToken == token &&
    after.kind == DS_TOUCH_DOWN && after.micros == event.micros && after.column == event.column && after.row == event.row;
}

boolean dsTouchReplayCancelPendingResumePause(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || replay.pause.active || !replay.start ||
      !replay.mode || !replay.mode->panel || !replay.queue || replay.start->dependent != &replay ||
      !(replay.start->stopPending || replay.start->resetStage) || dsSurfaceMode != replay.mode ||
      dsSurfacePauseContext || dsSurfaceResumeContext) return false;
  boolean active = dsSurfaceActive();
  boolean faulted = replay.mode->phase == DS_MODE_FAULT && dsWorkspaceOwner == DS_WORKSPACE_DREAMSEQUENCE &&
    replay.mode->panel == &dsWorkspaceArena.dreamsequence.panel &&
    replay.mode->grid == &dsWorkspaceArena.dreamsequence.grid;
  if (!active && !faulted) return false;
  DsTouchEvent event = {}; uint64_t token = 0;
  if (!dsTouchReplayPeekForCleanup(*replay.queue, event, token) || event.kind != DS_TOUCH_DOWN ||
      event.micros != replay.start->stopTimestamp || dsPanelKeyAt(LINNMODEL, event.column, event.row) != DS_PANEL_K2 ||
      !(replay.mode->panel->held[event.row] & (1u << (event.column - 17)))) return false;
  if (replay.start->resetStage ? !dsSurfaceOrderedResumeCancelPendingReset(*replay.start, event.micros) :
      !dsSurfaceOrderedResumeCancelPendingPause(*replay.start, event.micros)) return false;
  replay.servicing = true; replay.fault = true;
  boolean released = dsTouchReplayReleaseHeldK2(replay, event, active);
  replay.servicing = false;
  if (!released) return false;
  DsTouchEvent after = {}; uint64_t afterToken = 0;
  return dsSurfaceMode == replay.mode && (dsSurfaceActive() || (faulted && replay.mode->phase == DS_MODE_FAULT)) &&
    !(replay.mode->panel->held[event.row] & (1u << (event.column - 17))) &&
    dsTouchReplayPeekForCleanup(*replay.queue, after, afterToken) && afterToken == token &&
    after.kind == DS_TOUCH_DOWN && after.micros == event.micros && after.column == event.column && after.row == event.row;
}

boolean dsTouchReplayDetachResumeAfterAbort(DsTouchReplay& replay) {
  if (!replay.active || replay.servicing || replay.pause.active || !replay.start || !replay.mode ||
      !replay.mode->panel || !replay.mode->grid || !replay.queue || replay.queue->active ||
      replay.start->dependent != &replay || replay.capture || replay.start->stopPending || replay.start->resetStage ||
      replay.mode->panel->stripActive || replay.mode->panel->infoHeld) return false;
  for (byte i = 0; i < 4; ++i) if (replay.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (replay.mode->grid->owner[i]) return false;
  replay.start->dependent = NULL; replay.start = NULL; return true;
}

static DsTimelineDispatch dsTouchReplayFlushMidi(DsTouchReplay& replay, DsEngine& engine) {
  if (!replay.midiPending || engine.midiPendingCount != 1 || engine.midiPendingHead != replay.midiPendingHead ||
      !engine.midiPending[engine.midiPendingHead].active) return DS_TIMELINE_DISPATCH_ERROR;
  DsAsyncEngine* async = engine.asyncEngine;
  if (async) {
    DsAsyncNoteBridge* bridge = async->runtime.noteBridge;
    if (async->engine != &engine || async->runtime.runtime != &engine.runtime ||
        (bridge && (bridge->stageActive || bridge->abortPending || bridge->abortComplete))) return DS_TIMELINE_DISPATCH_ERROR;
    DsTouchReplay beforeReplay; memcpy(&beforeReplay, &replay, sizeof(beforeReplay));
    DsCvPending beforePending; memcpy(&beforePending, &engine.midiPending[engine.midiPendingHead], sizeof(beforePending));
    uint32_t timestamp = engine.serviceMicros;
    DsLatticeAsyncResult pump = dsAsyncNoteBridgePump(async->runtime);
    if (memcmp(&beforeReplay, &replay, sizeof(beforeReplay)) || engine.asyncEngine != async ||
        async->runtime.noteBridge != bridge || engine.serviceMicros != timestamp || engine.midiPendingCount != 1 ||
        engine.midiPendingHead != beforeReplay.midiPendingHead ||
        memcmp(&beforePending, &engine.midiPending[engine.midiPendingHead], sizeof(beforePending)) ||
        pump == DS_LATTICE_ASYNC_ERROR) return DS_TIMELINE_DISPATCH_ERROR;
    if (pump == DS_LATTICE_ASYNC_PENDING) return DS_TIMELINE_PENDING;
    if (pump != DS_LATTICE_ASYNC_READY) return DS_TIMELINE_DISPATCH_ERROR;
  }
  DsHarmonizerResult result = dsEngineFlushMidiInput(engine);
  if (result == DS_HARM_BUSY) return DS_TIMELINE_PENDING;
  if (result == DS_HARM_INVALID || engine.midiPendingCount) return DS_TIMELINE_DISPATCH_ERROR;
  replay.midiPending = false;
  return DS_TIMELINE_ACCEPTED;
}

DsTimelineDispatch dsTouchReplayDispatch(void* context, byte source, uint32_t timestamp,
                                         uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsTouchReplay& replay = *(DsTouchReplay*)context;
  boolean startPending = replay.start && (replay.start->stopPending || replay.start->resetStage);
  if (!replay.active || replay.fault || replay.servicing || (startPending && replay.pause.pending) ||
      (replay.shufflePending && (startPending || replay.pause.pending)) ||
      (replay.midiPending && (startPending || replay.pause.pending || replay.shufflePending)) ||
      resume != (replay.pause.pending || startPending || replay.shufflePending || replay.midiPending) || source != replay.source ||
      (replay.start && replay.start->dependent != &replay) ||
      !replay.mode || !replay.queue || !dsSurfaceActive() || dsSurfaceMode != replay.mode)
    return DS_TIMELINE_DISPATCH_ERROR;
  DsTouchEvent event = {}; uint64_t actual = 0;
  if (!dsTouchQueuePeek(*replay.queue, event, actual) || actual != token || event.micros != timestamp)
    return DS_TIMELINE_DISPATCH_ERROR;
  DsMode* mode = replay.mode;
  DsTouchQueue* queue = replay.queue;
  DsSurfaceOrderedResume* start = replay.start;
  boolean normalPause = start && !mode->surfaceStartFromPause &&
    (replay.pause.pending || (event.kind == DS_TOUCH_DOWN && dsSurfacePlayback == DS_SURFACE_PLAYING &&
     dsPanelKeyAt(LINNMODEL, event.column, event.row) == DS_PANEL_K2));
  byte expectedSource = replay.source;
  replay.servicing = true;
  DsTimelineDispatch action = DS_TIMELINE_ACCEPTED;
  if (resume && replay.midiPending) {
    if (event.kind != DS_TOUCH_MIDI_NOTE || !mode->engine) action = DS_TIMELINE_DISPATCH_ERROR;
    else action = dsTouchReplayFlushMidi(replay, *mode->engine);
  }
  else if (resume && replay.shufflePending) {
    DsEngine* engine = mode->engine;
    DsEngineEventAdapter* adapter = engine && engine->generator ? engine->generator->adapter : NULL;
    if (!adapter || adapter != replay.shuffleAdapter || adapter->engine != engine || !dsTouchReplaySimplePending(*adapter, replay.shuffleTarget) || !adapter->standaloneLease ||
        adapter->triggerPending || adapter->randomPending || adapter->midiActionPending ||
        adapter->parameter.task.status == DS_PARAM_EVENT_RUNNING ||
        engine->randomOwner != adapter || !mode->directGeneratorPending || mode->directGeneratorQueued ||
        mode->directGeneratorTarget != replay.shuffleTarget || !dsTouchReplaySimpleTarget(replay.shuffleTarget))
      action = DS_TIMELINE_DISPATCH_ERROR;
    else {
      byte target = mode->directGeneratorTarget;
      DsEventOperationProgress progress = dsEngineEventPoll(adapter, *engine);
      if (mode->engine != engine || !engine->generator || engine->generator->adapter != adapter ||
          !replay.shufflePending || replay.shuffleAdapter != adapter || replay.shuffleTarget != target ||
          !mode->directGeneratorPending || mode->directGeneratorQueued ||
          mode->directGeneratorTarget != target) action = DS_TIMELINE_DISPATCH_ERROR;
      else if (progress == DS_EVENT_OP_PENDING) {
        action = dsTouchReplaySimplePending(*adapter, target) && adapter->standaloneLease && engine->randomOwner == adapter ?
          DS_TIMELINE_PENDING : DS_TIMELINE_DISPATCH_ERROR;
      }
      else if (adapter->shufflePending || (adapter->generator && adapter->generator->pending) || adapter->standaloneLease || engine->randomOwner)
        action = DS_TIMELINE_DISPATCH_ERROR;
      else {
        replay.shufflePending = false;
        replay.shuffleAdapter = NULL; replay.shuffleTarget = 0;
        mode->directGeneratorPending = false;
        mode->rotationFeedback = progress == DS_EVENT_OP_DONE ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
        dsSurfaceDirty = true;
      }
    }
  }
  else if (resume) action = startPending ? (start->resetStage ? dsSurfaceOrderedResumeReset(*start, timestamp, true) :
    dsSurfaceOrderedResumePause(*start, timestamp, true)) : dsSurfaceOrderedPauseService(replay.pause, true);
  else {
    if (dsSurfacePauseContext || dsSurfaceResumeContext) {
      replay.servicing = false; replay.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
    }
    if (event.kind == DS_TOUCH_STOP) {
      DsTouchCapture* capture = (DsTouchCapture*)replay.capture;
      if (!capture || capture->replay != &replay || !queue->stopPending) {
        replay.servicing = false; replay.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
      }
      boolean waitingStart = start && !start->completed && start->source && start->source->scheduled;
      if (waitingStart && (dsSurfacePlayback == DS_SURFACE_START_REQUESTED ||
                           dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED)) {
        if (start->dispatched || start->stopPending || start->resetStage || !dsQuarterResumeCancel(*start->source)) {
          replay.servicing = false; replay.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
        }
        start->completed = true; start->stopRequested = false; mode->surfaceStartFromPause = false;
        dsSurfaceBeginStop(*mode);
      }
      else if (dsSurfacePlayback == DS_SURFACE_PLAYING || dsSurfacePlayback == DS_SURFACE_PAUSED ||
          dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED ||
          (dsSurfacePlayback == DS_SURFACE_STOPPED && dsSurfaceStoppedOutputsPending(*mode))) dsSurfaceBeginStop(*mode);
      else if (dsSurfacePlayback != DS_SURFACE_STOPPING && dsSurfacePlayback != DS_SURFACE_STOPPED) {
        replay.servicing = false; replay.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
      }
    } else if (event.kind == DS_TOUCH_MIDI_NOTE) {
      if (!mode->engine || mode->engine->midiPendingCount) action = DS_TIMELINE_DISPATCH_ERROR;
      else if (!Device.serialMode && !userFirmwareActive && !controlModeActive &&
               dsSurfacePlayback != DS_SURFACE_FAULT && dsSurfacePlayback != DS_SURFACE_STOPPING) {
        if (!dsEngineMidiInput(*mode->engine, event.x, event.millis) || mode->engine->midiPendingCount > 1)
          action = DS_TIMELINE_DISPATCH_ERROR;
        else if (mode->engine->midiPendingCount) {
          replay.midiPending = true; replay.midiPendingHead = mode->engine->midiPendingHead;
          action = dsTouchReplayFlushMidi(replay, *mode->engine);
        }
      }
    } else {
    if (event.row == 1 && event.column >= 17 && event.column <= 25 && event.kind != DS_TOUCH_UP)
      replay.stripPositions[event.column - 17] = event.x;
    dsSurfacePauseContext = &replay.pause;
    dsSurfaceResumeContext = start;
    dsSurfaceResumeOutcome = DS_TIMELINE_ACCEPTED;
    boolean wasDirectPending = mode->directGeneratorPending;
    if (event.kind == DS_TOUCH_DOWN) dsSurfaceDownSnapshot(event);
    else if (event.kind == DS_TOUCH_MOVE) dsSurfaceMoveSnapshot(event);
    else dsSurfaceReleaseSnapshot(event, replay.stripPositions);
    dsSurfacePauseContext = NULL;
    dsSurfaceResumeContext = NULL;
    if (event.row == 1 && event.column >= 17 && event.column <= 25 && event.kind == DS_TOUCH_UP)
      replay.stripPositions[event.column - 17] = 0;
    if (replay.pause.active) action = replay.pause.pending ? DS_TIMELINE_PENDING : DS_TIMELINE_DISPATCH_ERROR;
    else if (!wasDirectPending && mode->directGeneratorPending && !mode->directGeneratorQueued &&
             dsTouchReplaySimpleTarget(mode->directGeneratorTarget)) {
      DsEngine* engine = mode->engine;
      DsEngineEventAdapter* adapter = engine && engine->generator ? engine->generator->adapter : NULL;
      if (!adapter || adapter->engine != engine || engine->randomOwner != adapter ||
          !dsTouchReplaySimplePending(*adapter, mode->directGeneratorTarget) || !adapter->standaloneLease) action = DS_TIMELINE_DISPATCH_ERROR;
      else {
        replay.shuffleAdapter = adapter;
        replay.shuffleTarget = mode->directGeneratorTarget;
        replay.shufflePending = true;
        action = DS_TIMELINE_PENDING;
      }
    }
    else action = dsSurfaceResumeOutcome;
    dsSurfaceResumeOutcome = DS_TIMELINE_ACCEPTED;
    }
  }
  boolean intact = replay.active && replay.servicing && !replay.fault && replay.mode == mode &&
    replay.queue == queue && replay.start == start && (!start || start->dependent == &replay) &&
    replay.source == expectedSource;
  replay.servicing = false;
  DsTouchEvent after = {}; uint64_t afterToken = 0;
  if (!intact || !dsSurfaceActive() || dsSurfaceMode != mode ||
      !dsTouchQueuePeek(*queue, after, afterToken) || afterToken != token ||
      after.micros != event.micros || after.millis != event.millis || after.x != event.x ||
      after.column != event.column || after.row != event.row || after.kind != event.kind) {
    replay.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
  }
  if (action == DS_TIMELINE_DISPATCH_ERROR) { replay.fault = true; return action; }
  if (normalPause && action == DS_TIMELINE_ACCEPTED && dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED)
    start->restartAsStart = false;
  return action;
}

// Keep free-running modulation at the same ordered time as the next action.
// Call only after the caller has fenced every producer through timestamp.
static boolean dsSurfaceOrderedAdvanceLfos(DsMode& mode, uint32_t timestamp) {
  if (!mode.engine) return false;
  for (byte i = 0; i < 4; ++i)
    if (!mode.engine->lfos[i].syncDivision && !dsLfoAdvance(mode.engine->lfos[i], timestamp)) return false;
  return true;
}

static boolean dsSurfaceOrderedSameEventOps(const DsEventAsyncOps& a, const DsEventAsyncOps& b) {
  return a.context == b.context && a.read == b.read && a.draw == b.draw && a.begin == b.begin &&
    a.poll == b.poll && a.cancel == b.cancel && a.lease == b.lease;
}

boolean dsSurfaceOrderedPulseAdapterConnected(const DsMode& mode, DsEngineEventAdapter& adapter) {
  if (!mode.engine || !mode.asyncEngine || mode.engine->asyncEngine != mode.asyncEngine ||
      mode.asyncEngine->engine != mode.engine || adapter.engine != mode.engine) return false;
  DsEventAsyncOps direct = dsEngineEventOperations(adapter);
  if (dsSurfaceOrderedSameEventOps(mode.asyncEngine->eventOps, direct)) return true;
  if (!mode.mappedPhase || !dsSurfaceOrderedSameEventOps(mode.mappedPhase->delegate, direct)) return false;
  DsEventAsyncOps mapped = dsMappedEventPhaseOperations(*mode.mappedPhase);
  return dsSurfaceOrderedSameEventOps(mode.asyncEngine->eventOps, mapped);
}

DsTimelineDispatch dsSurfaceOrderedCompositionAction(void* context, byte source, uint32_t timestamp,
    uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsSurfaceOrderedComposition& action = *(DsSurfaceOrderedComposition*)context;
  if (!action.mode || !action.runtime || !action.touch || !action.start || !dsSurfaceActive() ||
      dsSurfaceMode != action.mode || !action.mode->engine || !action.mode->asyncEngine ||
      action.mode->engine->asyncEngine != action.mode->asyncEngine || !action.runtime->active ||
      action.runtime->runtime != &action.mode->asyncEngine->runtime || !action.runtime->clock ||
      !action.touch->active || action.touch->fault || action.touch->mode != action.mode ||
      action.touch->start != action.start || action.start->dependent != action.touch ||
      !dsSurfaceOrderedResumeValid(*action.start) || action.start->mode != action.mode ||
      action.runtime->clock != action.start->source->beat->clock ||
      action.runtime->source == action.touch->source || action.runtime->source == action.start->sourceIndex ||
      action.touch->source == action.start->sourceIndex ||
      (source != action.runtime->source && source != action.touch->source && source != action.start->sourceIndex &&
       (!action.deadline || source != action.deadline->source) &&
       (!action.pulse || source != action.pulse->source))) return DS_TIMELINE_DISPATCH_ERROR;
  DsAsyncEngine& async = *action.mode->asyncEngine;
  if (action.pulse) {
    if ((action.deadline && action.deadline->source == action.pulse->source) || !action.pulseAdapter || !dsSurfaceOrderedPulseAdapterConnected(*action.mode, *action.pulseAdapter) ||
        action.pulseAdapter->pulseSource != action.pulse || !action.pulse->active || action.pulse->fault ||
        !action.mode->engine->virtualCv || !dsVirtualPulseBoundTo(*action.pulse, *action.mode->engine->virtualCv) ||
        action.pulse->source == action.runtime->source ||
        action.pulse->source == action.touch->source || action.pulse->source == action.start->sourceIndex)
      return DS_TIMELINE_DISPATCH_ERROR;
  } else if (action.pulseAdapter) return DS_TIMELINE_DISPATCH_ERROR;
  if (action.deadline) {
    if (!action.deadline->active || action.deadline->fault || !async.virtualClock ||
        async.virtualClock->deadline != action.deadline || async.runtime.timelineDependent != async.virtualClock ||
        action.deadline->source == action.runtime->source || action.deadline->source == action.touch->source ||
        action.deadline->source == action.start->sourceIndex) return DS_TIMELINE_DISPATCH_ERROR;
  }
  else if (async.virtualClock || async.runtime.timelineDependent) return DS_TIMELINE_DISPATCH_ERROR;
  action.mode->engine->serviceMicros = timestamp;
  if (!dsSurfaceOrderedAdvanceLfos(*action.mode, timestamp)) return DS_TIMELINE_DISPATCH_ERROR;
  if (source == action.runtime->source)
    return dsTimelineRuntimePulse(action.runtime, source, timestamp, token, resume);
  if (source == action.touch->source)
    return dsTouchReplayDispatch(action.touch, source, timestamp, token, resume);
  if (action.deadline && source == action.deadline->source)
    return dsVirtualDeadlineDispatch(action.deadline, source, timestamp, token, resume);
  if (action.pulse && source == action.pulse->source)
    return dsVirtualPulseDispatch(action.pulse, source, timestamp, token, resume);
  return dsSurfaceOrderedResumeDispatch(action.start, source, timestamp, token, resume);
}
