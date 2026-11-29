/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

boolean dsAsyncRuntimeInit(DsAsyncRuntime& task, DsRuntime& runtime,
                           DsLatticeAsyncCallback callback, void (*cancel)(void*), void* context) {
  if (!callback || !cancel || runtime.asyncOwned || runtime.lattice.pulsing || runtime.fault) return false;
  task.runtime = &runtime;
  task.callback = callback;
  task.cancel = cancel;
  task.context = context;
  task.midiClock = NULL;
  task.noteBridge = NULL;
  task.servicing = false;
  task.cancelled = false;
  task.midiSyncLost = false;
  task.midiRestartRequired = false;
  task.timelineOwned = false;
  task.timelineClock = NULL;
  task.timelineDependent = NULL;
  dsLatticeContinuationInit(task.continuation);
  runtime.asyncOwned = true;
  return true;
}

boolean dsAsyncRuntimeRelease(DsAsyncRuntime& task) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || task.midiClock || task.noteBridge || task.servicing || task.continuation.active || task.runtime->lattice.enabled ||
      task.runtime->notes.activeCount) return false;
  task.runtime->asyncOwned = false;
  task.runtime = NULL;
  return true;
}

boolean dsAsyncNoteBridgeAttach(DsAsyncRuntime& task, DsAsyncNoteBridge& bridge,
                                boolean (*begin)(void*), DsLatticeAsyncResult (*service)(void*),
                                DsLatticeAsyncResult (*pump)(void*), boolean (*quiescent)(void*),
                                boolean (*abort)(void*), void* context) {
  if (!task.runtime || task.noteBridge || task.servicing || task.continuation.active || task.runtime->lattice.pulsing ||
      task.runtime->fault || task.runtime->notes.activeCount || task.runtime->notes.panic || bridge.owner ||
      !begin || !service || !pump || !quiescent || !abort || !context || bridge.servicing ||
      dsStoreOverlaps(&bridge, sizeof(bridge), &task, sizeof(task)) ||
      dsStoreOverlaps(&bridge, sizeof(bridge), task.runtime, sizeof(*task.runtime))) return false;
  DsRuntime* runtime = task.runtime;
  bridge.servicing = true;
  boolean quiet = quiescent(context);
  bridge.servicing = false;
  if (!quiet || task.runtime != runtime || task.noteBridge || task.servicing || task.continuation.active ||
      runtime->lattice.pulsing || runtime->fault || runtime->notes.activeCount || runtime->notes.panic || bridge.owner) return false;
  bridge.owner = &task; bridge.context = context; bridge.begin = begin; bridge.service = service;
  bridge.pump = pump; bridge.quiescent = quiescent; bridge.abort = abort;
  bridge.stageActive = bridge.downstreamStarted = bridge.servicing = bridge.abortPending = bridge.abortStarted = bridge.abortComplete = false;
  task.noteBridge = &bridge;
  return true;
}
static boolean dsAsyncNoteBridgePinned(const DsAsyncNoteBridge& bridge, const DsAsyncNoteBridge& pin,
                                          const DsRuntime* runtime);
boolean dsAsyncNoteBridgeDetach(DsAsyncNoteBridge& bridge) {
  DsAsyncRuntime* task = bridge.owner;
  if (!task || task->noteBridge != &bridge || bridge.stageActive || bridge.servicing || bridge.abortPending || task->servicing ||
      task->continuation.active || !task->runtime || task->runtime->notes.activeCount || task->runtime->notes.panic ||
      !bridge.quiescent) return false;
  void* context = bridge.context;
  boolean (*quiescent)(void*) = bridge.quiescent;
  DsRuntime* runtime = task->runtime;
  bridge.servicing = true;
  DsAsyncNoteBridge pin = bridge;
  boolean quiet = quiescent(context);
  boolean pinned = dsAsyncNoteBridgePinned(bridge, pin, runtime);
  bridge.servicing = false;
  if (!pinned || !quiet || task->noteBridge != &bridge || bridge.owner != task || bridge.context != context ||
      bridge.quiescent != quiescent || task->runtime != runtime || task->servicing || task->continuation.active ||
      runtime->notes.activeCount || runtime->notes.panic || bridge.stageActive) return false;
  task->noteBridge = NULL; bridge.owner = NULL; return true;
}
static boolean dsAsyncNoteBridgePinned(const DsAsyncNoteBridge& bridge, const DsAsyncNoteBridge& pin,
                                          const DsRuntime* runtime) {
  return pin.owner && bridge.owner == pin.owner && pin.owner->noteBridge == &bridge && pin.owner->runtime == runtime &&
    bridge.context == pin.context && bridge.begin == pin.begin && bridge.service == pin.service &&
    bridge.pump == pin.pump && bridge.quiescent == pin.quiescent && bridge.abort == pin.abort &&
    bridge.stageActive == pin.stageActive && bridge.downstreamStarted == pin.downstreamStarted &&
    bridge.servicing == pin.servicing && bridge.abortPending == pin.abortPending && bridge.abortStarted == pin.abortStarted &&
    bridge.abortComplete == pin.abortComplete;
}
DsLatticeAsyncResult dsAsyncNoteBridgePump(DsAsyncRuntime& task) {
  DsAsyncNoteBridge* bridge = task.noteBridge;
  if (!bridge) return DS_LATTICE_ASYNC_READY;
  if (bridge->owner != &task || !bridge->pump || bridge->servicing) return DS_LATTICE_ASYNC_ERROR;
  if (bridge->stageActive) return DS_LATTICE_ASYNC_READY;
  void* context = bridge->context;
  DsLatticeAsyncResult (*pump)(void*) = bridge->pump;
  bridge->servicing = true;
  DsRuntime* runtime = task.runtime;
  DsAsyncNoteBridge pin = *bridge;
  DsLatticeAsyncResult result = pump(context);
  if (!dsAsyncNoteBridgePinned(*bridge, pin, runtime)) result = DS_LATTICE_ASYNC_ERROR;
  bridge->servicing = false;
  return result;
}
DsLatticeAsyncResult dsAsyncRuntimeDispatch(void* raw, DsLattice& lattice, DsLatticePart part,
                                            boolean pre, uint64_t transport, boolean resume) {
  DsAsyncRuntime& task = *(DsAsyncRuntime*)raw;
  // Input can be serviced reentrantly while an earlier callback is running.
  // Do not start a later callback after loss or overflow of the source.
  if (task.midiClock && task.midiClock->status != DS_MIDI_CLOCK_INPUT_RUNNING)
    return DS_LATTICE_ASYNC_PENDING;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (part == DS_LATTICE_NOTES && !pre && task.noteBridge) {
    DsAsyncNoteBridge* bridge = task.noteBridge;
    if (bridge->owner != &task || bridge->servicing || !bridge->begin || !bridge->service ||
        (!resume && bridge->stageActive) || (resume && !bridge->stageActive)) return DS_LATTICE_ASYNC_ERROR;
    void* context = bridge->context;
    bool (*begin)(void*) = bridge->begin;
    DsLatticeAsyncResult (*service)(void*) = bridge->service;
    bridge->servicing = true;
    DsRuntime* runtime = task.runtime;
    if (!resume) {
      bridge->stageActive = true; bridge->downstreamStarted = false;
      DsAsyncNoteBridge pin = *bridge;
      boolean started = begin(context);
      if (!dsAsyncNoteBridgePinned(*bridge, pin, runtime) || !started) {
        bridge->servicing = false; return DS_LATTICE_ASYNC_ERROR;
      }
    }
    if (!bridge->downstreamStarted) {
      DsAsyncNoteBridge pin = *bridge;
      DsLatticeAsyncResult result = service(context);
      if (!dsAsyncNoteBridgePinned(*bridge, pin, runtime)) {
        bridge->servicing = false; return DS_LATTICE_ASYNC_ERROR;
      }
      if (result != DS_LATTICE_ASYNC_READY) { bridge->servicing = false; return result; }
    }
    boolean downstreamResume = bridge->downstreamStarted;
    bridge->downstreamStarted = true;
    DsAsyncNoteBridge pin = *bridge;
    DsLatticeAsyncCallback downstream = task.callback;
    void* downstreamContext = task.context;
    DsLatticeAsyncResult result = downstream(downstreamContext, lattice, part, pre, transport, downstreamResume);
    if (!dsAsyncNoteBridgePinned(*bridge, pin, runtime) || task.callback != downstream || task.context != downstreamContext) {
      bridge->servicing = false; return DS_LATTICE_ASYNC_ERROR;
    }
    if (result != DS_LATTICE_ASYNC_PENDING) bridge->stageActive = bridge->downstreamStarted = false;
    bridge->servicing = false; return result;
  }
#endif
  if (part == DS_LATTICE_NOTES && !pre && !resume) {
    dsMidiAgeNotes(task.runtime->notes);
    if (!dsMidiServiceNotes(task.runtime->notes, 2048)) task.runtime->outputBlocked = true;
  }
  return task.callback(task.context, lattice, part, pre, transport, resume);
}

void dsAsyncRuntimeAbort(DsAsyncRuntime& task) {
  if (!task.runtime) return;
  dsLatticeAsyncAbort(task.continuation);
  task.runtime->lattice.fault = true;
  task.runtime->fault = true;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (task.noteBridge) {
    task.runtime->lattice.enabled = false;
    if (!task.noteBridge->abortComplete) task.noteBridge->abortPending = true;
  }
  else
#endif
  dsRuntimeBeginPanic(*task.runtime);
  if (!task.continuation.servicing && !task.cancelled) {
    task.cancelled = true;
    task.cancel(task.context);
  }
}

static boolean dsAsyncNoteBridgeAbortPinned(const DsAsyncNoteBridge& bridge, const DsAsyncNoteBridge& pin,
                                               const DsRuntime* runtime) {
  return dsAsyncNoteBridgePinned(bridge, pin, runtime) && !pin.owner->servicing &&
    !pin.owner->continuation.active && !pin.owner->continuation.servicing;
}
DsLatticeAsyncResult dsAsyncNoteBridgeAbortServiceGuarded(DsAsyncNoteBridge& bridge,
                                                        boolean (*guard)(void*), void* guardContext) {
  DsAsyncRuntime* task = bridge.owner;
  if ((guard && !guard(guardContext)) || !task || task->noteBridge != &bridge || !task->runtime || !task->runtime->fault ||
      task->servicing || task->continuation.active || task->continuation.servicing || bridge.servicing ||
      !bridge.abort || !bridge.pump || !bridge.quiescent || !bridge.abortPending) return DS_LATTICE_ASYNC_INVALID;
  void* context = bridge.context;
  boolean (*abort)(void*) = bridge.abort;
  DsLatticeAsyncResult (*pump)(void*) = bridge.pump;
  boolean (*quiescent)(void*) = bridge.quiescent;
  bridge.servicing = true;
  DsRuntime* runtime = task->runtime;
  DsAsyncNoteBridge pin = bridge;
  if (!bridge.abortStarted) {
    boolean accepted = abort(context);
    if (!dsAsyncNoteBridgeAbortPinned(bridge, pin, runtime) || (guard && !guard(guardContext))) { bridge.servicing = false; return DS_LATTICE_ASYNC_ERROR; }
    if (!accepted) { bridge.servicing = false; return DS_LATTICE_ASYNC_PENDING; }
    bridge.abortStarted = true; pin.abortStarted = true;
  }
  DsLatticeAsyncResult result = pump(context);
  if (!dsAsyncNoteBridgeAbortPinned(bridge, pin, runtime) || (guard && !guard(guardContext))) { bridge.servicing = false; return DS_LATTICE_ASYNC_ERROR; }
  if (result == DS_LATTICE_ASYNC_READY) {
    boolean quiet = quiescent(context);
    if (!dsAsyncNoteBridgeAbortPinned(bridge, pin, runtime) || (guard && !guard(guardContext))) { bridge.servicing = false; return DS_LATTICE_ASYNC_ERROR; }
    if (quiet) {
      bridge.stageActive = bridge.downstreamStarted = bridge.abortPending = bridge.abortStarted = false;
      bridge.abortComplete = true;
    } else result = DS_LATTICE_ASYNC_PENDING;
  }
  bridge.servicing = false;
  return result;
}

DsLatticeAsyncResult dsAsyncNoteBridgeAbortService(DsAsyncNoteBridge& bridge) {
  return dsAsyncNoteBridgeAbortServiceGuarded(bridge, NULL, NULL);
}

// The owner must not invoke the synchronous runtime while this task is in use.
boolean dsAsyncRuntimeService(DsAsyncRuntime& task, uint32_t now, uint16_t pulseBudget,
                              byte stageBudget, uint16_t maxBacklog) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || task.midiClock || ((task.midiSyncLost || task.midiRestartRequired) && task.runtime->lattice.enabled) ||
      !task.runtime->asyncOwned || !task.callback || !task.cancel || task.servicing ||
      !pulseBudget || !stageBudget || pulseBudget > maxBacklog)
    return false;
  task.servicing = true;
  DsRuntime& runtime = *task.runtime;
  runtime.outputBlocked = false;
  if (!task.noteBridge && !dsMidiServiceNotes(runtime.notes, 2048)) runtime.outputBlocked = true;
  if (runtime.fault) { dsAsyncRuntimeAbort(task); task.servicing = false; return false; }
  if (!dsInternalClockAccumulate(runtime.clock, now, maxBacklog)) {
    dsAsyncRuntimeAbort(task);
    task.servicing = false;
    return false;
  }
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  DsLatticeAsyncResult pump = dsAsyncNoteBridgePump(task);
  if (pump == DS_LATTICE_ASYNC_PENDING) { task.servicing = false; return true; }
  if (pump != DS_LATTICE_ASYNC_READY) { dsAsyncRuntimeAbort(task); task.servicing = false; return false; }
#endif
  for (uint16_t completed = 0; completed < pulseBudget; ++completed) {
    if (!task.continuation.active) {
      if (runtime.clock.phase < DS_CLOCK_QUANTUM) break;
      if (!dsLatticeAsyncBegin(task.continuation, runtime.lattice, dsAsyncRuntimeDispatch, &task)) {
        dsAsyncRuntimeAbort(task);
        task.servicing = false;
        return false;
      }
      dsDiagnosticsPulse(runtime);
      runtime.clock.phase -= DS_CLOCK_QUANTUM;
    }
    DsLatticeAsyncResult result = dsLatticeAsyncService(task.continuation, stageBudget);
    if (runtime.fault) {
      dsAsyncRuntimeAbort(task);
      task.servicing = false;
      return false;
    }
    if (result == DS_LATTICE_ASYNC_PENDING) break;
    if (result != DS_LATTICE_ASYNC_READY) {
      dsAsyncRuntimeAbort(task);
      task.servicing = false;
      return false;
    }
  }
  task.servicing = false;
  return true;
}

// Selection is permitted only before the first edge and while the engine is
// stopped and silent. This keeps the internal and external clocks exclusive.
boolean dsAsyncRuntimeAttachMidiClock(DsAsyncRuntime& task, DsMidiClockInput& clock) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || !task.runtime->asyncOwned || !task.callback || !task.cancel || task.cancelled ||
      task.midiClock || task.midiSyncLost || task.servicing || task.continuation.active || task.runtime->fault ||
      task.runtime->clock.fault || task.runtime->lattice.fault || task.runtime->lattice.enabled ||
      task.runtime->lattice.pulsing || task.runtime->notes.activeCount || task.runtime->notes.panic ||
      clock.status != DS_MIDI_CLOCK_INPUT_RUNNING ||
      clock.maxBacklog < 2 || clock.seenEdge || clock.halfPending || clock.intervalMicros || clock.pending ||
      dsStoreOverlaps(&task, sizeof(task), &clock, sizeof(clock)) ||
      dsStoreOverlaps(task.runtime, sizeof(*task.runtime), &clock, sizeof(clock))) return false;
  task.midiClock = &clock;
  return true;
}

boolean dsAsyncRuntimeDetachMidiClock(DsAsyncRuntime& task, uint32_t now) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || !task.midiClock || task.servicing || task.continuation.active ||
      task.runtime->lattice.enabled || task.runtime->lattice.pulsing ||
      task.runtime->notes.activeCount || task.runtime->notes.panic ||
      (task.midiClock->status == DS_MIDI_CLOCK_INPUT_LOST && !task.runtime->fault)) return false;
  if (!dsInternalClockStart(task.runtime->clock, now, task.runtime->clock.tempo)) return false;
  dsMidiClockInputStop(*task.midiClock);
  task.midiClock = NULL;
  return true;
}

// A completed pulse can fall back to the last measured tempo for note aging.
// A partial callback must first be settled by the owner; never replay it here.
boolean dsAsyncRuntimeAgeAfterMidiClockLoss(DsAsyncRuntime& task, uint32_t now) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || !task.midiClock || task.servicing || task.continuation.active ||
      task.runtime->fault || task.runtime->lattice.fault || task.runtime->lattice.pulsing ||
      task.midiClock->status != DS_MIDI_CLOCK_INPUT_LOST) return false;
  double tempo = task.midiClock->intervalMicros ? 2500000.0 / task.midiClock->intervalMicros : task.runtime->clock.tempo;
  if (tempo < 1) tempo = 1;
  if (tempo > 300) tempo = 300;
  if (!dsInternalClockStart(task.runtime->clock, now, tempo)) return false;
  task.runtime->lattice.enabled = false;
  task.midiClock = NULL;
  task.midiSyncLost = true;
  return true;
}

boolean dsAsyncRuntimeClearMidiClockLoss(DsAsyncRuntime& task, uint32_t now) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || !task.midiSyncLost || task.midiClock || task.servicing || task.continuation.active ||
      task.runtime->fault || task.runtime->lattice.enabled || task.runtime->lattice.pulsing ||
      task.runtime->notes.activeCount || task.runtime->notes.panic) return false;
  if (!dsInternalClockStart(task.runtime->clock, now, task.runtime->clock.tempo)) return false;
  task.midiSyncLost = false;
  return true;
}

// Loss is reported without resuming an in-flight callback or starting another
// pulse. The owner must stop transport and settle any continuation and notes.
DsAsyncMidiClockResult dsAsyncRuntimeServiceMidiClock(DsAsyncRuntime& task, uint32_t now,
                                                      uint16_t pulseBudget, byte stageBudget, uint16_t seekPulses) {
  if (!task.runtime || task.timelineOwned || task.timelineDependent || !task.runtime->asyncOwned || !task.midiClock || !task.callback || !task.cancel ||
      (task.midiRestartRequired && task.runtime->lattice.enabled) || task.servicing ||
      !pulseBudget || !stageBudget || pulseBudget > task.midiClock->maxBacklog)
    return DS_ASYNC_MIDI_CLOCK_INVALID;
  task.servicing = true;
  DsRuntime& runtime = *task.runtime;
  runtime.outputBlocked = false;
  if (!task.noteBridge && !dsMidiServiceNotes(runtime.notes, 2048)) runtime.outputBlocked = true;
  if (runtime.fault) {
    dsAsyncRuntimeAbort(task);
    task.servicing = false;
    return DS_ASYNC_MIDI_CLOCK_ERROR;
  }
  if (seekPulses ? task.midiClock->status != DS_MIDI_CLOCK_INPUT_RUNNING :
      !dsMidiClockInputService(*task.midiClock, now)) {
    DsAsyncMidiClockResult result = task.midiClock->status == DS_MIDI_CLOCK_INPUT_LOST ?
      DS_ASYNC_MIDI_CLOCK_LOST : DS_ASYNC_MIDI_CLOCK_ERROR;
    if (result == DS_ASYNC_MIDI_CLOCK_ERROR) dsAsyncRuntimeAbort(task);
    task.servicing = false;
    return result;
  }
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  DsLatticeAsyncResult pump = dsAsyncNoteBridgePump(task);
  if (pump == DS_LATTICE_ASYNC_PENDING) { task.servicing = false; return DS_ASYNC_MIDI_CLOCK_READY; }
  if (pump != DS_LATTICE_ASYNC_READY) { dsAsyncRuntimeAbort(task); task.servicing = false; return DS_ASYNC_MIDI_CLOCK_ERROR; }
#endif
  uint16_t& pending = seekPulses ? seekPulses : task.midiClock->pending;
  if (!seekPulses) dsDiagnosticsBacklog(pending);
  for (uint16_t completed = 0; completed < pulseBudget; ++completed) {
    if (!task.continuation.active) {
      if (!pending) break;
      if (!dsLatticeAsyncBegin(task.continuation, runtime.lattice, dsAsyncRuntimeDispatch, &task)) {
        dsAsyncRuntimeAbort(task);
        task.servicing = false;
        return DS_ASYNC_MIDI_CLOCK_ERROR;
      }
      --pending;
    }
    DsLatticeAsyncResult result = dsLatticeAsyncService(task.continuation, stageBudget);
    if (runtime.fault || (result != DS_LATTICE_ASYNC_PENDING && result != DS_LATTICE_ASYNC_READY)) {
      dsAsyncRuntimeAbort(task);
      task.servicing = false;
      return DS_ASYNC_MIDI_CLOCK_ERROR;
    }
    // A callback can service MIDI input reentrantly and change the source.
    if (task.midiClock->status != DS_MIDI_CLOCK_INPUT_RUNNING) {
      DsAsyncMidiClockResult source = task.midiClock->status == DS_MIDI_CLOCK_INPUT_LOST ?
        DS_ASYNC_MIDI_CLOCK_LOST : DS_ASYNC_MIDI_CLOCK_ERROR;
      if (source == DS_ASYNC_MIDI_CLOCK_ERROR) dsAsyncRuntimeAbort(task);
      task.servicing = false;
      return source;
    }
    if (result == DS_LATTICE_ASYNC_PENDING) break;
  }
  task.servicing = false;
  return DS_ASYNC_MIDI_CLOCK_READY;
}
