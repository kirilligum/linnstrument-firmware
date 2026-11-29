/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsSurfaceOrderedOwnerUnwind(DsSurfaceOrderedOwner& owner) {
  if (owner.timeline.active && !dsTimelineClose(owner.timeline)) return false;
  if (owner.capture.active && !dsTouchCaptureRemove(owner.capture)) return false;
  if (owner.composition.deadline) {
    if (!owner.mode || !owner.mode->asyncEngine || !dsAsyncEngineDetachVirtualClock(*owner.mode->asyncEngine)) return false;
    owner.composition.deadline = NULL;
  }
  if (owner.composition.pulse) {
    DsVirtualPulseSource& pulse = *owner.composition.pulse;
    DsEngineEventAdapter* adapter = owner.composition.pulseAdapter;
    if (pulse.clearOwner) return false;
    if (!adapter || adapter->pulseSource != &pulse || adapter->triggerPending || adapter->pulseResume ||
        (adapter->engine && adapter->engine->randomOwner) || !pulse.active || pulse.fault || pulse.servicing ||
        pulse.reserved || pulse.pending || pulse.delivered || pulse.highPending || pulse.quietMode || !pulse.bank)
      return false;
    for (byte i = 0; i < 4; ++i) if (pulse.bank->buses[i].pulseActive) return false;
    if (!dsEngineEventUnbindPulseSource(*adapter) || !dsVirtualPulseClose(pulse)) return false;
    owner.composition.pulse = NULL; owner.composition.pulseAdapter = NULL;
  }
  if (owner.replay.start && !dsTouchReplayUnbindResume(owner.replay)) return false;
  if (owner.replay.active && !dsTouchReplayClose(owner.replay)) return false;
  if (owner.queue.active && !dsTouchQueueClose(owner.queue)) return false;
  if (owner.start.active && !dsSurfaceOrderedResumeClose(owner.start)) return false;
  if (owner.quarter.active && !dsQuarterResumeClose(owner.quarter)) return false;
  if (owner.beat.active && !dsSystemBeatClose(owner.beat)) return false;
  if (owner.runtime.active) {
    if (!dsTimelineRuntimeDetach(owner.runtime)) return false;
  }
  else if (owner.clock.active && !dsTimedClockDetach(owner.clock)) return false;
  owner.mode = NULL; owner.active = false;
  return true;
}

static void dsSurfaceOrderedOwnerFault(DsSurfaceOrderedOwner& owner) {
  owner.fault = true;
  if (owner.capture.active) dsTouchCaptureFail(owner.capture);
  else if (owner.mode && owner.mode->engine) {
    owner.mode->phase = DS_MODE_FAULT; owner.mode->engine->runtime.fault = true;
    dsRuntimeBeginPanic(owner.mode->engine->runtime);
    if (owner.mode->engine->virtualNotes) dsMidiBeginPanic(*owner.mode->engine->virtualNotes);
  }
}

boolean dsSurfaceOrderedOwnerAttach(DsSurfaceOrderedOwner& owner, DsMode& mode,
    DsPulseTimeInterval* clockSlots, uint16_t clockCapacity, DsTouchEvent* touchSlots,
    uint16_t touchCapacity, uint16_t maxBacklog, byte stageBudget) {
  if (owner.active || owner.servicing || owner.fault || owner.ccPending || owner.abortStage || owner.endStage ||
      owner.endClear.active || owner.endClear.fault || owner.endClock.active || owner.endClock.fault ||
      owner.endBank.active || owner.endBank.fault || owner.clock.active || owner.runtime.active ||
      owner.beat.active || owner.quarter.active || owner.start.active || owner.queue.active ||
      owner.replay.active || owner.timeline.active || owner.run.active || owner.capture.active ||
      !clockSlots || !clockCapacity || !touchSlots || !touchCapacity || !maxBacklog || !stageBudget ||
      !dsSurfaceActive() || dsSurfaceMode != &mode || !mode.engine || !mode.asyncEngine ||
      mode.engine->asyncEngine != mode.asyncEngine || dsSurfacePlayback != DS_SURFACE_STOPPED ||
      mode.engine->runtime.lattice.enabled || mode.engine->runtime.lattice.pulsing ||
      mode.engine->runtime.notes.activeCount || mode.engine->runtime.notes.panic || mode.engine->midiPendingCount ||
      (mode.engine->virtualNotes && (mode.engine->virtualNotes->activeCount || mode.engine->virtualNotes->panic)) ||
      Device.serialMode || userFirmwareActive || controlModeActive || displayMode != displayNormal ||
      dsTouchCaptureBound() || !dsWorkspaceOutsideArena(&owner, sizeof(owner)) ||
      !dsWorkspaceOutsideArena(clockSlots, (size_t)clockCapacity * sizeof(*clockSlots)) ||
      !dsWorkspaceOutsideArena(touchSlots, (size_t)touchCapacity * sizeof(*touchSlots)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &mode, sizeof(mode)) ||
      dsStoreOverlaps(&owner, sizeof(owner), clockSlots, (size_t)clockCapacity * sizeof(*clockSlots)) ||
      dsStoreOverlaps(&owner, sizeof(owner), touchSlots, (size_t)touchCapacity * sizeof(*touchSlots)) ||
      dsStoreOverlaps(&mode, sizeof(mode), clockSlots, (size_t)clockCapacity * sizeof(*clockSlots)) ||
      dsStoreOverlaps(&mode, sizeof(mode), touchSlots, (size_t)touchCapacity * sizeof(*touchSlots)) ||
      dsStoreOverlaps(clockSlots, (size_t)clockCapacity * sizeof(*clockSlots),
                      touchSlots, (size_t)touchCapacity * sizeof(*touchSlots))) return false;
  owner.servicing = true; owner.mode = &mode;
  uint32_t now = mode.engine->runtime.clock.lastMicros;
  boolean ok = dsTimedClockAttach(owner.clock, mode.engine->runtime.clock, clockSlots, clockCapacity, maxBacklog) &&
    dsTimelineRuntimeAttach(owner.runtime, mode.asyncEngine->runtime, owner.clock, 0, stageBudget) &&
    dsSystemBeatInit(owner.beat, owner.clock, 0) && dsQuarterResumeInit(owner.quarter, owner.beat) &&
    dsSurfaceOrderedResumeAttach(owner.start, mode, owner.quarter, 2) &&
    dsTouchQueueInit(owner.queue, touchSlots, touchCapacity, now) &&
    dsTouchReplayInit(owner.replay, mode, owner.queue, 1) && dsTouchReplayBindResume(owner.replay, owner.start);
  if (ok) {
    owner.replay.background = &owner.background;
    const DsTimelineSource clockSource = {&owner.clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0, NULL};
    const DsTimelineSource touchSource = {&owner.queue, dsTouchTimelinePeek, dsTouchTimelineCommit, 1, NULL};
    const DsTimelineSource startSource = {&owner.start, dsSurfaceOrderedResumePeek, dsSurfaceOrderedResumeCommit,
                                          2, dsSurfaceOrderedResumeRelease};
    owner.sources[0] = clockSource; owner.sources[1] = touchSource; owner.sources[2] = startSource;
    const DsSurfaceOrderedComposition composition = {&mode, &owner.runtime, &owner.replay, &owner.start, NULL, NULL, NULL};
    owner.composition = composition;
    ok = dsTimelineInit(owner.timeline, owner.sources, 3, dsSurfaceOrderedCompositionAction, &owner.composition, now) &&
      dsTouchCaptureInstall(owner.capture, owner.replay, owner.timeline);
  }
  if (!ok) {
    boolean unwound = dsSurfaceOrderedOwnerUnwind(owner);
    owner.servicing = false;
    if (!unwound) dsSurfaceOrderedOwnerFault(owner);
    return false;
  }
  owner.active = true; owner.servicing = false;
  return true;
}

boolean dsSurfaceOrderedOwnerAttachVirtualClock(DsSurfaceOrderedOwner& owner, DsVirtualClockBus& bus,
    boolean producersStopped) {
  if (!producersStopped || !owner.active || owner.fault || owner.servicing || owner.abortStage || !owner.mode ||
      !owner.mode->asyncEngine || !owner.capture.active || owner.capture.fault || owner.capture.servicing ||
      dsTouchCaptureBinding != &owner.capture || owner.ccPending || owner.run.active || owner.run.servicing || owner.run.fault ||
      !owner.timeline.active || owner.timeline.fault || owner.timeline.servicing || owner.timeline.fenced ||
      owner.timeline.pending || owner.timeline.sources != owner.sources || owner.timeline.count != 3 ||
      owner.composition.deadline || !dsTouchCaptureCompositionValid(owner.replay, owner.timeline) ||
      !owner.queue.active || owner.queue.fault || owner.queue.count || owner.queue.stopPending || !dsTouchQueueValid(owner.queue) ||
      !owner.start.completed || owner.start.dispatched || owner.start.stopPending || owner.start.resetStage ||
      owner.quarter.scheduled || owner.quarter.held || !bus.deadline || bus.deadline->source != 3 ||
      !bus.deadline->queue || !bus.deadline->queue->device.context ||
      dsStoreOverlaps(&owner, sizeof(owner), &bus, sizeof(bus)) ||
      dsStoreOverlaps(&owner, sizeof(owner), bus.deadline, sizeof(*bus.deadline)) ||
      dsStoreOverlaps(&owner, sizeof(owner), bus.deadline->queue, sizeof(*bus.deadline->queue)) ||
      dsStoreOverlaps(&owner, sizeof(owner), bus.deadline->queue->device.context, 1) ||
      (bus.ccSink && dsStoreOverlaps(&owner, sizeof(owner), bus.ccSink, sizeof(*bus.ccSink)))) return false;
  for (byte i = 0; i < 25; ++i) if (owner.capture.held[i]) return false;
  for (byte i = 0; i < 4; ++i) if (owner.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (owner.mode->grid->owner[i]) return false;
  owner.servicing = true;
  if (!dsAsyncEngineAttachVirtualClock(*owner.mode->asyncEngine, bus)) {
    owner.servicing = false; return false;
  }
  const DsTimelineSource lowSource = {bus.deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit,
                                      0, dsVirtualDeadlineRelease};
  owner.sources[0].priority = 1; owner.sources[1].priority = 2; owner.sources[2].priority = 3;
  owner.sources[3] = lowSource;
  owner.composition.deadline = bus.deadline;
  owner.timeline.count = 4;
  owner.servicing = false;
  return true;
}

boolean dsSurfaceOrderedOwnerAttachVirtualPulse(DsSurfaceOrderedOwner& owner, DsVirtualPulseSource& pulse,
    DsEngineEventAdapter& adapter, boolean producersStopped) {
  if (!producersStopped || !owner.active || owner.fault || owner.servicing || owner.abortStage || !owner.mode ||
      !owner.mode->engine || !owner.mode->asyncEngine || !owner.mode->panel || !owner.mode->grid ||
      !owner.mode->engine->virtualCv || owner.mode->engine->virtualCv->owner != owner.mode->engine ||
      !dsSurfaceOrderedPulseAdapterConnected(*owner.mode, adapter) || adapter.pulseSource || owner.mode->engine->randomOwner ||
      dsSurfaceRuntimeBusy() || owner.mode->asyncEngine->runtime.servicing ||
      owner.mode->asyncEngine->runtime.continuation.active || owner.mode->asyncEngine->events.status == DS_EVENT_ASYNC_RUNNING ||
      owner.mode->asyncEngine->awaitingEvents || owner.mode->asyncEngine->awaitingChord ||
      dsSurfacePlayback != DS_SURFACE_STOPPED || owner.mode->engine->runtime.lattice.enabled ||
      owner.mode->engine->runtime.lattice.pulsing || owner.mode->engine->runtime.notes.activeCount ||
      owner.mode->engine->runtime.notes.panic || owner.ccPending || owner.run.active || owner.run.servicing || owner.run.fault ||
      (owner.mode->engine->virtualNotes && (owner.mode->engine->virtualNotes->activeCount || owner.mode->engine->virtualNotes->panic)) ||
      !owner.capture.active || owner.capture.fault || owner.capture.servicing || dsTouchCaptureBinding != &owner.capture ||
      !owner.timeline.active || owner.timeline.fault || owner.timeline.servicing || owner.timeline.fenced ||
      owner.timeline.pending || owner.timeline.sources != owner.sources ||
      owner.timeline.count != (owner.composition.deadline ? 4 : 3) ||
      owner.composition.pulse || owner.composition.pulseAdapter ||
      !dsTouchCaptureCompositionValid(owner.replay, owner.timeline) ||
      !owner.queue.active || owner.queue.fault || owner.queue.count || owner.queue.stopPending || !dsTouchQueueValid(owner.queue) ||
      !owner.start.completed || owner.start.dispatched || owner.start.stopPending || owner.start.resetStage ||
      owner.quarter.scheduled || owner.quarter.held || !dsWorkspaceOutsideArena(&pulse, sizeof(pulse)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &pulse, sizeof(pulse)) ||
      dsStoreOverlaps(owner.mode, sizeof(*owner.mode), &pulse, sizeof(pulse)) ||
      dsStoreOverlaps(&adapter, sizeof(adapter), &pulse, sizeof(pulse)) ||
      dsStoreOverlaps(owner.clock.queue.slots, (size_t)owner.clock.queue.capacity * sizeof(*owner.clock.queue.slots), &pulse, sizeof(pulse)) ||
      dsStoreOverlaps(owner.queue.slots, (size_t)owner.queue.capacity * sizeof(*owner.queue.slots), &pulse, sizeof(pulse))) return false;
  for (byte i = 0; i < 25; ++i) if (owner.capture.held[i]) return false;
  for (byte i = 0; i < 4; ++i) if (owner.mode->panel->held[i] || owner.mode->engine->virtualCv->buses[i].pulseActive) return false;
  for (uint16_t i = 0; i < 128; ++i) if (owner.mode->grid->owner[i]) return false;
  owner.servicing = true;
  byte pulseIndex = owner.composition.deadline ? 4 : 3;
  boolean initialized = owner.composition.deadline ?
    dsVirtualPulseInitOwned(pulse, *owner.mode->engine->virtualCv, pulseIndex, owner.timeline.last, owner) :
    dsVirtualPulseInit(pulse, *owner.mode->engine->virtualCv, pulseIndex, owner.timeline.last);
  if (!initialized) { owner.servicing = false; return false; }
  if (!dsEngineEventBindPulseSource(adapter, pulse)) {
    boolean closed = dsVirtualPulseClose(pulse); owner.servicing = false;
    if (!closed) dsSurfaceOrderedOwnerFault(owner);
    return false;
  }
  // Isolated sketch: auto-bind only an exactly matching bank/clock CC route.
  if (owner.composition.deadline) {
    DsVirtualClockBus* clock = owner.mode->asyncEngine->virtualClock;
    DsVirtualCvCcRoute& route = pulse.bank->ccRoutes[3];
    if (!clock || clock->deadline != owner.composition.deadline || clock->bus != &pulse.bank->buses[3] ||
        (clock->ccSink && dsStoreOverlaps(&pulse, sizeof(pulse), clock->ccSink, sizeof(*clock->ccSink)))) {
      dsEngineEventUnbindPulseSource(adapter); dsVirtualPulseClose(pulse); owner.servicing = false; return false;
    }
    if (clock->ccSink && route.enabled && route.channel == clock->ccSink->channel && route.control == clock->ccSink->control) {
      byte lowValue, highValue;
      if (!dsVirtualCvCcValue(route, 0, lowValue) || !dsVirtualCvCcValue(route, 655360, highValue) ||
          lowValue != clock->ccSink->lowValue || highValue != clock->ccSink->highValue) {
        dsEngineEventUnbindPulseSource(adapter); dsVirtualPulseClose(pulse); owner.servicing = false; return false;
      }
      clock->scratchSharedRoute = &route; clock->scratchMinimum = route.minimum; clock->scratchMaximum = route.maximum;
      clock->scratchChannel = route.channel; clock->scratchControl = route.control; pulse.scratchSharedClock = clock;
    }
  }
  const DsTimelineSource low = {&pulse, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease};
  owner.sources[0].priority = 1; owner.sources[1].priority = 2; owner.sources[2].priority = 3;
  owner.sources[pulseIndex] = low; owner.composition.pulse = &pulse; owner.composition.pulseAdapter = &adapter;
  owner.timeline.count = pulseIndex + 1; owner.servicing = false;
  return true;
}

static boolean dsSurfaceOrderedRouteConfigSame(const DsVirtualCvCcRoute& a, const DsVirtualCvCcRoute& b) {
  return a.enabled == b.enabled && a.channel == b.channel && a.control == b.control &&
    a.minimum == b.minimum && a.maximum == b.maximum;
}
static boolean dsSurfaceOrderedCaptureAbortRoutes(DsSurfaceOrderedOwner& owner) {
  if (owner.abortRoutesReady || !owner.mode || !owner.mode->engine || !owner.mode->engine->virtualCv ||
      owner.endClock.active || owner.endBank.active) return false;
  DsVirtualCvBank& bank = *owner.mode->engine->virtualCv;
  if (bank.owner != owner.mode->engine || !owner.mode->asyncEngine || !owner.mode->asyncEngine->virtualClock ||
      owner.mode->asyncEngine->virtualClock->deadline != owner.composition.deadline ||
      owner.mode->asyncEngine->virtualClock->engineOwner != owner.mode->asyncEngine ||
      owner.mode->asyncEngine->runtime.timelineDependent != owner.mode->asyncEngine->virtualClock) return false;
  for (byte i = 0; i < 4; ++i) {
    byte low;
    if (bank.ccRoutes[i].enabled && !dsVirtualCvCcValue(bank.ccRoutes[i], 0, low)) return false;
    owner.abortRoutes[i] = bank.ccRoutes[i];
  }
  owner.abortRoutesReady = true;
  return true;
}
static boolean dsSurfaceOrderedAbortRoutesIntact(const DsSurfaceOrderedOwner& owner) {
  if (!owner.abortRoutesReady || !owner.mode || !owner.mode->engine || !owner.mode->engine->virtualCv ||
      owner.mode->engine->virtualCv->owner != owner.mode->engine) return false;
  for (byte i = 0; i < 4; ++i)
    if (!dsSurfaceOrderedRouteConfigSame(owner.abortRoutes[i], owner.mode->engine->virtualCv->ccRoutes[i])) return false;
  return true;
}
struct DsSurfaceOrderedNotePin {
  DsSurfaceOrderedOwner* owner;
  DsMode* mode;
  DsEngine* engine;
  DsAsyncEngine* async;
  DsNoteRequestRouter* router;
  DsAsyncNoteBridge* bridge;
  DsMidiNotes* virtualNotes;
  DsVirtualCvBank* bank;
  uint32_t timestamp;
  byte stage;
  boolean aborting;
};
static boolean dsSurfaceOrderedNotePinned(const DsSurfaceOrderedNotePin& pin) {
  const DsSurfaceOrderedOwner& owner = *pin.owner;
  if (!owner.servicing || owner.mode != pin.mode || pin.mode->engine != pin.engine ||
      pin.mode->asyncEngine != pin.async || pin.engine->virtualNotes != pin.virtualNotes ||
      pin.engine->virtualCv != pin.bank || dsNoteRouterCurrent != pin.router ||
      pin.router->physical != &pin.engine->runtime.notes || pin.router->virtualNotes != pin.virtualNotes ||
      pin.router->bank != pin.bank || (pin.bridge && pin.async->runtime.noteBridge != pin.bridge)) return false;
  if (pin.aborting)
    return owner.fault && owner.abortStage == pin.stage && owner.abortMicros == pin.timestamp;
  return !owner.fault && owner.endStage == pin.stage && owner.endTimestamp == pin.timestamp &&
    owner.timeline.fenced && !owner.timeline.pending && owner.timeline.last == pin.timestamp &&
    !pin.async->runtime.servicing && !pin.async->runtime.continuation.active;
}
static boolean dsSurfaceOrderedNoteGuard(void* raw) {
  return dsSurfaceOrderedNotePinned(*(const DsSurfaceOrderedNotePin*)raw);
}
static DsTimelineResult dsSurfaceOrderedOwnerEnd(DsSurfaceOrderedOwner& owner) {
  DsMode& mode = *owner.mode;
  DsEngine& engine = *mode.engine;
  DsVirtualClockBus* virtualClock = mode.asyncEngine->virtualClock;
  boolean clockPath = owner.composition.deadline && virtualClock &&
    virtualClock->deadline == owner.composition.deadline && virtualClock->engineOwner == mode.asyncEngine &&
    mode.asyncEngine->runtime.timelineDependent == virtualClock;
  boolean pulsePath = owner.composition.pulse && owner.composition.pulseAdapter;
  if (owner.endStage > 6 || !owner.run.active || !owner.timeline.fenced || owner.timeline.pending ||
      owner.timeline.last != owner.endTimestamp || owner.ccPending || dsSurfacePlayback != DS_SURFACE_STOPPING ||
      Device.serialMode || userFirmwareActive || controlModeActive ||
      (!engine.arrangementEnded && !owner.explicitStop) || engine.runtime.lattice.enabled || engine.runtime.lattice.pulsing ||
      engine.runtime.fault || engine.runtime.lattice.fault ||
      (engine.virtualCv && (engine.virtualCv->owner != &engine ||
       (pulsePath && (owner.composition.pulseAdapter->engine != &engine ||
        !dsSurfaceOrderedPulseAdapterConnected(mode, *owner.composition.pulseAdapter) ||
        owner.composition.pulseAdapter->pulseSource != owner.composition.pulse ||
        owner.composition.pulseAdapter->triggerPending || owner.composition.pulseAdapter->pulseResume ||
        !dsVirtualPulseBoundTo(*owner.composition.pulse, *engine.virtualCv))))) ||
      (!engine.virtualCv && (engine.virtualNotes || owner.composition.pulse || owner.composition.pulseAdapter ||
       owner.composition.deadline || virtualClock)) ||
      ((owner.composition.pulse || owner.composition.pulseAdapter) && !pulsePath) ||
      ((owner.composition.deadline || virtualClock) && !clockPath) ||
      (owner.endClear.active && ((owner.endStage != 5 && !(clockPath && owner.endStage == 6)) || owner.endClear.source != owner.composition.pulse)) ||
      (owner.endClock.active && (owner.endStage != 5 || owner.endClock.owner != virtualClock)) ||
      (owner.endBank.active && (owner.endStage != 6 || owner.endBank.bank != engine.virtualCv || owner.endBank.clock != virtualClock)) ||
      owner.endClear.fault || owner.endClock.fault || owner.endBank.fault ||
      mode.asyncEngine->runtime.continuation.active || mode.asyncEngine->runtime.servicing || mode.midiStopPending)
    return DS_TIMELINE_FAULT;
  if (clockPath && !dsSurfaceOrderedAbortRoutesIntact(owner)) return DS_TIMELINE_FAULT;
  if (owner.endStage == 1) {
    if (mode.midiTransportActive) {
      if (!mode.asyncEngine->midiClockEnabled) return DS_TIMELINE_FAULT;
      DsMidiResult result = dsAsyncEngineStopMidiTransport(*mode.asyncEngine);
      if (result == DS_MIDI_BUSY) return DS_TIMELINE_WAIT;
      if (result != DS_MIDI_ACCEPTED) return DS_TIMELINE_FAULT;
      mode.midiTransportActive = false;
    }
    owner.endStage = 2;
  }
  if (owner.endStage == 2) {
    if (!engine.runtime.notes.panic) return DS_TIMELINE_FAULT;
    if (dsNoteRouterOwns(engine.runtime.notes)) {
      DsNoteRequestRouter* router = dsNoteRouterCurrent;
      if (!engine.virtualNotes || router->physical != &engine.runtime.notes ||
          router->virtualNotes != engine.virtualNotes || router->bank != engine.virtualCv) return DS_TIMELINE_FAULT;
      DsSurfaceOrderedNotePin pin = {&owner, &mode, &engine, mode.asyncEngine, router, NULL,
                                     engine.virtualNotes, engine.virtualCv, owner.endTimestamp, 2, false};
      DsNoteDrainResult result = dsNoteRouterDrainGuarded(*router, pin.timestamp, dsSurfaceOrderedNoteGuard, &pin);
      if (!dsSurfaceOrderedNotePinned(pin)) return DS_TIMELINE_FAULT;
      if (result == DS_NOTE_DRAIN_WAIT) return DS_TIMELINE_WAIT;
      if (result != DS_NOTE_DRAIN_READY || dsNoteRouterCurrent != router ||
          !dsMidiEndPanic(engine.runtime.notes) ||
          (engine.virtualNotes->panic && !dsMidiEndPanic(*engine.virtualNotes))) return DS_TIMELINE_FAULT;
      owner.endStage = 3;
    } else {
      if (!dsMidiServiceNotes(engine.runtime.notes, 256) || engine.runtime.notes.activeCount) return DS_TIMELINE_WAIT;
      if (!dsMidiEndPanic(engine.runtime.notes)) return DS_TIMELINE_FAULT;
      owner.endStage = 3;
    }
  }
  if (owner.endStage == 3) {
    if (engine.virtualNotes && dsNoteRouterOwns(*engine.virtualNotes) && !dsNoteRouterOwns(engine.runtime.notes))
      return DS_TIMELINE_FAULT;
    if (engine.virtualNotes && !dsNoteRouterOwns(*engine.virtualNotes)) {
      if (!engine.virtualNotes->panic) dsMidiBeginPanic(*engine.virtualNotes);
      if (!dsVirtualCvNotesService(*engine.virtualNotes, *engine.virtualCv, 256, owner.endTimestamp))
        return DS_TIMELINE_FAULT;
      if (engine.virtualNotes->activeCount) return DS_TIMELINE_WAIT;
      if (!dsMidiEndPanic(*engine.virtualNotes)) return DS_TIMELINE_FAULT;
    }
    if (engine.virtualCv) for (byte i = 0; i < 16; ++i)
      if (engine.virtualCv->players[i].activeNotes) return DS_TIMELINE_FAULT;
    owner.endStage = 4;
  }
  if (owner.endStage == 4) {
    if (mode.directGeneratorPending || engine.randomOwner) return DS_TIMELINE_WAIT;
    DsAsyncEngine* async = mode.asyncEngine;
    DsVirtualPulseSource* pulse = owner.composition.pulse;
    DsEngineEventAdapter* adapter = owner.composition.pulseAdapter;
    uint32_t timestamp = owner.endTimestamp;
    DsVirtualCvCcRoute pinned[4];
    if (clockPath) for (byte i = 0; i < 4; ++i) pinned[i] = owner.abortRoutes[i];
    DsParamCall reset = dsGeneratorResetPattern(engine);
    if (clockPath) {
      boolean changed = !owner.abortRoutesReady;
      for (byte i = 0; i < 4; ++i) {
        if (!dsVirtualPulseSameRoute(pinned[i], owner.abortRoutes[i])) changed = true;
        owner.abortRoutes[i] = pinned[i];
      }
      owner.abortRoutesReady = true;
      if (changed) return DS_TIMELINE_FAULT;
    }
    if (!dsSurfaceActive() || dsSurfaceMode != &mode || owner.mode != &mode || mode.engine != &engine || mode.asyncEngine != async ||
        owner.fault || !owner.servicing || owner.endStage != 4 || owner.endTimestamp != timestamp ||
        owner.composition.pulse != pulse || owner.composition.pulseAdapter != adapter ||
        !owner.timeline.fenced || owner.timeline.pending || owner.timeline.last != timestamp ||
        (clockPath && !dsSurfaceOrderedAbortRoutesIntact(owner)))
      return DS_TIMELINE_FAULT;
    if (reset == DS_PARAM_BUSY) return DS_TIMELINE_WAIT;
    if (reset != DS_PARAM_READY) return DS_TIMELINE_FAULT;
    owner.endStage = 5;
  }
  if (owner.endStage == 5) {
    if (clockPath) {
      // At a fenced stop, cancel a pulse sharing an already-high clock bus
      // without changing its voltage. Clock stop then emits the low edge.
      if (pulsePath && virtualClock->bus->pulseActive && virtualClock->bus->voltage == 655360 &&
          (!virtualClock->ccSink || virtualClock->ccSink->high)) {
        if (!dsVirtualPulseAllowsBankService(*engine.virtualCv, owner.endTimestamp)) return DS_TIMELINE_FAULT;
        dsVirtualCvBusSetCore(*virtualClock->bus, virtualClock->bus->voltage);
      }
      if (!owner.endClock.active && !dsVirtualClockStopBegin(owner.endClock, *virtualClock, owner.endTimestamp))
        return DS_TIMELINE_FAULT;
      DsTimelineDispatch clear = dsVirtualClockStopPoll(owner.endClock);
      if (clear == DS_TIMELINE_PENDING) return DS_TIMELINE_WAIT;
      if (clear != DS_TIMELINE_ACCEPTED || !dsSurfaceOrderedAbortRoutesIntact(owner)) return DS_TIMELINE_FAULT;
    } else if (pulsePath) {
      if (!owner.endClear.active && !dsVirtualPulseClearBegin(owner.endClear, *owner.composition.pulse, owner.endTimestamp))
        return DS_TIMELINE_FAULT;
      DsTimelineDispatch clear = dsVirtualPulseClearPoll(owner.endClear);
      if (clear == DS_TIMELINE_PENDING) return DS_TIMELINE_WAIT;
      if (clear != DS_TIMELINE_ACCEPTED) return DS_TIMELINE_FAULT;
    }
    owner.endStage = 6;
  }
  if (clockPath && pulsePath) {
    if (!owner.endClear.active && !dsVirtualPulseClearBegin(owner.endClear, *owner.composition.pulse, owner.endTimestamp))
      return DS_TIMELINE_FAULT;
    DsTimelineDispatch clear = dsVirtualPulseClearPoll(owner.endClear);
    if (clear == DS_TIMELINE_PENDING) return DS_TIMELINE_WAIT;
    if (clear != DS_TIMELINE_ACCEPTED) return DS_TIMELINE_FAULT;
  }
  else if (clockPath || (engine.virtualCv && !pulsePath)) {
    if (!owner.endBank.active && !dsVirtualBankClearBegin(owner.endBank, *engine.virtualCv, virtualClock, owner.endTimestamp, true))
      return DS_TIMELINE_FAULT;
    DsTimelineDispatch clear = dsVirtualBankClearPoll(owner.endBank);
    if (clear == DS_TIMELINE_PENDING) return DS_TIMELINE_WAIT;
    if (clear != DS_TIMELINE_ACCEPTED) return DS_TIMELINE_FAULT;
  }
  if (!dsTouchQueueCancelStop(owner.queue)) return DS_TIMELINE_FAULT;
  if (dsNoteRouterOwns(engine.runtime.notes)) {
    DsNoteRequestRouter* router = dsNoteRouterCurrent;
    DsSurfaceOrderedNotePin pin = {&owner, &mode, &engine, mode.asyncEngine, router, NULL,
                                   engine.virtualNotes, engine.virtualCv, owner.endTimestamp, 6, false};
    boolean resumed = dsNoteRouterResume(*router);
    if (!dsSurfaceOrderedNotePinned(pin) || !resumed) return DS_TIMELINE_FAULT;
  }
  mode.transportResetReady = true; mode.midiTransportStarted = false; owner.start.restartAsStart = true;
  dsSurfacePlayback = DS_SURFACE_STOPPED; dsSurfaceDirty = true; owner.endStage = 0; owner.abortRoutesReady = false; owner.explicitStop = false;
  return DS_TIMELINE_MORE;
}

static boolean dsSurfaceOrderedOwnerCancelBackground(DsSurfaceOrderedOwner& owner) {
  if (!owner.background.active && !owner.replay.backgroundEvent && !owner.replay.backgroundSong) return true;
  if (!owner.mode || !owner.mode->directGeneratorPending || owner.mode->directGeneratorQueued ||
      (owner.mode->directGeneratorTarget != DS_TARGET_CHORD_GENERATE && owner.mode->directGeneratorTarget != DS_TARGET_GENERATE) || !owner.replay.backgroundEvent ||
      !owner.replay.backgroundSong) return false;
  if (owner.background.active && !dsBackgroundGeneratorCancel(owner.background)) return false;
  owner.replay.backgroundEvent = NULL; owner.replay.backgroundSong = NULL;
  owner.mode->directGeneratorPending = false;
  owner.mode->directGeneratorReset = false; owner.mode->directGeneratorMidiStopped = false;
  owner.mode->rotationFeedback = DS_PANEL_IGNORED;
  dsSurfaceDirty = true;
  return true;
}

static boolean dsSurfaceOrderedOwnerBackgroundIntact(const DsSurfaceOrderedOwner& owner) {
  const DsTouchReplay& replay = owner.replay;
  return !Device.serialMode && !userFirmwareActive && !controlModeActive &&
    owner.mode && owner.mode->engine && replay.background == &owner.background &&
    replay.backgroundEvent && replay.backgroundSong && owner.background.engine == owner.mode->engine &&
    owner.mode->engine->generator == replay.backgroundEvent && replay.backgroundEvent->bound &&
    replay.backgroundEvent->song == replay.backgroundSong && owner.mode->directGeneratorPending &&
    !owner.mode->directGeneratorQueued && (owner.mode->directGeneratorTarget == DS_TARGET_CHORD_GENERATE ||
      owner.mode->directGeneratorTarget == DS_TARGET_GENERATE);
}

static boolean dsSurfaceOrderedOwnerCommitIntact(void* raw) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  if (!owner.active || !owner.servicing || owner.fault || !dsSurfaceActive() ||
      dsSurfaceMode != owner.mode || !dsSurfaceOrderedOwnerBackgroundIntact(owner) || !owner.mode->asyncEngine)
    return false;
  DsAsyncEngine& async = *owner.mode->asyncEngine;
  return owner.mode->engine->asyncEngine == &async && async.engine == owner.mode->engine &&
    owner.runtime.active && owner.runtime.runtime == &async.runtime && owner.runtime.clock == &owner.clock &&
    async.runtime.runtime == &owner.mode->engine->runtime && async.runtime.timelineOwned &&
    async.runtime.timelineClock == &owner.clock && !async.runtime.servicing && !async.runtime.continuation.active;
}

struct DsOrderedFullPrepare {
  DsSurfaceOrderedOwner* owner;
  DsModeOwner* leaseOwner;
  DsSongSettingsScratch* leasedScratch;
  DsPreparedGeneratorReset reset;
  DsEngineTrack tracks[3];
  DsEngineChord chord;
  DsLattice lattice;
  DsInternalClock clock;
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  DsCustomChordLookup lookup;
  void* lookupContext;
  void* randomOwner;
  DsAsyncEngine* async;
  uint16_t masks[8];
  uint8_t maskPresets[8];
  bool midiActive;
  bool midiStarted;
  bool generatorReset;
  bool generatorMidiStopped;
  bool midiClockEnabled;
  bool midiClockOutput;
  uint8_t midiPending;
};
static boolean dsSurfaceOrderedSnapshotFull(void* raw) {
  DsOrderedFullPrepare& preparation = *(DsOrderedFullPrepare*)raw;
  DsSurfaceOrderedOwner& owner = *preparation.owner;
  if (!dsSurfaceOrderedOwnerBackgroundIntact(owner) || owner.background.session.staged.scale < 1 ||
      owner.background.session.staged.scale > 9) return false;
  DsEngine& engine = *owner.mode->engine;
  DsAsyncEngine* async = owner.mode->asyncEngine;
  if (!async || engine.asyncEngine != async || async->engine != &engine ||
      async->runtime.runtime != &engine.runtime || !async->runtime.timelineOwned ||
      async->runtime.timelineClock != &owner.clock || async->runtime.servicing ||
      async->runtime.continuation.active) return false;
  preparation.async = async;
  preparation.midiStarted = owner.mode->midiTransportStarted;
  preparation.generatorReset = owner.mode->directGeneratorReset;
  preparation.generatorMidiStopped = owner.mode->directGeneratorMidiStopped;
  preparation.midiClockEnabled = async->midiClockEnabled;
  preparation.midiClockOutput = engine.midiClockOutput;
  preparation.midiPending = async->midiTransportPending;
  memcpy(preparation.tracks, engine.tracks, sizeof(preparation.tracks));
  memcpy(&preparation.chord, &engine.chord, sizeof(preparation.chord));
  // The reset plan keeps this unchanged until its post-lookup snapshot check.
  memcpy(&preparation.reset.harmony, &engine.harmony, sizeof(preparation.reset.harmony));
  memcpy(&preparation.lattice, &engine.runtime.lattice, sizeof(preparation.lattice));
  memcpy(&preparation.clock, &engine.runtime.clock, sizeof(preparation.clock));
  memcpy(&preparation.reset.arranger, &engine.arranger, sizeof(preparation.reset.arranger));
  memcpy(&preparation.session, &owner.background.session, sizeof(preparation.session));
  if (!dsGeneratorSongEqual(preparation.session.original, *owner.replay.backgroundSong)) return false;
  memcpy(&preparation.guard, &owner.background.guard, sizeof(preparation.guard));
  byte scale = owner.background.session.staged.scale - 1;
  memcpy(preparation.masks, engine.scaleMasks[scale], sizeof(preparation.masks));
  memcpy(preparation.maskPresets, engine.scaleMaskPresets[scale], sizeof(preparation.maskPresets));
  preparation.lookup = engine.chordLookup; preparation.lookupContext = engine.chordLookupContext;
  preparation.randomOwner = engine.randomOwner; preparation.midiActive = owner.mode->midiTransportActive;
  return true;
}
static boolean dsSurfaceOrderedSnapshotFullIntact(void* raw) {
  const DsOrderedFullPrepare& preparation = *(const DsOrderedFullPrepare*)raw;
  const DsSurfaceOrderedOwner& owner = *preparation.owner;
  if (preparation.leaseOwner && (!owner.mode || dsIntegrationRunnerOwnerForMode(*owner.mode) != preparation.leaseOwner ||
      preparation.leaseOwner->scratch != preparation.leasedScratch ||
      !dsModeOwnerGenerationScratchHeld(*preparation.leaseOwner, &preparation))) return false;
  if (!dsSurfaceOrderedOwnerBackgroundIntact(owner) || owner.background.session.staged.scale < 1 ||
      owner.background.session.staged.scale > 9) return false;
  const DsEngine& engine = *owner.mode->engine;
  byte scale = owner.background.session.staged.scale - 1;
  DsAsyncEngine* async = preparation.async;
  return async && owner.mode->asyncEngine == async && engine.asyncEngine == async && async->engine == &engine &&
    async->runtime.runtime == &engine.runtime && async->runtime.timelineOwned &&
    async->runtime.timelineClock == &owner.clock && !async->runtime.servicing && !async->runtime.continuation.active &&
    async->midiClockEnabled == preparation.midiClockEnabled && engine.midiClockOutput == preparation.midiClockOutput &&
    async->midiTransportPending == preparation.midiPending && owner.mode->midiTransportStarted == preparation.midiStarted &&
    owner.mode->directGeneratorReset == preparation.generatorReset &&
    owner.mode->directGeneratorMidiStopped == preparation.generatorMidiStopped &&
    !memcmp(preparation.tracks, engine.tracks, sizeof(preparation.tracks)) &&
    !memcmp(&preparation.chord, &engine.chord, sizeof(preparation.chord)) &&
    !memcmp(&preparation.reset.harmony, &engine.harmony, sizeof(preparation.reset.harmony)) &&
    !memcmp(&preparation.lattice, &engine.runtime.lattice, sizeof(preparation.lattice)) &&
    !memcmp(&preparation.clock, &engine.runtime.clock, sizeof(preparation.clock)) &&
    !memcmp(&preparation.reset.arranger, &engine.arranger, sizeof(preparation.reset.arranger)) &&
    !memcmp(&preparation.session, &owner.background.session, sizeof(preparation.session)) &&
    !memcmp(&preparation.guard, &owner.background.guard, sizeof(preparation.guard)) &&
    dsGeneratorSongEqual(preparation.session.original, *owner.replay.backgroundSong) &&
    !memcmp(preparation.masks, engine.scaleMasks[scale], sizeof(preparation.masks)) &&
    !memcmp(preparation.maskPresets, engine.scaleMaskPresets[scale], sizeof(preparation.maskPresets)) &&
    preparation.lookup == engine.chordLookup && preparation.lookupContext == engine.chordLookupContext &&
    preparation.randomOwner == engine.randomOwner && preparation.midiActive == owner.mode->midiTransportActive;
}
static boolean dsSurfaceOrderedFullPinned(void* raw) {
  DsOrderedFullPrepare& preparation = *(DsOrderedFullPrepare*)raw;
  return dsSurfaceOrderedOwnerCommitIntact(preparation.owner) && dsSurfaceOrderedSnapshotFullIntact(raw);
}
static DsParamCall dsSurfaceOrderedPrepareFull(void* raw) {
  DsOrderedFullPrepare& preparation = *(DsOrderedFullPrepare*)raw;
  DsSurfaceOrderedOwner& owner = *preparation.owner;
  if (!dsSurfaceOrderedOwnerCommitIntact(&owner) || !dsSurfaceOrderedSnapshotFullIntact(&preparation) ||
      owner.timeline.pending || owner.timeline.fenced ||
      owner.run.active || owner.clock.pending || owner.clock.tempoPending || !dsTimedClockValid(owner.clock) ||
      owner.clock.clock != &owner.mode->engine->runtime.clock || owner.clock.clock->lastMicros != owner.timeline.last ||
      !dsTouchCaptureAllowsClockHorizon(owner.clock, owner.timeline.last)) return DS_PARAM_ERROR;
  DsParamCall ready = dsGeneratorPrepareResetPinned(*owner.mode->engine, owner.background.session,
    owner.background.guard, preparation.reset, dsSurfaceOrderedFullPinned, &preparation);
  if (ready != DS_PARAM_READY) return ready;
  DsAsyncEngine& async = *owner.mode->asyncEngine;
  if (owner.mode->midiTransportActive && async.midiClockEnabled) {
    DsMidiResult stop = dsAsyncEngineStopMidiTransport(async);
    if (stop == DS_MIDI_BUSY) { preparation.reset.ready = false; return DS_PARAM_BUSY; }
    if (stop != DS_MIDI_ACCEPTED) return DS_PARAM_ERROR;
    owner.mode->midiTransportActive = false;
    owner.mode->directGeneratorMidiStopped = true;
  }
  return DS_PARAM_READY;
}

static_assert(sizeof(DsOrderedFullPrepare) <= sizeof(((DsOwnerGenerationScratch*)0)->bytes), "generation scratch too small");
static_assert(alignof(DsOrderedFullPrepare) <= alignof(DsOwnerGenerationScratch), "generation scratch alignment");

static __attribute__((noinline)) DsBackgroundGenerationResult dsSurfaceOrderedCommitFullWithScratch(
    DsSurfaceOrderedOwner& owner, DsGeneratorEvent& event, DsOrderedFullPrepare& preparation) {
  preparation.owner = &owner;
  if (!dsSurfaceOrderedSnapshotFull(&preparation)) { dsSurfaceOrderedOwnerFault(owner); return DS_BG_FAILED; }
  DsBackgroundGenerationResult applied = preparation.leaseOwner ?
    dsBackgroundGeneratorCommitTransactionBorrowed(owner.background, owner.timeline.last, event.maxBacklog,
      dsSurfaceOrderedOwnerCommitIntact, &owner, dsSurfaceOrderedPrepareFull, &preparation,
      preparation.leasedScratch->generationHarmony) :
    dsBackgroundGeneratorCommitTransaction(owner.background, owner.timeline.last,
      event.maxBacklog, dsSurfaceOrderedOwnerCommitIntact, &owner, dsSurfaceOrderedPrepareFull, &preparation);
  if (applied == DS_BG_APPLIED) {
    if (!preparation.reset.ready || dsGeneratorCommitPreparedReset(*owner.mode->engine, owner.background.session,
        owner.background.guard, preparation.reset) != DS_PARAM_READY) {
      dsSurfaceOrderedOwnerFault(owner); return DS_BG_FAILED;
    }
    if (owner.mode->directGeneratorMidiStopped) {
      if (!dsAsyncEngineScheduleMidiTransport(*owner.mode->asyncEngine, false, false)) {
        dsSurfaceOrderedOwnerFault(owner); return DS_BG_FAILED;
      }
      owner.mode->midiTransportActive = true; owner.mode->directGeneratorMidiStopped = false;
    }
  }
  return applied;
}

static __attribute__((noinline)) DsBackgroundGenerationResult dsSurfaceOrderedCommitFullLocal(
    DsSurfaceOrderedOwner& owner, DsGeneratorEvent& event) {
  DsOrderedFullPrepare preparation = {};
  return dsSurfaceOrderedCommitFullWithScratch(owner, event, preparation);
}

static DsBackgroundGenerationResult dsSurfaceOrderedCommitFull(void* raw, void* rawEvent) {
  DsSurfaceOrderedOwner& owner = *(DsSurfaceOrderedOwner*)raw;
  DsGeneratorEvent& event = *(DsGeneratorEvent*)rawEvent;
  DsModeOwner* modeOwner = owner.mode ? dsIntegrationRunnerOwnerForMode(*owner.mode) : NULL;
  if (!modeOwner) return dsSurfaceOrderedCommitFullLocal(owner, event);
  void* storage = dsModeOwnerBorrowGenerationScratch(*modeOwner);
  if (!storage) return DS_BG_READY;
  DsOrderedFullPrepare& preparation = *new (storage) DsOrderedFullPrepare{};
  preparation.leaseOwner = modeOwner;
  preparation.leasedScratch = modeOwner->scratch;
  modeOwner->generationScratchExecuting = true;
  DsBackgroundGenerationResult result = dsSurfaceOrderedCommitFullWithScratch(owner, event, preparation);
  modeOwner->generationScratchExecuting = false;
  if (!dsModeOwnerReleaseGenerationScratch(*modeOwner, storage)) {
    dsSurfaceOrderedOwnerFault(owner);
    return DS_BG_FAILED;
  }
  return result;
}

DsTimelineResult dsSurfaceOrderedOwnerService(DsSurfaceOrderedOwner& owner, uint32_t otherWatermark, boolean otherComplete) {
  if (!owner.active) return DS_TIMELINE_INVALID;
  if (owner.fault) return DS_TIMELINE_FAULT;
  if (owner.servicing) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
  boolean endingPulse = owner.mode && owner.mode->engine && owner.mode->asyncEngine &&
    owner.mode->engine->arrangementEnded && dsSurfacePlayback == DS_SURFACE_PLAYING &&
    owner.timeline.pending && owner.timeline.selectedSource.context == &owner.clock &&
    owner.mode->asyncEngine->runtime.continuation.active;
  if (!owner.mode || !owner.mode->engine || owner.mode->engine->runtime.fault ||
      (owner.mode->engine->runtime.notes.panic && !owner.endStage && !endingPulse) || !dsSurfaceActive() || dsSurfaceMode != owner.mode ||
      !owner.capture.active || dsTouchCaptureBinding != &owner.capture ||
      owner.capture.fault || owner.capture.replay != &owner.replay || owner.capture.timeline != &owner.timeline ||
      !owner.timeline.active || owner.timeline.fault || !dsTouchCaptureCompositionValid(owner.replay, owner.timeline) ||
      !owner.clock.active || owner.clock.fault || owner.run.fault) {
    dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
  }
  if (Device.serialMode || userFirmwareActive || controlModeActive) {
    dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
  }
  if (owner.background.active) {
    if (!dsSurfaceOrderedOwnerBackgroundIntact(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
    if (dsSurfacePlayback == DS_SURFACE_STOPPING || owner.endStage) {
      if (!dsSurfaceOrderedOwnerCancelBackground(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
    } else if (owner.background.status == DS_BG_PENDING) {
      owner.servicing = true;
      DsBackgroundGenerationResult background = dsBackgroundGeneratorService(owner.background);
      owner.servicing = false;
      if (owner.fault || !dsSurfaceOrderedOwnerBackgroundIntact(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
      if (background == DS_BG_FAILED) {
        if (!dsSurfaceOrderedOwnerCancelBackground(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
        owner.mode->rotationFeedback = DS_PANEL_ERROR;
      }
    }
  }
  if (!otherComplete) {
    if (owner.run.active || owner.ccPending) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
    return DS_TIMELINE_WAIT;
  }
  if (!owner.capture.scannerSealed) {
    if (owner.run.active || owner.ccPending) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
    return DS_TIMELINE_WAIT;
  }
  if (owner.endStage) {
    if ((uint32_t)(otherWatermark - owner.endTimestamp) > 0x7fffffffu ||
        (uint32_t)(owner.capture.scannerWatermark - owner.endTimestamp) > 0x7fffffffu) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
    owner.servicing = true;
    DsTimelineResult end = dsSurfaceOrderedOwnerEnd(owner);
    owner.servicing = false;
    if (end == DS_TIMELINE_FAULT) dsSurfaceOrderedOwnerFault(owner);
    return end;
  }
  if (owner.ccPending) {
    if (owner.run.active || owner.timeline.last != owner.ccTimestamp || Device.serialMode ||
        userFirmwareActive || controlModeActive ||
        (uint32_t)(otherWatermark - owner.ccTimestamp) > 0x7fffffffu ||
        (uint32_t)(owner.capture.scannerWatermark - owner.ccTimestamp) > 0x7fffffffu) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
    owner.servicing = true;
    boolean sent = dsEngineServiceCc(*owner.mode->engine, owner.ccTimestamp);
    owner.servicing = false;
    if (!sent) return DS_TIMELINE_WAIT;
    owner.ccPending = false;
    return DS_TIMELINE_READY;
  }
  if (owner.run.active) {
    if ((uint32_t)(otherWatermark - owner.run.target) > 0x7fffffffu) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
  }
  else {
    uint32_t scanner = owner.capture.scannerWatermark - owner.timeline.last;
    uint32_t other = otherWatermark - owner.timeline.last;
    if (scanner > 0x7fffffffu || other > 0x7fffffffu) return DS_TIMELINE_WAIT;
    uint32_t target = owner.timeline.last + (scanner < other ? scanner : other);
    if (!dsTimelineClockRunBegin(owner.run, owner.timeline, owner.clock, target)) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
  }
  owner.servicing = true;
  DsTimelineResult result = dsTimelineClockRunService(owner.run);
  owner.servicing = false;
  if (result == DS_TIMELINE_MORE && dsSurfacePlayback == DS_SURFACE_PLAYING &&
      owner.mode->engine->arrangementEnded && owner.mode->engine->runtime.notes.panic &&
      owner.timeline.selectedSource.context == &owner.clock && !owner.timeline.pending &&
      (!owner.mode->engine->virtualCv || owner.composition.pulse ||
       (owner.composition.deadline && owner.mode->asyncEngine->virtualClock &&
        owner.mode->asyncEngine->virtualClock->deadline == owner.composition.deadline))) {
    if (owner.composition.deadline && !dsSurfaceOrderedCaptureAbortRoutes(owner)) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
    owner.endTimestamp = owner.timeline.last; owner.endStage = 1;
    dsSurfaceBeginStop(*owner.mode);
  }
  if (result == DS_TIMELINE_MORE && dsSurfacePlayback == DS_SURFACE_STOPPING && !owner.endStage &&
      owner.mode->engine->runtime.notes.panic && owner.timeline.selectedSource.context == &owner.queue && !owner.timeline.pending) {
    if (owner.composition.deadline && !dsSurfaceOrderedCaptureAbortRoutes(owner)) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
    owner.endTimestamp = owner.timeline.last; owner.endStage = 1; owner.explicitStop = true;
  }
  if (owner.fault || result == DS_TIMELINE_INVALID || result == DS_TIMELINE_FAULT ||
      (result == DS_TIMELINE_READY && (!dsSurfaceOrderedAdvanceLfos(*owner.mode, owner.timeline.last) ||
       (owner.composition.pulse && !dsVirtualPulseAdvance(*owner.composition.pulse, owner.timeline.last))))) {
    dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
  }
  if (result == DS_TIMELINE_READY) {
    if (owner.background.active && owner.background.status == DS_BG_READY) {
      if (!dsSurfaceOrderedOwnerBackgroundIntact(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
      DsGeneratorEvent* event = owner.replay.backgroundEvent;
      DsGeneratorSong* song = owner.replay.backgroundSong;
      if (!dsGeneratorSongEqual(*song, owner.background.session.original)) {
        dsBackgroundGeneratorCancel(owner.background);
        owner.mode->rotationFeedback = DS_PANEL_ERROR;
      } else {
        boolean full = owner.mode->directGeneratorTarget == DS_TARGET_GENERATE && owner.background.song.internalClock;
        owner.servicing = true;
        DsBackgroundGenerationResult applied = full ? dsSurfaceOrderedCommitFull(&owner, event) :
          dsBackgroundGeneratorCommit(owner.background, owner.timeline.last, event->maxBacklog,
            dsSurfaceOrderedOwnerCommitIntact, &owner);
        owner.servicing = false;
        if (owner.fault || !dsSurfaceOrderedOwnerBackgroundIntact(owner)) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
        if (applied == DS_BG_APPLIED) { *song = owner.background.song; owner.mode->rotationFeedback = DS_PANEL_APPLIED; }
        else if (applied != DS_BG_READY) {
          if (owner.mode->directGeneratorMidiStopped) { dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT; }
          owner.mode->rotationFeedback = DS_PANEL_ERROR;
        }
      }
      if (!owner.background.active) {
        owner.replay.backgroundEvent = NULL; owner.replay.backgroundSong = NULL;
        owner.mode->directGeneratorPending = false; dsSurfaceDirty = true;
      }
    }
    if (Device.serialMode || userFirmwareActive || controlModeActive) {
      dsSurfaceOrderedOwnerFault(owner); return DS_TIMELINE_FAULT;
    }
    owner.ccTimestamp = owner.timeline.last;
    owner.servicing = true;
    boolean sent = dsEngineServiceCc(*owner.mode->engine, owner.ccTimestamp);
    owner.servicing = false;
    if (!sent) { owner.ccPending = true; return DS_TIMELINE_WAIT; }
  }
  return result;
}

static boolean dsSurfaceOrderedOwnerVirtualQuiet(const DsSurfaceOrderedOwner& owner) {
  const DsAsyncEngine& async = *owner.mode->asyncEngine;
  if (owner.composition.pulse) {
    const DsVirtualPulseSource& pulse = *owner.composition.pulse;
    const DsEngineEventAdapter* adapter = owner.composition.pulseAdapter;
    if (pulse.clearOwner) return false;
    if (!adapter ||
        adapter->engine != owner.mode->engine || adapter->pulseSource != &pulse || adapter->triggerPending ||
        adapter->pulseResume || adapter->engine->randomOwner || !pulse.bank ||
        !dsVirtualPulseBoundTo(pulse, *pulse.bank) || pulse.fault || pulse.servicing || pulse.reserved ||
        pulse.pending || pulse.delivered || pulse.highPending || pulse.quietMode || !midiQueueIsEmpty()) return false;
    for (byte i = 0; i < 4; ++i) {
      const DsVirtualCvCcRoute& route = pulse.bank->ccRoutes[i];
      if (pulse.bank->buses[i].pulseActive || pulse.bank->buses[i].voltage || pulse.bank->envelopeActive[i] ||
          pulse.bank->slews[i].active) return false;
      if (route.enabled && route.sent) {
        byte low;
        if (!dsVirtualCvCcValue(route, 0, low) || route.lastValue != low) return false;
      }
    }
    if (!owner.composition.deadline) return !async.virtualClock && !async.runtime.timelineDependent;
  }
  else if (owner.composition.pulseAdapter) return false;
  if (!owner.composition.deadline) return !async.virtualClock && !async.runtime.timelineDependent;
  const DsVirtualClockBus* bus = async.virtualClock;
  if (!bus || !bus->active || bus->fault || bus->engineOwner != &async ||
      async.runtime.timelineDependent != bus || bus->deadline != owner.composition.deadline ||
      bus->servicing || bus->operation.queue || bus->highEdgePending || !bus->bus ||
      bus->bus->voltage || bus->bus->pulseActive || !bus->deadline->active || bus->deadline->fault ||
      bus->deadline->reserved || bus->deadline->phase || !bus->deadline->queue ||
      !bus->deadline->queue->active || bus->deadline->queue->fault || bus->deadline->queue->busy ||
      bus->deadline->queue->draining || bus->deadline->queue->count) return false;
  if (bus->ccSink && (!bus->ccSink->active || bus->ccSink->owner != bus || bus->ccSink->pending || bus->ccSink->high)) return false;
  const DsVirtualCvBank* bank = owner.mode->engine->virtualCv;
  if (!bank || bank->owner != owner.mode->engine || bus->bus != &bank->buses[3] || !midiQueueIsEmpty()) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsVirtualCvCcRoute& route = bank->ccRoutes[i];
    if (bank->buses[i].voltage || bank->buses[i].pulseActive || bank->envelopeActive[i] || bank->slews[i].active) return false;
    if (route.enabled && route.sent) { byte low; if (!dsVirtualCvCcValue(route, 0, low) || route.lastValue != low) return false; }
  }
  return true;
}

boolean dsSurfaceOrderedOwnerClose(DsSurfaceOrderedOwner& owner) {
  if (!owner.active || owner.servicing || owner.fault || owner.background.active || owner.abortStage || owner.endStage ||
      owner.endClear.active || owner.endClear.fault || owner.endClock.active || owner.endClock.fault ||
      owner.endBank.active || owner.endBank.fault || !owner.mode || !dsSurfaceActive() ||
      dsSurfaceMode != owner.mode || dsSurfacePlayback != DS_SURFACE_STOPPED || dsSurfaceRuntimeBusy() ||
      owner.mode->engine->runtime.lattice.enabled || owner.mode->engine->runtime.lattice.pulsing ||
      owner.mode->engine->runtime.notes.activeCount || owner.mode->engine->runtime.notes.panic ||
      (owner.mode->engine->virtualNotes && (owner.mode->engine->virtualNotes->activeCount || owner.mode->engine->virtualNotes->panic)) ||
      owner.ccPending || owner.run.active || owner.run.servicing || owner.run.fault || !owner.timeline.active || owner.timeline.fault ||
      owner.timeline.servicing || owner.timeline.pending || owner.timeline.fenced ||
      !owner.capture.active || owner.capture.fault || owner.capture.servicing || dsTouchCaptureBinding != &owner.capture ||
      !dsTouchCaptureCompositionValid(owner.replay, owner.timeline) || !owner.queue.active || owner.queue.fault ||
      !dsTouchQueueValid(owner.queue) || owner.queue.count || owner.queue.stopPending || owner.queue.serial == UINT64_MAX ||
      !owner.replay.active || owner.replay.fault || owner.replay.servicing || owner.replay.pause.active ||
      !owner.start.completed || owner.start.dispatched || owner.start.stopPending || owner.start.resetStage ||
      !dsQuarterResumeValid(owner.quarter) || owner.quarter.fault || owner.quarter.scheduled || owner.quarter.held ||
      !dsTimedClockValid(owner.clock) || owner.clock.fault || owner.clock.pending || owner.clock.tempoPending ||
      !owner.runtime.active || owner.runtime.runtime != &owner.mode->asyncEngine->runtime ||
      owner.runtime.runtime->servicing || owner.runtime.runtime->continuation.active ||
      !dsSurfaceOrderedOwnerVirtualQuiet(owner) || owner.mode->panel->stripActive || owner.mode->panel->infoHeld) return false;
  for (byte i = 0; i < 25; ++i) if (owner.capture.held[i]) return false;
  for (byte i = 0; i < 4; ++i) if (owner.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (owner.mode->grid->owner[i]) return false;
  owner.servicing = true;
  boolean ok = dsSurfaceOrderedOwnerUnwind(owner);
  owner.servicing = false;
  if (!ok) dsSurfaceOrderedOwnerFault(owner);
  return ok;
}

DsTimelineResult dsSurfaceOrderedOwnerAbort(DsSurfaceOrderedOwner& owner, boolean producersStopped) {
  if (!owner.active || !owner.mode || !owner.mode->engine || !owner.mode->asyncEngine ||
      !owner.mode->panel || !owner.mode->grid || (!owner.fault && !owner.capture.fault))
    return DS_TIMELINE_INVALID;
  if (!producersStopped) return DS_TIMELINE_WAIT;
  if (owner.servicing || dsSurfaceRuntimeBusy() || owner.timeline.servicing || owner.replay.servicing ||
      owner.capture.servicing || owner.mode->asyncEngine->runtime.servicing ||
      owner.mode->asyncEngine->runtime.continuation.servicing) return DS_TIMELINE_WAIT;
  if (dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE || dsSurfaceMode != owner.mode ||
      owner.mode->engine != &dsWorkspaceArena.dreamsequence.engine ||
      owner.mode->panel != &dsWorkspaceArena.dreamsequence.panel ||
      owner.mode->grid != &dsWorkspaceArena.dreamsequence.grid || owner.abortStage > 4)
    return DS_TIMELINE_FAULT;
  owner.servicing = true;
  if (!owner.abortStage) {
    if (!dsSurfaceOrderedOwnerCancelBackground(owner)) { owner.servicing = false; return DS_TIMELINE_FAULT; }
    owner.fault = true;
    owner.abortMicros = micros();
    if (owner.timeline.active && !dsTimelineAbort(owner.timeline)) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    dsAsyncRuntimeAbort(owner.mode->asyncEngine->runtime);
    if (owner.composition.pulseAdapter) dsEngineEventCancel(owner.composition.pulseAdapter);
    owner.abortStage = 1;
  }
  else if (owner.abortStage == 1) {
    if ((owner.replay.pause.active && !dsTouchReplayCancelPendingPause(owner.replay)) ||
        ((owner.start.stopPending || owner.start.resetStage) &&
         !dsTouchReplayCancelPendingResumePause(owner.replay)) ||
        (owner.queue.active && !dsTouchQueueAbort(owner.queue))) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    owner.abortStage = 2;
  }
  else if (owner.abortStage == 2) {
    dsModeQuarantineSurfaceTouches();
    if (owner.capture.active && !dsTouchCaptureAbort(owner.capture, true)) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    dsGridCancel(*owner.mode->grid);
    memset(owner.mode->panel->held, 0, sizeof(owner.mode->panel->held));
    owner.mode->panel->stripActive = owner.mode->panel->infoHeld = false;
    if ((owner.replay.start && !dsTouchReplayDetachResumeAfterAbort(owner.replay)) ||
        (owner.start.active && !dsSurfaceOrderedResumeAbort(owner.start)) ||
        (owner.replay.active && !dsTouchReplayAbort(owner.replay)) ||
        (owner.beat.active && !dsSystemBeatClose(owner.beat))) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    owner.abortStage = 3;
  }
  else if (owner.abortStage == 3) {
    DsAsyncEngine& engine = *owner.mode->asyncEngine;
    DsEngine& musical = *owner.mode->engine;
    if (musical.virtualCv && musical.virtualCv->owner != &musical) { owner.servicing = false; return DS_TIMELINE_FAULT; }
    if (owner.mode->midiTransportActive) {
      DsMidiResult stopped = dsAsyncEngineStopMidiTransport(engine);
      if (stopped == DS_MIDI_BUSY) { owner.servicing = false; return DS_TIMELINE_WAIT; }
      if (stopped != DS_MIDI_ACCEPTED) { owner.servicing = false; return DS_TIMELINE_FAULT; }
      owner.mode->midiTransportActive = false; owner.mode->midiStopPending = false;
    }
    if (owner.endBank.active) {
      DsTimelineDispatch quiet = dsVirtualBankClearAbortPoll(owner.endBank, true);
      if (quiet != DS_TIMELINE_ACCEPTED) {
        owner.servicing = false;
        return quiet == DS_TIMELINE_PENDING ? DS_TIMELINE_WAIT : DS_TIMELINE_FAULT;
      }
      owner.abortBankDone = true;
    }
    if (owner.endClock.active && !dsVirtualClockStopCancel(owner.endClock, true)) {
      owner.servicing = false; return DS_TIMELINE_FAULT;
    }
    if (owner.composition.pulse) {
      DsVirtualPulseSource& pulse = *owner.composition.pulse;
      DsEngineEventAdapter* adapter = owner.composition.pulseAdapter;
      if (!adapter || adapter->engine != owner.mode->engine || adapter->pulseSource != &pulse ||
          adapter->triggerPending || adapter->pulseResume || adapter->engine->randomOwner) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      if (pulse.clearOwner && !dsVirtualPulseClearCancel(*(DsVirtualPulseClearTask*)pulse.clearOwner, true)) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      if (owner.abortRoutesReady && !pulse.quietMode) {
        for (byte i = 0; i < 4; ++i) pulse.routes[i] = owner.abortRoutes[i];
        pulse.reservedBank = pulse.bank; pulse.quietTimestamp = owner.abortMicros;
        pulse.quietNext = pulse.quietSent = 0; pulse.quietMode = 1; pulse.scratchPinnedQuiet = true;
      }
      DsTimelineDispatch quiet = dsVirtualPulseQuietCc(pulse, owner.abortMicros, true);
      if (quiet != DS_TIMELINE_ACCEPTED) {
        owner.servicing = false;
        return quiet == DS_TIMELINE_PENDING ? DS_TIMELINE_WAIT : DS_TIMELINE_FAULT;
      }
      if (!midiQueueIsEmpty()) { owner.servicing = false; return DS_TIMELINE_WAIT; }
      // The physical lows are admitted and drained. Do not expose the stale
      // high pulse or running envelopes after releasing the bank fence.
      for (byte i = 0; i < 4; ++i) {
        dsVirtualCvBusSet(pulse.bank->buses[i], 0);
        pulse.bank->envelopeActive[i] = false;
        pulse.bank->slews[i].active = false;
      }
      if (!dsVirtualPulseAbort(pulse, true, true) || !dsEngineEventUnbindPulseSource(*adapter)) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      owner.composition.pulse = NULL; owner.composition.pulseAdapter = NULL; owner.abortBankDone = true;
    } else if (owner.composition.pulseAdapter) {
      owner.servicing = false; return DS_TIMELINE_FAULT;
    }
    if (engine.runtime.timelineDependent || engine.virtualClock) {
      if (!engine.virtualClock || engine.runtime.timelineDependent != engine.virtualClock) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      DsTimelineDispatch result = dsAsyncEngineQuietAbortedClock(engine, owner.abortMicros);
      if (result != DS_TIMELINE_ACCEPTED) {
        owner.servicing = false;
        return result == DS_TIMELINE_PENDING ? DS_TIMELINE_WAIT : DS_TIMELINE_FAULT;
      }
    }
    if (owner.composition.deadline && owner.composition.deadline->active &&
        !dsVirtualDeadlineAbort(*owner.composition.deadline)) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    owner.composition.deadline = NULL;
    if (dsNoteRouterOwns(musical.runtime.notes)) {
      DsNoteRequestRouter* router = dsNoteRouterCurrent;
      DsAsyncNoteBridge* bridge = engine.runtime.noteBridge;
      if (!musical.virtualNotes || router->physical != &musical.runtime.notes ||
          router->virtualNotes != musical.virtualNotes || router->bank != musical.virtualCv ||
          !bridge || bridge->owner != &engine.runtime) { owner.servicing = false; return DS_TIMELINE_FAULT; }
      DsSurfaceOrderedNotePin pin = {&owner, owner.mode, &musical, &engine, router, bridge,
                                     musical.virtualNotes, musical.virtualCv, owner.abortMicros, 3, true};
      if (bridge->abortPending) {
        DsLatticeAsyncResult result = dsAsyncNoteBridgeAbortServiceGuarded(*bridge, dsSurfaceOrderedNoteGuard, &pin);
        if (!dsSurfaceOrderedNotePinned(pin)) { owner.servicing = false; return DS_TIMELINE_FAULT; }
        if (result == DS_LATTICE_ASYNC_PENDING) { owner.servicing = false; return DS_TIMELINE_WAIT; }
        if (result != DS_LATTICE_ASYNC_READY) { owner.servicing = false; return DS_TIMELINE_FAULT; }
      }
      if (!bridge->abortComplete || dsNoteRouterCurrent != router || engine.runtime.noteBridge != bridge) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      DsNoteDrainResult result = dsNoteRouterDrainGuarded(*router, pin.timestamp, dsSurfaceOrderedNoteGuard, &pin);
      if (!dsSurfaceOrderedNotePinned(pin)) { owner.servicing = false; return DS_TIMELINE_FAULT; }
      if (result == DS_NOTE_DRAIN_WAIT) { owner.servicing = false; return DS_TIMELINE_WAIT; }
      if (result != DS_NOTE_DRAIN_READY || dsNoteRouterCurrent != router || engine.runtime.noteBridge != bridge ||
          (musical.runtime.notes.panic && !dsMidiEndPanic(musical.runtime.notes)) ||
          (musical.virtualNotes->panic && !dsMidiEndPanic(*musical.virtualNotes))) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
    } else {
      if (musical.virtualNotes && dsNoteRouterOwns(*musical.virtualNotes)) { owner.servicing = false; return DS_TIMELINE_FAULT; }
      if (musical.runtime.notes.activeCount && !musical.runtime.notes.panic) dsMidiBeginPanic(musical.runtime.notes);
      if (musical.virtualNotes && musical.virtualNotes->activeCount && !musical.virtualNotes->panic) dsMidiBeginPanic(*musical.virtualNotes);
      if (musical.runtime.notes.panic &&
          (!dsMidiServiceNotes(musical.runtime.notes, 256) || musical.runtime.notes.activeCount)) {
        owner.servicing = false; return DS_TIMELINE_WAIT;
      }
      if (musical.virtualNotes && musical.virtualNotes->activeCount) {
        if (!musical.virtualCv || !musical.virtualNotes->panic ||
            !dsVirtualCvNotesService(*musical.virtualNotes, *musical.virtualCv, 256, owner.abortMicros)) {
          owner.servicing = false; return DS_TIMELINE_FAULT;
        }
        if (musical.virtualNotes->activeCount) { owner.servicing = false; return DS_TIMELINE_WAIT; }
      }
    }
    if (owner.mode->engine->virtualCv && !owner.abortBankDone) {
      if (!dsVirtualBankClearAbortBegin(owner.endBank, *owner.mode->engine->virtualCv,
          owner.abortRoutesReady ? owner.abortRoutes : NULL, owner.abortMicros, true)) {
        owner.servicing = false; return DS_TIMELINE_FAULT;
      }
      owner.servicing = false; return DS_TIMELINE_MORE;
    }
    owner.abortStage = 4;
  }
  else {
    if ((owner.runtime.active && !dsTimelineRuntimeAbort(owner.runtime)) ||
        (owner.run.active && !dsTimelineClockRunAbort(owner.run))) {
      owner.servicing = false; return DS_TIMELINE_WAIT;
    }
    owner.active = false; owner.mode = NULL; owner.abortStage = owner.endStage = 0; owner.ccPending = false; owner.servicing = false;
    return DS_TIMELINE_READY;
  }
  owner.servicing = false;
  return DS_TIMELINE_MORE;
}

// Experimental stopped checkpoint. All inputs and slot storage remain exclusively owned by the caller.
boolean dsOrderedCheckpointBegin(DsOrderedCheckpoint& task, DsModeOwner& modeOwner, DsSurfaceOrderedOwner& ordered) {
  if (task.status != DS_ORDERED_CHECKPOINT_IDLE || task.servicing || !modeOwner.installed ||
      modeOwner.status != DS_OWNER_ACTIVE || !modeOwner.mode || !ordered.active || ordered.fault || ordered.servicing ||
      ordered.mode != modeOwner.mode || !dsSurfaceActive() || dsSurfaceMode != modeOwner.mode ||
      (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PLAYING && dsSurfacePlayback != DS_SURFACE_PAUSED) ||
      (!!ordered.composition.pulse != !!ordered.composition.pulseAdapter) ||
      (ordered.composition.deadline && (!modeOwner.mode->asyncEngine ||
       !modeOwner.mode->asyncEngine->virtualClock || modeOwner.mode->asyncEngine->virtualClock->deadline != ordered.composition.deadline)) ||
      !ordered.clock.queue.slots || !ordered.queue.slots ||
      !ordered.clock.queue.capacity || !ordered.queue.capacity || !ordered.clock.maxBacklog || !ordered.runtime.stageBudget ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || dsStoreOverlaps(&task, sizeof(task), &ordered, sizeof(ordered)) ||
      dsStoreOverlaps(&task, sizeof(task), &modeOwner, sizeof(modeOwner)) ||
      dsStoreOverlaps(&task, sizeof(task), modeOwner.mode, sizeof(*modeOwner.mode)) ||
      dsStoreOverlaps(&task, sizeof(task), ordered.clock.queue.slots,
                      (size_t)ordered.clock.queue.capacity * sizeof(*ordered.clock.queue.slots)) ||
      dsStoreOverlaps(&task, sizeof(task), ordered.queue.slots,
                      (size_t)ordered.queue.capacity * sizeof(*ordered.queue.slots))) return false;
  DsPulseTimeInterval* clockSlots = ordered.clock.queue.slots; DsTouchEvent* touchSlots = ordered.queue.slots;
  DsVirtualPulseSource* pulse = ordered.composition.pulse; DsEngineEventAdapter* pulseAdapter = ordered.composition.pulseAdapter;
  DsVirtualClockBus* virtualClock = ordered.composition.deadline ? modeOwner.mode->asyncEngine->virtualClock : NULL;
  if ((virtualClock && dsStoreOverlaps(&task, sizeof(task), virtualClock, sizeof(*virtualClock))) ||
      (pulse && dsStoreOverlaps(&task, sizeof(task), pulse, sizeof(*pulse))) ||
      (pulseAdapter && dsStoreOverlaps(&task, sizeof(task), pulseAdapter, sizeof(*pulseAdapter)))) return false;
  uint16_t clockCapacity = ordered.clock.queue.capacity, touchCapacity = ordered.queue.capacity;
  uint16_t maxBacklog = ordered.clock.maxBacklog; byte stageBudget = ordered.runtime.stageBudget;
  if (!dsModeOwnerRequestCheckpoint(modeOwner)) return false;
  task.modeOwner = &modeOwner; task.ordered = &ordered; task.clockSlots = clockSlots; task.touchSlots = touchSlots;
  task.pulse = pulse; task.pulseAdapter = pulseAdapter; task.virtualClock = virtualClock;
  task.clockCapacity = clockCapacity; task.touchCapacity = touchCapacity; task.maxBacklog = maxBacklog;
  task.stageBudget = stageBudget; task.detached = false; task.recovering = false; task.status = DS_ORDERED_CHECKPOINT_WAIT; return true;
}

DsOrderedCheckpointStatus dsOrderedCheckpointService(DsOrderedCheckpoint& task, uint32_t now,
    uint16_t budget, boolean outputDelivered, boolean producersStopped) {
  if (task.status != DS_ORDERED_CHECKPOINT_WAIT) return task.status;
  if (task.servicing || !task.modeOwner || !task.ordered || !budget || budget > 512) {
    task.status = DS_ORDERED_CHECKPOINT_FAILED; return task.status;
  }
  if (!producersStopped) return task.status;
  task.servicing = true;
  DsModeOwner& modeOwner = *task.modeOwner; DsSurfaceOrderedOwner& ordered = *task.ordered;
  if (!task.detached) {
    if (modeOwner.status != DS_OWNER_STOPPING || !ordered.active || ordered.mode != modeOwner.mode || ordered.fault) {
      task.status = DS_ORDERED_CHECKPOINT_FAILED;
    } else if (dsSurfacePlayback != DS_SURFACE_STOPPED || ordered.run.active || ordered.queue.count ||
               ordered.queue.stopPending || ordered.timeline.pending) {
      if (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_STOPPING &&
          !ordered.queue.stopPending && !dsSurfaceRequestStop()) task.status = DS_ORDERED_CHECKPOINT_FAILED;
      else if (ordered.capture.scannerSealed) {
        DsTimelineResult result = dsSurfaceOrderedOwnerService(ordered, now, true);
        if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) task.status = DS_ORDERED_CHECKPOINT_FAILED;
      }
    } else if (outputDelivered && dsSurfaceOrderedOwnerClose(ordered)) task.detached = true;
  } else if (modeOwner.status == DS_OWNER_STOPPING || modeOwner.status == DS_OWNER_SAVING ||
             (task.recovering && modeOwner.status == DS_OWNER_RECOVERING)) {
    dsModeOwnerService(modeOwner, now, budget, outputDelivered, true);
  } else if (task.recovering && modeOwner.status == DS_OWNER_SAVE_FAILED && modeOwner.recoveryVerified && modeOwner.recoveryScan) {
    if (dsModeOwnerAdoptVerifiedSave(modeOwner, *modeOwner.recoveryScan, true)) task.recovering = false;
    else if (dsModeOwnerRestorePreviousRoot(modeOwner, *modeOwner.recoveryScan, true)) {
      task.recovering = false;
      if (!dsModeOwnerRetrySave(modeOwner, true)) task.status = DS_ORDERED_CHECKPOINT_FAILED;
    } else task.status = DS_ORDERED_CHECKPOINT_FAILED;
  } else if (modeOwner.status == DS_OWNER_ACTIVE && !modeOwner.checkpoint && dsSurfaceActive() &&
             dsSurfaceMode == modeOwner.mode) {
    if (!dsSurfaceOrderedOwnerAttach(ordered, *modeOwner.mode, task.clockSlots, task.clockCapacity,
                                     task.touchSlots, task.touchCapacity, task.maxBacklog, task.stageBudget))
      task.status = DS_ORDERED_CHECKPOINT_FAILED;
    else if (task.virtualClock &&
             (!dsVirtualClockBusRebaseDetached(*task.virtualClock, ordered.timeline.last, true) ||
              !dsSurfaceOrderedOwnerAttachVirtualClock(ordered, *task.virtualClock, true)))
      task.status = DS_ORDERED_CHECKPOINT_FAILED;
    else if (task.pulse && !dsSurfaceOrderedOwnerAttachVirtualPulse(ordered, *task.pulse, *task.pulseAdapter, true))
      task.status = DS_ORDERED_CHECKPOINT_FAILED;
    else task.status = DS_ORDERED_CHECKPOINT_DONE;
  } else task.status = DS_ORDERED_CHECKPOINT_FAILED;
  if (task.status == DS_ORDERED_CHECKPOINT_FAILED) task.recovering = false;
  if (task.status == DS_ORDERED_CHECKPOINT_FAILED && dsSurfaceActive() && dsSurfaceMode == modeOwner.mode) {
    if (ordered.active && ordered.mode == modeOwner.mode) {
      if (!ordered.fault) dsSurfaceOrderedOwnerFault(ordered);
    } else {
      modeOwner.mode->phase = DS_MODE_FAULT;
      dsRuntimeBeginPanic(modeOwner.mode->engine->runtime);
      if (modeOwner.mode->engine->virtualNotes) dsMidiBeginPanic(*modeOwner.mode->engine->virtualNotes);
    }
  }
  task.servicing = false; return task.status;
}

// Retry is only allowed before an attempted root publication; ambiguous commits require recovery.
boolean dsOrderedCheckpointRetryBeforePublication(DsOrderedCheckpoint& task, boolean outputDelivered, boolean producersStopped) {
  if (task.status != DS_ORDERED_CHECKPOINT_FAILED || task.servicing || !task.detached ||
      !outputDelivered || !producersStopped || !task.modeOwner || !task.ordered || task.ordered->active ||
      task.modeOwner->status != DS_OWNER_SAVE_FAILED || !task.modeOwner->save || task.modeOwner->save->liveRootAttempted)
    return false;
  task.servicing = true;
  boolean started = dsModeOwnerRetrySave(*task.modeOwner, true);
  task.servicing = false;
  if (!started) return false;
  task.recovering = false; task.status = DS_ORDERED_CHECKPOINT_WAIT; return true;
}

// An attempted root publication is inspected before accepting or retrying it.
boolean dsOrderedCheckpointBeginRecovery(DsOrderedCheckpoint& task, boolean outputDelivered, boolean producersStopped) {
  if (task.status != DS_ORDERED_CHECKPOINT_FAILED || task.servicing || !task.detached || task.recovering ||
      !outputDelivered || !producersStopped || !task.modeOwner || !task.ordered || task.ordered->active ||
      task.modeOwner->status != DS_OWNER_SAVE_FAILED || !task.modeOwner->save || !task.modeOwner->save->liveRootAttempted)
    return false;
  task.servicing = true;
  boolean started = dsModeOwnerBeginRecovery(*task.modeOwner, true);
  task.servicing = false;
  if (!started) return false;
  task.recovering = true; task.status = DS_ORDERED_CHECKPOINT_WAIT; return true;
}

// Experimental ordered mode exit. The caller retains and exclusively services
// both owners and fences all other producers until terminal status.
boolean dsOrderedExitBegin(DsOrderedExit& task, DsModeOwner& modeOwner, DsSurfaceOrderedOwner& ordered) {
  if (task.status != DS_ORDERED_EXIT_IDLE || task.servicing) return false;
  task.prompted = false;
  if (!modeOwner.installed ||
      modeOwner.status != DS_OWNER_ACTIVE || !modeOwner.mode ||
      !ordered.active || ordered.fault || ordered.servicing ||
      ordered.mode != modeOwner.mode || !dsSurfaceActive() || dsSurfaceMode != modeOwner.mode ||
      (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PLAYING && dsSurfacePlayback != DS_SURFACE_PAUSED) ||
      !ordered.clock.queue.slots || !ordered.queue.slots || !ordered.clock.queue.capacity || !ordered.queue.capacity ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || dsStoreOverlaps(&task, sizeof(task), &ordered, sizeof(ordered)) ||
      dsStoreOverlaps(&task, sizeof(task), &modeOwner, sizeof(modeOwner)) ||
      dsStoreOverlaps(&task, sizeof(task), modeOwner.mode, sizeof(*modeOwner.mode)) ||
      dsStoreOverlaps(&task, sizeof(task), ordered.clock.queue.slots,
                      (size_t)ordered.clock.queue.capacity * sizeof(*ordered.clock.queue.slots)) ||
      dsStoreOverlaps(&task, sizeof(task), ordered.queue.slots,
                      (size_t)ordered.queue.capacity * sizeof(*ordered.queue.slots))) return false;
  if (dsModeMasksDirty(*modeOwner.mode)) {
    DsMode& mode = *modeOwner.mode;
    if (!ordered.queue.count && !ordered.queue.stopPending && !ordered.timeline.pending &&
        mode.phase == DS_MODE_ACTIVE && !mode.storageFence && !mode.midiInputQueue.servicing &&
        !mode.midiTimelineServicing && mode.engine && mode.grid && mode.panel) {
      dsModeRequestExit(mode);
      task.prompted = true;
    }
    return false;
  }
  DsPulseTimeInterval* clockSlots = ordered.clock.queue.slots; DsTouchEvent* touchSlots = ordered.queue.slots;
  DsVirtualPulseSource* pulse = ordered.composition.pulse; DsEngineEventAdapter* pulseAdapter = ordered.composition.pulseAdapter;
  DsVirtualClockBus* virtualClock = ordered.composition.deadline && modeOwner.mode->asyncEngine ? modeOwner.mode->asyncEngine->virtualClock : NULL;
  if (!!pulse != !!pulseAdapter || (ordered.composition.deadline && !virtualClock) ||
      !ordered.clock.maxBacklog || !ordered.runtime.stageBudget ||
      (pulse && dsStoreOverlaps(&task, sizeof(task), pulse, sizeof(*pulse))) ||
      (pulseAdapter && dsStoreOverlaps(&task, sizeof(task), pulseAdapter, sizeof(*pulseAdapter))) ||
      (virtualClock && dsStoreOverlaps(&task, sizeof(task), virtualClock, sizeof(*virtualClock)))) return false;
  if (!dsModeOwnerRequestExit(modeOwner)) return false;
  task.clockSlots = clockSlots; task.touchSlots = touchSlots; task.pulse = pulse; task.pulseAdapter = pulseAdapter;
  task.virtualClock = virtualClock; task.clockCapacity = ordered.clock.queue.capacity;
  task.touchCapacity = ordered.queue.capacity; task.maxBacklog = ordered.clock.maxBacklog; task.stageBudget = ordered.runtime.stageBudget;
  task.modeOwner = &modeOwner; task.ordered = &ordered; task.detached = false;
  task.status = DS_ORDERED_EXIT_WAIT; return true;
}
DsOrderedExitStatus dsOrderedExitService(DsOrderedExit& task, uint32_t now, uint16_t budget,
                                          boolean outputDelivered, boolean producersStopped) {
  if (task.status != DS_ORDERED_EXIT_WAIT) return task.status;
  if (task.servicing || !task.modeOwner || !task.ordered || !budget || budget > 512) {
    task.status = DS_ORDERED_EXIT_FAILED; return task.status;
  }
  if (!producersStopped) return task.status;
  task.servicing = true;
  DsModeOwner& modeOwner = *task.modeOwner; DsSurfaceOrderedOwner& ordered = *task.ordered;
  if (!task.detached) {
    if (modeOwner.status != DS_OWNER_STOPPING || !ordered.active || ordered.mode != modeOwner.mode || ordered.fault)
      task.status = DS_ORDERED_EXIT_FAILED;
    else if (dsSurfacePlayback != DS_SURFACE_STOPPED || ordered.run.active || ordered.queue.count ||
             ordered.queue.stopPending || ordered.timeline.pending) {
      if (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_STOPPING &&
          !ordered.queue.stopPending && !dsSurfaceRequestStop()) task.status = DS_ORDERED_EXIT_FAILED;
      else if (ordered.capture.scannerSealed) {
        DsTimelineResult result = dsSurfaceOrderedOwnerService(ordered, now, true);
        if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) task.status = DS_ORDERED_EXIT_FAILED;
      }
    } else if (outputDelivered && dsSurfaceOrderedOwnerClose(ordered)) task.detached = true;
  } else if (modeOwner.status == DS_OWNER_IDLE) task.status = DS_ORDERED_EXIT_DONE;
  else if (modeOwner.status == DS_OWNER_FAILED || modeOwner.status == DS_OWNER_SAVE_FAILED) task.status = DS_ORDERED_EXIT_FAILED;
  else dsModeOwnerService(modeOwner, now, budget, outputDelivered, true);
  if (task.status == DS_ORDERED_EXIT_FAILED && ordered.active && !ordered.fault) dsSurfaceOrderedOwnerFault(ordered);
  task.servicing = false; return task.status;
}
