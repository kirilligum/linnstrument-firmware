/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

static DsParamCall dsEngineEventParamGet(void* raw, uint16_t target, boolean isRaw, double& value) {
  return dsEngineParamGet(((DsEngineEventAdapter*)raw)->engine, target, isRaw, value);
}

static DsParamCall dsEngineEventParamSet(void* raw, uint16_t target, boolean isRaw, double value) {
  return dsEngineParamSet(((DsEngineEventAdapter*)raw)->engine, target, isRaw, value);
}

static DsParamCall dsEngineEventParamDelta(void* raw, uint16_t target, double value) {
  return dsEngineParamDelta(((DsEngineEventAdapter*)raw)->engine, target, value);
}

static byte dsEngineEventOwnedDraw(void* raw, byte maximum) {
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
  if (!adapter.engine || adapter.engine->randomOwner != &adapter || !adapter.engine->randomDraw || !maximum) return 0;
  return adapter.engine->randomDraw(adapter.engine->randomContext, maximum);
}

static DsParamCall dsEngineEventParamDraw(void* raw, byte maximum, byte& value) {
  if (!raw || !maximum) return DS_PARAM_ERROR;
  value = dsEngineEventOwnedDraw(raw, maximum);
  return value >= 1 && value <= maximum ? DS_PARAM_READY : DS_PARAM_ERROR;
}

void dsEngineEventAdapterInitState(DsEngineEventAdapter& adapter) {
  memset(&adapter, 0, sizeof(adapter));
}

// Initialize once before binding the adapter to an event runner.
boolean dsEngineEventAdapterInit(DsEngineEventAdapter& adapter, DsEngine& engine,
                                  DsEventReader read, void* context) {
  if (adapter.engine || !read || !engine.randomDraw) return false;
  adapter.engine = &engine;
  adapter.read = read;
  adapter.readContext = context;
  adapter.triggerPending = false;
  dsParamEventInit(adapter.parameter.task);
  DsParamEventOps ops = {&adapter, dsEngineEventParamGet, dsEngineEventParamSet,
                         dsEngineEventParamDelta, dsEngineEventParamDraw};
  adapter.parameter.ops = ops;
  return true;
}

// The caller owns the ordered timeline and must install the matching low-edge
// source before binding. This is an experimental adapter, not product wiring.
boolean dsEngineEventBindPulseSource(DsEngineEventAdapter& adapter, DsVirtualPulseSource& source) {
  if (!adapter.engine || adapter.pulseSource || !source.active || source.fault ||
      source.highPending || source.bank != adapter.engine->virtualCv ||
      !source.bank || source.bank->owner != adapter.engine || adapter.triggerPending ||
      adapter.engine->randomOwner) return false;
  adapter.pulseSource = &source;
  return true;
}

boolean dsEngineEventUnbindPulseSource(DsEngineEventAdapter& adapter) {
  if (!adapter.pulseSource || adapter.triggerPending || adapter.pulseResume ||
      adapter.pulseSource->highPending || (adapter.engine && adapter.engine->randomOwner)) return false;
  adapter.pulseSource = NULL;
  return true;
}

DsEventRead dsEngineEventRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& record) {
  if (!raw) return DS_EVENT_CORRUPT;
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
  if (!adapter.read || !adapter.engine) return DS_EVENT_CORRUPT;
  return adapter.read(adapter.readContext, segment, step, lane, record);
}

byte dsEngineEventDraw(void* raw, byte maximum) {
  if (!raw || !maximum) return 0;
  return dsEngineEventOwnedDraw(raw, maximum);
}

DsEventOperationResult dsEngineEventLease(void* raw, DsEngine& engine, boolean acquire) {
  if (!raw || ((DsEngineEventAdapter*)raw)->engine != &engine) return DS_EVENT_OP_FAILED;
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
  if (acquire) {
    if (engine.randomOwner) return DS_EVENT_OP_BUSY;
    engine.randomOwner = &adapter;
    return DS_EVENT_OP_ACCEPTED;
  }
  if (engine.randomOwner != &adapter || adapter.standaloneLease) return DS_EVENT_OP_FAILED;
  engine.randomOwner = NULL;
  return DS_EVENT_OP_ACCEPTED;
}

void dsGeneratorEventInitState(DsGeneratorEvent& event) {
  memset(&event, 0, sizeof(event));
}

// The bound song and session remain owned by this adapter until unbound.
boolean dsEngineEventBindGenerator(DsEngineEventAdapter& adapter, DsGeneratorEvent& event,
                                   DsGeneratorSong& song, DsGeneratorSession& session,
                                   uint16_t watchdog, uint16_t maxBacklog) {
  if (!adapter.engine || adapter.engine->generator || adapter.generator || event.bound || !watchdog || !maxBacklog) return false;
  event.song = &song;
  event.adapter = &adapter;
  event.session = &session;
  event.watchdog = watchdog;
  event.maxBacklog = maxBacklog;
  event.bound = true;
  event.pending = false;
  adapter.generator = &event;
  adapter.engine->generator = &event;
  return true;
}

boolean dsEngineEventUnbindGenerator(DsEngineEventAdapter& adapter) {
  if (!adapter.engine || !adapter.generator || adapter.engine->generator != adapter.generator || adapter.generator->pending) return false;
  adapter.engine->generator = NULL;
  adapter.generator->bound = false;
  adapter.generator->adapter = NULL;
  adapter.generator = NULL;
  return true;
}

boolean dsEngineGeneratorBegin(DsEngineEventAdapter& adapter, const DsEventRecord& record) {
  if (!adapter.generator || record.flags || record.target < DS_TARGET_CHORD_GENERATE ||
      record.target > DS_TARGET_GENERATE) return false;
  DsGeneratorEvent& event = *adapter.generator;
  DsGeneratorScope scope = record.target == DS_TARGET_CHORD_GENERATE ? DS_GEN_CHORD_LITE :
    record.target == DS_TARGET_SEQ_GENERATE ? DS_GEN_SEQUENCE : DS_GEN_FULL;
  DsGeneratorSong snapshot = *event.song;
  snapshot.selectedTrack = adapter.engine->selectedTrack;
  if (adapter.engine->asyncEngine)
    snapshot.internalClock = !adapter.engine->asyncEngine->runtime.midiClock;
  if (!dsGeneratorEngineCapture(*adapter.engine, snapshot) ||
      !dsGeneratorSessionBegin(*event.session, snapshot, scope, event.watchdog)) return false;
  if (!dsGeneratorEngineGuardInit(*adapter.engine, *event.session, event.guard)) {
    dsGeneratorSessionCancel(*event.session);
    return false;
  }
  *event.song = snapshot;
  event.resetPosition = true;
  event.pending = true;
  return true;
}

DsEventOperationProgress dsEngineGeneratorPoll(DsEngineEventAdapter& adapter) {
  DsGeneratorEvent& event = *adapter.generator;
  if (event.session->status == DS_GEN_BUSY) {
    DsGeneratorStatus status = dsGeneratorSessionService(*event.session, dsEngineEventOwnedDraw, &adapter, 1);
    if (status == DS_GEN_BUSY) return DS_EVENT_OP_PENDING;
    if (status != DS_GEN_DONE) { event.pending = false; return DS_EVENT_OP_ERROR; }
  }
  DsGeneratorApplyResult result = dsGeneratorEngineApply(*adapter.engine, *event.song, *event.session,
    event.guard, adapter.engine->serviceMicros, event.maxBacklog);
  if (result == DS_GEN_APPLY_BUSY) return DS_EVENT_OP_PENDING;
  event.pending = false;
  if (result != DS_GEN_APPLIED) return DS_EVENT_OP_ERROR;
  // Upstream assigns zero to the whole position table; reset the selected track instead.
  if (event.resetPosition) adapter.engine->tracks[event.song->selectedTrack].sequence.cursor.position = 0;
  return DS_EVENT_OP_DONE;
}

boolean dsEngineRandomInteger(double input, int64_t& result) {
  if (input != input || input < -9223372036854775808.0 || input >= 9223372036854775808.0) return false;
  int64_t value = (int64_t)input;
  if ((double)value != input) return false;
  result = value;
  return true;
}

boolean dsEngineRandomOptionBegin(DsEngineEventAdapter& adapter, const DsEventRecord& record) {
  if ((record.flags & ~(DS_EVENT_PARAM_RAW | DS_EVENT_PARAM_LIMIT_MASK)) ||
      (record.flags & DS_EVENT_PARAM_RAW)) return false;
  byte limit = (record.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1;
  if (limit != DS_PARAM_LIMIT_OFF && limit != DS_PARAM_LIMIT_CLAMP) return false;
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  int64_t low = 1, high = 0;
  if (dsEngineOptionTarget(*adapter.engine, record.target, maximum, number, muted)) high = maximum;
  else {
    DsEngineNumberRef numeric;
    if (!dsEngineNumberTarget(*adapter.engine, record.target, numeric)) return false;
    low = numeric.minimum;
    high = numeric.maximum;
  }
  double current = 0;
  if (dsEngineParamGet(adapter.engine, record.target, false, current) != DS_PARAM_READY) return false;
  if (limit == DS_PARAM_LIMIT_CLAMP &&
      (!dsEngineRandomInteger(record.minimum, low) || !dsEngineRandomInteger(record.maximum, high))) return false;
  if (low > high) return false;
  uint64_t difference = (uint64_t)high - (uint64_t)low;
  if (difference > 0x7fffffffffffffffull) return false;
  adapter.randomLow = low;
  adapter.randomWidth = difference + 1;
  adapter.randomSample = 0;
  adapter.randomDigits = 0;
  adapter.triggerTarget = record.target;
  adapter.randomPending = true;
  return true;
}

DsEventOperationProgress dsEngineRandomOptionPoll(DsEngineEventAdapter& adapter) {
  if (adapter.randomDigits == 17) {
    DsParamCall result = dsEngineParamSet(adapter.engine, adapter.triggerTarget, false, (double)adapter.randomValue);
    if (result == DS_PARAM_BUSY) return DS_EVENT_OP_PENDING;
    adapter.randomPending = false;
    return result == DS_PARAM_READY ? DS_EVENT_OP_DONE : DS_EVENT_OP_ERROR;
  }
  byte upper = adapter.randomWidth <= 255 ? (byte)adapter.randomWidth : 16;
  byte draw = 0;
  DsParamCall result = dsEngineEventParamDraw(&adapter, upper, draw);
  if (result == DS_PARAM_BUSY) return DS_EVENT_OP_PENDING;
  if (result != DS_PARAM_READY || draw < 1 || draw > upper) {
    adapter.randomPending = false;
    return DS_EVENT_OP_ERROR;
  }
  if (adapter.randomWidth <= 255) {
    adapter.randomValue = adapter.randomLow + (int64_t)(draw - 1);
    adapter.randomDigits = 17;
  }
  else {
    adapter.randomSample = (adapter.randomSample << 4) | (draw - 1);
    if (++adapter.randomDigits == 16) {
      uint64_t threshold = (uint64_t)(0 - adapter.randomWidth) % adapter.randomWidth;
      if (adapter.randomSample < threshold) {
        adapter.randomSample = 0;
        adapter.randomDigits = 0;
      }
      else {
        adapter.randomValue = adapter.randomLow + (int64_t)(adapter.randomSample % adapter.randomWidth);
        adapter.randomDigits = 17;
      }
    }
  }
  return DS_EVENT_OP_PENDING;
}

boolean dsEngineShuffleBegin(DsEngineEventAdapter& adapter, const DsEventRecord& record) {
  if (record.flags || record.target < DS_TARGET_SEQ_SHUFFLE_1 ||
      record.target > DS_TARGET_SEQ_SHUFFLE_LOOP_1 + 2 * DS_TARGET_SEQ_STRIDE) return false;
  uint16_t offset = record.target - DS_TARGET_SEQ_SHUFFLE_1;
  byte trackIndex = offset / DS_TARGET_SEQ_STRIDE;
  byte kind = offset % DS_TARGET_SEQ_STRIDE;
  if (trackIndex > 2 || kind > 1) return false;
  DsSeqTrack& track = adapter.engine->tracks[trackIndex].sequence;
  byte pattern = track.cursor.activePattern;
  if (!dsSeqValid(track.cursor, track.lengths) || !dsSeqTransformValid(track, pattern)) return false;
  // The parameter task is idle while an action owns its scratch storage.
  static_assert(sizeof(adapter.parameter.task.remaining) >= 64, "shuffle scratch must fit");
  byte* scratch = (byte*)adapter.parameter.task.remaining;
  memcpy(scratch, track.rows[pattern], 32);
  memcpy(scratch + 32, track.rows[pattern], 32);
  adapter.shuffleTrack = trackIndex;
  adapter.shufflePattern = pattern;
  adapter.shuffleLength = track.lengths[pattern];
  adapter.shuffleIndex = kind ? track.lengths[pattern] : 16;
  adapter.shufflePending = true;
  return true;
}

DsEventOperationProgress dsEngineShufflePoll(DsEngineEventAdapter& adapter) {
  DsSeqTrack& track = adapter.engine->tracks[adapter.shuffleTrack].sequence;
  byte pattern = adapter.shufflePattern;
  byte* original = (byte*)adapter.parameter.task.remaining;
  byte* scratch = original + 32;
  if (!dsSeqValid(track.cursor, track.lengths) || track.cursor.activePattern != pattern ||
      track.lengths[pattern] != adapter.shuffleLength || memcmp(track.rows[pattern], original, 32)) {
    adapter.shufflePending = false;
    return DS_EVENT_OP_ERROR;
  }
  if (adapter.shuffleIndex > 1) {
    byte draw = 0;
    DsParamCall result = dsEngineEventParamDraw(&adapter, adapter.shuffleIndex, draw);
    if (result == DS_PARAM_BUSY) return DS_EVENT_OP_PENDING;
    if (result != DS_PARAM_READY || !draw || draw > adapter.shuffleIndex) {
      adapter.shufflePending = false;
      return DS_EVENT_OP_ERROR;
    }
    uint16_t left, right;
    memcpy(&left, scratch + 2 * (adapter.shuffleIndex - 1), sizeof(left));
    memcpy(&right, scratch + 2 * (draw - 1), sizeof(right));
    memcpy(scratch + 2 * (adapter.shuffleIndex - 1), &right, sizeof(right));
    memcpy(scratch + 2 * (draw - 1), &left, sizeof(left));
    --adapter.shuffleIndex;
    return DS_EVENT_OP_PENDING;
  }
  memcpy(track.rows[pattern], scratch, 32);
  adapter.shufflePending = false;
  return DS_EVENT_OP_DONE;
}

DsEventOperationResult dsEngineEventBegin(void* raw, DsEngine& engine, const DsEventRecord& record) {
  if (!raw || ((DsEngineEventAdapter*)raw)->engine != &engine) return DS_EVENT_OP_FAILED;
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
  if (adapter.triggerPending || adapter.randomPending || adapter.shufflePending ||
      adapter.midiActionPending ||
      (adapter.generator && adapter.generator->pending) ||
      adapter.parameter.task.status == DS_PARAM_EVENT_RUNNING) return DS_EVENT_OP_BUSY;
  if (engine.randomOwner && engine.randomOwner != &adapter) return DS_EVENT_OP_BUSY;
  if (!engine.randomOwner) {
    engine.randomOwner = &adapter;
    adapter.standaloneLease = true;
  }
  DsEventOperationResult result = DS_EVENT_OP_FAILED;
  if (record.operation == DS_EVENT_INVOKE) {
    if (record.target >= DS_TARGET_CHORD_GENERATE && record.target <= DS_TARGET_GENERATE)
      result = dsEngineGeneratorBegin(adapter, record) ? DS_EVENT_OP_ACCEPTED : DS_EVENT_OP_FAILED;
    else result = dsEngineShuffleBegin(adapter, record) ? DS_EVENT_OP_ACCEPTED : DS_EVENT_OP_FAILED;
  }
  else if (record.operation == DS_PARAM_RANDOM)
    result = dsEngineRandomOptionBegin(adapter, record) ? DS_EVENT_OP_ACCEPTED : DS_EVENT_OP_FAILED;
  else if (record.operation == DS_PARAM_TRIGGER) {
    byte track = 0;
    DsSeqSignal signal = DS_SEQ_TRIGGER_START;
    if (!(record.flags & ~(DS_EVENT_PARAM_RAW | DS_EVENT_PARAM_LIMIT_MASK)) &&
        (dsEngineTriggerTarget(record.target, track, signal) ||
         (engine.virtualCv && engine.virtualCv->owner == &engine && dsVirtualCvIsTrigger(record.target)))) {
      adapter.triggerTarget = record.target;
      adapter.triggerPending = true;
      adapter.pulseResume = false;
      adapter.pulseTimestamp = engine.serviceMicros;
      result = DS_EVENT_OP_ACCEPTED;
    }
  }
  else result = dsEventParamBegin(adapter.parameter, record);
  if (result == DS_EVENT_OP_ACCEPTED)
    adapter.actionTarget = record.target == DS_TARGET_NEXT_ARRANGER ||
      (record.target >= DS_TARGET_MIDI_EVENT_BASE && record.target < DS_TARGET_MIDI_EVENT_END) ? record.target : 0;
  if (result != DS_EVENT_OP_ACCEPTED && adapter.standaloneLease) {
    engine.randomOwner = NULL;
    adapter.standaloneLease = false;
  }
  return result;
}

static DsEventOperationProgress dsEngineEventMidiPoll(DsEngineEventAdapter& adapter) {
  DsMidiResult result = adapter.engine->transportSeeking ? DS_MIDI_ACCEPTED :
    dsMidiQueuePatchEvent(adapter.midiActionTarget, adapter.midiActionValue);
  if (result == DS_MIDI_BUSY) return DS_EVENT_OP_PENDING;
  adapter.midiActionPending = false;
  return result == DS_MIDI_ACCEPTED ? DS_EVENT_OP_DONE : DS_EVENT_OP_ERROR;
}

DsEventOperationProgress dsEngineEventPoll(void* raw, DsEngine& engine) {
  if (!raw || ((DsEngineEventAdapter*)raw)->engine != &engine) return DS_EVENT_OP_ERROR;
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
  if (engine.randomOwner != &adapter) return DS_EVENT_OP_ERROR;
  DsEventOperationProgress result;
  if (adapter.midiActionPending) result = dsEngineEventMidiPoll(adapter);
  else if (adapter.generator && adapter.generator->pending) result = dsEngineGeneratorPoll(adapter);
  else if (adapter.shufflePending) result = dsEngineShufflePoll(adapter);
  else if (adapter.randomPending) result = dsEngineRandomOptionPoll(adapter);
  else if (adapter.triggerPending) {
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
    if (adapter.pulseSource && dsVirtualCvIsTrigger(adapter.triggerTarget)) {
      if (adapter.pulseTimestamp != engine.serviceMicros ||
          adapter.pulseSource->bank != engine.virtualCv) result = DS_EVENT_OP_ERROR;
      else {
        DsTimelineDispatch dispatched = dsVirtualPulseTrigger(*adapter.pulseSource,
          (adapter.triggerTarget - 123) / 7, adapter.pulseTimestamp, adapter.pulseResume);
        result = dispatched == DS_TIMELINE_ACCEPTED ? DS_EVENT_OP_DONE :
          dispatched == DS_TIMELINE_PENDING ? DS_EVENT_OP_PENDING : DS_EVENT_OP_ERROR;
        if (result == DS_EVENT_OP_PENDING) adapter.pulseResume = true;
      }
    }
    else
#endif
    result = dsEngineParamTrigger(engine, adapter.triggerTarget) ? DS_EVENT_OP_DONE : DS_EVENT_OP_ERROR;
    if (result != DS_EVENT_OP_PENDING) { adapter.triggerPending = false; adapter.pulseResume = false; }
  }
  else result = dsEventParamPoll(adapter.parameter);
  if (result != DS_EVENT_OP_PENDING && adapter.actionTarget) {
    uint16_t action = adapter.actionTarget;
    adapter.actionTarget = 0;
    if (result == DS_EVENT_OP_DONE && action == DS_TARGET_NEXT_ARRANGER) {
      double position = engine.nextArrangerPosition;
      if (!engine.arranger.length || engine.arranger.length > 64) result = DS_EVENT_OP_ERROR;
      else if (position <= engine.arranger.length) {
        byte segment = (byte)position;
        if ((double)segment != position || !dsArrangerCue(engine.arranger, segment)) result = DS_EVENT_OP_ERROR;
      }
    }
    else if (result == DS_EVENT_OP_DONE && action >= DS_TARGET_MIDI_EVENT_BASE && action < DS_TARGET_MIDI_EVENT_END) {
      double value = 0;
      if (dsEngineParamGet(&engine, action, false, value) != DS_PARAM_READY || value < 1 || value > 128 || value != (int)value)
        result = DS_EVENT_OP_ERROR;
      else {
        adapter.midiActionTarget = action;
        adapter.midiActionValue = (byte)value;
        adapter.midiActionPending = true;
        result = dsEngineEventMidiPoll(adapter);
      }
    }
  }
  if (result != DS_EVENT_OP_PENDING && adapter.standaloneLease) {
    engine.randomOwner = NULL;
    adapter.standaloneLease = false;
  }
  return result;
}

void dsEngineEventCancel(void* raw) {
  if (raw) {
    DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)raw;
    adapter.triggerPending = false;
    adapter.pulseResume = false;
    adapter.randomPending = false;
    adapter.shufflePending = false;
    adapter.midiActionPending = false;
    adapter.actionTarget = 0;
    dsEventParamCancel(adapter.parameter);
    if (adapter.generator && adapter.generator->pending) {
      dsGeneratorSessionCancel(*adapter.generator->session);
      adapter.generator->pending = false;
    }
    if (adapter.standaloneLease) {
      if (adapter.engine && adapter.engine->randomOwner == &adapter) adapter.engine->randomOwner = NULL;
      adapter.standaloneLease = false;
    }
  }
}

DsEventAsyncOps dsEngineEventOperations(DsEngineEventAdapter& adapter) {
  DsEventAsyncOps ops = {&adapter, dsEngineEventRead, dsEngineEventDraw,
    dsEngineEventBegin, dsEngineEventPoll, dsEngineEventCancel, dsEngineEventLease};
  return ops;
}
