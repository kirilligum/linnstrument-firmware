/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

boolean dsEngineSeqSyncForCursor(DsEngineTrack& track, const DsSeqCursor& cursor) {
  byte previous = track.sequence.cursor.activePattern;
  if (!dsSeqValid(track.sequence.cursor, track.sequence.lengths) ||
      !dsSeqValid(cursor, track.sequence.lengths)) return false;
  if (previous == cursor.activePattern) return true;
  return dsSeqSyncTransforms(track.sequence, track.transforms, cursor.activePattern,
    track.transforms.patternRotation[previous], track.transforms.loopRotation[previous],
    track.transforms.shift[previous]);
}

boolean dsEngineSeqCommitCursor(DsEngineTrack& track, const DsSeqCursor& cursor) {
  if (!dsEngineSeqSyncForCursor(track, cursor)) return false;
  track.sequence.cursor = cursor;
  return true;
}

boolean dsEngineSeqApplySignal(DsEngineTrack& track, DsSeqSignal signal) {
  DsSeqCursor cursor = track.sequence.cursor;
  if (!dsSeqApplySignal(cursor, track.sequence.lengths, signal)) return false;
  return dsEngineSeqCommitCursor(track, cursor);
}

boolean dsEngineInit(DsEngine& engine, uint32_t now, uint16_t tempo,
                     const uint16_t* divisions, const byte* swings,
                     DsRandomDraw randomDraw, void* randomContext) {
  if (!randomDraw || !dsRuntimeInit(engine.runtime, now, tempo, divisions, swings)) return false;
  memset(engine.routes, 0, sizeof(engine.routes));
  memset(engine.ccRoutes, 0, sizeof(engine.ccRoutes));
  memset(engine.ccState, 0, sizeof(engine.ccState));
  for (byte i = 0; i < 4; ++i) {
    dsLfoInit(engine.lfos[i], now, 1000, DS_LFO_SINE, i + 1);
    engine.routes[i].depth = engine.ccRoutes[i].depth = 100;
    engine.routes[i].amount = engine.ccRoutes[i].amount = 50;
    engine.ccRoutes[i].channel = 1;
  }
  engine.serviceMicros = now;
  memset(engine.tracks, 0, sizeof(engine.tracks));
  memset(&engine.chord, 0, sizeof(engine.chord));
  dsArrangerInit(engine.arranger);
  engine.nextArrangerPosition = 1;
  for (byte i = 0; i < 4; ++i) engine.chord.lengths[i] = 4;
  engine.chord.queuedPattern = 255;
  engine.chord.maxNotes = 25;
  engine.chord.channel = 1;
  engine.chord.voice = 1;
  engine.chord.pendingVoice = 1;
  engine.chord.dynamics = 70;
  engine.chord.strumStyle = 1;
  engine.chord.strumLength = 15;
  engine.meterNumerator = 4;
  engine.meterDenominator = 3;
  for (byte denominator = 1; denominator <= 5; ++denominator) {
    uint16_t divisor = 1u << (denominator - 1);
    uint16_t beat = 192u / divisor;
    if (divisions[DS_LATTICE_METRO] == 96u / divisor &&
        divisions[DS_LATTICE_MEASURE] % beat == 0 &&
        divisions[DS_LATTICE_MEASURE] / beat >= 1 && divisions[DS_LATTICE_MEASURE] / beat <= 99) {
      engine.meterNumerator = divisions[DS_LATTICE_MEASURE] / beat;
      engine.meterDenominator = denominator;
      break;
    }
  }
  // Default to Norns' "step" duration when the caller's division is a
  // recognized Dreamsequence value; retain a valid fallback otherwise.
  if (dsDivisionIndex(divisions[DS_LATTICE_CHORD])) {
    engine.chord.duration = divisions[DS_LATTICE_CHORD];
    engine.chord.durationIndex = 0;
  }
  else {
    engine.chord.duration = 192;
    engine.chord.durationIndex = 15;
  }
  for (byte i = 0; i < 3; ++i) {
    dsSeqInitTrack(engine.tracks[i].sequence);
    if (dsDivisionIndex(divisions[DS_LATTICE_SEQ_1 + i])) {
      engine.tracks[i].duration = divisions[DS_LATTICE_SEQ_1 + i];
      engine.tracks[i].durationIndex = 0;
    }
    else {
      engine.tracks[i].duration = 24;
      engine.tracks[i].durationIndex = 8;
    }
    engine.tracks[i].channel = 1;
    engine.tracks[i].voice = 1;
    engine.tracks[i].pending.voice = 1;
    engine.tracks[i].dynamics = 70;
  }
  memset(&engine.harmony, 0, sizeof(engine.harmony));
  if (!dsSetChord(engine.harmony, 1, 1, false, 0)) return false;
  for (byte scale = 1; scale <= 9; ++scale)
    for (byte mask = 1; mask <= 8; ++mask) {
      engine.scaleMasks[scale - 1][mask - 1] = dsDefaultScaleMask(scale, mask);
      engine.scaleMaskPresets[scale - 1][mask - 1] = dsMaskPresetMatchSorted(engine.scaleMasks[scale - 1][mask - 1]);
    }
  memcpy(engine.harmony.masks, engine.scaleMasks[0], sizeof(engine.harmony.masks));
  memcpy(engine.harmony.maskPresets, engine.scaleMaskPresets[0], sizeof(engine.harmony.maskPresets));
  memset(&engine.cvHarmonizer, 0, sizeof(engine.cvHarmonizer));
  engine.cvHarmonizer.config.duration = 48;
  engine.cvHarmonizer.config.map = 1;
  engine.cvHarmonizer.config.channel = 1;
  engine.cvHarmonizer.config.dynamics = 70;
  engine.cvHarmonizer.config.dedupeTicks = 2;
  engine.cvHarmonizer.chordRetrigger = true;
  memset(&engine.cvPending, 0, sizeof(engine.cvPending));
  memset(&engine.midiHarmonizer, 0, sizeof(engine.midiHarmonizer));
  engine.midiHarmonizer.duration = 48;
  engine.midiHarmonizer.map = 1;
  engine.midiHarmonizer.channel = 1;
  engine.midiHarmonizer.dynamics = 70;
  engine.midiHarmonizer.dedupeTicks = 2;
  engine.midiHarmonizer.enabled = true;
  engine.midiPendingHead = engine.midiPendingCount = 0;
  engine.midiVoice = 1;
  engine.midiDurationIndex = 10;
  engine.midiInputPort = 1;
  memset(engine.midiEventValues, 1, sizeof(engine.midiEventValues));
  engine.cvCenter = 0;
  engine.cvAmplitude = 0;
  engine.cvSource = 0;
  engine.cvVoice = 1;
  engine.cvDivisionIndex = 0;
  dsSprocketInit(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM], 2, swings[DS_LATTICE_CV_HARM]);
  engine.cvDurationIndex = dsDivisionIndex(engine.cvHarmonizer.config.duration);
  for (byte i = 0; i < 4; ++i) engine.crowOutputMode[i] = i + 2;
  engine.randomDraw = randomDraw;
  engine.randomContext = randomContext;
  engine.randomOwner = NULL;
  engine.generator = NULL;
  engine.asyncEngine = NULL;
  engine.virtualCv = NULL;
  engine.virtualNotes = NULL;
  engine.midiSongContinue = true;
  engine.midiClockOutput = false;
  engine.transportPauseRequested = false;
  engine.transportPaused = false;
  engine.transportSeeking = false;
  engine.selectedTrack = 0;
  engine.otherCallback = NULL;
  engine.otherContext = NULL;
  engine.chordLookup = NULL;
  engine.chordLookupContext = NULL;
  engine.arrangerEvents = NULL;
  engine.arrangerEventsContext = NULL;
  engine.arrangerEnabled = false;
  engine.arrangementEnded = false;
  engine.dedupeTicks = 2;
  engine.dedupeIndex = 1;
  return true;
}

boolean dsEngineSetScaleMask(DsEngine& engine, byte scale, byte mask, uint16_t intervals) {
  if (scale < 1 || scale > 9 || mask < 1 || mask > 8 || (intervals & 0xf000u)) return false;
  engine.scaleMasks[scale - 1][mask - 1] = intervals;
  byte preset = dsMaskPresetMatchSorted(intervals);
  engine.scaleMaskPresets[scale - 1][mask - 1] = preset;
  if (engine.harmony.scale == scale) {
    engine.harmony.masks[mask - 1] = intervals;
    engine.harmony.maskPresets[mask - 1] = preset;
  }
  return true;
}

boolean dsEngineSetMaskPreset(DsEngine& engine, byte scale, byte mask, byte preset) {
  if (!dsMaskPreset(preset) || scale < 1 || scale > 9 || mask < 1 || mask > 8) return false;
  engine.scaleMasks[scale - 1][mask - 1] = dsMaskPresetBits(preset);
  engine.scaleMaskPresets[scale - 1][mask - 1] = preset;
  if (engine.harmony.scale == scale) {
    engine.harmony.masks[mask - 1] = engine.scaleMasks[scale - 1][mask - 1];
    engine.harmony.maskPresets[mask - 1] = preset;
  }
  return true;
}

DsParamCall dsEnginePrepareScale(DsEngine& engine, byte scale, DsNoteMapContext& harmony) {
  if (scale < 1 || scale > 9) return DS_PARAM_ERROR;
  DsNoteMapContext next = engine.harmony;
  DsCustomChordStatus custom = DS_CUSTOM_DEFAULT;
  uint32_t intervals = 0;
  if (engine.chord.hasCurrentChord && engine.chordLookup) {
    custom = engine.chordLookup(engine.chordLookupContext, scale, engine.chord.lastPattern,
                                next.degree, engine.chord.lastStep, intervals);
    if (custom == DS_CUSTOM_BUSY) return DS_PARAM_BUSY;
    if (custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) return DS_PARAM_ERROR;
  }
  if (!dsSetChord(next, scale, next.degree, custom == DS_CUSTOM_PRESENT, intervals)) return DS_PARAM_ERROR;
  memcpy(next.masks, engine.scaleMasks[scale - 1], sizeof(next.masks));
  memcpy(next.maskPresets, engine.scaleMaskPresets[scale - 1], sizeof(next.maskPresets));
  harmony = next;
  return DS_PARAM_READY;
}

DsParamCall dsEnginePreloadFirstChord(DsEngine& engine, DsCustomChordLookup lookup, void* context) {
  if (engine.runtime.lattice.pulsing || (engine.asyncEngine &&
      (engine.asyncEngine->runtime.servicing || engine.asyncEngine->runtime.continuation.active))) return DS_PARAM_BUSY;
  byte pattern = engine.chord.activePattern;
  if (pattern > 3 || engine.harmony.scale < 1 || engine.harmony.scale > 9) return DS_PARAM_ERROR;
  byte degree = engine.chord.steps[pattern][0];
  if (!degree) degree = engine.harmony.degree;
  if (degree < 1 || degree > 14) return DS_PARAM_ERROR;
  uint32_t intervals = 0;
  DsCustomChordStatus custom = lookup ? lookup(context, engine.harmony.scale, pattern, degree, 0, intervals) : DS_CUSTOM_DEFAULT;
  if (custom == DS_CUSTOM_BUSY) return DS_PARAM_BUSY;
  if ((custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) || (intervals & 0xff000000u)) return DS_PARAM_ERROR;
  DsNoteMapContext next = engine.harmony;
  if (!dsSetChord(next, next.scale, degree, custom == DS_CUSTOM_PRESENT, intervals)) return DS_PARAM_ERROR;
  engine.harmony = next;
  engine.chord.lastPattern = pattern;
  engine.chord.lastStep = 0;
  engine.chord.hasCurrentChord = true;
  return DS_PARAM_READY;
}

boolean dsEngineDraw(DsEngine& engine, byte maximum, byte& value) {
  if (engine.randomOwner) return false;
  value = engine.randomDraw(engine.randomContext, maximum);
  return value >= 1 && value <= maximum;
}

boolean dsEngineLfoSignal(DsEngine& engine, uint32_t now, DsLfoSignal signal) {
  // Validate every update before changing any live oscillator. Applying the
  // signal to a copy is deterministic and keeps stack use to one LFO.
  for (byte i = 0; i < 4; ++i) {
    DsLfo candidate = engine.lfos[i];
    if (!dsLfoApplySignal(candidate, now, signal)) return false;
  }
  for (byte i = 0; i < 4; ++i) if (!dsLfoApplySignal(engine.lfos[i], now, signal)) return false;
  return true;
}

boolean dsEngineSetRoute(DsEngine& engine, byte index, const DsModRoute& route) {
  if (index > 3 || !dsModTargetValid(route.target) || route.depth > 100 ||
      route.amount < -100 || route.amount > 100 || route.offset < -32767 ||
      (route.enabled && (route.target == DS_MOD_OFF || engine.ccRoutes[index].enabled))) return false;
  engine.routes[index] = route;
  return true;
}

boolean dsEngineClockCcReserved(const DsEngine& engine, byte channel, byte control) {
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  const DsAsyncEngine* async = engine.asyncEngine;
  const DsVirtualClockBus* clock = async ? async->virtualClock : NULL;
  const DsClockCcSink* sink = clock ? clock->ccSink : NULL;
  if (!clock || !clock->active || !sink) return false;
  if (clock->engineOwner != async || !sink->active || sink->owner != clock ||
      sink->channel < 1 || sink->channel > 16 || sink->control > 127) return true;
  return sink->channel == channel && sink->control == control;
#else
  return false;
#endif
}

boolean dsEngineSetCcRoute(DsEngine& engine, byte index, const DsCcRoute& route) {
  if (index > 3 || route.channel < 1 || route.channel > 16 || route.control > 127 ||
      route.base > 127 || route.depth > 100 || route.amount < -127 || route.offset < -32767 ||
      (route.enabled && (engine.routes[index].enabled ||
       dsEngineClockCcReserved(engine, route.channel, route.control)))) return false;
  if (engine.virtualCv) {
    if (engine.virtualCv->owner != &engine) return false;
    for (byte i = 0; i < 4; ++i)
      if (route.enabled && engine.virtualCv->ccRoutes[i].enabled && route.channel == engine.virtualCv->ccRoutes[i].channel &&
          route.control == engine.virtualCv->ccRoutes[i].control) return false;
  }
  for (byte i = 0; i < 4; ++i) {
    if (i != index && route.enabled && engine.ccRoutes[i].enabled &&
        route.channel == engine.ccRoutes[i].channel && route.control == engine.ccRoutes[i].control &&
        route.base != engine.ccRoutes[i].base) return false;
  }
  DsCcRoute previousRoutes[4];
  DsCcOutputState previousState[4];
  memcpy(previousRoutes, engine.ccRoutes, sizeof(previousRoutes));
  memcpy(previousState, engine.ccState, sizeof(previousState));
  engine.ccRoutes[index] = route;
  memset(engine.ccState, 0, sizeof(engine.ccState));
  for (byte i = 0; i < 4; ++i) {
    boolean found = false;
    for (byte pass = 0; pass < 2 && !found; ++pass) {
      for (byte j = 0; j < 4; ++j) {
        if ((previousRoutes[j].enabled ? 0 : 1) == pass && previousState[j].sent &&
            previousRoutes[j].channel == engine.ccRoutes[i].channel &&
            previousRoutes[j].control == engine.ccRoutes[i].control) {
          engine.ccState[i] = previousState[j];
          found = true;
          break;
        }
      }
    }
  }
  return true;
}

boolean dsEngineServiceCc(DsEngine& engine, uint32_t now) {
  for (byte i = 0; i < 4; ++i) {
    const DsCcRoute& route = engine.ccRoutes[i];
    if (!route.enabled) continue;
    boolean leader = true;
    for (byte j = 0; j < i; ++j) {
      if (engine.ccRoutes[j].enabled && engine.ccRoutes[j].channel == route.channel &&
          engine.ccRoutes[j].control == route.control) leader = false;
    }
    if (!leader) continue;
    int32_t value = route.base;
    for (byte j = i; j < 4; ++j) {
      const DsCcRoute& contribution = engine.ccRoutes[j];
      if (!contribution.enabled || contribution.channel != route.channel || contribution.control != route.control) continue;
      int32_t sample = (int32_t)dsLfoSample(engine.lfos[j]) * contribution.depth / 100 + contribution.offset;
      if (sample > 32767) sample = 32767;
      if (sample < -32767) sample = -32767;
      value += sample * contribution.amount / 32767;
    }
    byte target = value < 0 ? 0 : (value > 127 ? 127 : value);
    DsCcOutputState& state = engine.ccState[i];
    if (state.sent && (target == state.lastValue || (uint32_t)(now - state.lastSentMicros) < 40000)) continue;
    if (!dsMidiQueueCc(route.channel, route.control, target)) return false;
    state.lastSentMicros = now;
    state.lastValue = target;
    state.sent = true;
  }
  return true;
}

boolean dsEngineDynamicsModulation(const DsEngine& engine, byte target, int16_t& modulation) {
  if (target < DS_MOD_SEQ1_DYNAMICS || !dsModTargetValid(target)) return false;
  int32_t sum = 0;
  for (byte i = 0; i < 4; ++i) {
    const DsModRoute& route = engine.routes[i];
    if (!route.enabled || route.target != target) continue;
    if (route.depth > 100 || route.amount < -100 || route.amount > 100 || route.offset < -32767) return false;
    int32_t sample = (int32_t)dsLfoSample(engine.lfos[i]) * route.depth / 100 + route.offset;
    if (sample > 32767) sample = 32767;
    if (sample < -32767) sample = -32767;
    sum += sample * route.amount / 32767;
  }
  modulation = (int16_t)sum;
  return true;
}

boolean dsEngineResolveDynamics(const DsEngine& engine, byte target, byte base, byte& effective) {
  if (base > 100) return false;
  int16_t modulation = 0;
  if (!dsEngineDynamicsModulation(engine, target, modulation)) return false;
  int32_t sum = (int32_t)base + modulation;
  effective = sum < 0 ? 0 : (sum > 100 ? 100 : sum);
  return true;
}

boolean dsEngineMidiClockOnsetsBlocked(const DsEngine& engine) {
  if (!engine.asyncEngine) return false;
  const DsAsyncRuntime& runtime = engine.asyncEngine->runtime;
  return runtime.midiSyncLost || runtime.midiRestartRequired ||
    (runtime.midiClock && runtime.midiClock->status != DS_MIDI_CLOCK_INPUT_RUNNING);
}

void dsEngineDiscardPendingOnsets(DsEngine& engine) {
  for (byte i = 0; i < 3; ++i) engine.tracks[i].pending.count = engine.tracks[i].pending.next = 0;
  engine.chord.pendingCount = engine.chord.pendingNext = 0;
  dsStrumCancel(engine.chord.strum);
  engine.cvPending.active = false;
  engine.midiPendingHead = engine.midiPendingCount = 0;
}

DsSeqPlaybackResult dsEngineFlushChord(DsEngine& engine) {
  DsEngineChord& chord = engine.chord;
  if (chord.pendingCount > 64 || chord.pendingNext > chord.pendingCount) return DS_SEQ_INVALID;
  if (!chord.pendingCount) return DS_SEQ_PLAYED;
  if (chord.pendingVoice < 1 || chord.pendingVoice > DS_VOICE_SILENT ||
      (chord.pendingVoice > 1 && chord.pendingVoice < DS_VOICE_SILENT &&
       (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes)))
    return DS_SEQ_INVALID;
  const bool strumming = chord.strum.active;
  while (chord.pendingNext < chord.pendingCount) {
    byte index = chord.pendingNext;
    if (strumming && !dsStrumNext(chord.strum, engine.serviceMicros, index)) return DS_SEQ_PLAYED;
    if (index >= chord.pendingCount) return DS_SEQ_INVALID;
    const byte note = chord.pendingNotes[index];
    const byte velocity = chord.pendingVelocities[index];
    if (!strumming || (note <= 127 && velocity)) {
      DsMidiResult result = chord.pendingVoice == DS_VOICE_SILENT ? DS_MIDI_ACCEPTED : chord.pendingVoice == 1 ?
        dsMidiRequest(engine.runtime.notes, note, velocity, chord.pendingChannel, chord.pendingDuration, chord.pendingDedupe) :
        dsVirtualCvNoteRequest(*engine.virtualNotes, *engine.virtualCv, chord.pendingVoice - 2,
          note, velocity, chord.pendingDuration, chord.pendingDedupe, engine.serviceMicros);
      if (result == DS_MIDI_BUSY) return DS_SEQ_PENDING;
      if (result == DS_MIDI_INVALID) return DS_SEQ_INVALID;
    }
    if (strumming && !dsStrumAcknowledge(chord.strum, engine.serviceMicros, engine.runtime.clock.beatMicros))
      return DS_SEQ_INVALID;
    ++chord.pendingNext;
    if (strumming && !chord.strum.active) break;
  }
  chord.pendingNext = chord.pendingCount = 0;
  return DS_SEQ_PLAYED;
}

// Queue voicing for the current harmony through the same scheduler used by
// chord steps and editor auditions.
DsSeqPlaybackResult dsEngineScheduleChord(DsEngine& engine) {
  if (engine.transportSeeking) return DS_SEQ_PLAYED;
  DsEngineChord& chord = engine.chord;
  byte dynamicsBase;
  boolean dynamicsFractional;
  if (!dsChordDynamicsParts(chord.dynamics, dynamicsBase, dynamicsFractional)) return DS_SEQ_INVALID;
  int8_t rampIntegral;
  boolean rampFractional;
  if (!dsSignedPercentParts(chord.ramp, rampIntegral, rampFractional)) return DS_SEQ_INVALID;
  boolean exactVelocity = dynamicsFractional || rampFractional;
  byte fractionalVelocity = 0;
  double fractionalEffective = 0;
  if (exactVelocity) {
    int16_t modulation = 0;
    if (!dsEngineDynamicsModulation(engine, DS_MOD_CHORD_DYNAMICS, modulation)) return DS_SEQ_INVALID;
    if (!dsVelocityAddModulation(chord.dynamics, modulation, fractionalEffective)) return DS_SEQ_INVALID;
    if (!rampIntegral && !rampFractional && !dsVelocityUnramped(fractionalEffective, fractionalVelocity)) return DS_SEQ_INVALID;
  }
  int16_t tones[64];
  byte count = 0;
  if (!dsTransformChord(engine.harmony, chord.range, chord.maxNotes, chord.inversion, tones, 64, count)) return DS_SEQ_INVALID;
  chord.pendingChannel = chord.channel;
  chord.pendingVoice = chord.voice;
  chord.pendingDuration = chord.duration;
  chord.pendingDedupe = engine.dedupeTicks;
  byte dynamics = 0;
  if (!exactVelocity && !dsEngineResolveDynamics(engine, DS_MOD_CHORD_DYNAMICS, dynamicsBase, dynamics)) return DS_SEQ_INVALID;
  dsStrumCancel(chord.strum);
  chord.pendingCount = chord.pendingNext = 0;
  for (byte i = 0; i < count; ++i) {
    int note = tones[i] + engine.harmony.tonic + chord.octave * 12 + 48;
    int span = count == 1 ? 1 : count - 1;
    int ordinal = chord.strumStyle == 3 ? count - 1 - i : i;
    int scaled = dynamics * (100 * span + rampIntegral * ordinal);
    int maximum = 10000 * span;
    if (scaled > maximum) scaled = maximum;
    if (exactVelocity && (rampIntegral || rampFractional) &&
        !dsVelocityRampedFractional(fractionalEffective, chord.ramp, ordinal, span, fractionalVelocity)) return DS_SEQ_INVALID;
    byte velocity = exactVelocity ? fractionalVelocity : ((int32_t)scaled * 127) / maximum;
    if (chord.strumStyle != 1 || (note >= 0 && note <= 127 && velocity)) {
      chord.pendingNotes[chord.pendingCount] = note >= 0 && note <= 127 ? note : 255;
      chord.pendingVelocities[chord.pendingCount++] = velocity;
    }
  }
  if (chord.strumStyle != 1 && chord.pendingCount &&
      !dsStrumStart(chord.strum, chord.pendingCount, chord.strumStyle - 1, chord.strumLength,
                    chord.strumCurve, engine.runtime.lattice.parts[DS_LATTICE_CHORD].division,
                    engine.serviceMicros)) return DS_SEQ_INVALID;
  DsSeqPlaybackResult result = dsEngineFlushChord(engine);
  if (result == DS_SEQ_PENDING) engine.runtime.outputBlocked = true;
  return result;
}

boolean dsEngineChordTarget(DsEngine& engine, byte& pattern, byte& position, boolean& consumesQueue) {
  DsEngineChord& chord = engine.chord;
  byte dynamicsBase; boolean dynamicsFractional; int8_t rampBase; boolean rampFractional;
  if (!dsChordDynamicsParts(chord.dynamics, dynamicsBase, dynamicsFractional) ||
      !dsSignedPercentParts(chord.ramp, rampBase, rampFractional)) return false;
  if (chord.activePattern > 3 || (chord.queuedPattern > 3 && chord.queuedPattern != 255) ||
      chord.position > 16 || (chord.pendingCount && !chord.strum.active) || chord.range > 64 || chord.maxNotes < 1 ||
      chord.maxNotes > 25 || chord.inversion > 16 || chord.octave < -4 || chord.octave > 4 ||
      chord.channel < 1 || chord.channel > 16 || chord.duration < 1 || chord.duration > 1536 || chord.strumStyle < 1 ||
      chord.strumStyle > 3 || chord.strumLength < 1 || chord.strumLength > 15 ||
      chord.strumCurve < -100 || chord.strumCurve > 100) return false;
  for (byte i = 0; i < 4; ++i) if (chord.lengths[i] < 1 || chord.lengths[i] > 16) return false;
  pattern = chord.activePattern;
  position = chord.position + 1;
  consumesQueue = false;
  if (chord.position >= chord.lengths[pattern]) {
    if (chord.queuedPattern != 255) {
      pattern = chord.queuedPattern;
      consumesQueue = true;
    }
    position = 1;
  }
  return true;
}

DsChordAdvanceResult dsEngineAdvanceChordAttempt(DsEngine& engine, boolean selectionPrepared) {
  DsEngineChord& chord = engine.chord;
  if (chord.voice < 1 || chord.voice > DS_VOICE_SILENT ||
      (chord.voice > 1 && chord.voice < DS_VOICE_SILENT &&
       (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes)))
    return DS_CHORD_ADVANCE_ERROR;
  byte pattern = 0, position = 0;
  boolean consumesQueue = false;
  if (!dsEngineChordTarget(engine, pattern, position, consumesQueue)) return DS_CHORD_ADVANCE_ERROR;
  if (selectionPrepared) {
    pattern = chord.activePattern;
    position = chord.position;
    consumesQueue = false;
    if (position < 1 || position > 16) return DS_CHORD_ADVANCE_ERROR;
  }
  else if (engine.arrangerEnabled && engine.arranger.position && engine.arrangerEvents) {
    chord.activePattern = pattern;
    chord.position = position;
    if (consumesQueue) chord.queuedPattern = 255;
    consumesQueue = false;
    if (!engine.arrangerEvents(engine.arrangerEventsContext, engine, engine.arranger.position, position, 2)) return DS_CHORD_ADVANCE_ERROR;
    pattern = chord.activePattern;
    position = chord.position;
    if (pattern > 3 || position < 1 || position > 16) return DS_CHORD_ADVANCE_ERROR;
  }
  byte degree = chord.steps[pattern][position - 1];
  if (degree > 14) return DS_CHORD_ADVANCE_ERROR;
  DsCustomChordStatus custom = DS_CUSTOM_DEFAULT;
  uint32_t intervals = 0;
  if (degree && engine.chordLookup) {
    custom = engine.chordLookup(engine.chordLookupContext, engine.harmony.scale, pattern, degree, position - 1, intervals);
    if (custom == DS_CUSTOM_BUSY) return DS_CHORD_ADVANCE_BUSY;
    if ((custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) || (intervals & 0xff000000u)) return DS_CHORD_ADVANCE_ERROR;
  }
  chord.activePattern = pattern;
  chord.position = position;
  if (consumesQueue) chord.queuedPattern = 255;
  engine.cvHarmonizer.chordRetrigger = true;
  if (degree) {
    if (!dsSetChord(engine.harmony, engine.harmony.scale, degree, custom == DS_CUSTOM_PRESENT, intervals)) return DS_CHORD_ADVANCE_ERROR;
    chord.lastPattern = pattern;
    chord.lastStep = position - 1;
    chord.hasCurrentChord = true;
    if (!chord.muted && dsEngineScheduleChord(engine) == DS_SEQ_INVALID) return DS_CHORD_ADVANCE_ERROR;
  }
  DsSeqSignal signal = degree ? DS_SEQ_CHORD_STEP : DS_SEQ_EMPTY_STEP;
  for (byte i = 0; i < 3; ++i) {
    if (!dsEngineSeqApplySignal(engine.tracks[i], signal)) return DS_CHORD_ADVANCE_ERROR;
  }
  return DS_CHORD_ADVANCE_DONE;
}

boolean dsEngineAdvanceChordImpl(DsEngine& engine, boolean selectionPrepared) {
  return dsEngineAdvanceChordAttempt(engine, selectionPrepared) == DS_CHORD_ADVANCE_DONE;
}

boolean dsEngineAdvanceChord(DsEngine& engine) {
  return dsEngineAdvanceChordImpl(engine, false);
}

DsArrangerResult dsEngineArrangerTarget(DsEngine& engine, byte& segment, byte& step, byte& pattern, boolean& boundary) {
  DsEngineChord& chord = engine.chord;
  if (chord.activePattern > 3 || chord.lengths[chord.activePattern] < 1 ||
      chord.lengths[chord.activePattern] > 16) return DS_ARRANGER_INVALID;
  boundary = (!engine.arranger.position && !chord.position) || chord.position >= chord.lengths[chord.activePattern];
  if (boundary) {
    DsArranger preview = engine.arranger;
    DsArrangerResult result = dsArrangerAdvance(preview, pattern);
    if (result != DS_ARRANGER_STEP) return result;
    segment = preview.position;
    step = 1;
  }
  else {
    segment = engine.arranger.position;
    step = chord.position + 1;
    pattern = chord.activePattern + 1;
  }
  return DS_ARRANGER_STEP;
}

boolean dsEngineFinishArrangement(DsEngine& engine) {
  if (engine.arranger.raw[0] > 4) return false;
  byte pattern = 0;
  if (dsArrangerAdvance(engine.arranger, pattern) != DS_ARRANGER_END) return false;
  if (engine.arranger.raw[0]) engine.chord.activePattern = engine.arranger.raw[0] - 1;
  engine.chord.position = 0;
  engine.chord.queuedPattern = 255;
  return true;
}

boolean dsEngineSetArranger(DsEngine& engine, boolean enabled, DsArrangerEvents events, void* context) {
  if (enabled && !events) return false;
  engine.arrangerEnabled = enabled;
  engine.arrangerEvents = events;
  engine.arrangerEventsContext = context;
  engine.arrangementEnded = false;
  return true;
}

boolean dsEngineSetCvSource(DsEngine& engine, byte source, int32_t center, int32_t amplitude) {
  if (source > 4 || amplitude < 0 || (int64_t)center - amplitude < INT32_MIN ||
      (int64_t)center + amplitude > INT32_MAX) return false;
  engine.cvSource = source;
  engine.cvCenter = center;
  engine.cvAmplitude = amplitude;
  return true;
}

DsHarmonizerResult dsEngineHarmonizerPlay(DsEngine& engine, const DsHarmonizerConfig& config,
                                         int32_t note, byte voice) {
  if (voice == 1) return dsHarmonizerPlay(config, engine.runtime.notes, note);
  if (voice == DS_VOICE_SILENT) return dsHarmonizerValid(config) ? DS_HARM_SILENT : DS_HARM_INVALID;
  if (voice < 2 || voice > 17 || !engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes)
    return DS_HARM_INVALID;
  if (note < 0 || note > 127 || !config.dynamics) return DS_HARM_SILENT;
  byte velocity;
  if (!dsVelocityUnramped(config.dynamics, velocity)) return DS_HARM_INVALID;
  if (!velocity) return DS_HARM_SILENT;
  DsMidiResult result = dsVirtualCvNoteRequest(*engine.virtualNotes, *engine.virtualCv, voice - 2,
    note, velocity, config.duration, config.dedupeTicks, engine.serviceMicros);
  return result == DS_MIDI_BUSY ? DS_HARM_BUSY : result == DS_MIDI_INVALID ? DS_HARM_INVALID : DS_HARM_PLAYED;
}

static boolean dsHarmonizerCapturePending(DsCvPending& pending, const DsHarmonizerConfig& config,
                                           byte note, byte voice) {
  byte velocity;
  if (!dsHarmonizerValid(config) || !dsVelocityUnramped(config.dynamics, velocity)) return false;
  pending.duration = config.duration;
  pending.channel = config.channel;
  pending.dedupeTicks = config.dedupeTicks;
  pending.velocity = velocity;
  pending.note = note;
  pending.voice = voice;
  pending.active = true;
  return true;
}

static DsHarmonizerResult dsHarmonizerPlayPending(DsEngine& engine, const DsCvPending& pending) {
  if (pending.channel < 1 || pending.channel > 16 || pending.note > 127 || pending.velocity > 127 ||
      pending.duration < 1 || pending.duration > 1536 || pending.dedupeTicks > 48) return DS_HARM_INVALID;
  if (pending.voice == DS_VOICE_SILENT) return DS_HARM_SILENT;
  if (pending.voice != 1 && (pending.voice < 2 || pending.voice > 17 || !engine.virtualCv ||
      engine.virtualCv->owner != &engine || !engine.virtualNotes)) return DS_HARM_INVALID;
  if (!pending.velocity) return DS_HARM_SILENT;
  DsMidiResult result;
  if (pending.voice == 1) {
    result = dsMidiRequest(engine.runtime.notes, pending.note, pending.velocity, pending.channel,
                           pending.duration, pending.dedupeTicks);
  } else {
    result = dsVirtualCvNoteRequest(*engine.virtualNotes, *engine.virtualCv, pending.voice - 2,
      pending.note, pending.velocity, pending.duration, pending.dedupeTicks, engine.serviceMicros);
  }
  return result == DS_MIDI_BUSY ? DS_HARM_BUSY : result == DS_MIDI_INVALID ? DS_HARM_INVALID : DS_HARM_PLAYED;
}

boolean dsEngineCvTrigger(DsEngine& engine, int32_t voltage) {
  if (engine.runtime.fault || engine.runtime.notes.panic || engine.cvPending.active) return false;
  DsCvHarmonizer& cv = engine.cvHarmonizer;
  int16_t modulation;
  double dynamics;
  if (!dsEngineDynamicsModulation(engine, DS_MOD_CV_HARM_DYNAMICS, modulation) ||
      !dsVelocityAddModulation(cv.config.dynamics, modulation, dynamics)) return false;
  DsHarmonizerConfig effective = cv.config;
  effective.dynamics = dynamics;
  const byte voice = engine.transportSeeking ? DS_VOICE_SILENT : engine.cvVoice;
  if (voice != 1) {
    if (!dsHarmonizerValid(cv.config)) return false;
    if (!cv.config.enabled) return true;
    int32_t mapped;
    if (!dsMapNote(engine.harmony, cv.config.map, dsHarmonizerVoltageIndex(voltage), cv.config.octave, mapped)) return false;
    mapped += 36;
    DsHarmonizerResult result = DS_HARM_SILENT;
    if (cv.chordRetrigger || !cv.autoRest || !cv.hasPrevious || cv.previousNote != mapped)
      result = dsEngineHarmonizerPlay(engine, effective, mapped, voice);
    if (result == DS_HARM_INVALID || mapped < INT16_MIN || mapped > INT16_MAX) return false;
    if (result == DS_HARM_BUSY) {
      if (!dsHarmonizerCapturePending(engine.cvPending, effective, mapped, voice)) return false;
      engine.runtime.outputBlocked = true;
    }
    cv.previousNote = mapped;
    cv.hasPrevious = true;
    cv.chordRetrigger = false;
    return true;
  }
  DsCvHarmonizer sampled = cv;
  sampled.config = effective;
  DsHarmonizerResult result = dsHarmonizerCvSample(sampled, engine.harmony, engine.runtime.notes, voltage);
  cv.previousNote = sampled.previousNote;
  cv.hasPrevious = sampled.hasPrevious;
  cv.chordRetrigger = sampled.chordRetrigger;
  if (result == DS_HARM_INVALID) return false;
  if (result == DS_HARM_BUSY) {
    int32_t mapped;
    if (!dsMapNote(engine.harmony, cv.config.map, dsHarmonizerVoltageIndex(voltage), cv.config.octave, mapped) ||
        mapped < -36 || mapped > 91) return false;
    if (!dsHarmonizerCapturePending(engine.cvPending, effective, mapped + 36, 1)) return false;
    cv.previousNote = mapped + 36;
    cv.hasPrevious = true;
    cv.chordRetrigger = false;
    engine.runtime.outputBlocked = true;
  }
  return true;
}

DsHarmonizerResult dsEngineFlushCv(DsEngine& engine) {
  if (!engine.cvPending.active) return DS_HARM_SILENT;
  DsHarmonizerResult result = dsHarmonizerPlayPending(engine, engine.cvPending);
  if (result != DS_HARM_BUSY && result != DS_HARM_INVALID) engine.cvPending.active = false;
  return result;
}

// Capture the mapped note and its route at input time. A full queue is a
// recoverable fault, never an unnoticed dropped note or a mismatched note-off.
boolean dsEngineMidiInput(DsEngine& engine, byte note, byte velocity) {
  if (note > 127 || velocity > 127 || !dsHarmonizerValid(engine.midiHarmonizer)) return false;
  if (dsEngineMidiClockOnsetsBlocked(engine)) return true;
  if (!velocity || !engine.midiHarmonizer.enabled) return true;
  int32_t mapped;
  if (!dsMapNote(engine.harmony, engine.midiHarmonizer.map, (int32_t)note - 35,
                 engine.midiHarmonizer.octave, mapped)) return false;
  mapped += 36;
  int16_t modulation;
  double dynamics;
  if (!dsEngineDynamicsModulation(engine, DS_MOD_MIDI_HARM_DYNAMICS, modulation) ||
      !dsVelocityAddModulation(engine.midiHarmonizer.dynamics, modulation, dynamics)) return false;
  if (mapped < 0 || mapped > 127 || !dynamics) return true;
  if (engine.midiPendingCount >= 8 || engine.runtime.fault || engine.runtime.notes.panic) return false;
  byte tail = (engine.midiPendingHead + engine.midiPendingCount) % 8;
  DsCvPending& pending = engine.midiPending[tail];
  DsHarmonizerConfig effective = engine.midiHarmonizer;
  effective.dynamics = dynamics;
  if (!dsHarmonizerCapturePending(pending, effective, mapped, engine.midiVoice)) return false;
  ++engine.midiPendingCount;
  return true;
}

DsHarmonizerResult dsEngineFlushMidiInput(DsEngine& engine) {
  if (!engine.midiPendingCount) return DS_HARM_SILENT;
  DsCvPending& pending = engine.midiPending[engine.midiPendingHead];
  DsHarmonizerResult result = dsHarmonizerPlayPending(engine, pending);
  if (result != DS_HARM_BUSY && result != DS_HARM_INVALID) {
    pending.active = false;
    engine.midiPendingHead = (engine.midiPendingHead + 1) % 8;
    --engine.midiPendingCount;
  }
  return result;
}

boolean dsEngineRequestPause(DsEngine& engine) {
  if (!engine.runtime.lattice.enabled || engine.runtime.fault || engine.runtime.lattice.fault ||
      engine.transportPauseRequested || engine.transportPaused) return false;
  engine.transportPauseRequested = true;
  return true;
}

boolean dsEngineCancelPause(DsEngine& engine) {
  if (!engine.transportPauseRequested || engine.transportPaused) return false;
  engine.transportPauseRequested = false;
  return true;
}

boolean dsEngineResumePause(DsEngine& engine) {
  DsLattice& lattice = engine.runtime.lattice;
  if (!engine.transportPaused || lattice.pulsing || lattice.fault || engine.runtime.fault || engine.runtime.notes.panic)
    return false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) lattice.parts[i].enabled = true;
  lattice.enabled = true;
  engine.transportPaused = false;
  return true;
}

DsSeqPlaybackResult dsEngineFlushSequence(DsEngine& engine, DsSeqPending& pending) {
  if (pending.count > 12 || pending.next > pending.count) return DS_SEQ_INVALID;
  if (!pending.count) return DS_SEQ_PLAYED;
  if (pending.voice < 1 || pending.voice > DS_VOICE_SILENT) return DS_SEQ_INVALID;
  if (pending.voice == DS_VOICE_SILENT || engine.transportSeeking) {
    pending.count = pending.next = 0;
    return DS_SEQ_PLAYED;
  }
  if (pending.voice == 1) return dsSeqFlushPending(pending, engine.runtime.notes);
  if (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes) return DS_SEQ_INVALID;
  while (pending.next < pending.count) {
    DsMidiResult result = dsVirtualCvNoteRequest(*engine.virtualNotes, *engine.virtualCv, pending.voice - 2,
      pending.notes[pending.next], pending.velocity, pending.duration, pending.dedupeTicks, engine.serviceMicros);
    if (result == DS_MIDI_BUSY) return DS_SEQ_PENDING;
    if (result == DS_MIDI_INVALID) return DS_SEQ_INVALID;
    ++pending.next;
  }
  pending.count = pending.next = 0;
  return DS_SEQ_PLAYED;
}

boolean dsEngineDispatchPart(DsEngine& engine, DsLattice& lattice, DsLatticePart part,
                             boolean pre, uint64_t transport) {
  if (!pre && part == DS_LATTICE_SIXTEENTH && engine.transportPauseRequested) {
    DsSprocket& sixteenth = lattice.parts[DS_LATTICE_SIXTEENTH];
    if (!sixteenth.division || sixteenth.phase < 1 || sixteenth.phase > sixteenth.division) return false;
    sixteenth.phase = sixteenth.phase == 1 ? sixteenth.division : sixteenth.phase - 1;
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) lattice.parts[i].enabled = false;
    --lattice.transport;
    lattice.enabled = false;
    engine.transportPauseRequested = false;
    engine.transportPaused = true;
  }
  if (!pre && part == DS_LATTICE_NOTES) {
    DsAsyncNoteBridge* bridge = engine.asyncEngine ? engine.asyncEngine->runtime.noteBridge : NULL;
    if (bridge && (!bridge->stageActive || !bridge->servicing)) return false;
    if (engine.virtualNotes && !bridge && !engine.runtime.notes.order) {
      if (!engine.virtualCv || engine.virtualCv->owner != &engine) return false;
      dsMidiAgeNotes(*engine.virtualNotes);
      if (!dsVirtualCvNotesService(*engine.virtualNotes, *engine.virtualCv, 2048, engine.serviceMicros)) return false;
    }
    for (byte i = 0; i < 4; ++i) {
      if (engine.lfos[i].syncDivision && !dsLfoAdvanceSync(engine.lfos[i], 1, lattice.enabled)) return false;
    }
  }
  if (!pre && part == DS_LATTICE_MEASURE && !dsEngineLfoSignal(engine, engine.serviceMicros, DS_LFO_SIGNAL_MEASURE)) return false;
  if (engine.otherCallback && !engine.otherCallback(engine.otherContext, lattice, part, pre, transport)) return false;
  if (!pre && part == DS_LATTICE_CV_HARM && engine.cvDivisionIndex && engine.cvSource && engine.cvHarmonizer.config.enabled) {
    if (engine.cvSource > 4) return false;
    int32_t voltage;
    if (!dsHarmonizerLfoVoltage(engine.lfos[engine.cvSource - 1], engine.cvCenter, engine.cvAmplitude, voltage)) return false;
    return dsEngineCvTrigger(engine, voltage);
  }
  if (!pre && part == DS_LATTICE_MEASURE) {
    for (byte i = 0; i < 3; ++i) {
      if (!dsEngineSeqApplySignal(engine.tracks[i], DS_SEQ_MEASURE)) return false;
    }
  }
  if (pre || part < DS_LATTICE_SEQ_1 || part > DS_LATTICE_SEQ_3) return true;
  byte index = part - DS_LATTICE_SEQ_1;
  DsEngineTrack& player = engine.tracks[index];
  if (player.voice < 1 || player.voice > DS_VOICE_SILENT ||
      (player.voice > 1 && player.voice < DS_VOICE_SILENT &&
       (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes))) return false;
  if (player.pending.count) return false;
  DsSeqCursor cursor = player.sequence.cursor;
  boolean ready = false;
  if (!dsSeqAdvanceCursor(cursor, player.sequence.lengths, false, ready)) return false;
  if (!dsEngineSeqSyncForCursor(player, cursor)) return false;
  byte probability = 1;
  byte draws[11], count = 0;
  if (ready && !player.sequence.muted) {
    if (!dsEngineDraw(engine, 100, probability)) return false;
    byte probabilityThreshold = 0;
    boolean probabilityFractional = false;
    if (!dsChordDynamicsParts(player.sequence.probability, probabilityThreshold, probabilityFractional)) return false;
    if (probability <= probabilityThreshold && player.sequence.poolMode == 4) {
      uint16_t row = player.sequence.rows[cursor.activePattern][cursor.position - 1];
      byte selected = 0;
      for (byte i = 0; i < 12; ++i) if (row & (1u << i)) ++selected;
      for (byte remaining = selected; remaining > 1; --remaining) {
        if (!dsEngineDraw(engine, remaining, draws[count])) return false;
        ++count;
      }
    }
  }
  byte dynamics = 0, dynamicsBase = 0, fractionalVelocity = 0;
  boolean dynamicsFractional = false, accentFractional = false;
  int8_t accentBase = 0;
  if (!dsChordDynamicsParts(player.dynamics, dynamicsBase, dynamicsFractional) ||
      !dsSignedPercentParts(player.accent, accentBase, accentFractional)) return false;
  boolean exactVelocity = dynamicsFractional || accentFractional;
  if (exactVelocity) {
    int16_t modulation = 0;
    double effective = 0;
    if (!dsEngineDynamicsModulation(engine, DS_MOD_SEQ1_DYNAMICS + index, modulation) ||
        !dsVelocityAddModulation(player.dynamics, modulation, effective) ||
        !dsVelocitySequenceFractional(effective, player.accent, lattice.parts[part].downbeat, fractionalVelocity)) return false;
  }
  else if (!dsEngineResolveDynamics(engine, DS_MOD_SEQ1_DYNAMICS + index, dynamicsBase, dynamics)) return false;
  DsSeqPlaybackResult result = exactVelocity ?
    dsSeqPrepareVelocityStep(player.sequence, engine.harmony, player.pending, false, probability,
      draws, count, player.channel, fractionalVelocity, player.duration, engine.dedupeTicks) :
    dsSeqPrepareStep(player.sequence, engine.harmony, player.pending, false, probability, draws, count,
      player.channel, dynamics, accentBase, lattice.parts[part].downbeat, player.duration, engine.dedupeTicks);
  if (result == DS_SEQ_PLAYED && player.pending.count) {
    player.pending.voice = player.voice;
    result = dsEngineFlushSequence(engine, player.pending);
  }
  if (result == DS_SEQ_PENDING) engine.runtime.outputBlocked = true;
  return result != DS_SEQ_INVALID;
}

boolean dsEngineDispatch(void* raw, DsLattice& lattice, DsLatticePart part,
                         boolean pre, uint64_t transport) {
  DsEngine& engine = *(DsEngine*)raw;
  if (!dsEngineDispatchPart(engine, lattice, part, pre, transport)) return false;
  if (part != DS_LATTICE_CHORD) return true;
  if (engine.arrangerEnabled) {
    if (!engine.arrangerEvents) return false;
    byte segment = 0, step = 0, pattern = 0;
    boolean boundary = false;
    DsArrangerResult target = dsEngineArrangerTarget(engine, segment, step, pattern, boundary);
    if (target == DS_ARRANGER_INVALID) return false;
    if (target == DS_ARRANGER_END) {
      if (!pre) {
        if (!dsEngineFinishArrangement(engine)) return false;
        engine.arrangementEnded = true;
        dsRuntimeBeginPanic(engine.runtime);
        for (byte i = 1; i < DS_LATTICE_PARTS; ++i) lattice.parts[i].enabled = false;
      }
      return true;
    }
    if (pre) return !segment || engine.arrangerEvents(engine.arrangerEventsContext, engine, segment, step, 1);
    if (boundary) {
      if (dsArrangerAdvance(engine.arranger, pattern) != DS_ARRANGER_STEP) return false;
      engine.chord.activePattern = pattern - 1;
      engine.chord.position = 0;
      engine.chord.queuedPattern = 255;
    }
  }
  return pre || dsEngineAdvanceChord(engine);
}

boolean dsEnginePrepareService(DsEngine& engine, uint32_t now) {
  boolean blocked = false;
  engine.serviceMicros = now;
  for (byte i = 0; i < 4; ++i) {
    if (!engine.lfos[i].syncDivision && !dsLfoAdvance(engine.lfos[i], now)) {
      engine.runtime.fault = true;
      dsRuntimeBeginPanic(engine.runtime);
      break;
    }
  }
  if (dsEngineMidiClockOnsetsBlocked(engine)) {
    dsEngineDiscardPendingOnsets(engine);
    return blocked;
  }
  if (!engine.runtime.fault && !engine.runtime.notes.panic) {
    DsHarmonizerResult midiResult = dsEngineFlushMidiInput(engine);
    if (midiResult == DS_HARM_INVALID) {
      engine.runtime.fault = true;
      dsRuntimeBeginPanic(engine.runtime);
    }
    if (midiResult == DS_HARM_BUSY || engine.midiPendingCount) blocked = true;
    if (dsEngineMidiClockOnsetsBlocked(engine)) { dsEngineDiscardPendingOnsets(engine); return blocked; }
    DsHarmonizerResult cvResult = dsEngineFlushCv(engine);
    if (cvResult == DS_HARM_INVALID) {
      engine.runtime.fault = true;
      dsRuntimeBeginPanic(engine.runtime);
    }
    if (cvResult == DS_HARM_BUSY) blocked = true;
    if (dsEngineMidiClockOnsetsBlocked(engine)) { dsEngineDiscardPendingOnsets(engine); return blocked; }
    DsSeqPlaybackResult chordResult = dsEngineFlushChord(engine);
    if (chordResult == DS_SEQ_INVALID) {
      engine.runtime.fault = true;
      dsRuntimeBeginPanic(engine.runtime);
    }
    if (chordResult == DS_SEQ_PENDING) blocked = true;
    if (dsEngineMidiClockOnsetsBlocked(engine)) { dsEngineDiscardPendingOnsets(engine); return blocked; }
    for (byte i = 0; i < 3; ++i) {
      DsSeqPlaybackResult result = dsEngineFlushSequence(engine, engine.tracks[i].pending);
      if (result == DS_SEQ_INVALID) {
        engine.runtime.fault = true;
        dsRuntimeBeginPanic(engine.runtime);
        break;
      }
      if (result == DS_SEQ_PENDING) blocked = true;
      if (dsEngineMidiClockOnsetsBlocked(engine)) { dsEngineDiscardPendingOnsets(engine); return blocked; }
    }
  }
  return blocked;
}

boolean dsEngineFinishService(DsEngine& engine, uint32_t now, boolean blocked, boolean ok) {
  if (!engine.transportSeeking && !engine.runtime.fault && !engine.runtime.notes.panic &&
      !dsEngineServiceCc(engine, now)) blocked = true;
  if (engine.virtualCv) {
    if (engine.virtualCv->owner != &engine || !dsVirtualCvBankService(*engine.virtualCv, now)) {
      engine.runtime.fault = true;
      dsRuntimeBeginPanic(engine.runtime);
      ok = false;
    }
    else if (!engine.transportSeeking && !engine.runtime.fault && !engine.runtime.notes.panic &&
             !dsVirtualCvBankServiceCc(*engine.virtualCv, now)) blocked = true;
  }
  if (blocked) engine.runtime.outputBlocked = true;
  if (engine.runtime.fault || engine.runtime.notes.panic) {
    dsEngineDiscardPendingOnsets(engine);
  }
  return ok;
}

boolean dsEngineService(DsEngine& engine, uint32_t now, uint16_t pulseBudget, uint16_t maxBacklog) {
  if (engine.runtime.asyncOwned) return false;
  boolean blocked = dsEnginePrepareService(engine, now);
  boolean ok = dsRuntimeService(engine.runtime, now, pulseBudget, maxBacklog, dsEngineDispatch, &engine);
  return dsEngineFinishService(engine, now, blocked, ok);
}
