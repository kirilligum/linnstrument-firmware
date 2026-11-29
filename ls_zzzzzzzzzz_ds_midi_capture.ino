/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// This capture is opt-in and currently has no panel or product binding.
// The mode owner supplies a transport callback and retains the mode object.
boolean dsModeBeginMidiInputCapture(DsMode& mode, uint32_t now,
                                    DsMidiTransportCommandCallback command, void* context) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.asyncEngine->runtime.runtime != &mode.engine->runtime || !mode.engine->runtime.asyncOwned ||
      !mode.asyncEngine->runtime.callback || !mode.asyncEngine->runtime.cancel || mode.asyncEngine->runtime.cancelled ||
      mode.asyncEngine->runtime.continuation.servicing || mode.midiInputDriver.servicing ||
      !command || mode.midiInputSelected || mode.midiTimelineServicing || mode.directGeneratorPending || mode.midiStopPending ||
      mode.midiTransportActive || mode.midiResumePending ||
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE ||
      mode.midiInputQueue.active || mode.midiInputQueue.servicing || mode.asyncEngine->runtime.midiClock ||
      mode.asyncEngine->runtime.midiSyncLost || mode.asyncEngine->runtime.midiRestartRequired ||
      dsSurfaceRuntimeBusy() || dsSurfacePlayback != DS_SURFACE_STOPPED ||
      Device.serialMode || userFirmwareActive || controlModeActive || !dsMidiDinOutputDrained() ||
      midiClockStatus != midiClockOff || !dsSongStateQuiescent(*mode.engine, false, true)) return false;
  if (!dsMidiClockInputStart(mode.midiInputClock, now, 32)) return false;
  dsMidiClockInputStop(mode.midiInputClock);
  if (!dsMidiTransportDriverInit(mode.midiInputDriver, mode.midiInputClock, 32, command, context)) return false;
  dsMidiTransportQueueInit(mode.midiInputQueue);
  receivedSongPositionPointer = false;
  mode.midiInputSelected = true;
  return true;
}

boolean dsModeEndMidiInputCapture(DsMode& mode) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.midiInputSelected || !mode.engine || !mode.asyncEngine ||
      mode.asyncEngine->engine != mode.engine || mode.asyncEngine->runtime.runtime != &mode.engine->runtime ||
      !mode.engine->runtime.asyncOwned || mode.asyncEngine->runtime.continuation.servicing ||
      Device.serialMode || userFirmwareActive || controlModeActive ||
      dsSurfaceRuntimeBusy() || dsSurfacePlayback != DS_SURFACE_STOPPED || mode.midiTimelineServicing || mode.midiInputQueue.servicing ||
      mode.directGeneratorPending || mode.midiStopPending || mode.midiTransportActive || mode.midiResumePending ||
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE ||
      mode.midiInputQueue.fault || !mode.midiInputQueue.active || mode.midiInputQueue.count ||
      mode.midiInputDriver.clock != &mode.midiInputClock || mode.midiInputDriver.servicing ||
      mode.midiInputDriver.running || mode.midiInputDriver.failed || mode.asyncEngine->runtime.midiClock ||
      mode.asyncEngine->runtime.midiSyncLost || mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_STOPPED ||
      !dsMidiDinOutputDrained() || !dsSongStateQuiescent(*mode.engine, false, true)) return false;
  mode.midiInputSelected = false;
  mode.midiInputQueue.active = false;
  mode.asyncEngine->runtime.midiRestartRequired = false;
  return true;
}

// Explicit recovery after the owner has resolved and cleared sync loss.
// No other queue consumer or outstanding queue token may exist here.
boolean dsModeRecoverMidiInputCapture(DsMode& mode, boolean discardQueuedEvents) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE || !mode.midiInputSelected ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.asyncEngine->runtime.runtime != &mode.engine->runtime || dsSurfaceRuntimeBusy() ||
      Device.serialMode || userFirmwareActive || controlModeActive || dsSurfacePlayback != DS_SURFACE_STOPPED ||
      mode.directGeneratorPending || mode.midiStopPending || mode.midiTransportActive || mode.midiResumePending ||
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE ||
      mode.midiTimelineServicing || mode.midiInputQueue.servicing || !mode.midiInputQueue.active ||
      mode.midiInputQueue.fault || mode.midiInputQueue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      mode.midiInputQueue.count > DS_MIDI_INPUT_QUEUE_CAPACITY || (mode.midiInputQueue.count && !discardQueuedEvents) ||
      mode.midiInputDriver.clock != &mode.midiInputClock || !mode.midiInputDriver.command ||
      mode.midiInputDriver.maxBacklog < 2 || mode.midiInputDriver.servicing || mode.midiInputDriver.failed || !mode.midiInputDriver.running ||
      mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_LOST || mode.asyncEngine->runtime.midiClock ||
      mode.midiInputClock.pending || mode.midiInputClock.halfPending || !mode.engine->runtime.asyncOwned ||
      !mode.asyncEngine->runtime.callback || !mode.asyncEngine->runtime.cancel || mode.asyncEngine->runtime.cancelled ||
      mode.asyncEngine->runtime.continuation.servicing || mode.asyncEngine->runtime.midiSyncLost ||
      !mode.asyncEngine->runtime.midiRestartRequired || !dsMidiDinOutputDrained() ||
      !dsSongStateQuiescent(*mode.engine, false, true)) return false;
  dsMidiClockInputStop(mode.midiInputClock);
  mode.midiInputDriver.running = false;
  dsMidiTransportQueueInit(mode.midiInputQueue);
  return true;
}

boolean dsModeAttachMidiInputClock(DsMode& mode) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE || !mode.midiInputSelected ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.asyncEngine->runtime.runtime != &mode.engine->runtime || dsSurfaceRuntimeBusy() ||
      Device.serialMode || userFirmwareActive || controlModeActive || dsSurfacePlayback != DS_SURFACE_STOPPED ||
      mode.midiTimelineServicing || mode.midiInputQueue.servicing || !mode.midiInputQueue.active || mode.midiInputQueue.fault ||
      mode.midiInputQueue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY || mode.midiInputQueue.count > DS_MIDI_INPUT_QUEUE_CAPACITY ||
      mode.midiInputDriver.clock != &mode.midiInputClock || mode.midiInputDriver.servicing || mode.midiInputDriver.failed ||
      !mode.midiInputDriver.command || mode.midiInputDriver.maxBacklog < 2 || !mode.midiInputDriver.running ||
      mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_RUNNING || mode.directGeneratorPending ||
      mode.midiStopPending || mode.midiTransportActive || mode.midiResumePending ||
      mode.asyncEngine->midiTransportPending != DS_MIDI_TRANSPORT_NONE || !dsMidiDinOutputDrained() ||
      !dsSongStateQuiescent(*mode.engine, false, true)) return false;
  uint32_t start = mode.midiInputClock.lastMicros;
  if ((uint32_t)(start - mode.engine->serviceMicros) > 0x7fffffffu) return false;
  for (byte i = 0; i < 4; ++i)
    if (!mode.engine->lfos[i].syncDivision && (uint32_t)(start - mode.engine->lfos[i].lastMicros) > 0x7fffffffu)
      return false;
  if (!dsAsyncEngineAttachMidiClock(*mode.asyncEngine, mode.midiInputClock)) return false;
  mode.asyncEngine->runtime.midiRestartRequired = false;
  dsSurfaceDirty = true;
  return true;
}

boolean dsSurfaceMidiInputSelected() {
  return dsSurfaceActive() && dsSurfaceMode->midiInputSelected;
}

static void dsModeMidiInputFault(DsMode& mode) {
  mode.engine->transportSeeking = false;
  if (mode.chordEditor) mode.chordEditor->auditionPending = false;
  mode.midiInputQueue.count = 0;
  mode.midiInputQueue.active = false;
  mode.midiInputQueue.fault = true;
  mode.midiInputDriver.failed = true;
  mode.midiInputClock.pending = 0;
  mode.midiInputClock.halfPending = false;
  if (mode.midiInputClock.status == DS_MIDI_CLOCK_INPUT_RUNNING)
    mode.midiInputClock.status = DS_MIDI_CLOCK_INPUT_FAULT;
  if (!mode.engine->runtime.fault) {
    if (mode.asyncEngine) dsAsyncRuntimeAbort(mode.asyncEngine->runtime);
    else { mode.engine->runtime.fault = true; dsRuntimeBeginPanic(mode.engine->runtime); }
  }
  if (mode.engine->virtualNotes && !mode.engine->virtualNotes->panic) dsMidiBeginPanic(*mode.engine->virtualNotes);
  dsSurfacePlayback = DS_SURFACE_FAULT;
  dsSurfaceDirty = true;
}

DsAsyncMidiClockResult dsModeResolveMidiInputLoss(DsMode& mode, uint32_t now) {
  if (!dsSurfaceMidiInputSelected() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.asyncEngine->runtime.runtime != &mode.engine->runtime || dsSurfaceRuntimeBusy() ||
      dsSurfacePlayback == DS_SURFACE_FAULT || mode.midiTimelineServicing || mode.midiInputQueue.servicing ||
      !mode.midiInputQueue.active || mode.midiInputQueue.fault || mode.midiInputDriver.servicing ||
      mode.midiInputDriver.failed || !mode.midiInputDriver.running ||
      mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.servicing ||
      mode.asyncEngine->runtime.midiClock != &mode.midiInputClock ||
      mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_LOST) return DS_ASYNC_MIDI_CLOCK_INVALID;
  DsAsyncMidiClockResult result = dsAsyncEngineResolveMidiClockLoss(*mode.asyncEngine, now);
  if (result == DS_ASYNC_MIDI_CLOCK_LOST) {
    mode.asyncEngine->runtime.midiRestartRequired = true;
    if (mode.chordEditor) mode.chordEditor->auditionPending = false;
    mode.engine->transportPauseRequested = false;
    mode.engine->transportPaused = false;
    mode.surfaceStartFromPause = false;
    mode.transportStartAfterReset = false;
    mode.midiResumePending = false;
    if (mode.midiTransportActive) mode.midiStopPending = true;
    dsSurfacePlayback = DS_SURFACE_STOPPED;
    dsSurfaceDirty = true;
  }
  else if (result == DS_ASYNC_MIDI_CLOCK_ERROR) dsModeMidiInputFault(mode);
  return result;
}

static DsMidiTransportDispatch dsModeMidiInputDispatch(void* context, const DsMidiTransportEvent& event) {
  DsMode& mode = *(DsMode*)context;
  // Already accepted pulses belong before a subsequent transport command.
  // The owner must advance the engine before retrying that command.
  if (event.kind != DS_MIDI_INPUT_CLOCK && mode.midiInputClock.pending) return DS_MIDI_TRANSPORT_BUSY;
  if (event.kind != DS_MIDI_INPUT_CLOCK && mode.asyncEngine->runtime.continuation.active)
    return DS_MIDI_TRANSPORT_BUSY;
  // Start initializes the source after the command callback. Do not accept an
  // edge until the owner has attached that source to the engine. A new Start
  // or Continue must also wait for any previous attachment to be detached.
  if (event.kind == DS_MIDI_INPUT_CLOCK && mode.midiInputDriver.running &&
      mode.asyncEngine->runtime.midiClock != &mode.midiInputClock) return DS_MIDI_TRANSPORT_BUSY;
  if ((event.kind == DS_MIDI_INPUT_START || event.kind == DS_MIDI_INPUT_CONTINUE) &&
      mode.asyncEngine->runtime.midiClock) return DS_MIDI_TRANSPORT_BUSY;
  return dsMidiTransportDriverDispatch(&mode.midiInputDriver, event);
}

// The owner must consume pending pulses and order midpoint interpolation against
// queued event timestamps before using this service to drive a running engine.
DsMidiTransportService dsModeServiceMidiInputCapture(DsMode& mode, byte budget) {
  if (!dsSurfaceMidiInputSelected() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE ||
      Device.serialMode || userFirmwareActive || controlModeActive || dsSurfaceRuntimeBusy() ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.midiTimelineServicing ||
      mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.servicing ||
      mode.midiInputDriver.clock != &mode.midiInputClock || mode.midiInputDriver.failed ||
      !budget || budget > DS_MIDI_INPUT_QUEUE_CAPACITY || mode.midiInputQueue.servicing ||
      !mode.midiInputQueue.active || mode.midiInputQueue.fault) return DS_MIDI_TRANSPORT_INVALID;
  DsMidiTransportService result = dsMidiTransportQueueService(mode.midiInputQueue, budget,
    dsModeMidiInputDispatch, &mode);
  if (result == DS_MIDI_TRANSPORT_FAULT) dsModeMidiInputFault(mode);
  return result;
}

// This isolated coordinator does not perform transport commands, attach or
// detach the source, or resolve sync loss. The owner performs those steps and
// initializes previous to the source's start timestamp after each attachment.
static DsModeMidiTimelineResult dsModeMidiTimelineStep(DsMode& mode, uint32_t now,
                                                       uint32_t& previous, byte stageBudget) {
  DsAsyncRuntime& runtime = mode.asyncEngine->runtime;
  boolean detachedEvent = false;
  uint32_t detachedTimestamp = previous;
  if (runtime.midiClock) {
    if (runtime.midiClock != &mode.midiInputClock) return DS_MODE_MIDI_TIMELINE_INVALID;
    if (mode.midiInputClock.status == DS_MIDI_CLOCK_INPUT_STOPPED) return DS_MODE_MIDI_TIMELINE_WAIT;
    if (mode.midiInputClock.status == DS_MIDI_CLOCK_INPUT_LOST) return DS_MODE_MIDI_TIMELINE_LOST;
    if (mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_RUNNING) {
      dsModeMidiInputFault(mode);
      return DS_MODE_MIDI_TIMELINE_FAULT;
    }
    uint32_t horizon;
    boolean futureEvent = false;
    if (!dsMidiTransportServiceHorizon(mode.midiInputQueue, previous, now, horizon)) {
      // A producer can enqueue after the caller sampled now. Leave that event
      // queued while servicing up to now; fault on stale or ambiguous time.
      uint32_t elapsed = now - previous;
      if (elapsed <= 0x7fffffffu && mode.midiInputQueue.count &&
          mode.midiInputQueue.count <= DS_MIDI_INPUT_QUEUE_CAPACITY &&
          mode.midiInputQueue.head < DS_MIDI_INPUT_QUEUE_CAPACITY) {
        uint32_t next = mode.midiInputQueue.events[mode.midiInputQueue.head].timestamp - previous;
        if (next > elapsed && next <= 0x7fffffffu) { horizon = now; futureEvent = true; }
      }
      if (!futureEvent) {
        dsModeMidiInputFault(mode);
        return DS_MODE_MIDI_TIMELINE_FAULT;
      }
    }
    DsAsyncMidiClockResult result = dsAsyncEngineServiceMidiClock(*mode.asyncEngine, horizon, 1, stageBudget);
    if (mode.midiInputQueue.fault || mode.engine->runtime.fault || result == DS_ASYNC_MIDI_CLOCK_ERROR) {
      dsModeMidiInputFault(mode);
      return DS_MODE_MIDI_TIMELINE_FAULT;
    }
    if (result == DS_ASYNC_MIDI_CLOCK_LOST) return DS_MODE_MIDI_TIMELINE_LOST;
    if (result != DS_ASYNC_MIDI_CLOCK_READY) return DS_MODE_MIDI_TIMELINE_INVALID;
    previous = horizon;
    if (futureEvent || runtime.continuation.active || mode.midiInputClock.pending) return DS_MODE_MIDI_TIMELINE_WAIT;
  }
  else if (mode.midiInputDriver.running) return DS_MODE_MIDI_TIMELINE_WAIT;
  if (mode.midiInputQueue.count) {
    // A callback may append after the horizon was calculated. Recheck the
    // head before dispatch, whether the source is attached or stopped.
    uint32_t elapsed = now - previous;
    if (elapsed > 0x7fffffffu || mode.midiInputQueue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
        mode.midiInputQueue.count > DS_MIDI_INPUT_QUEUE_CAPACITY) {
      dsModeMidiInputFault(mode);
      return DS_MODE_MIDI_TIMELINE_FAULT;
    }
    uint32_t next = mode.midiInputQueue.events[mode.midiInputQueue.head].timestamp - previous;
    if (next > 0x7fffffffu) {
      dsModeMidiInputFault(mode);
      return DS_MODE_MIDI_TIMELINE_FAULT;
    }
    if (next > elapsed) return DS_MODE_MIDI_TIMELINE_WAIT;
    detachedEvent = !runtime.midiClock;
    detachedTimestamp = mode.midiInputQueue.events[mode.midiInputQueue.head].timestamp;
  }
  DsMidiTransportService result = dsMidiTransportQueueService(mode.midiInputQueue, 1, dsModeMidiInputDispatch, &mode);
  if (result == DS_MIDI_TRANSPORT_FAULT) {
    dsModeMidiInputFault(mode);
    return DS_MODE_MIDI_TIMELINE_FAULT;
  }
  if (result == DS_MIDI_TRANSPORT_WAIT) return DS_MODE_MIDI_TIMELINE_WAIT;
  if (result == DS_MIDI_TRANSPORT_READY && detachedEvent) previous = detachedTimestamp;
  return result == DS_MIDI_TRANSPORT_READY ? DS_MODE_MIDI_TIMELINE_READY : DS_MODE_MIDI_TIMELINE_INVALID;
}

DsModeMidiTimelineResult dsModeServiceMidiInputTimeline(DsMode& mode, uint32_t now,
                                                        uint32_t& previous, byte stageBudget) {
  if (!dsSurfaceMidiInputSelected() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE ||
      Device.serialMode || userFirmwareActive || controlModeActive || dsSurfaceRuntimeBusy() ||
      !mode.engine || !mode.asyncEngine || mode.asyncEngine->engine != mode.engine ||
      mode.asyncEngine->runtime.runtime != &mode.engine->runtime || mode.midiTimelineServicing ||
      mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.servicing ||
      !mode.midiInputQueue.active || mode.midiInputQueue.fault || mode.midiInputQueue.servicing ||
      mode.midiInputDriver.failed || mode.midiInputDriver.clock != &mode.midiInputClock || !stageBudget ||
      dsStoreOverlaps(&mode, sizeof(mode), &previous, sizeof(previous)) ||
      dsStoreOverlaps(mode.engine, sizeof(*mode.engine), &previous, sizeof(previous)) ||
      dsStoreOverlaps(mode.asyncEngine, sizeof(*mode.asyncEngine), &previous, sizeof(previous)))
    return DS_MODE_MIDI_TIMELINE_INVALID;
  mode.midiTimelineServicing = true;
  DsModeMidiTimelineResult result = dsModeMidiTimelineStep(mode, now, previous, stageBudget);
  mode.midiTimelineServicing = false;
  return result;
}

// After recovery, discard free-running edges until a restart is queued. Once
// queued, preserve following edges even if the owner has not dispatched it.
static boolean dsMidiInputRestartQueued(const DsMidiTransportQueue& queue) {
  if (queue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY || queue.count > DS_MIDI_INPUT_QUEUE_CAPACITY) return false;
  boolean restart = false;
  for (byte i = 0; i < queue.count; ++i) {
    byte kind = queue.events[(queue.head + i) % DS_MIDI_INPUT_QUEUE_CAPACITY].kind;
    if (kind == DS_MIDI_INPUT_START || kind == DS_MIDI_INPUT_CONTINUE) restart = true;
    else if (kind == DS_MIDI_INPUT_STOP) restart = false;
  }
  return restart;
}

boolean dsSurfaceCaptureMidiTransport(byte kind, uint16_t data, uint32_t now) {
  if (!dsSurfaceMidiInputSelected()) return false;
  DsMode& mode = *dsSurfaceMode;
  if (mode.panel->songExit || dsStockFileSongLocked(mode)) return true;
  if (kind == DS_MIDI_INPUT_NOTE && (mode.engine->transportSeeking || dsSurfacePlayback == DS_SURFACE_FAULT ||
      dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED || dsSurfacePlayback == DS_SURFACE_STOPPING)) return true;
  if (mode.midiInputQueue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      mode.midiInputQueue.count > DS_MIDI_INPUT_QUEUE_CAPACITY) {
    dsModeMidiInputFault(mode);
    return true;
  }
  if (mode.stockRecords && kind == DS_MIDI_INPUT_CLOCK &&
      mode.midiInputClock.status != DS_MIDI_CLOCK_INPUT_RUNNING &&
      !dsMidiInputRestartQueued(mode.midiInputQueue)) return true;
  // A recovered clock can keep transmitting while the owner lets notes age
  // and waits for an explicit restart. These edges must not fill the queue or
  // resume transport on their own.
  if (!Device.serialMode && !userFirmwareActive && !controlModeActive && kind == DS_MIDI_INPUT_CLOCK &&
      ((mode.midiInputClock.status == DS_MIDI_CLOCK_INPUT_LOST && mode.midiInputDriver.running) ||
       (mode.asyncEngine && mode.asyncEngine->runtime.midiRestartRequired && !mode.midiInputDriver.running &&
        !dsMidiInputRestartQueued(mode.midiInputQueue))) &&
      mode.midiInputQueue.active && !mode.midiInputQueue.fault && !mode.engine->runtime.fault) return true;
  if (!Device.serialMode && !userFirmwareActive && !controlModeActive &&
      dsMidiTransportQueuePush(mode.midiInputQueue, kind, data, now)) return true;
  dsModeMidiInputFault(mode);
  return true;
}
