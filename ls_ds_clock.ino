/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/lattice.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

// One-based indices match the original parameters. Index zero has a
// parameter-specific meaning and is handled by the caller.
const uint16_t dsDivisionTicks[] = {
  2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 144, 192, 240,
  256, 288, 320, 336, 384, 432, 448, 480, 512, 528, 576, 624, 640,
  672, 704, 720, 768, 816, 832, 864, 896, 912, 960, 1008, 1024,
  1056, 1088, 1104, 1152, 1200, 1216, 1248, 1280, 1296, 1344,
  1392, 1408, 1440, 1472, 1488, 1536
};
static_assert(sizeof(dsDivisionTicks) / sizeof(dsDivisionTicks[0]) == 57, "division count");

boolean dsDivisionLookup(byte index, uint16_t& ticks) {
  if (index < 1 || index > 57) return false;
  ticks = dsDivisionTicks[index - 1];
  return true;
}

byte dsDivisionIndex(uint16_t ticks) {
  for (byte i = 0; i < 57; ++i) if (dsDivisionTicks[i] == ticks) return i + 1;
  return 0;
}

// Phase units are microseconds times BPM times 48. Service at least once per
// 2^31 microseconds, and choose a backlog limit appropriate for the dispatcher.
const uint32_t DS_CLOCK_QUANTUM = 60000000;

boolean dsInternalClockStart(DsInternalClock& clock, uint32_t now, double tempo) {
  if (!(tempo >= 1 && tempo <= 300)) return false;
  clock.phase = 0;
  clock.phaseFraction = 0;
  clock.lastMicros = now;
  clock.tempo = tempo;
  clock.beatMicros = (uint32_t)(60000000.0 / tempo + 0.5);
  clock.started = true;
  clock.fault = false;
  return true;
}

boolean dsInternalClockAccumulate(DsInternalClock& clock, uint32_t now, uint16_t maxBacklog) {
  if (!clock.started || clock.fault || maxBacklog == 0 || !(clock.tempo >= 1 && clock.tempo <= 300) ||
      !(clock.phaseFraction >= 0 && clock.phaseFraction < 1)) return false;
  uint32_t elapsed = now - clock.lastMicros;
  if (elapsed > 0x7fffffffu) {
    clock.fault = true;
    return false;
  }
  double addition = (double)elapsed * clock.tempo * 48 + clock.phaseFraction;
  uint64_t whole = (uint64_t)addition;
  clock.phase += whole;
  clock.phaseFraction = addition - (double)whole;
  clock.lastMicros = now;
  const uint64_t backlog = clock.phase / DS_CLOCK_QUANTUM;
  dsDiagnosticsBacklog(backlog > UINT32_MAX ? UINT32_MAX : (uint32_t)backlog);
  if (backlog > maxBacklog) {
    clock.fault = true;
    return false;
  }
  return true;
}

boolean dsInternalClockPoll(DsInternalClock& clock, uint32_t now, uint16_t budget,
                            uint16_t maxBacklog, uint16_t& pulses) {
  if (budget == 0 || budget > maxBacklog) return false;
  if (!dsInternalClockAccumulate(clock, now, maxBacklog)) return false;
  uint16_t due = clock.phase / DS_CLOCK_QUANTUM;
  pulses = due < budget ? due : budget;
  clock.phase -= (uint64_t)pulses * DS_CLOCK_QUANTUM;
  return true;
}

boolean dsInternalClockSetTempo(DsInternalClock& clock, uint32_t now, double tempo,
                                uint16_t maxBacklog) {
  if (!(tempo >= 1 && tempo <= 300)) return false;
  if (!dsInternalClockAccumulate(clock, now, maxBacklog)) return false;
  clock.tempo = tempo;
  clock.beatMicros = (uint32_t)(60000000.0 / tempo + 0.5);
  return true;
}

// Divisions and phase are in 48 PPQN pulses. The two halves of a pulse allow
// the caller to run the upstream pre-action before applying a queued division.
boolean dsSprocketInit(DsSprocket& s, uint16_t division, byte swing) {
  if (division < 1 || division > 19008 || swing > 100) return false;
  memset(&s, 0, sizeof(s));
  s.phase = division;
  s.division = division;
  s.swing = swing;
  s.enabled = true;
  return true;
}

boolean dsSprocketQueueDivision(DsSprocket& s, uint16_t division) {
  if (division < 1 || division > 19008) return false;
  s.queuedDivision = division;
  return true;
}

boolean dsSprocketBegin(DsSprocket& s, uint64_t transport, boolean& preAction) {
  if (s.pulsePending) return false;
  if (s.division < 1 || s.division > 19008 || s.queuedDivision > 19008 ||
      s.swing > 100 || s.phase < -19008 || s.phase > 38016) return false;
  s.pulsePending = true;
  s.pulseTransport = transport;
  s.prePending = s.phase == s.division;
  preAction = s.prePending;
  return true;
}

boolean dsSprocketEnd(DsSprocket& s, boolean& action) {
  if (!s.pulsePending) return false;
  if (s.prePending && s.queuedDivision) {
    uint16_t division = s.queuedDivision;
    // Pause at zero uses UINT64_MAX as the source lattice's transient -1.
    uint16_t remainder = s.pulseTransport == UINT64_MAX ? division - 1 : s.pulseTransport % division;
    bool nextDownbeat = s.pulseTransport == UINT64_MAX || ((s.pulseTransport / division) & 1u) != 0;
    s.division = division;
    s.queuedDivision = 0;
    s.phase = remainder == 0 ? division : remainder;
    s.downbeat = remainder == 0 ? nextDownbeat : !nextDownbeat;
  }
  action = false;
  if (s.enabled) {
    ++s.phase;
    int32_t swingFactor = s.downbeat ? 2 * s.swing : 100;
    if (s.phase * 100 > s.division * swingFactor) {
      s.phase -= s.division;
      action = true;
      s.downbeat = !s.downbeat;
    }
  }
  s.pulsePending = false;
  return true;
}

// Part indices follow the source's order and creation order within each group.
boolean dsLatticeInit(DsLattice& lattice, const uint16_t* divisions, const byte* swings) {
  if (!divisions || !swings) return false;
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) {
    if (divisions[i] < 1 || divisions[i] > 19008 || swings[i] > 100) return false;
  }
  memset(&lattice, 0, sizeof(lattice));
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i) dsSprocketInit(lattice.parts[i], divisions[i], swings[i]);
  lattice.enabled = true;
  return true;
}

boolean dsLatticePulse(DsLattice& lattice, DsLatticeCallback callback, void* context) {
  if (lattice.fault || lattice.pulsing || !callback) return false;
  lattice.pulsing = true;
  if (!lattice.enabled) {
    if (!callback(context, lattice, DS_LATTICE_NOTES, false, lattice.transport)) lattice.fault = true;
  }
  else {
    for (byte i = 0; i < DS_LATTICE_PARTS; ++i) {
      boolean pre = false, action = false;
      DsLatticePart part = (DsLatticePart)i;
      if (!dsSprocketBegin(lattice.parts[i], lattice.transport, pre) ||
          (pre && part == DS_LATTICE_CHORD && !callback(context, lattice, part, true, lattice.transport)) ||
          !dsSprocketEnd(lattice.parts[i], action)) {
        lattice.fault = true;
        break;
      }
      if (action) {
        lattice.parts[i].downbeat = !lattice.parts[i].downbeat;
        boolean ok = callback(context, lattice, part, false, lattice.transport);
        lattice.parts[i].downbeat = !lattice.parts[i].downbeat;
        if (!ok) {
          lattice.fault = true;
          break;
        }
      }
    }
    if (!lattice.fault) ++lattice.transport;
  }
  lattice.pulsing = false;
  return !lattice.fault;
}
