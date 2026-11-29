/* Crow curve semantics, GPL-3.0. Reference: monome/crow
 * 4ca8b7d1b6ad8d07b368bcf18244054a5de0747c, lib/shapes.c.
 * The sampled tables approximate the source curves, without the source's
 * floating-point calls on the instrument's control path. */

static boolean dsVirtualCvModesValid(const byte* modes) {
  if (!modes) return false;
  for (byte i = 0; i < 4; ++i) if (modes[i] < 1 || modes[i] > (i == 3 ? 5 : 4)) return false;
  return true;
}
static boolean dsVirtualCvVoiceEligible(const byte* modes, byte voice) {
  byte player = voice - 2;
  byte pitch = player / 4, envelope = player % 4;
  if (envelope >= pitch + 1) ++envelope;
  return modes[pitch] == 2 && (!envelope || modes[envelope - 1] == 3);
}
boolean dsVirtualCvVoiceCount(const byte modes[4], byte& count) {
  if (!dsVirtualCvModesValid(modes) || dsStoreOverlaps(modes, 4, &count, sizeof(count))) return false;
  byte result = 2; // NONE and the instrument's MIDI output.
  for (byte voice = 2; voice < DS_VOICE_SILENT; ++voice) if (dsVirtualCvVoiceEligible(modes, voice)) ++result;
  count = result; return true;
}
boolean dsVirtualCvVoiceToOption(const byte modes[4], byte voice, byte& option) {
  if (!dsVirtualCvModesValid(modes) || dsStoreOverlaps(modes, 4, &option, sizeof(option)) ||
      voice < 1 || voice > DS_VOICE_SILENT) return false;
  if (voice == DS_VOICE_SILENT) { option = 1; return true; }
  byte next = 2;
  for (byte raw = 2; raw < DS_VOICE_SILENT; ++raw) if (dsVirtualCvVoiceEligible(modes, raw)) {
    if (raw == voice) { option = next; return true; }
    ++next;
  }
  if (voice == 1) { option = next; return true; }
  return false;
}
boolean dsVirtualCvOptionToVoice(const byte modes[4], byte option, byte& voice) {
  if (!dsVirtualCvModesValid(modes) || dsStoreOverlaps(modes, 4, &voice, sizeof(voice)) || !option) return false;
  if (option == 1) { voice = DS_VOICE_SILENT; return true; }
  byte next = 2;
  for (byte raw = 2; raw < DS_VOICE_SILENT; ++raw) if (dsVirtualCvVoiceEligible(modes, raw)) {
    if (next++ == option) { voice = raw; return true; }
  }
  if (next == option) { voice = 1; return true; }
  return false;
}
boolean dsVirtualCvReconcileVoice(const byte modes[4], byte previous, byte& voice) {
  if (!dsVirtualCvModesValid(modes) || dsStoreOverlaps(modes, 4, &voice, sizeof(voice)) ||
      previous < 1 || previous > DS_VOICE_SILENT) return false;
  byte option = 0;
  voice = dsVirtualCvVoiceToOption(modes, previous, option) ? previous : DS_VOICE_SILENT;
  return true;
}

static const uint16_t dsCvExpTable[65] = {
  64, 71, 79, 89, 99, 110, 123, 137, 152, 170,
  189, 211, 235, 262, 292, 325, 362, 403, 450, 501,
  558, 622, 693, 773, 861, 960, 1069, 1192, 1328, 1480,
  1649, 1838, 2048, 2282, 2543, 2834, 3158, 3520, 3922, 4371,
  4871, 5428, 6049, 6741, 7512, 8371, 9329, 10396, 11585, 12910,
  14387, 16033, 17867, 19910, 22188, 24726, 27554, 30706, 34218, 38132,
  42494, 47355, 52772, 58808, 65535
};

static uint16_t dsVirtualCvPoint(byte index, bool sine) {
  if (!sine) return dsCvExpTable[index];
  // A rising half-cosine reuses the oscillator's quarter-sine samples.
  if (index <= 32) return 32767u - DS_LFO_SINE_TABLE[(32 - index) * 2];
  return 32768u + DS_LFO_SINE_TABLE[(index - 32) * 2];
}

static uint16_t dsVirtualCvInterpolate(uint16_t phase, bool sine) {
  uint32_t scaled = (uint32_t)phase * 64u;
  byte index = scaled / 65535u;
  if (index >= 64) return 65535u;
  uint16_t first = dsVirtualCvPoint(index, sine);
  uint16_t last = dsVirtualCvPoint(index + 1, sine);
  uint32_t fraction = scaled % 65535u;
  return first + ((uint32_t)(last - first) * fraction + 32767u) / 65535u;
}

boolean dsVirtualCvShapeSample(byte shape, uint16_t phase, uint16_t& sample) {
  switch (shape) {
    case DS_CV_LINEAR: sample = phase; return true;
    case DS_CV_SINE: sample = dsVirtualCvInterpolate(phase, true); return true;
    case DS_CV_LOG: sample = 65535u - dsVirtualCvInterpolate(65535u - phase, false); return true;
    case DS_CV_EXP: sample = dsVirtualCvInterpolate(phase, false); return true;
    case DS_CV_NOW: sample = 65535u; return true;
    default: return false;
  }
}

static const int32_t DS_CV_OCTAVE = 1L << 28;

// Normalize the tuning ratio to [1, 2), then extract one log2 bit per square.
static int32_t dsVirtualCvLog2Tuning(uint32_t tuningMilliHz) {
  uint32_t reference = 440000;
  int exponent = 0;
  while (tuningMilliHz < reference) { tuningMilliHz *= 2; --exponent; }
  while (tuningMilliHz >= 2 * reference) { reference *= 2; ++exponent; }
  uint32_t ratio = ((uint64_t)tuningMilliHz << 31) / reference;
  int32_t octaves = exponent * DS_CV_OCTAVE;
  for (int32_t bit = DS_CV_OCTAVE / 2; bit; bit >>= 1) {
    uint64_t squared = ((uint64_t)ratio * ratio) >> 31;
    if (squared >= (1ull << 32)) {
      squared >>= 1;
      octaves += bit;
    }
    ratio = squared;
  }
  return octaves;
}

boolean dsVirtualCvPitch(byte note, uint32_t tuningMilliHz, int32_t& voltage) {
  if (note > 127 || tuningMilliHz < 20000u || tuningMilliHz > 4000000u) return false;
  // Norns musicutil maps A4 to 440 Hz. Crow's player subtracts the
  // note-equivalent of its configured oscillator tuning before dividing by 12.
  int64_t octaves = ((int64_t)note - 69) * DS_CV_OCTAVE / 12 - dsVirtualCvLog2Tuning(tuningMilliHz);
  const int32_t unit = DS_CV_OCTAVE / 65536;
  int32_t rounded = (octaves < 0 ? octaves - unit / 2 : octaves + unit / 2) / unit;
  voltage = constrain(rounded, -5 * 65536, 10 * 65536);
  return true;
}

void dsVirtualCvBusInit(DsVirtualCvBus& bus) {
  if (!dsVirtualBankClearAllowsBus(bus)) return;
  bus.voltage = 0;
  bus.pulseStart = 0;
  bus.pulseDuration = 0;
  bus.pulseActive = false;
}

static void dsVirtualCvBusSetCore(DsVirtualCvBus& bus, int32_t voltage) {
  bus.voltage = voltage < -327680 ? -327680 : voltage > 655360 ? 655360 : voltage;
  bus.pulseActive = false;
  bus.pulseDuration = 0;
}
void dsVirtualCvBusSet(DsVirtualCvBus& bus, int32_t voltage) {
  if (!dsVirtualBankClearAllowsBus(bus)) return;
  dsVirtualCvBusSetCore(bus, voltage);
}

void dsVirtualCvBusGate(DsVirtualCvBus& bus, boolean high) {
  dsVirtualCvBusSet(bus, high ? 655360 : 0);
}

void dsVirtualCvBusTrigger(DsVirtualCvBus& bus, uint32_t now) {
  dsVirtualCvBusTimedTrigger(bus, now, 10000);
}

boolean dsVirtualCvBusTimedTrigger(DsVirtualCvBus& bus, uint32_t now, uint32_t durationMicros) {
  if (!dsVirtualBankClearAllowsBus(bus)) return false;
  if (!durationMicros || durationMicros > 0x7fffffffu) return false;
  bus.voltage = 655360;
  bus.pulseStart = now;
  bus.pulseDuration = durationMicros;
  bus.pulseActive = true;
  return true;
}

// The Crow clock sprocket uses 48 pulses per beat. The upstream gate ends
// halfway through the swung interval, with downbeat selecting the short side.
boolean dsVirtualCvClockPulseDuration(double tempo, uint16_t division, byte swing,
                                       boolean downbeat, uint32_t& durationMicros) {
  if (!(tempo >= 1.0 && tempo <= 300.0) || !division || division > 1536 || swing < 50 || swing > 99) return false;
  double result = 12500.0 * division * (downbeat ? 100 - swing : swing) / tempo;
  if (!(result >= 1.0 && result <= 2147483647.0)) return false;
  durationMicros = (uint32_t)(result + 0.5);
  return true;
}

boolean dsVirtualCvBusStepped(DsVirtualCvBus& bus, byte index) {
  if (!dsVirtualBankClearAllowsBus(bus)) return false;
  if (index < 1 || index > 8) return false;
  dsVirtualCvBusSet(bus, (int32_t)(2 * index - 1) * 20480);
  return true;
}

boolean dsVirtualCvBusService(DsVirtualCvBus& bus, uint32_t now) {
  if (!dsVirtualBankClearAllowsBus(bus)) return false;
  if (!bus.pulseActive) return true;
  uint32_t elapsed = now - bus.pulseStart;
  if (elapsed > 0x7fffffffu || !bus.pulseDuration || bus.pulseDuration > 0x7fffffffu) {
    dsVirtualCvBusSet(bus, 0);
    return false;
  }
  if (elapsed >= bus.pulseDuration) dsVirtualCvBusSet(bus, 0);
  return true;
}

static boolean dsVirtualEnvelopeConfigValid(const DsVirtualEnvelopeConfig& config) {
  return !(config.attackMicros < 100 || config.attackMicros > 3000000 ||
      config.decayMicros < 100 || config.decayMicros > 10000000 ||
      config.releaseMicros < 100 || config.releaseMicros > 10000000 ||
      config.attackShape > DS_CV_NOW || config.decayShape > DS_CV_NOW || config.releaseShape > DS_CV_NOW);
}

boolean dsVirtualEnvelopeInit(DsVirtualEnvelope& envelope, const DsVirtualEnvelopeConfig& config, uint32_t now) {
  if (!dsVirtualBankClearAllowsEnvelope(envelope)) return false;
  if (!dsVirtualEnvelopeConfigValid(config)) return false;
  DsVirtualEnvelopeConfig saved = config;
  memset(&envelope, 0, sizeof(envelope));
  envelope.config = saved;
  envelope.stageStart = now;
  envelope.stage = DS_CV_ENV_IDLE;
  return true;
}

static void dsVirtualEnvelopeBegin(DsVirtualEnvelope& envelope, byte stage, int32_t target,
                                   uint32_t duration, byte shape, uint32_t now) {
  envelope.stage = stage;
  envelope.start = envelope.current;
  envelope.target = target;
  envelope.duration = duration;
  envelope.shape = shape;
  envelope.stageStart = now;
}

boolean dsVirtualEnvelopeService(DsVirtualEnvelope& envelope, uint32_t now) {
  if (!dsVirtualBankClearAllowsEnvelope(envelope)) return false;
  if (envelope.stage > DS_CV_ENV_RELEASE) return false;
  for (byte transitions = 0; transitions < 3; ++transitions) {
    if (envelope.stage == DS_CV_ENV_IDLE || envelope.stage == DS_CV_ENV_SUSTAIN) return true;
    if (!envelope.duration || envelope.shape > DS_CV_NOW) return false;
    uint32_t elapsed = now - envelope.stageStart;
    if (elapsed > 0x7fffffffu) return false;
    if (elapsed < envelope.duration) {
      uint16_t phase = (uint64_t)elapsed * 65535u / envelope.duration;
      uint16_t shaped;
      if (!dsVirtualCvShapeSample(envelope.shape, phase, shaped)) return false;
      int64_t change = (int64_t)(envelope.target - envelope.start) * shaped;
      envelope.current = envelope.start + change / 65535;
      return true;
    }
    uint32_t boundary = envelope.stageStart + envelope.duration;
    envelope.current = envelope.target;
    if (envelope.stage == DS_CV_ENV_ATTACK) {
      int32_t sustain = (int64_t)envelope.peak * envelope.config.sustain / 65535;
      dsVirtualEnvelopeBegin(envelope, DS_CV_ENV_DECAY, sustain,
                             envelope.config.decayMicros, envelope.config.decayShape, boundary);
    }
    else if (envelope.stage == DS_CV_ENV_DECAY) envelope.stage = DS_CV_ENV_SUSTAIN;
    else envelope.stage = DS_CV_ENV_IDLE;
  }
  return false;
}

static boolean dsVirtualEnvelopeTrigger(DsVirtualEnvelope& envelope, byte velocity, boolean legato, uint32_t now) {
  if (velocity > 127 || !dsVirtualEnvelopeConfigValid(envelope.config) || !dsVirtualEnvelopeService(envelope, now)) return false;
  envelope.peak = ((uint32_t)velocity * 655360u + 63u) / 127u;
  if (legato) {
    int32_t sustain = (int64_t)envelope.peak * envelope.config.sustain / 65535;
    dsVirtualEnvelopeBegin(envelope, DS_CV_ENV_DECAY, sustain,
                           envelope.config.decayMicros, envelope.config.decayShape, now);
  }
  else dsVirtualEnvelopeBegin(envelope, DS_CV_ENV_ATTACK, envelope.peak,
                              envelope.config.attackMicros, envelope.config.attackShape, now);
  return true;
}

boolean dsVirtualEnvelopeOn(DsVirtualEnvelope& envelope, byte velocity, uint32_t now) {
  if (!dsVirtualBankClearAllowsEnvelope(envelope)) return false;
  if (envelope.activeNotes == 65535 ||
      !dsVirtualEnvelopeTrigger(envelope, velocity, envelope.activeNotes && envelope.config.legato, now)) return false;
  ++envelope.activeNotes;
  return true;
}

boolean dsVirtualEnvelopeOff(DsVirtualEnvelope& envelope, uint32_t now) {
  if (!dsVirtualBankClearAllowsEnvelope(envelope)) return false;
  if (!envelope.activeNotes || !dsVirtualEnvelopeConfigValid(envelope.config) || !dsVirtualEnvelopeService(envelope, now)) return false;
  if (--envelope.activeNotes == 0)
    dsVirtualEnvelopeBegin(envelope, DS_CV_ENV_RELEASE, 0,
                           envelope.config.releaseMicros, envelope.config.releaseShape, now);
  return true;
}

boolean dsVirtualCvBankInit(DsVirtualCvBank& bank, uint32_t now) {
  if (!dsVirtualBankClearAllows(bank)) return false;
  memset(&bank, 0, sizeof(bank));
  DsVirtualEnvelopeConfig config = {100000, 1000000, 500000, 49151,
    DS_CV_LOG, DS_CV_LOG, DS_CV_LOG, false};
  for (byte bus = 0; bus < 4; ++bus) {
    dsVirtualCvBusInit(bank.buses[bus]);
    if (!dsVirtualEnvelopeInit(bank.envelopes[bus], config, now)) return false;
    bank.tuningMilliHz[bus] = 440000;
    bank.ccRoutes[bus].channel = 1;
    bank.ccRoutes[bus].maximum = 655360;
    bank.eventValues[bus][5] = 1;
  }
  byte player = 0;
  for (byte pitch = 0; pitch < 4; ++pitch) for (byte env = 0; env <= 4; ++env) {
    if (env == pitch + 1) continue;
    bank.players[player].pitchBus = pitch;
    bank.players[player].envelopeBus = env;
    ++player;
  }
  return player == 16;
}

// Both objects must remain alive and must not be reinitialized while attached.
boolean dsEngineAttachVirtualCv(DsEngine& engine, DsVirtualCvBank& bank) {
  if (!dsVirtualBankClearAllows(bank)) return false;
  if (engine.virtualCv || engine.virtualNotes || bank.owner || engine.runtime.lattice.enabled || engine.runtime.lattice.pulsing || engine.runtime.fault) return false;
  for (byte i = 0; i < 16; ++i) if (bank.players[i].activeNotes) return false;
  for (byte i = 0; i < 4; ++i) {
    if (bank.envelopeActive[i] || bank.slews[i].active || bank.buses[i].pulseActive) return false;
    for (byte j = 0; j < 4; ++j)
      if (bank.ccRoutes[i].enabled && engine.ccRoutes[j].enabled &&
          bank.ccRoutes[i].channel == engine.ccRoutes[j].channel &&
          bank.ccRoutes[i].control == engine.ccRoutes[j].control) return false;
  }
  engine.virtualCv = &bank;
  bank.owner = &engine;
  return true;
}

boolean dsEngineAttachVirtualNotes(DsEngine& engine, DsMidiNotes& notes) {
  if (!engine.virtualCv || !dsVirtualBankClearAllows(*engine.virtualCv) || engine.virtualCv->owner != &engine || engine.virtualNotes ||
      &notes == &engine.runtime.notes || engine.runtime.fault || engine.runtime.lattice.enabled || engine.runtime.lattice.pulsing ||
      notes.activeCount || notes.panic || notes.serviceCursor >= 2048) return false;
  for (byte i = 0; i < 16; ++i) if (engine.virtualCv->players[i].activeNotes) return false;
  for (uint16_t i = 0; i < 256; ++i) if (notes.active[i]) return false;
  engine.virtualNotes = &notes;
  return true;
}

boolean dsEngineDetachVirtualCv(DsEngine& engine) {
  DsVirtualCvBank* bank = engine.virtualCv;
  if (!bank || !dsVirtualBankClearAllows(*bank) || bank->owner != &engine || engine.runtime.lattice.enabled || engine.runtime.lattice.pulsing) return false;
  if (engine.virtualNotes && (engine.virtualNotes->activeCount || engine.virtualNotes->panic)) return false;
  if (engine.virtualNotes) for (uint16_t i = 0; i < 256; ++i) if (engine.virtualNotes->active[i]) return false;
  for (byte i = 0; i < 16; ++i) if (bank->players[i].activeNotes) return false;
  for (byte i = 0; i < 4; ++i)
    if (bank->ccRoutes[i].enabled || bank->envelopeActive[i] || bank->slews[i].active || bank->buses[i].pulseActive) return false;
  for (byte i = 0; i < 3; ++i) if (engine.tracks[i].pending.count) return false;
  if (engine.chord.pendingCount || engine.cvPending.active) return false;
  bank->owner = NULL;
  engine.virtualCv = NULL;
  engine.virtualNotes = NULL;
  return true;
}

boolean dsVirtualCvBankService(DsVirtualCvBank& bank, uint32_t now) {
  if (!dsVirtualBankClearAllows(bank)) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  if (!dsVirtualPulseAllowsBankService(bank, now)) return false;
#endif
  for (byte bus = 0; bus < 4; ++bus) {
    if (bank.envelopeActive[bus]) {
      if (!dsVirtualEnvelopeService(bank.envelopes[bus], now)) return false;
      bank.buses[bus].voltage = bank.envelopes[bus].current;
      if (bank.envelopes[bus].stage == DS_CV_ENV_IDLE) bank.envelopeActive[bus] = false;
    }
    else if (bank.slews[bus].active) {
      DsVirtualCvSlew& slew = bank.slews[bus];
      uint32_t elapsed = now - slew.startMicros;
      if (elapsed > 0x7fffffffu || !slew.durationMicros) return false;
      if (elapsed >= slew.durationMicros) {
        bank.buses[bus].voltage = slew.target;
        slew.active = false;
      }
      else {
        uint16_t shaped;
        uint16_t phase = (uint64_t)elapsed * 65535u / slew.durationMicros;
        if (!dsVirtualCvShapeSample(DS_CV_SINE, phase, shaped)) return false;
        bank.buses[bus].voltage = slew.start + (int64_t)(slew.target - slew.start) * shaped / 65535;
      }
    }
    else if (!dsVirtualCvBusService(bank.buses[bus], now)) return false;
  }
  return true;
}

boolean dsVirtualCvBankSet(DsVirtualCvBank& bank, byte bus, int32_t voltage, uint32_t now) {
  if (bus >= 4 || !dsVirtualCvBankService(bank, now)) return false;
  bank.envelopeActive[bus] = false;
  bank.slews[bus].active = false;
  dsVirtualCvBusSet(bank.buses[bus], voltage);
  return true;
}

static boolean dsVirtualCvBankTriggerCore(DsVirtualCvBank& bank, byte bus, uint32_t now) {
  if (bus >= 4 || !dsVirtualCvBankService(bank, now)) return false;
  bank.envelopeActive[bus] = false;
  bank.slews[bus].active = false;
  dsVirtualCvBusTrigger(bank.buses[bus], now);
  return true;
}

boolean dsVirtualCvBankTrigger(DsVirtualCvBank& bank, byte bus, uint32_t now) {
  if (!dsVirtualBankClearAllows(bank)) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  if (!dsVirtualPulseAllowsBankTrigger(bank)) return false;
#endif
  return dsVirtualCvBankTriggerCore(bank, bus, now);
}

boolean dsVirtualCvEventGet(const DsVirtualCvBank& bank, uint16_t target, double& value) {
  if (target < 123 || target > 150) return false;
  byte offset = (target - 123) % 7;
  if (!offset) return false;
  value = bank.eventValues[(target - 123) / 7][offset - 1];
  return true;
}

boolean dsVirtualCvEventSet(DsVirtualCvBank& bank, uint16_t target, double value, uint32_t now) {
  if (target < 123 || target > 150 || value != value) return false;
  byte bus = (target - 123) / 7;
  byte offset = (target - 123) % 7;
  if (!offset) return false;
  static const int16_t minimum[] = {0, -50, -60, -500, -5000, 1};
  static const int16_t maximum[] = {1, 100, 120, 1000, 10000, 8};
  static const uint16_t denominator[] = {1, 10, 12, 100, 1000, 1};
  byte field = offset - 1;
  if (value < minimum[field]) value = minimum[field];
  if (value > maximum[field]) value = maximum[field];
  if (bank.eventValues[bus][field] == value) return true;
  double volts = field == 0 ? value * 10.0 : field == 5 ? (value - 0.5) * 5.0 / 8.0 : value / denominator[field];
  double scaled = volts * 65536.0;
  int32_t voltage = scaled < 0 ? (int32_t)(scaled - 0.5) : (int32_t)(scaled + 0.5);
  if (!dsVirtualCvBankSet(bank, bus, voltage, now)) return false;
  bank.eventValues[bus][field] = value;
  return true;
}

boolean dsVirtualCvIsTrigger(uint16_t target) {
  return target >= 123 && target <= 150 && (target - 123) % 7 == 0;
}

boolean dsVirtualCvEventTrigger(DsVirtualCvBank& bank, uint16_t target, uint32_t now) {
  return dsVirtualCvIsTrigger(target) && dsVirtualCvBankTrigger(bank, (target - 123) / 7, now);
}

boolean dsVirtualCvBankSetCcRoute(DsVirtualCvBank& bank, byte bus, const DsVirtualCvCcRoute& route) {
  if (!dsVirtualBankClearAllows(bank)) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  // A bound pulse source must retain its output addresses until cleanup.
  if (!dsVirtualPulseAllowsBankTrigger(bank)) return false;
#endif
  if (bus >= 4 || route.channel < 1 || route.channel > 16 || route.control > 127 ||
      route.minimum < -327680 || route.maximum > 655360 || route.minimum >= route.maximum) return false;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  DsAsyncEngine* async = bank.owner ? bank.owner->asyncEngine : NULL;
  DsVirtualClockBus* clock = async ? async->virtualClock : NULL;
  boolean pinned = clock && clock->scratchSharedRoute == &bank.ccRoutes[bus];
  if (pinned) {
    const DsVirtualCvCcRoute& current = bank.ccRoutes[bus];
    if (route.enabled != current.enabled || route.channel != current.channel || route.control != current.control ||
        route.minimum != current.minimum || route.maximum != current.maximum) return false;
  }
#else
  const bool pinned = false;
#endif
  if (bank.owner) {
    if (bank.owner->virtualCv != &bank) return false;
    if (route.enabled && !pinned && dsEngineClockCcReserved(*bank.owner, route.channel, route.control)) return false;
    for (byte i = 0; i < 4; ++i)
      if (route.enabled && bank.owner->ccRoutes[i].enabled && route.channel == bank.owner->ccRoutes[i].channel &&
          route.control == bank.owner->ccRoutes[i].control) return false;
  }
  for (byte i = 0; i < 4; ++i)
    if (i != bus && route.enabled && bank.ccRoutes[i].enabled &&
        route.channel == bank.ccRoutes[i].channel && route.control == bank.ccRoutes[i].control) return false;
  return dsVirtualCvCommitCcRoute(bank, bus, route);
}

boolean dsVirtualCvCommitCcRoute(DsVirtualCvBank& bank, byte bus, const DsVirtualCvCcRoute& route) {
  const DsVirtualCvCcRoute& current = bank.ccRoutes[bus];
  const boolean sameAddress = current.channel == route.channel && current.control == route.control;
  if (bus == 3 && bank.owner && bank.owner->crowOutputMode[3] == 5 &&
      current.enabled && (!route.enabled || !sameAddress) && !dsVirtualCvReleaseClockGate(bank)) return false;
  DsVirtualCvCcRoute previous = bank.ccRoutes[bus];
  bank.ccRoutes[bus] = route;
  if (sameAddress) {
    bank.ccRoutes[bus].sent = previous.sent;
    bank.ccRoutes[bus].lastSentMicros = previous.lastSentMicros;
    bank.ccRoutes[bus].lastValue = previous.lastValue;
  }
  else {
    bank.ccRoutes[bus].sent = false;
    bank.ccRoutes[bus].lastSentMicros = 0;
  }
  return true;
}

static boolean dsVirtualCvCcValue(const DsVirtualCvCcRoute& route, int32_t voltage, byte& value) {
  if (route.channel < 1 || route.channel > 16 || route.control > 127 ||
      route.minimum < -327680 || route.maximum > 655360 || route.minimum >= route.maximum) return false;
  if (voltage < route.minimum) voltage = route.minimum;
  if (voltage > route.maximum) voltage = route.maximum;
  uint32_t span = route.maximum - route.minimum;
  value = ((uint64_t)(voltage - route.minimum) * 127u + span / 2u) / span;
  return true;
}

static DsMidiResult dsVirtualCvSendCc(DsVirtualCvCcRoute& route, int32_t voltage,
                                   uint32_t now, boolean clock) {
  if (!route.enabled) return DS_MIDI_DEDUPED;
  byte value;
  if (!dsVirtualCvCcValue(route, voltage, value)) return DS_MIDI_INVALID;
  if (route.sent && (value == route.lastValue || (!clock && (uint32_t)(now - route.lastSentMicros) < 40000)))
    return DS_MIDI_DEDUPED;
  if (!dsMidiQueueCc(route.channel, route.control, value)) return DS_MIDI_BUSY;
  route.sent = true;
  route.lastValue = value;
  route.lastSentMicros = now;
  return DS_MIDI_ACCEPTED;
}

boolean dsVirtualCvReleaseClockGate(DsVirtualCvBank& bank) {
  DsVirtualCvCcRoute& route = bank.ccRoutes[3];
  if (route.sent) {
    DsMidiResult result = dsVirtualCvSendCc(route, 0, micros(), true);
    if (result == DS_MIDI_BUSY || result == DS_MIDI_INVALID) return false;
  }
  dsVirtualCvBusSet(bank.buses[3], 0);
  return true;
}

DsMidiResult dsVirtualCvClockPulse(DsVirtualCvBank& bank, uint32_t now, uint32_t duration) {
  if (!dsVirtualCvBankService(bank, now)) return DS_MIDI_INVALID;
  DsVirtualCvBus& bus = bank.buses[3];
  // A high gate retains the first falling edge when a clock pulse overlaps it.
  if (bus.pulseActive) {
    const uint32_t elapsed = now - bus.pulseStart;
    if (duration < bus.pulseDuration - elapsed) bus.pulseDuration = elapsed + duration;
    return DS_MIDI_ACCEPTED;
  }
  bank.envelopeActive[3] = bank.slews[3].active = false;
  dsVirtualCvBusSet(bus, 0);
  DsVirtualCvCcRoute& route = bank.ccRoutes[3];
  DsMidiResult result = dsVirtualCvSendCc(route, 0, now, true);
  if (result == DS_MIDI_BUSY || result == DS_MIDI_INVALID) return result;
  result = dsVirtualCvSendCc(route, 655360, now, true);
  if (result == DS_MIDI_BUSY || result == DS_MIDI_INVALID) return result;
  return dsVirtualCvBusTimedTrigger(bus, now, duration) ? DS_MIDI_ACCEPTED : DS_MIDI_INVALID;
}

boolean dsVirtualCvBankServiceCc(DsVirtualCvBank& bank, uint32_t now) {
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  DsAsyncEngine* async = bank.owner ? bank.owner->asyncEngine : NULL;
  DsVirtualClockBus* clock = async ? async->virtualClock : NULL;
  if (clock && clock->scratchSharedRoute) {
    DsClockCcSink* sink = clock->ccSink;
    const DsVirtualCvCcRoute& shared = bank.ccRoutes[3];
    byte low = 0, high = 0;
    if (!clock->active || clock->fault || clock->servicing || clock->engineOwner != async ||
        clock->bus != &bank.buses[3] || clock->scratchSharedRoute != &shared || !sink ||
        !sink->active || sink->owner != clock || sink->pending || !shared.enabled ||
        shared.channel != clock->scratchChannel || shared.control != clock->scratchControl ||
        shared.minimum != clock->scratchMinimum || shared.maximum != clock->scratchMaximum ||
        sink->channel != clock->scratchChannel || sink->control != clock->scratchControl ||
        !dsVirtualCvCcValue(shared, 0, low) || !dsVirtualCvCcValue(shared, 655360, high) ||
        low != sink->lowValue || high != sink->highValue) return false;
  }
#endif
  if (!dsVirtualCvBankService(bank, now)) return false;
  for (byte bus = 0; bus < 4; ++bus) {
    DsVirtualCvCcRoute& route = bank.ccRoutes[bus];
    const bool clockGate = bus == 3 && bank.owner && bank.owner->crowOutputMode[3] == 5;
    const DsMidiResult result = dsVirtualCvSendCc(route, bank.buses[bus].voltage, now, clockGate);
    if (result == DS_MIDI_BUSY || result == DS_MIDI_INVALID) return false;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
    if (result == DS_MIDI_ACCEPTED && clock && clock->scratchSharedRoute == &route && clock->ccSink) {
      clock->ccSink->sent = true;
      clock->ccSink->high = route.lastValue != clock->ccSink->lowValue;
      clock->ccSink->lastTime = now;
    }
#endif
  }
  return true;
}

boolean dsVirtualCvBankShutdown(DsVirtualCvBank& bank, uint32_t now, uint16_t budget, boolean disableRoutes) {
  if (!dsVirtualBankClearAllows(bank)) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  // Ordered cleanup must finish before generic shutdown clears pulse state.
  if (!dsVirtualPulseAllowsBankTrigger(bank)) return false;
#endif
  if (!budget || budget > 2048) return false;
  // Stop must not wait for a clock pulse whose deadline may be minutes away.
  for (byte bus = 0; bus < 4; ++bus)
    if (bank.buses[bus].pulseActive) dsVirtualCvBusSet(bank.buses[bus], 0);
  for (byte player = 0; player < 16; ++player) {
    while (bank.players[player].activeNotes) {
      if (!budget || !dsVirtualCvPlayerOff(bank, player, now)) return false;
      --budget;
    }
  }
  if (!dsVirtualCvBankServiceCc(bank, now)) return false;
  for (byte bus = 0; bus < 4; ++bus) {
    if (bank.envelopeActive[bus] || bank.slews[bus].active || bank.buses[bus].pulseActive) return false;
    const DsVirtualCvCcRoute& route = bank.ccRoutes[bus];
    if (route.enabled) {
      byte value;
      if (!dsVirtualCvCcValue(route, bank.buses[bus].voltage, value) || !route.sent || route.lastValue != value) return false;
    }
  }
  if (disableRoutes) for (byte bus = 0; bus < 4; ++bus) bank.ccRoutes[bus].enabled = false;
  return true;
}

boolean dsEngineShutdownVirtual(DsEngine& engine, uint32_t now, uint16_t budget, boolean disableRoutes) {
  if (!engine.virtualCv || engine.virtualCv->owner != &engine || !budget || budget > 2048) return false;
  if (engine.virtualNotes) {
    if (!engine.virtualNotes->panic) dsMidiBeginPanic(*engine.virtualNotes);
    if (!dsVirtualCvNotesService(*engine.virtualNotes, *engine.virtualCv, budget, now) || engine.virtualNotes->activeCount)
      return false;
  }
  if (!dsVirtualCvBankShutdown(*engine.virtualCv, now, budget, disableRoutes)) return false;
  return !engine.virtualNotes || dsMidiEndPanic(*engine.virtualNotes);
}

// Validate every bus before a note operation can change the bank.
static boolean dsVirtualCvPlayerCanService(const DsVirtualCvBank& bank, uint32_t now) {
  if (!dsVirtualBankClearAllows(bank)) return false;
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  if (!dsVirtualPulseAllowsBankService(bank, now)) return false;
#endif
  for (byte bus = 0; bus < 4; ++bus) {
    if (bank.envelopeActive[bus]) {
      DsVirtualEnvelope preview = bank.envelopes[bus];
      if (!dsVirtualEnvelopeService(preview, now)) return false;
    } else if (bank.slews[bus].active) {
      const DsVirtualCvSlew& slew = bank.slews[bus];
      uint32_t elapsed = now - slew.startMicros;
      if (elapsed > 0x7fffffffu || !slew.durationMicros) return false;
      if (elapsed < slew.durationMicros) {
        uint16_t shaped;
        if (!dsVirtualCvShapeSample(DS_CV_SINE, (uint64_t)elapsed * 65535u / slew.durationMicros, shaped)) return false;
      }
    } else {
      DsVirtualCvBus preview = bank.buses[bus];
      if (!dsVirtualCvBusService(preview, now)) return false;
    }
  }
  return true;
}

boolean dsVirtualCvPlayerOn(DsVirtualCvBank& bank, byte playerIndex, byte note, byte velocity, uint32_t now) {
  if (playerIndex >= 16 || velocity > 127) return false;
  DsVirtualCvPlayer& player = bank.players[playerIndex];
  if (player.pitchBus >= 4 || player.envelopeBus > 4 || player.envelopeBus == player.pitchBus + 1 ||
      player.activeNotes == 65535 || bank.portamentoMicros[player.pitchBus] > 1000000) return false;
  if (player.envelopeBus && !dsVirtualEnvelopeConfigValid(bank.envelopes[player.envelopeBus - 1].config)) return false;
  int32_t pitch;
  if (!dsVirtualCvPitch(note, bank.tuningMilliHz[player.pitchBus], pitch) ||
      !dsVirtualCvPlayerCanService(bank, now) || !dsVirtualCvBankService(bank, now)) return false;
  byte bus = player.pitchBus;
  bank.envelopeActive[bus] = false;
  bank.buses[bus].pulseActive = false;
  DsVirtualCvSlew& slew = bank.slews[bus];
  slew.active = player.activeNotes && bank.portamentoMicros[bus];
  if (slew.active) {
    slew.start = bank.buses[bus].voltage;
    slew.target = pitch;
    slew.startMicros = now;
    slew.durationMicros = bank.portamentoMicros[bus];
  }
  else bank.buses[bus].voltage = pitch;
  if (player.envelopeBus) {
    bus = player.envelopeBus - 1;
    DsVirtualEnvelope& envelope = bank.envelopes[bus];
    envelope.current = bank.buses[bus].voltage;
    envelope.stage = DS_CV_ENV_IDLE;
    if (!dsVirtualEnvelopeTrigger(envelope, velocity, player.activeNotes && envelope.config.legato, now)) return false;
    bank.envelopeActive[bus] = true;
    bank.slews[bus].active = false;
    bank.buses[bus].pulseActive = false;
  }
  ++player.activeNotes;
  return true;
}

boolean dsVirtualCvPlayerOff(DsVirtualCvBank& bank, byte playerIndex, uint32_t now) {
  if (playerIndex >= 16) return false;
  DsVirtualCvPlayer& player = bank.players[playerIndex];
  if (!player.activeNotes || player.pitchBus >= 4 || player.envelopeBus > 4 ||
      player.envelopeBus == player.pitchBus + 1) return false;
  if (player.envelopeBus && !dsVirtualEnvelopeConfigValid(bank.envelopes[player.envelopeBus - 1].config)) return false;
  if (!dsVirtualCvPlayerCanService(bank, now) || !dsVirtualCvBankService(bank, now)) return false;
  if (--player.activeNotes == 0 && player.envelopeBus) {
    byte bus = player.envelopeBus - 1;
    DsVirtualEnvelope& envelope = bank.envelopes[bus];
    envelope.current = bank.buses[bus].voltage;
    dsVirtualEnvelopeBegin(envelope, DS_CV_ENV_RELEASE, 0,
                           envelope.config.releaseMicros, envelope.config.releaseShape, now);
    bank.envelopeActive[bus] = true;
    bank.slews[bus].active = false;
    bank.buses[bus].pulseActive = false;
  }
  return true;
}

// There are exactly 16 virtual players and 128 MIDI pitches. Reuse the
// existing packed lifetime format for every distinct player/pitch pair.
DsMidiResult dsVirtualCvNoteRequest(DsMidiNotes& notes, DsVirtualCvBank& bank, byte playerIndex,
                                    byte note, byte velocity, uint16_t duration,
                                    byte dedupeTicks, uint32_t now) {
  if (!dsVirtualBankClearAllows(bank)) return DS_MIDI_BUSY;
  if (playerIndex >= 16 || note > 127 || velocity < 1 || velocity > 127 ||
      duration < 1 || duration > 1536 || dedupeTicks > 48) return DS_MIDI_INVALID;
  if (dsMidiAdmissionBlocked(notes)) return DS_MIDI_BUSY;
  DsVirtualCvPlayer& player = bank.players[playerIndex];
  if (player.pitchBus >= 4 || player.envelopeBus > 4 || player.envelopeBus == player.pitchBus + 1 ||
      bank.portamentoMicros[player.pitchBus] > 1000000 ||
      (player.envelopeBus && !dsVirtualEnvelopeConfigValid(bank.envelopes[player.envelopeBus - 1].config)))
    return DS_MIDI_INVALID;
  int32_t pitch;
  if (!dsVirtualCvPitch(note, bank.tuningMilliHz[player.pitchBus], pitch)) return DS_MIDI_INVALID;
  uint16_t index = (uint16_t)playerIndex * 128 + note;
  byte mask = 1u << (index & 7);
  boolean active = notes.active[index >> 3] & mask;
  if ((active && !player.activeNotes) || (!active && player.activeNotes == 65535)) return DS_MIDI_INVALID;
  if (dsNoteRouterOwns(notes))
    return dsNoteRouterRequest(notes, &bank, index, velocity, duration, dedupeTicks, now);
  uint16_t remaining = dsMidiRemaining(notes, index);
  if (active && remaining && dedupeTicks && dsMidiElapsed(notes, index) < dedupeTicks) {
    if (duration > remaining) remaining = duration;
    dsMidiSetLifetime(notes, index, remaining, 0);
    return DS_MIDI_DEDUPED;
  }
  if (!dsVirtualCvPlayerCanService(bank, now) || !dsVirtualCvBankService(bank, now)) return DS_MIDI_BUSY;
  if (active && !dsVirtualCvPlayerOff(bank, playerIndex, now)) return DS_MIDI_BUSY;
  if (!dsVirtualCvPlayerOn(bank, playerIndex, note, velocity, now)) return DS_MIDI_BUSY;
  if (active) {
    if (duration > remaining) remaining = duration;
  }
  else {
    remaining = duration;
    dsMidiAdmit(notes, index);
  }
  dsMidiSetLifetime(notes, index, remaining, 0);
  return DS_MIDI_ACCEPTED;
}

boolean dsVirtualCvNotesService(DsMidiNotes& notes, DsVirtualCvBank& bank, uint16_t scanBudget, uint32_t now) {
  if (dsNoteRouterOwns(notes)) return false;
  if (!dsVirtualBankClearAllows(bank)) return false;
  if (!scanBudget || scanBudget > 2048) return false;
  if (notes.order) return !notes.panic || dsMidiOrderService(*notes.order, scanBudget, now);
  for (uint16_t scanned = 0; scanned < scanBudget && notes.activeCount; ++scanned) {
    uint16_t index = notes.serviceCursor;
    byte mask = 1u << (index & 7);
    if ((notes.active[index >> 3] & mask) && (notes.panic || !dsMidiRemaining(notes, index))) {
      if (!dsVirtualCvPlayerOff(bank, index / 128, now)) return false;
      dsMidiForget(notes, index);
    }
    notes.serviceCursor = (index + 1) & 2047;
  }
  return true;
}
