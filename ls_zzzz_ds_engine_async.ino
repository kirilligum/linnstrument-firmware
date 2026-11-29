/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

void dsAsyncEngineCancel(void* raw) {
  DsAsyncEngine& task = *(DsAsyncEngine*)raw;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (task.virtualClock && (!task.virtualClock->active || dsVirtualClockBusAbort(*task.virtualClock))) {
    task.virtualClock->engineOwner = NULL;
    task.virtualClock = NULL;
    task.runtime.timelineDependent = NULL;
  }
#endif
  dsEventAsyncCancel(task.events);
  task.awaitingEvents = false;
  task.awaitingChord = false;
  task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
}

DsLatticeAsyncResult dsAsyncEngineAdvanceChord(DsAsyncEngine& task, boolean selectionPrepared) {
  DsChordAdvanceResult result = dsEngineAdvanceChordAttempt(*task.engine, selectionPrepared);
  if (result == DS_CHORD_ADVANCE_BUSY) {
    task.awaitingChord = true;
    task.chordSelectionPrepared = selectionPrepared;
    return DS_LATTICE_ASYNC_PENDING;
  }
  task.awaitingChord = false;
  return result == DS_CHORD_ADVANCE_DONE ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
}

DsLatticeAsyncResult dsAsyncEngineFinishEvents(DsAsyncEngine& task) {
  DsEventAsyncStatus status = dsEventAsyncService(task.events, *task.engine, task.eventBudget);
  if (status == DS_EVENT_ASYNC_RUNNING) return DS_LATTICE_ASYNC_PENDING;
  task.awaitingEvents = false;
  if (status != DS_EVENT_ASYNC_DONE) return DS_LATTICE_ASYNC_ERROR;
  if (task.afterChordEvents) return dsAsyncEngineAdvanceChord(task, true);
  return DS_LATTICE_ASYNC_READY;
}

DsLatticeAsyncResult dsAsyncEngineDispatch(void* raw, DsLattice& lattice, DsLatticePart part,
                                           boolean pre, uint64_t transport, boolean resume) {
  DsAsyncEngine& task = *(DsAsyncEngine*)raw;
  DsEngine& engine = *task.engine;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  if (!pre && part == DS_LATTICE_CROW_CLOCK && task.virtualClock) {
    if (engine.crowOutputMode[3] < 1 || engine.crowOutputMode[3] > 5) return DS_LATTICE_ASYNC_ERROR;
    if (!resume && engine.crowOutputMode[3] != 5)
      return dsEngineDispatchPart(engine, lattice, part, pre, transport) ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
    DsTimedClock* clock = task.runtime.timelineClock;
    boolean available = false; uint32_t timestamp = 0; uint64_t token = 0;
    if (!task.runtime.timelineOwned || !task.runtime.servicing || !clock ||
        dsTimedClockPeek(*clock, available, timestamp, token) != DS_TIMED_CLOCK_READY ||
        !available || timestamp != engine.serviceMicros) return DS_LATTICE_ASYNC_ERROR;
    if (!resume) {
      DsSprocket& sprocket = lattice.parts[DS_LATTICE_CROW_CLOCK];
      uint32_t duration = 0;
      if (dsVirtualClockBusAdvance(*task.virtualClock, timestamp) != DS_VCLOCK_BUS_READY ||
          !dsVirtualCvClockPulseDuration(engine.runtime.clock.tempo, sprocket.division,
                                        sprocket.swing, sprocket.downbeat, duration) ||
          dsVirtualClockBusBeginHigh(*task.virtualClock, timestamp, duration) != DS_VCLOCK_BUS_PENDING)
        return DS_LATTICE_ASYNC_ERROR;
    }
    DsVirtualClockBusResult result = dsVirtualClockBusPoll(*task.virtualClock);
    if (result == DS_VCLOCK_BUS_PENDING) return DS_LATTICE_ASYNC_PENDING;
    if (result != DS_VCLOCK_BUS_READY) return DS_LATTICE_ASYNC_ERROR;
    return dsEngineDispatchPart(engine, lattice, part, pre, transport) ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
  }
#endif
  if (!pre && part == DS_LATTICE_CROW_CLOCK && engine.virtualCv && engine.crowOutputMode[3] == 5 &&
      !engine.transportSeeking && !task.runtime.timelineOwned) {
    const DsSprocket& sprocket = lattice.parts[DS_LATTICE_CROW_CLOCK];
    const uint32_t duty = (uint32_t)sprocket.division *
      (sprocket.downbeat ? 100 - sprocket.swing : sprocket.swing);
    const uint32_t duration = ((uint64_t)engine.runtime.clock.beatMicros * duty + 2400) / 4800;
    DsMidiResult result = dsVirtualCvClockPulse(*engine.virtualCv, engine.serviceMicros, duration);
    if (result == DS_MIDI_BUSY) return DS_LATTICE_ASYNC_PENDING;
    if (result != DS_MIDI_ACCEPTED) return DS_LATTICE_ASYNC_ERROR;
    return dsEngineDispatchPart(engine, lattice, part, pre, transport) ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
  }
  if (part == DS_LATTICE_NOTES && !pre && engine.runtime.notes.order) {
    DsMidiOrder& order = *engine.runtime.notes.order;
    if (!resume) dsMidiOrderAge(order);
    if (!dsMidiOrderService(order, 256, engine.serviceMicros)) {
      engine.runtime.outputBlocked = true;
      return DS_LATTICE_ASYNC_PENDING;
    }
    resume = false;
  }
  if (part == DS_LATTICE_NOTES && !pre && task.midiClockEnabled && !task.runtime.midiClock) {
    DsMidiResult result = dsMidiClockPulse(task.midiClock);
    if (result == DS_MIDI_BUSY) return DS_LATTICE_ASYNC_PENDING;
    if (result != DS_MIDI_ACCEPTED) return DS_LATTICE_ASYNC_ERROR;
    return dsEngineDispatchPart(engine, lattice, part, pre, transport) ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
  }
  // Upstream handles stop before either Start or Song Continue at this
  // boundary. A pause also clears its start flag, so no old transport command
  // may leak into a later resume.
  if (!pre && part == DS_LATTICE_SIXTEENTH && engine.transportPauseRequested) {
    if (resume || !dsEngineDispatchPart(engine, lattice, part, pre, transport)) return DS_LATTICE_ASYNC_ERROR;
    task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
    return DS_LATTICE_ASYNC_READY;
  }
  if (!pre && task.midiClockEnabled &&
      ((part == DS_LATTICE_MEASURE && task.midiTransportPending == DS_MIDI_TRANSPORT_START) ||
       (part == DS_LATTICE_SIXTEENTH && task.midiTransportPending == DS_MIDI_TRANSPORT_SONG_CONTINUE))) {
    DsMidiResult result = task.midiTransportPending == DS_MIDI_TRANSPORT_START ?
      dsMidiClockRealtime(MIDIStart) : dsMidiClockSongContinue(transport);
    if (result == DS_MIDI_BUSY) return DS_LATTICE_ASYNC_PENDING;
    if (result != DS_MIDI_ACCEPTED) return DS_LATTICE_ASYNC_ERROR;
    task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
    return dsEngineDispatchPart(engine, lattice, part, pre, transport) ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_ERROR;
  }
  if (resume) {
    if (part != DS_LATTICE_CHORD) return DS_LATTICE_ASYNC_ERROR;
    if (task.awaitingChord) return dsAsyncEngineAdvanceChord(task, task.chordSelectionPrepared);
    if (!task.awaitingEvents) return DS_LATTICE_ASYNC_ERROR;
    return dsAsyncEngineFinishEvents(task);
  }
  if (!dsEngineDispatchPart(engine, lattice, part, pre, transport)) return DS_LATTICE_ASYNC_ERROR;
  if (part != DS_LATTICE_CHORD) return DS_LATTICE_ASYNC_READY;
  if (!engine.arrangerEnabled) {
    if (pre) return DS_LATTICE_ASYNC_READY;
    return dsAsyncEngineAdvanceChord(task, false);
  }
  byte segment = 0, step = 0, pattern = 0;
  boolean boundary = false;
  DsArrangerResult target = dsEngineArrangerTarget(engine, segment, step, pattern, boundary);
  if (target == DS_ARRANGER_INVALID) return DS_LATTICE_ASYNC_ERROR;
  if (target == DS_ARRANGER_END) {
    if (!pre) {
      if (!dsEngineFinishArrangement(engine)) return DS_LATTICE_ASYNC_ERROR;
      engine.arrangementEnded = true;
      dsRuntimeBeginPanic(engine.runtime);
      for (byte i = 1; i < DS_LATTICE_PARTS; ++i) lattice.parts[i].enabled = false;
    }
    return DS_LATTICE_ASYNC_READY;
  }
  if (!pre) {
    if (boundary) {
      if (dsArrangerAdvance(engine.arranger, pattern) != DS_ARRANGER_STEP) return DS_LATTICE_ASYNC_ERROR;
      engine.chord.activePattern = pattern - 1;
      engine.chord.position = 0;
      engine.chord.queuedPattern = 255;
    }
    byte selected = 0, position = 0;
    boolean consumesQueue = false;
    if (!dsEngineChordTarget(engine, selected, position, consumesQueue)) return DS_LATTICE_ASYNC_ERROR;
    engine.chord.activePattern = selected;
    engine.chord.position = position;
    if (consumesQueue) engine.chord.queuedPattern = 255;
    segment = engine.arranger.position;
    step = position;
    if (!segment)
      return dsAsyncEngineAdvanceChord(task, true);
  }
  else if (!segment) return DS_LATTICE_ASYNC_READY;
  if (!dsEventAsyncBegin(task.events, task.eventOps, segment, step, pre ? 1 : 2))
    return DS_LATTICE_ASYNC_ERROR;
  task.awaitingEvents = true;
  task.afterChordEvents = !pre;
  return dsAsyncEngineFinishEvents(task);
}

void dsAsyncEngineInitState(DsAsyncEngine& task) {
  memset(&task, 0, sizeof(task));
}

boolean dsAsyncEngineAttachVirtualClock(DsAsyncEngine& task, DsVirtualClockBus& bus) {
  if (!dsVirtualBankClearAllowsClock(bus)) return false;
  if (!task.engine || task.engine->asyncEngine != &task || task.virtualClock || !task.runtime.timelineOwned ||
      task.runtime.cancelled || task.engine->runtime.fault || task.engine->runtime.notes.panic ||
      !task.runtime.timelineClock || task.runtime.timelineDependent || task.runtime.runtime != &task.engine->runtime ||
      !task.runtime.timelineClock->active || task.runtime.timelineClock->fault ||
      !dsTimedClockValid(*task.runtime.timelineClock) || task.runtime.timelineClock->pending || task.runtime.timelineClock->tempoPending ||
      task.runtime.timelineClock->clock != &task.engine->runtime.clock || task.runtime.servicing || task.runtime.continuation.active ||
      task.engine->runtime.lattice.pulsing || !task.engine->virtualCv ||
      task.engine->virtualCv->owner != task.engine || !bus.active || bus.fault || bus.servicing || bus.engineOwner || bus.stopOwner ||
      bus.operation.queue || bus.highEdgePending ||
      (bus.ccSink && (!bus.ccSink->active || bus.ccSink->owner != &bus || bus.ccSink->pending || bus.ccSink->high)) ||
      bus.bus != &task.engine->virtualCv->buses[3] || !bus.deadline || bus.deadline->stopOwner ||
      bus.bus->voltage || bus.bus->pulseActive ||
      !bus.deadline->active || bus.deadline->fault || bus.deadline->reserved || bus.deadline->phase ||
      bus.deadline->context != &bus || bus.deadline->output != dsVirtualClockBusLow ||
      !bus.deadline->queue || !bus.deadline->queue->active || bus.deadline->queue->fault ||
      bus.deadline->queue->busy || bus.deadline->queue->draining || bus.deadline->queue->stopOwner ||
      bus.deadline->queue->deadlineOwner != bus.deadline || bus.deadline->queue->count ||
      bus.deadline->queue->now != task.engine->runtime.clock.lastMicros || bus.last != bus.deadline->queue->now ||
      dsStoreOverlaps(&task, sizeof(task), &bus, sizeof(bus)) ||
      dsStoreOverlaps(task.engine, sizeof(*task.engine), &bus, sizeof(bus))) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  // The experimental pulse source owns every bus in this bank. Its output
  // state has not yet been unified with the clock's separate CC sink.
  if (!dsVirtualPulseAllowsBankTrigger(*task.engine->virtualCv)) return false;
#endif
  DsVirtualCvCcRoute* shared = NULL;
  if (bus.ccSink) for (byte i = 0; i < 4; ++i) {
    const DsCcRoute& lfo = task.engine->ccRoutes[i];
    DsVirtualCvCcRoute& cv = task.engine->virtualCv->ccRoutes[i];
    if (lfo.enabled && lfo.channel == bus.ccSink->channel && lfo.control == bus.ccSink->control) return false;
    if (cv.enabled && cv.channel == bus.ccSink->channel && cv.control == bus.ccSink->control) {
      byte low, high;
      if (i != 3 || !dsVirtualCvCcValue(cv, 0, low) || !dsVirtualCvCcValue(cv, 655360, high) ||
          low != bus.ccSink->lowValue || high != bus.ccSink->highValue) return false;
      shared = &cv;
    }
  }
  // Isolated prototype: publication is after every collision and mapping check.
  if (shared) {
    bus.scratchSharedRoute = shared; bus.scratchMinimum = shared->minimum; bus.scratchMaximum = shared->maximum;
    bus.scratchChannel = shared->channel; bus.scratchControl = shared->control;
  }
  task.virtualClock = &bus;
  bus.engineOwner = &task;
  task.runtime.timelineDependent = &bus;
  return true;
}

boolean dsAsyncEngineDetachVirtualClock(DsAsyncEngine& task) {
  if (task.virtualClock && !dsVirtualBankClearAllowsClock(*task.virtualClock)) return false;
  if (!task.engine || task.engine->asyncEngine != &task || !task.virtualClock ||
      task.runtime.timelineDependent != task.virtualClock || task.virtualClock->engineOwner != &task || task.runtime.servicing ||
      task.runtime.continuation.active || task.engine->runtime.lattice.pulsing ||
      task.virtualClock->servicing || task.virtualClock->stopOwner ||
      (task.virtualClock->deadline && task.virtualClock->deadline->stopOwner) ||
      task.virtualClock->operation.queue || task.virtualClock->highEdgePending || !task.virtualClock->bus ||
      (task.virtualClock->ccSink && (!task.virtualClock->ccSink->active ||
       task.virtualClock->ccSink->owner != task.virtualClock || task.virtualClock->ccSink->pending || task.virtualClock->ccSink->high)) ||
      task.virtualClock->bus->voltage || task.virtualClock->bus->pulseActive) return false;
  if (task.virtualClock->active && (!task.virtualClock->deadline || !task.virtualClock->deadline->queue ||
      task.virtualClock->deadline->reserved || task.virtualClock->deadline->phase ||
      task.virtualClock->deadline->queue->busy || task.virtualClock->deadline->queue->draining || task.virtualClock->deadline->queue->stopOwner ||
      task.virtualClock->deadline->queue->deadlineOwner != task.virtualClock->deadline || task.virtualClock->deadline->queue->count)) return false;
  task.virtualClock->scratchSharedRoute = NULL;
  task.virtualClock->engineOwner = NULL;
  task.virtualClock = NULL;
  task.runtime.timelineDependent = NULL;
  return true;
}

static DsTimelineDispatch dsAsyncEngineQuietClock(DsAsyncEngine& task, uint32_t timestamp, boolean aborted) {
  if (!task.engine || task.engine->asyncEngine != &task || !task.virtualClock ||
      task.runtime.cancelled != aborted || !task.runtime.timelineOwned ||
      task.runtime.timelineDependent != task.virtualClock || task.virtualClock->engineOwner != &task || task.runtime.servicing ||
      task.runtime.continuation.active || task.runtime.continuation.servicing || task.engine->runtime.lattice.pulsing ||
      (!aborted && (task.engine->runtime.fault || task.engine->runtime.notes.panic))) return DS_TIMELINE_DISPATCH_ERROR;
  DsTimelineDispatch result = task.virtualClock->ccSink ?
    dsVirtualClockBusQuietCc(*task.virtualClock, timestamp) : DS_TIMELINE_ACCEPTED;
  if (result != DS_TIMELINE_ACCEPTED) return result;
  if (!dsVirtualClockBusAbort(*task.virtualClock)) return DS_TIMELINE_DISPATCH_ERROR;
  task.virtualClock->scratchSharedRoute = NULL;
  task.virtualClock->engineOwner = NULL;
  task.virtualClock = NULL;
  task.runtime.timelineDependent = NULL;
  return DS_TIMELINE_ACCEPTED;
}

DsTimelineDispatch dsAsyncEngineQuietAbortedClock(DsAsyncEngine& task, uint32_t timestamp) {
  return dsAsyncEngineQuietClock(task, timestamp, true);
}

DsTimelineDispatch dsAsyncEngineQuietClockForStop(DsAsyncEngine& task, uint32_t timestamp, boolean stopCommitted) {
  if (!stopCommitted) return DS_TIMELINE_DISPATCH_ERROR;
  return dsAsyncEngineQuietClock(task, timestamp, false);
}

boolean dsAsyncEngineSetMidiClockOutput(DsAsyncEngine& task, boolean enabled) {
  if (!task.engine || task.engine->asyncEngine != &task || task.runtime.servicing || task.runtime.continuation.active || task.engine->runtime.lattice.pulsing)
    return false;
  if (enabled && !task.midiClockEnabled) dsMidiClockOutputInit(task.midiClock);
  if (!enabled) task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
  task.midiClockEnabled = enabled;
  task.engine->midiClockOutput = enabled;
  return true;
}

boolean dsAsyncEngineScheduleMidiTransport(DsAsyncEngine& task, boolean resume, boolean songMode) {
  if (!task.engine || !task.midiClockEnabled || task.runtime.servicing || task.runtime.continuation.active ||
      task.engine->runtime.lattice.pulsing || task.midiTransportPending != DS_MIDI_TRANSPORT_NONE) return false;
  task.midiTransportPending = resume && songMode ? DS_MIDI_TRANSPORT_SONG_CONTINUE : DS_MIDI_TRANSPORT_START;
  return true;
}

DsMidiResult dsAsyncEngineStopMidiTransport(DsAsyncEngine& task) {
  if (!task.engine || !task.midiClockEnabled) return DS_MIDI_INVALID;
  if (task.runtime.servicing || task.runtime.continuation.active || task.engine->runtime.lattice.pulsing) return DS_MIDI_BUSY;
  DsMidiResult result = dsMidiClockRealtime(MIDIStop);
  if (result == DS_MIDI_ACCEPTED) task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
  return result;
}

// The caller owns and pins each event-step snapshot for both event phases.
boolean dsAsyncEngineInit(DsAsyncEngine& task, DsEngine& engine, const DsEventAsyncOps& events,
                          byte eventBudget) {
  if (task.engine || engine.asyncEngine) return false;
  if (!eventBudget || !events.read || !events.draw || !events.begin || !events.poll || !events.cancel)
    return false;
  task.engine = &engine;
  task.virtualClock = NULL;
  task.eventOps = events;
  task.eventBudget = eventBudget;
  task.awaitingEvents = false;
  task.awaitingChord = false;
  task.chordSelectionPrepared = false;
  task.afterChordEvents = false;
  task.modeAttached = false;
  task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
  task.midiClockEnabled = engine.midiClockOutput;
  dsMidiClockOutputInit(task.midiClock);
  dsEventAsyncInit(task.events);
  if (!dsAsyncRuntimeInit(task.runtime, engine.runtime, dsAsyncEngineDispatch, dsAsyncEngineCancel, &task)) {
    task.engine = NULL;
    return false;
  }
  engine.asyncEngine = &task;
  return true;
}

boolean dsAsyncEngineRelease(DsAsyncEngine& task) {
  if (!task.engine || task.engine->asyncEngine != &task || task.virtualClock || task.engine->randomOwner || task.modeAttached || task.runtime.servicing || task.runtime.continuation.active || task.awaitingEvents || task.awaitingChord ||
      task.events.status == DS_EVENT_ASYNC_RUNNING || task.engine->runtime.lattice.enabled ||
      task.engine->runtime.notes.activeCount || task.engine->chord.pendingCount ||
      (task.engine->virtualNotes && (task.engine->virtualNotes->activeCount || task.engine->virtualNotes->panic)) ||
      task.engine->cvPending.active) return false;
  for (byte i = 0; i < 3; ++i) if (task.engine->tracks[i].pending.count) return false;
  if (!dsAsyncRuntimeRelease(task.runtime)) return false;
  task.engine->asyncEngine = NULL;
  task.engine = NULL;
  return true;
}

boolean dsAsyncEngineSetArranger(DsAsyncEngine& task, boolean enabled) {
  if (!task.engine || task.runtime.servicing || task.runtime.continuation.active || task.awaitingEvents || task.awaitingChord ||
      task.engine->runtime.fault || task.engine->runtime.notes.panic)
    return false;
  task.engine->arrangerEnabled = enabled;
  task.engine->arrangementEnded = false;
  return true;
}

boolean dsAsyncEngineService(DsAsyncEngine& task, uint32_t now, uint16_t pulseBudget,
                              byte stageBudget, uint16_t maxBacklog) {
  if (!task.engine || task.runtime.timelineOwned) return false;
  if (task.runtime.servicing) return false;
  if (!pulseBudget || !stageBudget || pulseBudget > maxBacklog) return false;
  DsEngine& engine = *task.engine;
  if (engine.runtime.notes.panic && (task.awaitingEvents || task.awaitingChord)) {
    dsAsyncRuntimeAbort(task.runtime);
    return dsEngineFinishService(engine, now, false, false);
  }
  boolean blocked = dsEnginePrepareService(engine, now);
  boolean ok = dsAsyncRuntimeService(task.runtime, now, pulseBudget, stageBudget, maxBacklog);
  return dsEngineFinishService(engine, now, blocked, ok);
}

// The mode owner must also prove physical MIDI output has drained. These
// checks cover only work and virtual voices owned by the engine.
static boolean dsAsyncEngineClockQuiescent(const DsAsyncEngine& task) {
  if (!task.engine || task.runtime.timelineOwned || task.engine->asyncEngine != &task || task.runtime.runtime != &task.engine->runtime ||
      task.awaitingEvents || task.awaitingChord || task.events.status == DS_EVENT_ASYNC_RUNNING ||
      task.midiTransportPending != DS_MIDI_TRANSPORT_NONE) return false;
  const DsEngine& engine = *task.engine;
  for (uint16_t i = 0; i < 256; ++i) if (engine.runtime.notes.active[i]) return false;
  if (engine.chord.pendingCount || engine.chord.strum.active || engine.cvPending.active || engine.midiPendingCount)
    return false;
  for (byte i = 0; i < 3; ++i) if (engine.tracks[i].pending.count) return false;
  if (engine.virtualNotes && (!engine.virtualCv || engine.virtualNotes->activeCount || engine.virtualNotes->panic))
    return false;
  if (engine.virtualNotes)
    for (uint16_t i = 0; i < 256; ++i) if (engine.virtualNotes->active[i]) return false;
  if (engine.virtualCv) {
    if (engine.virtualCv->owner != &engine) return false;
    for (byte i = 0; i < 16; ++i) if (engine.virtualCv->players[i].activeNotes) return false;
    for (byte i = 0; i < 4; ++i)
      if (engine.virtualCv->envelopeActive[i] || engine.virtualCv->slews[i].active || engine.virtualCv->buses[i].pulseActive)
        return false;
  }
  return true;
}

boolean dsAsyncEngineAttachMidiClock(DsAsyncEngine& task, DsMidiClockInput& clock) {
  if (!task.engine || dsStoreOverlaps(&task, sizeof(task), &clock, sizeof(clock)) ||
      dsStoreOverlaps(task.engine, sizeof(*task.engine), &clock, sizeof(clock)) ||
      (task.engine->virtualCv && dsStoreOverlaps(task.engine->virtualCv, sizeof(*task.engine->virtualCv), &clock, sizeof(clock))) ||
      (task.engine->virtualNotes && dsStoreOverlaps(task.engine->virtualNotes, sizeof(*task.engine->virtualNotes), &clock, sizeof(clock))))
    return false;
  return dsAsyncEngineClockQuiescent(task) && dsAsyncRuntimeAttachMidiClock(task.runtime, clock);
}

boolean dsAsyncEngineDetachMidiClock(DsAsyncEngine& task, uint32_t now) {
  return dsAsyncEngineClockQuiescent(task) && dsAsyncRuntimeDetachMidiClock(task.runtime, now);
}

boolean dsAsyncEngineClearMidiClockLoss(DsAsyncEngine& task, uint32_t now) {
  return dsAsyncEngineClockQuiescent(task) && dsAsyncRuntimeClearMidiClockLoss(task.runtime, now);
}

// The caller owns transport, routing and sync-loss presentation. Check input
// loss before flushing pending onsets, and never run the internal clock here.
DsAsyncMidiClockResult dsAsyncEngineServiceMidiClock(DsAsyncEngine& task, uint32_t now,
                                                     uint16_t pulseBudget, byte stageBudget, uint16_t seekPulses) {
  if (!task.engine || task.runtime.timelineOwned || task.engine->asyncEngine != &task || task.runtime.runtime != &task.engine->runtime ||
      !task.engine->runtime.asyncOwned || !task.runtime.callback || !task.runtime.cancel ||
      (task.runtime.midiRestartRequired && task.engine->runtime.lattice.enabled) ||
      !task.runtime.midiClock || task.runtime.servicing || task.runtime.continuation.servicing ||
      !pulseBudget || !stageBudget || pulseBudget > task.runtime.midiClock->maxBacklog)
    return DS_ASYNC_MIDI_CLOCK_INVALID;
  DsEngine& engine = *task.engine;
  boolean blocked = false;
  if (seekPulses || dsMidiClockInputService(*task.runtime.midiClock, now)) {
    if (!seekPulses && task.runtime.midiClock->intervalMicros) {
      double tempo = 2500000.0 / task.runtime.midiClock->intervalMicros;
      if (tempo < 1) tempo = 1;
      if (tempo > 300) tempo = 300;
      engine.runtime.clock.tempo = tempo;
      engine.runtime.clock.beatMicros = (uint32_t)(60000000.0 / tempo + 0.5);
    }
    blocked = dsEnginePrepareService(engine, now);
  }
  DsAsyncMidiClockResult result = dsAsyncRuntimeServiceMidiClock(task.runtime, now, pulseBudget, stageBudget, seekPulses);
  if (result != DS_ASYNC_MIDI_CLOCK_READY) {
    dsEngineDiscardPendingOnsets(engine);
    if (result == DS_ASYNC_MIDI_CLOCK_ERROR) dsEngineFinishService(engine, now, blocked, false);
    return result;
  }
  return dsEngineFinishService(engine, now, blocked, true) ? DS_ASYNC_MIDI_CLOCK_READY : DS_ASYNC_MIDI_CLOCK_ERROR;
}

// An interrupted callback cannot safely be resumed after loss. Escalate that
// case to the existing bounded panic path; a completed pulse can age notes.
DsAsyncMidiClockResult dsAsyncEngineResolveMidiClockLoss(DsAsyncEngine& task, uint32_t now) {
  if (!task.engine || task.engine->asyncEngine != &task || task.runtime.runtime != &task.engine->runtime ||
      !task.runtime.midiClock || task.runtime.servicing || task.runtime.continuation.servicing ||
      task.runtime.midiClock->status != DS_MIDI_CLOCK_INPUT_LOST)
    return DS_ASYNC_MIDI_CLOCK_INVALID;
  DsEngine& engine = *task.engine;
  dsEngineDiscardPendingOnsets(engine);
  if (!task.runtime.continuation.active && dsAsyncRuntimeAgeAfterMidiClockLoss(task.runtime, now))
    return DS_ASYNC_MIDI_CLOCK_LOST;
  dsAsyncRuntimeAbort(task.runtime);
  if (engine.virtualNotes && !engine.virtualNotes->panic) dsMidiBeginPanic(*engine.virtualNotes);
  return DS_ASYNC_MIDI_CLOCK_ERROR;
}
