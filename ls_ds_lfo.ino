/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static const int16_t DS_LFO_SINE_TABLE[65] = {0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793, 12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956, 30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757, 32767};

uint32_t dsLfoRandomAdvance(uint32_t state, uint32_t count) {
  uint32_t multiplier = 1664525u, increment = 1013904223u;
  uint32_t combinedMultiplier = 1, combinedIncrement = 0;
  while (count) {
    if (count & 1u) {
      combinedIncrement = combinedIncrement * multiplier + increment;
      combinedMultiplier *= multiplier;
    }
    increment = (multiplier + 1u) * increment;
    multiplier *= multiplier;
    count >>= 1;
  }
  return combinedMultiplier * state + combinedIncrement;
}

boolean dsLfoInit(DsLfo& lfo, uint32_t now, uint16_t rateMilliHz, byte wave, uint32_t seed) {
  if (rateMilliHz < 10 || rateMilliHz > 20000 || wave > DS_LFO_RANDOM_GLIDE) return false;
  lfo.phase = 0;
  lfo.remainder = 0;
  lfo.lastMicros = now;
  lfo.randomState = seed;
  lfo.phaseOffset = 0;
  lfo.rateMilliHz = rateMilliHz;
  lfo.syncDivision = 0;
  lfo.syncRemainder = 0;
  lfo.wave = wave;
  lfo.resetPolicy = DS_LFO_RESET_FREE;
  return true;
}

boolean dsLfoAdvance(DsLfo& lfo, uint32_t now) {
  if (lfo.syncDivision || lfo.rateMilliHz < 10 || lfo.rateMilliHz > 20000 || lfo.wave > DS_LFO_RANDOM_GLIDE) return false;
  uint32_t elapsed = now - lfo.lastMicros;
  if (elapsed > 0x7fffffffu) return false;
  uint64_t scaled = (uint64_t)elapsed * lfo.rateMilliHz;
  uint32_t cycles = scaled / 1000000000u;
  uint64_t fractional = (scaled % 1000000000u) * 4294967296ull + lfo.remainder;
  uint64_t phase = (uint64_t)lfo.phase + fractional / 1000000000u;
  cycles += phase >> 32;
  lfo.phase = phase;
  lfo.remainder = fractional % 1000000000u;
  lfo.lastMicros = now;
  lfo.randomState = dsLfoRandomAdvance(lfo.randomState, cycles);
  return true;
}

boolean dsLfoSetRate(DsLfo& lfo, uint32_t now, uint16_t rateMilliHz) {
  if (rateMilliHz < 10 || rateMilliHz > 20000 || !dsLfoAdvance(lfo, now)) return false;
  lfo.rateMilliHz = rateMilliHz;
  return true;
}

boolean dsLfoSetSync(DsLfo& lfo, uint32_t now, uint16_t division) {
  if (division < 1 || division > 1536) return false;
  if (!lfo.syncDivision) {
    if (!dsLfoAdvance(lfo, now)) return false;
    lfo.syncRemainder = 0;
  }
  else lfo.syncRemainder = (uint32_t)lfo.syncRemainder * division / lfo.syncDivision;
  lfo.syncDivision = division;
  lfo.lastMicros = now;
  return true;
}

boolean dsLfoSetFree(DsLfo& lfo, uint32_t now) {
  if (!lfo.syncDivision) return dsLfoAdvance(lfo, now);
  lfo.syncDivision = 0;
  lfo.syncRemainder = 0;
  lfo.remainder = 0;
  lfo.lastMicros = now;
  return true;
}

boolean dsLfoAdvanceSync(DsLfo& lfo, uint32_t pulses, boolean playing) {
  if (!lfo.syncDivision || lfo.syncDivision > 1536 || lfo.syncRemainder >= lfo.syncDivision) return false;
  if (!playing) return true;
  uint64_t scaled = ((uint64_t)pulses << 32) + lfo.syncRemainder;
  uint64_t phase = (uint64_t)lfo.phase + scaled / lfo.syncDivision;
  lfo.syncRemainder = scaled % lfo.syncDivision;
  lfo.phase = phase;
  lfo.randomState = dsLfoRandomAdvance(lfo.randomState, phase >> 32);
  return true;
}

boolean dsLfoSetOffset(DsLfo& lfo, uint16_t degrees) {
  if (degrees > 359) return false;
  lfo.phaseOffset = ((uint64_t)degrees << 32) / 360;
  return true;
}

boolean dsLfoApplySignal(DsLfo& lfo, uint32_t now, DsLfoSignal signal) {
  if (lfo.resetPolicy > DS_LFO_RESET_MEASURE || signal < DS_LFO_SIGNAL_START || signal > DS_LFO_SIGNAL_MEASURE ||
      lfo.rateMilliHz < 10 || lfo.rateMilliHz > 20000 || lfo.wave > DS_LFO_RANDOM_GLIDE ||
      lfo.syncDivision > 1536 || (lfo.syncDivision && lfo.syncRemainder >= lfo.syncDivision)) return false;
  if (!lfo.syncDivision && !dsLfoAdvance(lfo, now)) return false;
  if ((signal == DS_LFO_SIGNAL_START && lfo.resetPolicy == DS_LFO_RESET_START) ||
      (signal == DS_LFO_SIGNAL_MEASURE && lfo.resetPolicy == DS_LFO_RESET_MEASURE)) {
    lfo.phase = 0;
    lfo.remainder = 0;
    lfo.syncRemainder = 0;
  }
  return true;
}

int16_t dsLfoSample(const DsLfo& lfo) {
  uint64_t offsetPhase = (uint64_t)lfo.phase + lfo.phaseOffset;
  uint32_t phase = offsetPhase;
  uint32_t randomState = dsLfoRandomAdvance(lfo.randomState, offsetPhase >> 32);
  uint32_t unit = phase >> 16;
  switch (lfo.wave) {
    case DS_LFO_SINE: {
      phase -= 0x40000000u;
      byte quadrant = phase >> 30;
      uint32_t offset = (phase >> 16) & 0x3fffu;
      if (quadrant & 1) offset = 16384 - offset;
      byte index = offset >> 8;
      int32_t sample = DS_LFO_SINE_TABLE[index];
      if (index < 64) sample += ((int32_t)(DS_LFO_SINE_TABLE[index + 1] - sample) * (offset & 255)) / 256;
      return quadrant >= 2 ? -sample : sample;
    }
    case DS_LFO_TRIANGLE:
      return unit < 32768 ? -32767 + (int32_t)unit * 2 : 98303 - (int32_t)unit * 2;
    case DS_LFO_RISE:
      return -32767 + (int32_t)((unit * 65534u) / 65535u);
    case DS_LFO_FALL:
      return 32767 - (int32_t)((unit * 65534u) / 65535u);
    case DS_LFO_SQUARE:
      return unit < 32768 ? -32767 : 32767;
    case DS_LFO_RANDOM_STEP:
      return (int32_t)(randomState >> 16) - 32768;
    case DS_LFO_RANDOM_GLIDE: {
      int32_t first = (int32_t)(randomState >> 16) - 32768;
      int32_t next = (int32_t)(dsLfoRandomAdvance(randomState, 1) >> 16) - 32768;
      return first + ((int64_t)(next - first) * unit) / 65536;
    }
  }
  return 0;
}
