/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/events.lua and dreamsequence.lua,
and monome/norns option.lua revision 42961b9cf7e986933663e8e084c924e6caee3132.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/
#include <float.h>

// Internal identities remain stable in DSC1 and pending notes. User-visible
// option indices are derived separately from the current Crow output modes.
boolean dsEngineVoiceTarget(DsEngine& engine, uint16_t target, byte*& voice) {
  if (target == DS_TARGET_CHORD_VOICE) { voice = &engine.chord.voice; return true; }
  if (target == DS_TARGET_CV_VOICE) { voice = &engine.cvVoice; return true; }
  if (target == DS_TARGET_MIDI_VOICE) { voice = &engine.midiVoice; return true; }
  if (target >= DS_TARGET_SEQ_MUTE_1 && target < DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE &&
      (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE == 1) {
    voice = &engine.tracks[(target - DS_TARGET_SEQ_MUTE_1) / DS_TARGET_SEQ_STRIDE].voice; return true;
  }
  voice = NULL; return false;
}

// Used only for persisted raw identities on a quarantined song candidate.
boolean dsEngineSetRawVoice(DsEngine& engine, uint16_t target, byte rawVoice) {
  byte* voice = NULL;
  if (!dsEngineVoiceTarget(engine, target, voice) || rawVoice < 1 || rawVoice > DS_VOICE_SILENT) return false;
  if (rawVoice > 1 && rawVoice < DS_VOICE_SILENT && *voice != rawVoice &&
      (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes)) return false;
  *voice = rawVoice; return true;
}

boolean dsEngineReconcileCrowVoices(DsEngine& engine, const byte modes[4]) {
  if (!modes || dsStoreOverlaps(&engine, sizeof(engine), modes, 4)) return false;
  byte* players[] = {&engine.chord.voice, &engine.tracks[0].voice, &engine.tracks[1].voice,
    &engine.tracks[2].voice, &engine.cvVoice, &engine.midiVoice};
  byte reconciled[6];
  for (byte i = 0; i < 6; ++i)
    if (!dsVirtualCvReconcileVoice(modes, *players[i], reconciled[i])) return false;
  memcpy(engine.crowOutputMode, modes, 4);
  for (byte i = 0; i < 6; ++i) *players[i] = reconciled[i];
  return true;
}

boolean dsEngineOptionTarget(DsEngine& engine, uint16_t target, byte& maximum,
                              byte*& number, bool*& muted) {
  number = NULL;
  muted = NULL;
  if (dsEngineVoiceTarget(engine, target, number)) return dsVirtualCvVoiceCount(engine.crowOutputMode, maximum);
  if (target >= DS_TARGET_CROW_OUTPUT_1 && target < DS_TARGET_CROW_OUTPUT_1 + 4) {
    byte index = target - DS_TARGET_CROW_OUTPUT_1;
    maximum = index == 3 ? 5 : 4;
    number = &engine.crowOutputMode[index]; return true;
  }
  if (target == DS_TARGET_SCALE) { maximum = 9; number = &engine.harmony.scale; return true; }
  if (target == DS_TARGET_METER_DENOMINATOR) { maximum = 5; number = &engine.meterDenominator; return true; }
  if (target == DS_TARGET_MIDI_CONTINUE_MODE) { maximum = 2; muted = &engine.midiSongContinue; return true; }
  if (target == DS_TARGET_MIDI_CLOCK_OUTPUT) {
    maximum = 2;
    muted = &engine.midiClockOutput;
    return true;
  }
  if ((target == DS_TARGET_CHORD_ALGORITHM || target == DS_TARGET_SEQ_ALGORITHM) &&
      engine.generator && engine.generator->bound && engine.generator->song) {
    maximum = target == DS_TARGET_CHORD_ALGORITHM ? 4 : 10;
    number = target == DS_TARGET_CHORD_ALGORITHM ? &engine.generator->song->chordAlgorithm :
      &engine.generator->song->sequenceAlgorithm;
    return true;
  }
  if (target == DS_TARGET_CHORD_MUTE) {
    maximum = 2;
    muted = &engine.chord.muted;
    return true;
  }
  if (target == DS_TARGET_CHORD_STRUM) { maximum = 3; number = &engine.chord.strumStyle; return true; }
  if (target == DS_TARGET_CV_AUTO_REST) { maximum = 2; muted = &engine.cvHarmonizer.autoRest; return true; }
  if (target == DS_TARGET_CV_MAP) { maximum = 25; number = &engine.cvHarmonizer.config.map; return true; }
  if (target == DS_TARGET_MIDI_MAP) { maximum = 25; number = &engine.midiHarmonizer.map; return true; }
  if (target < DS_TARGET_SEQ_MUTE_1 || target >= DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE)
    return false;
  byte track = (target - DS_TARGET_SEQ_MUTE_1) / DS_TARGET_SEQ_STRIDE;
  byte offset = (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE;
  DsSeqTrack& seq = engine.tracks[track].sequence;
  switch (offset) {
    case 0: maximum = 2; muted = &seq.muted; return true;
    case 3: maximum = 4; number = &seq.poolMode; return true;
    case 5: maximum = 6; number = &seq.cursor.startMode; return true;
    case 6: maximum = 5; number = &seq.cursor.resetMode; return true;
    case 7: maximum = 3; number = &seq.cursor.changeMode; return true;
    case 8: maximum = 4; number = &seq.cursor.activePattern; return true;
    case 18: maximum = 25; number = &seq.noteMap; return true;
    default: return false;
  }
}

boolean dsEnginePatternOption(uint16_t target) {
  return target >= DS_TARGET_SEQ_PATTERN_1 &&
         target <= DS_TARGET_SEQ_PATTERN_1 + 2 * DS_TARGET_SEQ_STRIDE &&
         (target - DS_TARGET_SEQ_PATTERN_1) % DS_TARGET_SEQ_STRIDE == 0;
}

// The engine stores these musical parameters as integers. Norns' Number can
// also hold fractional values; those are rejected until the engine can retain
// and apply them without silently losing information.
boolean dsEngineNumberTarget(DsEngine& engine, uint16_t target, DsEngineNumberRef& ref) {
  ref.unsignedValue = NULL;
  ref.signedValue = NULL;
  ref.wideValue = NULL;
  ref.floatingValue = NULL;
  ref.transformTrack = NULL;
  ref.transformPattern = 0;
  ref.transformKind = 0;
  ref.wrap = false;
  ref.sprocket = NULL;
  ref.durationTicks = NULL;
  ref.durationIndex = NULL;
  ref.divisionTarget = false;
  ref.minimum = 0;
  ref.maximum = 100;
  if (target >= DS_TARGET_MIDI_EVENT_BASE && target < DS_TARGET_MIDI_EVENT_END) {
    uint16_t offset = target - DS_TARGET_MIDI_EVENT_BASE;
    ref.unsignedValue = &engine.midiEventValues[offset / 3][offset % 3];
    ref.minimum = 1;
    ref.maximum = 128;
    return true;
  }
  if (engine.virtualCv && engine.virtualCv->owner == &engine && target >= 123 && target <= 150) {
    byte offset = (target - 123) % 7;
    if (!offset) return false;
    static const int16_t minimum[] = {0, -50, -60, -500, -5000, 1};
    static const int16_t maximum[] = {1, 100, 120, 1000, 10000, 8};
    ref.floatingValue = &engine.virtualCv->eventValues[(target - 123) / 7][offset - 1];
    ref.minimum = minimum[offset - 1];
    ref.maximum = maximum[offset - 1];
    return true;
  }
  DsEngineChord& chord = engine.chord;
  switch (target) {
    case DS_TARGET_DEDUPE: ref.unsignedValue = &engine.dedupeIndex; ref.maximum = 10; return true;
    case DS_TARGET_MIDI_CHANNEL:
      ref.unsignedValue = &engine.midiHarmonizer.channel; ref.minimum = 1; ref.maximum = 16; return true;
    case DS_TARGET_MIDI_PORT:
      ref.unsignedValue = &engine.midiInputPort; ref.minimum = ref.maximum = 1; return true;
    case DS_TARGET_MIDI_OCTAVE:
      ref.signedValue = &engine.midiHarmonizer.octave; ref.minimum = -4; ref.maximum = 4; return true;
    case DS_TARGET_MIDI_DURATION:
      ref.unsignedValue = &engine.midiDurationIndex; ref.minimum = 1; ref.maximum = 57; return true;
    case DS_TARGET_MIDI_DYNAMICS:
      ref.floatingValue = &engine.midiHarmonizer.dynamics; return true;
    case DS_TARGET_METER_NUMERATOR: ref.unsignedValue = &engine.meterNumerator; ref.minimum = 1; ref.maximum = 99; return true;
    case DS_TARGET_TONIC: ref.signedValue = &engine.harmony.tonic; ref.minimum = -12; ref.maximum = 12; return true;
    case DS_TARGET_TEMPO: ref.floatingValue = &engine.runtime.clock.tempo; ref.minimum = 1; ref.maximum = 300; return true;
    case DS_TARGET_NEXT_ARRANGER: ref.floatingValue = &engine.nextArrangerPosition; ref.minimum = 1; ref.maximum = 64; return true;
    case DS_TARGET_CHORD_DIVISION:
    case DS_TARGET_CHORD_DURATION:
      ref.sprocket = &engine.runtime.lattice.parts[DS_LATTICE_CHORD];
      ref.durationTicks = &chord.duration;
      ref.durationIndex = &chord.durationIndex;
      ref.divisionTarget = target == DS_TARGET_CHORD_DIVISION;
      ref.unsignedValue = ref.divisionTarget ? NULL : ref.durationIndex;
      ref.minimum = ref.divisionTarget ? 5 : 0; ref.maximum = 57; return true;
    case DS_TARGET_CROW_CLOCK_DIVISION:
      ref.sprocket = &engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK];
      ref.divisionTarget = true; ref.minimum = 1; ref.maximum = 58; return true;
    case DS_TARGET_CROW_CLOCK_SWING:
      ref.unsignedValue = &engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK].swing;
      ref.minimum = 50; ref.maximum = 99; return true;
    case DS_TARGET_CHORD_SWING:
      ref.unsignedValue = &engine.runtime.lattice.parts[DS_LATTICE_CHORD].swing;
      ref.minimum = 50; ref.maximum = 99; return true;
    case DS_TARGET_CV_SWING:
      ref.unsignedValue = &engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].swing;
      ref.minimum = 50; ref.maximum = 99; return true;
    case DS_TARGET_CV_CHANNEL:
      ref.unsignedValue = &engine.cvHarmonizer.config.channel; ref.minimum = 1; ref.maximum = 16; return true;
    case DS_TARGET_CV_OCTAVE:
      ref.signedValue = &engine.cvHarmonizer.config.octave; ref.minimum = -4; ref.maximum = 4; return true;
    case DS_TARGET_CV_DYNAMICS:
      ref.floatingValue = &engine.cvHarmonizer.config.dynamics; return true;
    case DS_TARGET_CV_DIVISION:
      ref.unsignedValue = &engine.cvDivisionIndex; ref.minimum = 0; ref.maximum = 57; return true;
    case DS_TARGET_CV_DURATION:
      ref.sprocket = &engine.runtime.lattice.parts[DS_LATTICE_CV_HARM];
      ref.durationTicks = &engine.cvHarmonizer.config.duration;
      ref.durationIndex = &engine.cvDurationIndex;
      ref.unsignedValue = ref.durationIndex;
      ref.minimum = 0; ref.maximum = 57; return true;
    case DS_TARGET_CHORD_LENGTH:
      if (chord.activePattern > 3) return false;
      ref.unsignedValue = &chord.lengths[chord.activePattern]; ref.minimum = 1; ref.maximum = 16; return true;
    case DS_TARGET_CHORD_CHANNEL: ref.unsignedValue = &chord.channel; ref.minimum = 1; ref.maximum = 16; return true;
    case DS_TARGET_CHORD_OCTAVE: ref.signedValue = &chord.octave; ref.minimum = -4; ref.maximum = 4; return true;
    case DS_TARGET_CHORD_RANGE: ref.unsignedValue = &chord.range; ref.maximum = 64; return true;
    case DS_TARGET_CHORD_NOTES: ref.unsignedValue = &chord.maxNotes; ref.minimum = 1; ref.maximum = 25; return true;
    case DS_TARGET_CHORD_INVERSION: ref.unsignedValue = &chord.inversion; ref.maximum = 16; return true;
    case DS_TARGET_CHORD_DYNAMICS: ref.floatingValue = &chord.dynamics; return true;
    case DS_TARGET_CHORD_RAMP: ref.floatingValue = &chord.ramp; ref.minimum = -100; return true;
    case DS_TARGET_CHORD_STRUM_LENGTH: ref.unsignedValue = &chord.strumLength; ref.minimum = 1; ref.maximum = 15; return true;
    case DS_TARGET_CHORD_STRUM_CURVE: ref.signedValue = &chord.strumCurve; ref.minimum = -100; return true;
  }
  if (target < DS_TARGET_SEQ_MUTE_1 || target >= DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE) return false;
  byte trackIndex = (target - DS_TARGET_SEQ_MUTE_1) / DS_TARGET_SEQ_STRIDE;
  byte offset = (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE;
  DsEngineTrack& track = engine.tracks[trackIndex];
  switch (offset) {
    case 13:
    case 14:
    case 15: {
      byte pattern = track.sequence.cursor.activePattern;
      if (pattern > 3) return false;
      ref.transformTrack = &track;
      ref.transformPattern = pattern;
      ref.transformKind = offset - 12;
      ref.wideValue = offset == 13 ? &track.transforms.patternRotation[pattern] :
        offset == 14 ? &track.transforms.loopRotation[pattern] : &track.transforms.shift[pattern];
      ref.wrap = offset != 14;
      ref.minimum = offset == 14 ? -9999 : 0;
      ref.maximum = offset == 13 ? 15 : offset == 14 ? 9999 : 11;
      return true;
    }
    case 12:
    case 20:
      ref.sprocket = &engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + trackIndex];
      ref.durationTicks = &track.duration;
      ref.durationIndex = &track.durationIndex;
      ref.divisionTarget = offset == 12;
      ref.unsignedValue = ref.divisionTarget ? NULL : ref.durationIndex;
      ref.minimum = ref.divisionTarget ? 1 : 0; ref.maximum = 57; return true;
    case 2: ref.unsignedValue = &track.channel; ref.minimum = 1; ref.maximum = 16; return true;
    case 4: ref.unsignedValue = &track.sequence.polyphony; ref.minimum = 1; ref.maximum = 12; return true;
    case 9:
      if (track.sequence.cursor.activePattern > 3) return false;
      ref.unsignedValue = &track.sequence.lengths[track.sequence.cursor.activePattern]; ref.minimum = 1; ref.maximum = 16; return true;
    case 19: ref.signedValue = &track.sequence.octave; ref.minimum = -4; ref.maximum = 4; return true;
    case 21:
      ref.unsignedValue = &engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + trackIndex].swing;
      ref.minimum = 50; ref.maximum = 99; return true;
    case 22: ref.floatingValue = &track.accent; ref.minimum = -100; return true;
    case 23: ref.floatingValue = &track.dynamics; return true;
    case 24: ref.floatingValue = &track.sequence.probability; return true;
    default: return false;
  }
}

DsParamCall dsEngineSetMeter(DsEngine& engine, byte numerator, byte denominator) {
  if (numerator < 1 || numerator > 99 || denominator < 1 || denominator > 5) return DS_PARAM_ERROR;
  uint16_t divisor = 1u << (denominator - 1);
  uint16_t measure = (uint32_t)numerator * 192u / divisor;
  uint16_t metro = 96u / divisor;
  DsSprocket& measureSprocket = engine.runtime.lattice.parts[DS_LATTICE_MEASURE];
  DsSprocket& metroSprocket = engine.runtime.lattice.parts[DS_LATTICE_METRO];
  uint16_t configuredMeasure = measureSprocket.queuedDivision ? measureSprocket.queuedDivision : measureSprocket.division;
  uint16_t configuredMetro = metroSprocket.queuedDivision ? metroSprocket.queuedDivision : metroSprocket.division;
  if (engine.meterNumerator == numerator && engine.meterDenominator == denominator &&
      configuredMeasure == measure && configuredMetro == metro) return DS_PARAM_READY;
  if (engine.runtime.lattice.pulsing || engine.runtime.lattice.enabled || engine.transportPaused) return DS_PARAM_BUSY;
  if (dsSurfaceActive() && dsSurfaceMode->engine == &engine) {
    if (dsSurfacePlayback != DS_SURFACE_STOPPED) return DS_PARAM_BUSY;
  }
  if (measureSprocket.pulsePending || metroSprocket.pulsePending) return DS_PARAM_BUSY;
  if (configuredMeasure != measure && !dsSprocketQueueDivision(measureSprocket, measure)) return DS_PARAM_ERROR;
  if (configuredMetro != metro && !dsSprocketQueueDivision(metroSprocket, metro)) return DS_PARAM_ERROR;
  engine.meterNumerator = numerator;
  engine.meterDenominator = denominator;
  return DS_PARAM_READY;
}

DsParamCall dsEngineParamGet(void* raw, uint16_t target, boolean isRaw, double& value) {
  if (!raw || isRaw) return DS_PARAM_ERROR;
  DsEngineNumberRef numeric;
  if (dsEngineNumberTarget(*(DsEngine*)raw, target, numeric)) {
    uint16_t configured = numeric.divisionTarget ? (numeric.sprocket->queuedDivision ?
      numeric.sprocket->queuedDivision : numeric.sprocket->division) : 0;
    byte divisionIndex = numeric.divisionTarget ? dsDivisionIndex(configured) : 0;
    double current = numeric.divisionTarget ? (target == DS_TARGET_CROW_CLOCK_DIVISION ?
      (configured == 1 ? 1 : divisionIndex ? divisionIndex + 1 : 0) : divisionIndex) :
      numeric.floatingValue ? *numeric.floatingValue : numeric.wideValue ? *numeric.wideValue :
      numeric.unsignedValue ? *numeric.unsignedValue : *numeric.signedValue;
    if (!(current >= numeric.minimum && current <= numeric.maximum)) return DS_PARAM_ERROR;
    value = current;
    return DS_PARAM_READY;
  }
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  if (!dsEngineOptionTarget(*(DsEngine*)raw, target, maximum, number, muted)) return DS_PARAM_ERROR;
  byte* voice = NULL;
  if (dsEngineVoiceTarget(*(DsEngine*)raw, target, voice)) {
    byte option = 0;
    if (!dsVirtualCvVoiceToOption(((DsEngine*)raw)->crowOutputMode, *voice, option)) return DS_PARAM_ERROR;
    value = option; return DS_PARAM_READY;
  }
  int current = muted ? (*muted ? 2 : 1) : *number + (dsEnginePatternOption(target) ? 1 : 0);
  if (current < 1 || current > maximum) return DS_PARAM_ERROR;
  value = current;
  return DS_PARAM_READY;
}

// Exact binary64 remainder for the small positive ranges used by transforms.
// The common in-range case avoids integer division on the musical path.
static boolean dsEngineWrapRemainder(double value, byte range, double& output) {
  uint64_t bits;
  memcpy(&bits, &value, sizeof(bits));
  uint32_t field = (bits >> 52) & 0x7ff;
  if (field == 0x7ff || !range || range > 16) return false;
  if (value > -(double)range && value < (double)range) { output = value; return true; }
  int exponent = (int)field - 1023;
  if (exponent < 0) { output = value; return true; }
  uint64_t mantissa = (bits & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
  double remainder;
  if (exponent < 52) {
    byte shift = 52 - exponent;
    uint64_t divisor = (uint64_t)range << shift;
    uint64_t part = mantissa % divisor;
    remainder = (double)part / (double)(UINT64_C(1) << shift);
  }
  else {
    uint32_t part = mantissa % range;
    uint32_t factor = 2 % range, product = 1 % range;
    unsigned power = exponent - 52;
    while (power) {
      if (power & 1) product = product * factor % range;
      factor = factor * factor % range;
      power >>= 1;
    }
    remainder = part * product % range;
  }
  output = bits >> 63 ? -remainder : remainder;
  return true;
}

DsParamCall dsEngineParamSet(void* raw, uint16_t target, boolean isRaw, double value) {
  if (!raw || isRaw || value != value) return DS_PARAM_ERROR;
  DsEngineNumberRef numeric;
  if (dsEngineNumberTarget(*(DsEngine*)raw, target, numeric)) {
    if (numeric.wrap) {
      int range = numeric.maximum - numeric.minimum + 1;
      if (numeric.minimum != 0 || range < 1 || range > 16 || !dsEngineWrapRemainder(value, range, value)) return DS_PARAM_ERROR;
      if (value < 0) value += range;
      value += numeric.minimum;
    }
    if (value < numeric.minimum) value = numeric.minimum;
    if (value > numeric.maximum) value = numeric.maximum;
    if (numeric.floatingValue) {
      DsEngine& engine = *(DsEngine*)raw;
      if (*numeric.floatingValue == value) return DS_PARAM_READY;
      if (target >= 123 && target <= 150 && engine.virtualCv)
        return dsVirtualCvEventSet(*engine.virtualCv, target, value, engine.serviceMicros) ? DS_PARAM_READY : DS_PARAM_ERROR;
      if (target != DS_TARGET_TEMPO) { *numeric.floatingValue = value; return DS_PARAM_READY; }
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
      if (engine.asyncEngine && engine.asyncEngine->runtime.timelineOwned) {
        DsAsyncRuntime& task = engine.asyncEngine->runtime;
        if (task.runtime != &engine.runtime || !task.timelineClock ||
            task.timelineClock->clock != &engine.runtime.clock)
          return DS_PARAM_ERROR;
        if (!task.servicing) {
          if (task.continuation.active || engine.serviceMicros != engine.runtime.clock.lastMicros)
            return DS_PARAM_ERROR;
          if (task.timelineClock->pending) {
            boolean available = false;
            uint32_t timestamp = 0;
            uint64_t token = 0;
            if (task.timelineClock->pending != 1 ||
                dsTimedClockPeek(*task.timelineClock, available, timestamp, token) != DS_TIMED_CLOCK_READY ||
                !available || timestamp != engine.serviceMicros) return DS_PARAM_ERROR;
            return dsTimedClockSetTempoAtHeldPulse(*task.timelineClock, token, timestamp, value) == DS_TIMED_CLOCK_READY ?
              DS_PARAM_READY : DS_PARAM_ERROR;
          }
          return dsTimedClockSetTempo(*task.timelineClock, engine.serviceMicros, value) == DS_TIMED_CLOCK_READY ?
            DS_PARAM_READY : DS_PARAM_ERROR;
        }
        boolean available = false;
        uint32_t timestamp = 0;
        uint64_t token = 0;
        if (dsTimedClockPeek(*task.timelineClock, available, timestamp, token) != DS_TIMED_CLOCK_READY ||
            !available || timestamp != engine.serviceMicros) return DS_PARAM_ERROR;
        return dsTimedClockSetTempoAtHeldPulse(*task.timelineClock, token, timestamp, value) == DS_TIMED_CLOCK_READY ?
          DS_PARAM_READY : DS_PARAM_ERROR;
      }
#endif
      return dsInternalClockSetTempo(engine.runtime.clock, engine.serviceMicros, value, 65535) ? DS_PARAM_READY : DS_PARAM_ERROR;
    }
    int selected = (int)value;
    if ((double)selected != value) return DS_PARAM_ERROR;
    if (target == DS_TARGET_CROW_CLOCK_DIVISION) {
      uint16_t ticks = 1;
      if (selected != 1 && !dsDivisionLookup(selected - 1, ticks)) return DS_PARAM_ERROR;
      uint16_t configured = numeric.sprocket->queuedDivision ? numeric.sprocket->queuedDivision : numeric.sprocket->division;
      if (ticks == configured) return DS_PARAM_READY;
      return dsSprocketQueueDivision(*numeric.sprocket, ticks) ? DS_PARAM_READY : DS_PARAM_ERROR;
    }
    if (target == DS_TARGET_DEDUPE) {
      DsEngine& engine = *(DsEngine*)raw;
      uint16_t ticks = 0;
      if (selected && !dsDivisionLookup(selected, ticks)) return DS_PARAM_ERROR;
      engine.dedupeIndex = selected;
      engine.dedupeTicks = ticks;
      engine.midiHarmonizer.dedupeTicks = ticks;
      engine.cvHarmonizer.config.dedupeTicks = ticks;
      return DS_PARAM_READY;
    }
    if (target == DS_TARGET_MIDI_DURATION) {
      DsEngine& engine = *(DsEngine*)raw;
      uint16_t ticks;
      if (!dsDivisionLookup(selected, ticks)) return DS_PARAM_ERROR;
      engine.midiHarmonizer.duration = ticks;
      engine.midiDurationIndex = selected;
      return DS_PARAM_READY;
    }
    if (target == DS_TARGET_METER_NUMERATOR) {
      DsEngine& engine = *(DsEngine*)raw;
      return dsEngineSetMeter(engine, selected, engine.meterDenominator);
    }
    if (target == DS_TARGET_CV_DIVISION) {
      DsEngine& engine = *(DsEngine*)raw;
      if (engine.cvDivisionIndex == selected) return DS_PARAM_READY;
      DsSprocket& sprocket = engine.runtime.lattice.parts[DS_LATTICE_CV_HARM];
      uint16_t ticks = 2;
      if (selected && !dsDivisionLookup(selected, ticks)) return DS_PARAM_ERROR;
      if (!dsSprocketQueueDivision(sprocket, ticks)) return DS_PARAM_ERROR;
      if (selected && !engine.cvDurationIndex) engine.cvHarmonizer.config.duration = ticks;
      engine.cvDivisionIndex = selected;
      return DS_PARAM_READY;
    }
    if (numeric.transformTrack) {
      if (*numeric.wideValue == selected) return DS_PARAM_READY;
      DsEngineTrack& track = *numeric.transformTrack;
      boolean ok = numeric.transformKind == 3 ?
        dsSeqShiftAbsolute(track.sequence, track.transforms, numeric.transformPattern, selected) :
        dsSeqRotateAbsolute(track.sequence, track.transforms, numeric.transformPattern, selected, numeric.transformKind == 2);
      return ok ? DS_PARAM_READY : DS_PARAM_ERROR;
    }
    if (numeric.sprocket) {
      if (target == DS_TARGET_CV_DURATION && !selected && !((DsEngine*)raw)->cvDivisionIndex) {
        *numeric.durationIndex = 0;
        return DS_PARAM_READY;
      }
      uint16_t ticks = 0;
      if (numeric.divisionTarget) {
        if (!dsDivisionLookup(selected, ticks)) return DS_PARAM_ERROR;
        uint16_t configured = numeric.sprocket->queuedDivision ? numeric.sprocket->queuedDivision : numeric.sprocket->division;
        if (ticks == configured) return DS_PARAM_READY;
        if (!dsSprocketQueueDivision(*numeric.sprocket, ticks)) return DS_PARAM_ERROR;
        if (*numeric.durationIndex == 0) *numeric.durationTicks = ticks;
      }
      else {
        if (*numeric.durationIndex == selected) return DS_PARAM_READY;
        if (selected == 0) ticks = numeric.sprocket->queuedDivision ? numeric.sprocket->queuedDivision : numeric.sprocket->division;
        else if (!dsDivisionLookup(selected, ticks)) return DS_PARAM_ERROR;
        if (!dsDivisionIndex(ticks)) return DS_PARAM_ERROR;
        *numeric.durationTicks = ticks;
        *numeric.durationIndex = selected;
      }
      return DS_PARAM_READY;
    }
    if (numeric.unsignedValue) *numeric.unsignedValue = selected;
    else *numeric.signedValue = selected;
    return DS_PARAM_READY;
  }
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  if (!dsEngineOptionTarget(*(DsEngine*)raw, target, maximum, number, muted)) return DS_PARAM_ERROR;
  if ((target == DS_TARGET_CHORD_ALGORITHM || target == DS_TARGET_SEQ_ALGORITHM) &&
      ((DsEngine*)raw)->generator->pending) return DS_PARAM_BUSY;
  byte selected = value <= 1 ? 1 : (value >= maximum ? maximum : (byte)value);
  if (target >= DS_TARGET_CROW_OUTPUT_1 && target < DS_TARGET_CROW_OUTPUT_1 + 4) {
    DsEngine& engine = *(DsEngine*)raw;
    byte index = target - DS_TARGET_CROW_OUTPUT_1;
    if (engine.crowOutputMode[index] == selected) return DS_PARAM_READY;
    if (engine.crowOutputMode[index] == 5 && engine.virtualCv &&
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
        (!engine.asyncEngine || !engine.asyncEngine->runtime.timelineOwned) &&
#endif
        !dsVirtualCvReleaseClockGate(*engine.virtualCv)) return DS_PARAM_BUSY;
    byte modes[4]; memcpy(modes, engine.crowOutputMode, sizeof(modes)); modes[index] = selected;
    return dsEngineReconcileCrowVoices(engine, modes) ? DS_PARAM_READY : DS_PARAM_ERROR;
  }
  if (target == DS_TARGET_METER_DENOMINATOR) {
    DsEngine& engine = *(DsEngine*)raw;
    return dsEngineSetMeter(engine, engine.meterNumerator, selected);
  }
  byte* voice = NULL;
  if (dsEngineVoiceTarget(*(DsEngine*)raw, target, voice)) {
    DsEngine& engine = *(DsEngine*)raw;
    byte rawVoice = 0;
    if (!dsVirtualCvOptionToVoice(engine.crowOutputMode, selected, rawVoice)) return DS_PARAM_ERROR;
    return dsEngineSetRawVoice(engine, target, rawVoice) ? DS_PARAM_READY : DS_PARAM_ERROR;
  }
  if (target == DS_TARGET_MIDI_CLOCK_OUTPUT) {
    DsEngine& engine = *(DsEngine*)raw;
    if (!engine.asyncEngine) return DS_PARAM_ERROR;
    boolean enabled = selected == 2;
    if (engine.asyncEngine->midiClockEnabled == enabled && engine.midiClockOutput == enabled) return DS_PARAM_READY;
    if (engine.runtime.lattice.enabled || engine.runtime.notes.panic || engine.runtime.notes.activeCount) return DS_PARAM_BUSY;
    if (dsSurfaceActive() && dsSurfaceMode->engine == &engine &&
        (dsSurfaceMode->midiStopPending || dsSurfaceMode->midiTransportActive || dsSurfaceMode->midiResumePending)) return DS_PARAM_BUSY;
    return dsAsyncEngineSetMidiClockOutput(*engine.asyncEngine, enabled) ? DS_PARAM_READY : DS_PARAM_BUSY;
  }
  if (target == DS_TARGET_SCALE) {
    DsEngine& engine = *(DsEngine*)raw;
    if (engine.harmony.scale == selected) return DS_PARAM_READY;
    return dsEnginePrepareScale(engine, selected, engine.harmony);
  }
  if (target >= DS_TARGET_SEQ_CHANGE_1 && target <= DS_TARGET_SEQ_CHANGE_1 + 2 * DS_TARGET_SEQ_STRIDE &&
      (target - DS_TARGET_SEQ_CHANGE_1) % DS_TARGET_SEQ_STRIDE == 0) {
    DsEngineTrack& track = ((DsEngine*)raw)->tracks[(target - DS_TARGET_SEQ_CHANGE_1) / DS_TARGET_SEQ_STRIDE];
    DsSeqCursor cursor = track.sequence.cursor;
    if (!dsSeqValid(cursor, track.sequence.lengths)) return DS_PARAM_ERROR;
    if (cursor.changeMode == selected) return DS_PARAM_READY;
    if (!dsSeqSetChangeMode(cursor, track.sequence.lengths, selected) ||
        !dsEngineSeqCommitCursor(track, cursor)) return DS_PARAM_ERROR;
    return DS_PARAM_READY;
  }
  if (dsEnginePatternOption(target)) {
    DsEngineTrack& track = ((DsEngine*)raw)->tracks[(target - DS_TARGET_SEQ_PATTERN_1) / DS_TARGET_SEQ_STRIDE];
    DsSeqCursor cursor = track.sequence.cursor;
    if (!dsSeqValid(cursor, track.sequence.lengths)) return DS_PARAM_ERROR;
    if (cursor.activePattern == selected - 1) return DS_PARAM_READY;
    cursor.activePattern = selected - 1;
    return dsEngineSeqCommitCursor(track, cursor) ? DS_PARAM_READY : DS_PARAM_ERROR;
  }
  if (muted) *muted = selected == 2;
  else *number = selected;
  return DS_PARAM_READY;
}

// Computes a numeric or option edit without invoking its action. A subsequent
// set can still report busy or error if the live engine changed meanwhile.
DsParamCall dsEnginePreviewDelta(DsEngine& engine, uint16_t target, double current, double amount, double& output) {
  if (current != current || amount != amount) return DS_PARAM_ERROR;
  DsEngineNumberRef numeric;
  if (dsEngineNumberTarget(engine, target, numeric)) {
    if (current < numeric.minimum || current > numeric.maximum) return DS_PARAM_ERROR;
    double value = current + amount;
    if (numeric.wrap) {
      int range = numeric.maximum - numeric.minimum + 1;
      if (numeric.minimum != 0 || range < 1 || range > 16 || !dsEngineWrapRemainder(value, range, value)) return DS_PARAM_ERROR;
      if (value < 0) value += range;
      value += numeric.minimum;
    }
    if (value < numeric.minimum) value = numeric.minimum;
    if (value > numeric.maximum) value = numeric.maximum;
    if (!numeric.floatingValue && value != (int)value) return DS_PARAM_ERROR;
    output = value;
    return DS_PARAM_READY;
  }
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  if (!dsEngineOptionTarget(engine, target, maximum, number, muted) ||
      current < 1 || current > maximum || current != (int)current) return DS_PARAM_ERROR;
  int delta;
  if (amount >= maximum) delta = maximum;
  else if (amount <= -maximum) delta = -maximum;
  else {
    delta = (int)amount;
    if (amount > delta) ++delta;
    else if (amount < delta) --delta;
  }
  double value = current + delta;
  output = value < 1 ? 1 : value > maximum ? maximum : value;
  return DS_PARAM_READY;
}

DsParamCall dsEngineParamDelta(void* raw, uint16_t target, double amount) {
  if (!raw || amount != amount) return DS_PARAM_ERROR;
  double current = 0, value = 0;
  if (dsEngineParamGet(raw, target, false, current) != DS_PARAM_READY ||
      dsEnginePreviewDelta(*(DsEngine*)raw, target, current, amount, value) != DS_PARAM_READY) return DS_PARAM_ERROR;
  return dsEngineParamSet(raw, target, false, value);
}

DsParamCall dsEngineParamDraw(void* raw, byte maximum, byte& value) {
  if (!raw || !maximum) return DS_PARAM_ERROR;
  DsEngine& engine = *(DsEngine*)raw;
  if (engine.randomOwner) return DS_PARAM_BUSY;
  if (!engine.randomDraw) return DS_PARAM_ERROR;
  value = engine.randomDraw(engine.randomContext, maximum);
  return value >= 1 && value <= maximum ? DS_PARAM_READY : DS_PARAM_ERROR;
}

boolean dsEngineTriggerTarget(uint16_t target, byte& track, DsSeqSignal& signal) {
  if (target < DS_TARGET_SEQ_START_1 || target > DS_TARGET_SEQ_RESET_1 + 2 * DS_TARGET_SEQ_STRIDE)
    return false;
  uint16_t offset = target - DS_TARGET_SEQ_START_1;
  track = offset / DS_TARGET_SEQ_STRIDE;
  byte kind = offset % DS_TARGET_SEQ_STRIDE;
  if (track > 2 || kind > 1) return false;
  signal = kind == 0 ? DS_SEQ_TRIGGER_START : DS_SEQ_TRIGGER_RESET;
  return true;
}

boolean dsEngineParamTrigger(DsEngine& engine, uint16_t target) {
  if (dsVirtualCvIsTrigger(target))
    return engine.virtualCv && engine.virtualCv->owner == &engine &&
      (engine.transportSeeking || dsVirtualCvEventTrigger(*engine.virtualCv, target, engine.serviceMicros));
  byte track = 0;
  DsSeqSignal signal = DS_SEQ_TRIGGER_START;
  if (!dsEngineTriggerTarget(target, track, signal)) return false;
  return dsEngineSeqApplySignal(engine.tracks[track], signal);
}

DsParamEventOps dsEngineParamOperations(DsEngine& engine) {
  DsParamEventOps ops = {&engine, dsEngineParamGet, dsEngineParamSet, dsEngineParamDelta, dsEngineParamDraw};
  return ops;
}
