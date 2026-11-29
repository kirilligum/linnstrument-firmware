/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <float.h>

// Routes are upstream lookup IDs. Some destinations are not implemented yet;
// keeping them visible makes missing functionality explicit and navigable.
static const byte dsPanelSongTargets[] = {1,2,3,DS_TARGET_METER_NUMERATOR,DS_TARGET_METER_DENOMINATOR,4,5,6,7,8,9,DS_TARGET_DEDUPE,11,12,10,13,14,15};
static const byte dsPanelChordTargets[] = {19,20,21,22,23,24,29,30,31,16,25,26,27,28,17,18};
static const byte dsPanelSequenceOffsets[] = {1,2,18,3,4,19,13,14,15,12,20,21,22,23,24,5,6,7,0,8,9,10,11,16,17};
static const byte dsPanelMidiTargets[] = {107,108,110,109,111,112,113,DS_TARGET_MIDI_CLOCK_OUTPUT,DS_TARGET_MIDI_CONTINUE_MODE};
static const byte dsPanelModTargets[] = {114,115,116,118,117,119,120,121,122};
static_assert(sizeof(dsPanelSongTargets) + sizeof(dsPanelChordTargets) + 3 * sizeof(dsPanelSequenceOffsets) +
  sizeof(dsPanelMidiTargets) + sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS +
  4 * DS_PANEL_BUS_FIELDS == DS_PANEL_DEFERRED_SLOTS, "update deferred storage for panel routes");

byte dsPanelTargetCount(byte page) {
  switch (page) {
    case DS_PAGE_SONG: return sizeof(dsPanelSongTargets);
    case DS_PAGE_CHORD: return sizeof(dsPanelChordTargets);
    case DS_PAGE_SEQ1: case DS_PAGE_SEQ2: case DS_PAGE_SEQ3: return sizeof(dsPanelSequenceOffsets);
    case DS_PAGE_MIDI: return sizeof(dsPanelMidiTargets);
    case DS_PAGE_MOD: return sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 4 * DS_PANEL_BUS_FIELDS;
    default: return 0;
  }
}

boolean dsPanelTargetAt(byte page, byte index, uint16_t& target) {
  if (index >= dsPanelTargetCount(page)) return false;
  switch (page) {
    case DS_PAGE_SONG: target = dsPanelSongTargets[index]; return true;
    case DS_PAGE_CHORD: target = dsPanelChordTargets[index]; return true;
    case DS_PAGE_SEQ1: case DS_PAGE_SEQ2: case DS_PAGE_SEQ3:
      target = DS_TARGET_SEQ_MUTE_1 + (page - DS_PAGE_SEQ1) * DS_TARGET_SEQ_STRIDE + dsPanelSequenceOffsets[index];
      return true;
    case DS_PAGE_MIDI: target = dsPanelMidiTargets[index]; return true;
    case DS_PAGE_MOD:
      if (index < sizeof(dsPanelModTargets)) target = dsPanelModTargets[index];
      else if (index < sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS)
        target = DS_PANEL_LFO_TARGET_BASE + index - sizeof(dsPanelModTargets);
      else if (index < sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS)
        target = DS_PANEL_CV_TARGET_BASE + index - sizeof(dsPanelModTargets) - 4 * DS_PANEL_LFO_FIELDS;
      else target = DS_PANEL_BUS_TARGET_BASE + index - sizeof(dsPanelModTargets) - 4 * DS_PANEL_LFO_FIELDS - DS_PANEL_CV_FIELDS;
      return true;
    default: return false;
  }
}

// Slot identities are the panel route, not the selected track or pattern.
// The owner must keep the route table stable while a transaction is pending.
boolean dsPanelDeferredSlot(byte page, byte index, uint16_t& slot) {
  if (page >= DS_PAGE_COUNT || index >= dsPanelTargetCount(page)) return false;
  uint16_t offset = index;
  for (byte i = 0; i < page; ++i) offset += dsPanelTargetCount(i);
  if (offset >= DS_PANEL_DEFERRED_SLOTS) return false;
  slot = offset;
  return true;
}

static boolean dsPanelDeferredClearOwned(DsPanelDeferred& pending, const void* owner) {
  if (pending.owner != owner || (pending.scratch && pending.scratch->busy)) return false;
  if (pending.scratch) {
    memset(pending.scratch->present, 0, sizeof(pending.scratch->present));
    memset(pending.scratch->active, 0, sizeof(pending.scratch->active));
    pending.scratch->count = 0;
  }
  memset(pending.present, 0, sizeof(pending.present));
  pending.count = 0;
  pending.owner = NULL;
  return true;
}

boolean dsPanelDeferredClear(DsPanelDeferred& pending) {
  return dsPanelDeferredClearOwned(pending, NULL);
}

boolean dsPanelDeferredInit(DsPanelDeferred& pending, double* values) {
  if (!values || dsStoreOverlaps(&pending, sizeof(pending), values, sizeof(double) * DS_PANEL_DEFERRED_SLOTS)) return false;
  pending.values = values;
  pending.scratch = NULL;
  pending.owner = NULL;
  return dsPanelDeferredClear(pending);
}

boolean dsPanelDeferredInitScratch(DsPanelDeferred& pending, DsPanelScratch& scratch) {
  if (!scratch.device.read || !scratch.device.write || scratch.device.size < DS_PANEL_SCRATCH_BYTES || scratch.busy ||
      dsStoreOverlaps(&pending, sizeof(pending), &scratch, sizeof(scratch))) return false;
  pending.values = NULL;
  pending.scratch = &scratch;
  pending.owner = NULL;
  return dsPanelDeferredClear(pending);
}

boolean dsPanelDeferredHas(const DsPanelDeferred& pending, byte page, byte index) {
  uint16_t slot;
  return dsPanelDeferredSlot(page, index, slot) && (pending.present[slot / 8] & (1u << (slot % 8)));
}

boolean dsPanelDeferredGet(const DsPanelDeferred& pending, byte page, byte index, double& value) {
  uint16_t slot;
  if (!dsPanelDeferredSlot(page, index, slot) || !(pending.present[slot / 8] & (1u << (slot % 8)))) return false;
  if (pending.scratch) return dsPanelScratchGet(*pending.scratch, page, index, value) == DS_PANEL_SCRATCH_READY;
  value = pending.values[slot];
  return true;
}

boolean dsPanelDeferredPut(DsPanelDeferred& pending, byte page, byte index, double value) {
  uint16_t slot;
  if (pending.owner || !dsPanelDeferredSlot(page, index, slot) || value != value || value > DBL_MAX || value < -DBL_MAX) return false;
  if (pending.scratch && dsPanelScratchPut(*pending.scratch, page, index, value) != DS_PANEL_SCRATCH_READY) return false;
  byte mask = 1u << (slot % 8);
  if (!(pending.present[slot / 8] & mask)) {
    pending.present[slot / 8] |= mask;
    ++pending.count;
  }
  if (!pending.scratch) pending.values[slot] = value;
  return true;
}

boolean dsPanelDeferredRemove(DsPanelDeferred& pending, byte page, byte index) {
  uint16_t slot;
  if (pending.owner || !dsPanelDeferredSlot(page, index, slot) || !(pending.present[slot / 8] & (1u << (slot % 8)))) return false;
  if (pending.scratch && dsPanelScratchRemove(*pending.scratch, page, index) != DS_PANEL_SCRATCH_READY) return false;
  pending.present[slot / 8] &= ~(1u << (slot % 8));
  --pending.count;
  return true;
}

// Internal consumption occurs only while the commit owns the store.
static void dsPanelDeferredConsume(DsPanelDeferred& pending, uint16_t slot) {
  byte bit = 1u << (slot % 8);
  pending.present[slot / 8] &= ~bit;
  --pending.count;
  if (pending.scratch) {
    pending.scratch->present[slot / 8] &= ~bit;
    --pending.scratch->count;
  }
}

boolean dsPanelBusTarget(uint16_t target, byte& bus, byte& field) {
  if (target < DS_PANEL_BUS_TARGET_BASE || target >= DS_PANEL_BUS_TARGET_BASE + 4 * DS_PANEL_BUS_FIELDS) return false;
  bus = (target - DS_PANEL_BUS_TARGET_BASE) / DS_PANEL_BUS_FIELDS;
  field = (target - DS_PANEL_BUS_TARGET_BASE) % DS_PANEL_BUS_FIELDS;
  return true;
}

int32_t dsPanelCvDecivolts(int32_t voltage) {
  int64_t magnitude = voltage < 0 ? -(int64_t)voltage : voltage;
  int32_t value = (magnitude * 10 + 32768) / 65536;
  return voltage < 0 ? -value : value;
}

int32_t dsPanelCvFromDecivolts(int32_t value) {
  int64_t magnitude = value < 0 ? -(int64_t)value : value;
  int32_t voltage = (magnitude * 65536 + 5) / 10;
  return value < 0 ? -voltage : voltage;
}

DsPanelResult dsPanelBusDelta(const DsPanelState& panel, DsEngine& engine, uint16_t target, int16_t delta) {
  if (engine.virtualCv && !dsVirtualBankClearAllows(*engine.virtualCv)) return DS_PANEL_BUSY;
  byte bus, field;
  if (!dsPanelBusTarget(target, bus, field) || !engine.virtualCv || engine.virtualCv->owner != &engine)
    return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
  if (!delta) return DS_PANEL_APPLIED;
  int32_t current;
  double value;
  if (!dsPanelBusValue(engine, target, current) ||
      !dsPanelBusPreviewDelta(panel, target, current, delta, value)) return DS_PANEL_ERROR;
  return dsPanelBusApplyValue(engine, target, value);
}

boolean dsPanelBusValue(const DsEngine& engine, uint16_t target, int32_t& output) {
  byte bus, field;
  if (!dsPanelBusTarget(target, bus, field) || !engine.virtualCv || engine.virtualCv->owner != &engine) return false;
  const DsVirtualCvBank& bank = *engine.virtualCv;
  const DsVirtualCvCcRoute& route = bank.ccRoutes[bus];
  const DsVirtualEnvelopeConfig& config = bank.envelopes[bus].config;
  switch (field) {
    case 0: output = route.enabled ? 1 : 0; return true;
    case 1: output = route.channel; return true;
    case 2: output = route.control; return true;
    case 3: output = dsPanelCvDecivolts(route.minimum); return true;
    case 4: output = dsPanelCvDecivolts(route.maximum); return true;
    case 5: output = bank.portamentoMicros[bus] / 1000; return true;
    case 6: output = bank.tuningMilliHz[bus]; return true;
    case 7: output = config.attackMicros / 100; return true;
    case 8: output = config.decayMicros / 100; return true;
    case 9: output = ((uint32_t)config.sustain * 100 + 32767) / 65535; return true;
    case 10: output = config.releaseMicros / 100; return true;
    case 11: output = config.legato ? 1 : 0; return true;
    case 12: output = config.attackShape; return true;
    case 13: output = config.decayShape; return true;
    case 14: output = config.releaseShape; return true;
    default: return false;
  }
}

static const int16_t dsPanelBusMinimum[DS_PANEL_BUS_FIELDS] = {0, 1, 0, -50, -50, 0, 20000, 1, 1, 0, 1};
static const int32_t dsPanelBusMaximum[DS_PANEL_BUS_FIELDS] = {
  1, 16, 127, 100, 100, 1000, 4000000, 30000, 100000, 100, 100000, 1, DS_CV_NOW, DS_CV_NOW, DS_CV_NOW
};

static bool dsPanelBusNumber(byte field, double input, int32_t& value) {
  if (input != input || input < -50 || input > 4000000) return false;
  value = (int32_t)input;
  return input == value && value >= dsPanelBusMinimum[field] && value <= dsPanelBusMaximum[field];
}

boolean dsPanelBusPreviewDelta(const DsPanelState& panel, uint16_t target, double current, int16_t delta, double& output) {
  byte bus, field;
  int32_t value;
  if (!dsPanelBusTarget(target, bus, field) || !dsPanelBusNumber(field, current, value)) return false;
  int32_t step = 1;
  if (field == 6) {
    step = 1000;
    for (byte i = 0; i < panel.decimalPlaces && i < 3; ++i) step /= 10;
  }
  value += (int32_t)delta * step;
  output = constrain(value, (int32_t)dsPanelBusMinimum[field], dsPanelBusMaximum[field]);
  return true;
}

static void dsPanelBusRouteNumber(DsVirtualCvCcRoute& route, byte field, int32_t value) {
  switch (field) {
    case 0: route.enabled = value != 0; break;
    case 1: route.channel = value; break;
    case 2: route.control = value; break;
    case 3: route.minimum = dsPanelCvFromDecivolts(value); break;
    case 4: route.maximum = dsPanelCvFromDecivolts(value); break;
  }
}

static boolean dsPanelBusRouteValue(DsVirtualCvCcRoute& route, byte field, double input) {
  int32_t value;
  if (field > 4 || !dsPanelBusNumber(field, input, value)) return false;
  dsPanelBusRouteNumber(route, field, value);
  return true;
}

DsPanelResult dsPanelBusApplyValue(DsEngine& engine, uint16_t target, double input) {
  if (engine.virtualCv && !dsVirtualBankClearAllows(*engine.virtualCv)) return DS_PANEL_BUSY;
  byte bus, field;
  if (!dsPanelBusTarget(target, bus, field) || !engine.virtualCv || engine.virtualCv->owner != &engine) return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
  int32_t value;
  if (!dsPanelBusNumber(field, input, value)) return DS_PANEL_ERROR;
  DsVirtualCvBank& bank = *engine.virtualCv;
  if (field <= 4) {
    DsVirtualCvCcRoute route = bank.ccRoutes[bus];
    dsPanelBusRouteNumber(route, field, value);
    const DsVirtualCvCcRoute& previous = bank.ccRoutes[bus];
    if (route.enabled == previous.enabled && route.channel == previous.channel && route.control == previous.control &&
        route.minimum == previous.minimum && route.maximum == previous.maximum) return DS_PANEL_APPLIED;
    return dsVirtualCvBankSetCcRoute(bank, bus, route) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
  }
  DsVirtualEnvelopeConfig& config = bank.envelopes[bus].config;
  switch (field) {
    case 5: bank.portamentoMicros[bus] = value * 1000; break;
    case 6: bank.tuningMilliHz[bus] = value; break;
    case 7: config.attackMicros = value * 100; break;
    case 8: config.decayMicros = value * 100; break;
    case 9: config.sustain = ((uint32_t)value * 65535 + 50) / 100; break;
    case 10: config.releaseMicros = value * 100; break;
    case 11: config.legato = value != 0; break;
    case 12: config.attackShape = value; break;
    case 13: config.decayShape = value; break;
    case 14: config.releaseShape = value; break;
  }
  return DS_PANEL_APPLIED;
}

boolean dsPanelCvTarget(uint16_t target, byte& field) {
  if (target < DS_PANEL_CV_TARGET_BASE || target >= DS_PANEL_CV_TARGET_BASE + DS_PANEL_CV_FIELDS) return false;
  field = target - DS_PANEL_CV_TARGET_BASE;
  return true;
}

DsPanelResult dsPanelCvDelta(DsEngine& engine, uint16_t target, int16_t delta) {
  byte field;
  if (!dsPanelCvTarget(target, field)) return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing || engine.cvPending.active) return DS_PANEL_BUSY;
  if (!delta) return DS_PANEL_APPLIED;
  int32_t current;
  double value;
  if (!dsPanelCvValue(engine, target, current) ||
      !dsPanelCvPreviewDelta(target, current, delta, value)) return DS_PANEL_ERROR;
  return dsPanelCvApplyValue(engine, target, value);
}

boolean dsPanelCvValue(const DsEngine& engine, uint16_t target, int32_t& output) {
  byte field;
  if (!dsPanelCvTarget(target, field)) return false;
  switch (field) {
    case 0: output = engine.cvSource; return true;
    case 1: output = engine.cvHarmonizer.config.enabled ? 1 : 0; return true;
    case 2: output = engine.cvCenter / 1000000; return true;
    case 3: output = engine.cvAmplitude / 1000000; return true;
    default: return false;
  }
}

boolean dsPanelCvPreviewDelta(uint16_t target, double current, int16_t delta, double& output) {
  byte field;
  if (!dsPanelCvTarget(target, field) || current != current || current < -2148 || current > 2147 ||
      current != (int32_t)current) return false;
  int32_t value = (int32_t)current + delta;
  int32_t minimum = field == 2 ? -60 : 0;
  int32_t maximum = field == 0 ? 4 : field == 1 ? 1 : 120;
  output = value < minimum ? minimum : value > maximum ? maximum : value;
  return true;
}

DsPanelResult dsPanelCvApplyValue(DsEngine& engine, uint16_t target, double input) {
  byte field;
  if (!dsPanelCvTarget(target, field)) return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing || engine.cvPending.active) return DS_PANEL_BUSY;
  if (input != input || input < -60 || input > 120 || input != (int32_t)input) return DS_PANEL_ERROR;
  int32_t value = (int32_t)input;
  switch (field) {
    case 0:
      if (value < 0 || value > 4) return DS_PANEL_ERROR;
      return dsEngineSetCvSource(engine, value, engine.cvCenter, engine.cvAmplitude) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    case 1:
      if (value < 0 || value > 1) return DS_PANEL_ERROR;
      engine.cvHarmonizer.config.enabled = value != 0;
      return DS_PANEL_APPLIED;
    case 2:
      return dsEngineSetCvSource(engine, engine.cvSource, value * 1000000, engine.cvAmplitude) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    case 3:
      if (value < 0) return DS_PANEL_ERROR;
      return dsEngineSetCvSource(engine, engine.cvSource, engine.cvCenter, value * 1000000) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
  }
  return DS_PANEL_INVALID;
}

boolean dsPanelCurrentTarget(const DsPanelState& panel, uint16_t& target) {
  return panel.page < DS_PAGE_COUNT && dsPanelTargetAt(panel.page, panel.selection[panel.page], target);
}

boolean dsPanelLfoTarget(uint16_t target, byte& index, byte& field) {
  if (target < DS_PANEL_LFO_TARGET_BASE || target >= DS_PANEL_LFO_TARGET_BASE + 4 * DS_PANEL_LFO_FIELDS)
    return false;
  index = (target - DS_PANEL_LFO_TARGET_BASE) / DS_PANEL_LFO_FIELDS;
  field = (target - DS_PANEL_LFO_TARGET_BASE) % DS_PANEL_LFO_FIELDS;
  return true;
}

boolean dsPanelLfoSetRoutes(DsEngine& engine, byte index, const DsModRoute& route, const DsCcRoute& cc) {
  DsModRoute previous = engine.routes[index];
  DsCcRoute previousCc = engine.ccRoutes[index];
  DsCcOutputState previousState[4];
  memcpy(previousState, engine.ccState, sizeof(previousState));
  engine.routes[index].enabled = false;
  engine.ccRoutes[index].enabled = false;
  if (!dsEngineSetRoute(engine, index, route) || !dsEngineSetCcRoute(engine, index, cc)) {
    engine.routes[index] = previous;
    engine.ccRoutes[index] = previousCc;
    memcpy(engine.ccState, previousState, sizeof(previousState));
    return false;
  }
  if (memcmp(&previousCc, &cc, sizeof(cc)) == 0)
    memcpy(engine.ccState, previousState, sizeof(previousState));
  return true;
}

DsPanelResult dsPanelLfoDelta(DsEngine& engine, uint16_t target, int16_t delta, uint32_t now) {
  byte index, field;
  if (!dsPanelLfoTarget(target, index, field)) return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
  if (!delta) return DS_PANEL_APPLIED;
  int32_t current;
  double value;
  if (!dsPanelLfoValue(engine, target, current) ||
      !dsPanelLfoPreviewDelta(target, current, delta, value)) return DS_PANEL_ERROR;
  return dsPanelLfoApplyValue(engine, target, value, now);
}

// Values are exact native units: millihertz, sync pulses, degrees, or the
// corresponding route field. This lets a pending edit survive clock movement.
boolean dsPanelLfoValue(const DsEngine& engine, uint16_t target, int32_t& output) {
  byte index, field;
  if (!dsPanelLfoTarget(target, index, field)) return false;
  const DsLfo& lfo = engine.lfos[index];
  const DsModRoute& route = engine.routes[index];
  const DsCcRoute& cc = engine.ccRoutes[index];
  switch (field) {
    case 0: output = lfo.wave; break;
    case 1: output = lfo.rateMilliHz; break;
    case 2: output = lfo.syncDivision; break;
    case 3: {
      uint32_t degrees = ((uint64_t)lfo.phaseOffset * 360u + 0x80000000ull) >> 32;
      output = degrees > 359 ? 359 : degrees;
      break;
    }
    case 4: output = lfo.resetPolicy; break;
    case 5: output = route.enabled ? route.target : cc.enabled ? 5 : 0; break;
    case 6: output = route.depth; break;
    case 7: output = route.amount; break;
    case 8: output = route.offset; break;
    case 9: output = cc.channel; break;
    case 10: output = cc.control; break;
    case 11: output = cc.base; break;
    default: return false;
  }
  return true;
}

static const int16_t dsPanelLfoMinimum[DS_PANEL_LFO_FIELDS] = {0, 10, 0, 0, 0, 0, 0, -100, -32767, 1, 0, 0};
static const int16_t dsPanelLfoMaximum[DS_PANEL_LFO_FIELDS] = {
  DS_LFO_RANDOM_GLIDE, 20000, 1536, 359, DS_LFO_RESET_MEASURE, DS_MOD_CV_HARM_DYNAMICS, 100, 100, 32767, 16, 127, 127
};

static bool dsPanelLfoNumber(byte field, double input, int32_t& value) {
  if (input != input || input < -32767 || input > 32767) return false;
  value = (int32_t)input;
  return input == value && value >= dsPanelLfoMinimum[field] && value <= dsPanelLfoMaximum[field];
}

boolean dsPanelLfoPreviewDelta(uint16_t target, double current, int16_t delta, double& output) {
  byte index, field;
  int32_t value;
  if (!dsPanelLfoTarget(target, index, field) || !dsPanelLfoNumber(field, current, value)) return false;
  if (field == 2) {
    byte division = dsDivisionIndex(value);
    int32_t selected = division;
    if (value && !division) {
      for (byte i = 1; i <= 57; ++i) {
        uint16_t ticks;
        if (!dsDivisionLookup(i, ticks)) return false;
        if (ticks > value) { selected = delta < 0 ? i : i - 1; break; }
        selected = i;
      }
    }
    selected += delta;
    selected = selected < 0 ? 0 : selected > 57 ? 57 : selected;
    uint16_t ticks = 0;
    if (selected && !dsDivisionLookup(selected, ticks)) return false;
    output = ticks;
    return true;
  }
  int32_t step = field == 1 ? 10 : field == 8 ? 256 : 1;
  value += (int32_t)delta * step;
  output = constrain(value, (int32_t)dsPanelLfoMinimum[field], (int32_t)dsPanelLfoMaximum[field]);
  return true;
}

static void dsPanelLfoRouteNumber(DsModRoute& route, DsCcRoute& cc, byte field, int32_t value) {
  switch (field) {
    case 5:
      route.enabled = value >= 1 && value != DS_MOD_MIDI_CC;
      if (route.enabled) route.target = value;
      cc.enabled = value == 5;
      break;
    case 6: route.depth = cc.depth = value; break;
    case 7: route.amount = cc.amount = value; break;
    case 8: route.offset = cc.offset = value; break;
    case 9: cc.channel = value; break;
    case 10: cc.control = value; break;
    case 11: cc.base = value; break;
  }
}

static bool dsPanelLfoRouteValue(DsModRoute& route, DsCcRoute& cc, byte field, double input) {
  int32_t value;
  if (field < 5 || field >= DS_PANEL_LFO_FIELDS || !dsPanelLfoNumber(field, input, value)) return false;
  dsPanelLfoRouteNumber(route, cc, field, value);
  return true;
}

DsPanelResult dsPanelLfoApplyValue(DsEngine& engine, uint16_t target, double input, uint32_t now) {
  byte index, field;
  if (!dsPanelLfoTarget(target, index, field)) return DS_PANEL_UNSUPPORTED;
  if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
  int32_t value;
  if (!dsPanelLfoNumber(field, input, value)) return DS_PANEL_ERROR;
  DsLfo& lfo = engine.lfos[index];
  switch (field) {
    case 0:
      lfo.wave = value; return DS_PANEL_APPLIED;
    case 1:
      if (lfo.syncDivision) { lfo.rateMilliHz = value; return DS_PANEL_APPLIED; }
      return dsLfoSetRate(lfo, now, value) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    case 2:
      return (value ? dsLfoSetSync(lfo, now, value) : dsLfoSetFree(lfo, now)) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    case 3:
      return dsLfoSetOffset(lfo, value) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    case 4:
      lfo.resetPolicy = value; return DS_PANEL_APPLIED;
    default: {
      DsModRoute route = engine.routes[index];
      DsCcRoute cc = engine.ccRoutes[index];
      dsPanelLfoRouteNumber(route, cc, field, value);
      return dsPanelLfoSetRoutes(engine, index, route, cc) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
    }
  }
}

DsPanelResult dsPanelSyncGrid(const DsPanelState& panel, DsGridState& grid) {
  if (!panel.syncViews) return DS_PANEL_APPLIED;
  if (panel.page == DS_PAGE_SONG) {
    if (grid.view != DS_GRID_ARRANGER && !dsGridSetView(grid, DS_GRID_ARRANGER, grid.track, 0)) return DS_PANEL_ERROR;
  }
  if (panel.page == DS_PAGE_CHORD) {
    if (grid.view != DS_GRID_CHORD && !dsGridSetView(grid, DS_GRID_CHORD, grid.track, 0)) return DS_PANEL_ERROR;
  }
  else if (panel.page >= DS_PAGE_SEQ1 && panel.page <= DS_PAGE_SEQ3) {
    byte track = panel.page - DS_PAGE_SEQ1;
    if ((grid.view != DS_GRID_SEQUENCE || grid.track != track) &&
        !dsGridSetView(grid, DS_GRID_SEQUENCE, track, 0)) return DS_PANEL_ERROR;
  }
  return DS_PANEL_APPLIED;
}

DsPanelResult dsPanelSelectPageAt(DsPanelState& panel, DsGridState& grid, byte page, uint32_t nowMillis) {
  if (page >= DS_PAGE_COUNT || grid.view > DS_GRID_ARRANGER || grid.track > 2 || grid.offset > 8 || grid.arrangerOffset > 48)
    return DS_PANEL_INVALID;
  panel.page = page;
  panel.repeatKey = DS_PANEL_NONE;
  panel.fileChoice = 0;
  panel.fileConfirm = false;
  panel.fileResult = DS_PANEL_IGNORED;
  if (panel.infoHeld) panel.infoStartMillis = nowMillis;
  if (page >= DS_PAGE_SEQ1 && page <= DS_PAGE_SEQ3) panel.selectedTrack = page - DS_PAGE_SEQ1;
  return dsPanelSyncGrid(panel, grid);
}

DsPanelResult dsPanelSelectPage(DsPanelState& panel, DsGridState& grid, byte page) {
  return dsPanelSelectPageAt(panel, grid, page, millis());
}

// Begin again on each selection change, as the source clones the live value
// even if the previous pending value for that route remains in the store.
DsPanelResult dsPanelCorePreviewBegin(DsPanelCorePreview& preview, const DsPanelState& panel, DsEngine& engine) {
  preview.valid = false;
  if (panel.page >= DS_PAGE_COUNT) return DS_PANEL_INVALID;
  if (engine.randomOwner) return DS_PANEL_BUSY;
  uint16_t target = 0;
  if (!dsPanelCurrentTarget(panel, target)) return DS_PANEL_UNSUPPORTED;
  byte index, field;
  double value;
  if (dsPanelLfoTarget(target, index, field)) {
    if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
    int32_t observed;
    if (!dsPanelLfoValue(engine, target, observed)) return DS_PANEL_ERROR;
    value = observed;
  }
  else if (dsPanelCvTarget(target, field)) {
    if (engine.runtime.lattice.pulsing || engine.cvPending.active) return DS_PANEL_BUSY;
    int32_t observed;
    if (!dsPanelCvValue(engine, target, observed)) return DS_PANEL_ERROR;
    value = observed;
  }
  else if (dsPanelBusTarget(target, index, field)) {
    if (!engine.virtualCv || engine.virtualCv->owner != &engine) return DS_PANEL_UNSUPPORTED;
    if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
    int32_t observed;
    if (!dsPanelBusValue(engine, target, observed)) return DS_PANEL_ERROR;
    value = observed;
  }
  else {
    byte maximum = 0;
    byte* number = NULL;
    bool* muted = NULL;
    DsEngineNumberRef numeric;
    boolean isNumber = dsEngineNumberTarget(engine, target, numeric);
    if (!isNumber && !dsEngineOptionTarget(engine, target, maximum, number, muted)) return DS_PANEL_UNSUPPORTED;
    if (dsEngineParamGet(&engine, target, false, value) != DS_PARAM_READY) return DS_PANEL_ERROR;
  }
  preview.value = value;
  preview.page = panel.page;
  preview.selection = panel.selection[panel.page];
  preview.valid = true;
  return DS_PANEL_APPLIED;
}

// The caller owns the pending store and decides when to apply its contents.
DsPanelResult dsPanelDeferredStageCore(DsPanelDeferred& pending, DsPanelCorePreview& preview,
                                      const DsPanelState& panel, DsEngine& engine, int16_t delta) {
  if (panel.page >= DS_PAGE_COUNT || !preview.valid || preview.page != panel.page ||
      preview.selection != panel.selection[panel.page]) return DS_PANEL_INVALID;
  if (pending.owner || engine.randomOwner) return DS_PANEL_BUSY;
  uint16_t target = 0;
  if (!dsPanelCurrentTarget(panel, target)) return DS_PANEL_UNSUPPORTED;
  if (!delta) return DS_PANEL_IGNORED;
  byte selection = panel.selection[panel.page];
  double result;
  byte index, field;
  if (dsPanelLfoTarget(target, index, field)) {
    if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
    if (!dsPanelLfoPreviewDelta(target, preview.value, delta, result)) return DS_PANEL_ERROR;
  }
  else if (dsPanelCvTarget(target, field)) {
    if (engine.runtime.lattice.pulsing || engine.cvPending.active) return DS_PANEL_BUSY;
    if (!dsPanelCvPreviewDelta(target, preview.value, delta, result)) return DS_PANEL_ERROR;
  }
  else if (dsPanelBusTarget(target, index, field)) {
    if (!engine.virtualCv || engine.virtualCv->owner != &engine) return DS_PANEL_UNSUPPORTED;
    if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
    if (!dsPanelBusPreviewDelta(panel, target, preview.value, delta, result)) return DS_PANEL_ERROR;
  }
  else {
    DsEngineNumberRef numeric;
    boolean isNumber = dsEngineNumberTarget(engine, target, numeric);
    double amount = isNumber && numeric.floatingValue ? delta * dsPanelDecimalStep(panel.decimalPlaces) : delta;
    if (dsEnginePreviewDelta(engine, target, preview.value, amount, result) != DS_PARAM_READY) return DS_PANEL_ERROR;
  }
  if (!dsPanelDeferredPut(pending, panel.page, selection, result)) return DS_PANEL_ERROR;
  preview.value = result;
  return DS_PANEL_APPLIED;
}

void dsPanelDeferredCommitInit(DsPanelDeferredCommit& task) { memset(&task, 0, sizeof(task)); }

// Pending values and engine are exclusively owned until completion or cancel.
// Reinitializing either object during a commit invalidates that contract.
boolean dsPanelDeferredCommitBegin(DsPanelDeferredCommit& task, DsPanelDeferred& pending, DsEngine& engine) {
  if (task.status == DS_DEFER_COMMIT_RUNNING || task.status == DS_DEFER_COMMIT_WAIT ||
      task.status == DS_DEFER_COMMIT_ERROR || task.status == DS_DEFER_COMMIT_UNSUPPORTED ||
      pending.owner || pending.count > DS_PANEL_DEFERRED_SLOTS ||
      (pending.values && dsStoreOverlaps(pending.values, sizeof(double) * DS_PANEL_DEFERRED_SLOTS, &engine, sizeof(engine))) ||
      (pending.scratch && dsStoreOverlaps(pending.scratch, sizeof(*pending.scratch), &engine, sizeof(engine))) ||
      dsStoreOverlaps(&task, sizeof(task), &pending, sizeof(pending)) ||
      dsStoreOverlaps(&task, sizeof(task), &engine, sizeof(engine)) ||
      dsStoreOverlaps(&pending, sizeof(pending), &engine, sizeof(engine))) return false;
  task.pending = &pending;
  task.engine = &engine;
  task.cursor = task.applied = 0;
  task.servicing = false;
  task.routeActive = false;
  task.routeCursor = 0;
  task.routeBank = NULL;
  task.status = pending.count ? DS_DEFER_COMMIT_RUNNING : DS_DEFER_COMMIT_DONE;
  if (pending.count) pending.owner = &task;
  return true;
}

// Recheck only configuration. CC sent-state is updated by playback and must not
// cause a restart or be overwritten by a prepared route graph.
static boolean dsPanelDeferredRoutesUnchanged(const DsPanelDeferredCommit& task, const DsVirtualCvBank* bank) {
  for (byte i = 0; i < 4; ++i) {
    const DsModRoute& a = task.originalRoutes[i];
    const DsModRoute& b = task.engine->routes[i];
    const DsCcRoute& c = task.originalCc[i];
    const DsCcRoute& d = task.engine->ccRoutes[i];
    if (a.offset != b.offset || a.amount != b.amount || a.depth != b.depth ||
        a.target != b.target || a.enabled != b.enabled || c.offset != d.offset ||
        c.amount != d.amount || c.depth != d.depth || c.channel != d.channel ||
        c.control != d.control || c.base != d.base || c.enabled != d.enabled) return false;
    if (bank) {
      const DsVirtualCvCcRoute& x = task.originalBusRoutes[i];
      const DsVirtualCvCcRoute& y = bank->ccRoutes[i];
      if (x.minimum != y.minimum || x.maximum != y.maximum || x.channel != y.channel ||
          x.control != y.control || x.enabled != y.enabled) return false;
    }
  }
  return true;
}

// Each step reads at most one route value. If another action changes the route
// configuration while preparing the graph, restart from that newer state.
static DsPanelResult dsPanelDeferredRouteStep(DsPanelDeferredCommit& task, boolean& didRead) {
  DsEngine& engine = *task.engine;
  DsPanelDeferred& pending = *task.pending;
  didRead = false;
  if (engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
  DsVirtualCvBank* bank = engine.virtualCv;
  if (bank && bank->owner != &engine) return DS_PANEL_ERROR;
  if (!task.routeActive) {
    memcpy(task.routes, engine.routes, sizeof(task.routes));
    memcpy(task.originalRoutes, engine.routes, sizeof(task.originalRoutes));
    memcpy(task.cc, engine.ccRoutes, sizeof(task.cc));
    memcpy(task.originalCc, engine.ccRoutes, sizeof(task.originalCc));
    if (bank) {
      memcpy(task.busRoutes, bank->ccRoutes, sizeof(task.busRoutes));
      memcpy(task.originalBusRoutes, bank->ccRoutes, sizeof(task.originalBusRoutes));
    }
    task.routeBank = bank;
    task.routeCursor = 0;
    task.routeActive = true;
  }
  if (task.routeBank != bank) return DS_PANEL_ERROR;
  DsModRoute* routes = task.routes;
  DsCcRoute* cc = task.cc;
  DsVirtualCvCcRoute* busRoutes = task.busRoutes;
  if (task.routeCursor < 48) {
    byte i = task.routeCursor / 12;
    byte offset = task.routeCursor % 12;
    byte field = offset < 7 ? offset + 5 : offset - 7;
    byte selection = offset < 7 ? sizeof(dsPanelModTargets) + i * DS_PANEL_LFO_FIELDS + field :
      sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + i * DS_PANEL_BUS_FIELDS + field;
    uint16_t slot;
    if (!dsPanelDeferredSlot(DS_PAGE_MOD, selection, slot)) return DS_PANEL_ERROR;
    if (pending.present[slot / 8] & (1u << (slot % 8))) {
      if (offset >= 7 && !bank) return DS_PANEL_UNSUPPORTED;
      double value;
      didRead = pending.scratch != NULL;
      if (!dsPanelDeferredGet(pending, DS_PAGE_MOD, selection, value)) return DS_PANEL_ERROR;
      if (offset < 7 ? !dsPanelLfoRouteValue(routes[i], cc[i], field, value) :
                       !dsPanelBusRouteValue(busRoutes[i], field, value)) return DS_PANEL_ERROR;
    }
    ++task.routeCursor;
    if (task.routeCursor < 48) return DS_PANEL_PARTIAL;
  }
  if (!dsPanelDeferredRoutesUnchanged(task, bank)) {
    task.routeActive = false;
    return DS_PANEL_BUSY;
  }
#if defined(LINN_DESKTOP) || defined(DS_ORDERED_CAPTURE_ENABLED)
  // LFO-only edits may proceed, but changing an owned output route must wait
  // until ordered cleanup releases the bank.
  if (bank && !dsVirtualPulseAllowsBankTrigger(*bank)) for (byte i = 0; i < 4; ++i) {
    const DsVirtualCvCcRoute& before = bank->ccRoutes[i];
    const DsVirtualCvCcRoute& after = busRoutes[i];
    if (before.minimum != after.minimum || before.maximum != after.maximum ||
        before.channel != after.channel || before.control != after.control || before.enabled != after.enabled)
      return DS_PANEL_BUSY;
  }
#endif
  for (byte i = 0; i < 4; ++i) {
    if ((cc[i].enabled && dsEngineClockCcReserved(engine, cc[i].channel, cc[i].control)) ||
        (bank && busRoutes[i].enabled && dsEngineClockCcReserved(engine, busRoutes[i].channel, busRoutes[i].control)))
      return DS_PANEL_ERROR;
    if (!dsModTargetValid(routes[i].target) || routes[i].depth > 100 || routes[i].amount < -100 ||
        routes[i].amount > 100 || routes[i].offset < -32767 ||
        (routes[i].enabled && (routes[i].target == DS_MOD_OFF || cc[i].enabled)) ||
        cc[i].channel < 1 || cc[i].channel > 16 || cc[i].control > 127 || cc[i].base > 127 ||
        cc[i].depth > 100 || cc[i].amount < -127 || cc[i].offset < -32767) return DS_PANEL_ERROR;
    if (bank && (busRoutes[i].channel < 1 || busRoutes[i].channel > 16 || busRoutes[i].control > 127 ||
        busRoutes[i].minimum < -327680 || busRoutes[i].maximum > 655360 ||
        busRoutes[i].minimum >= busRoutes[i].maximum)) return DS_PANEL_ERROR;
    for (byte j = 0; j < 4; ++j) {
      if (i != j && cc[i].enabled && cc[j].enabled && cc[i].channel == cc[j].channel &&
          cc[i].control == cc[j].control && cc[i].base != cc[j].base) return DS_PANEL_ERROR;
      if (bank && cc[i].enabled && busRoutes[j].enabled && cc[i].channel == busRoutes[j].channel &&
          cc[i].control == busRoutes[j].control) return DS_PANEL_ERROR;
      if (bank && i != j && busRoutes[i].enabled && busRoutes[j].enabled &&
          busRoutes[i].channel == busRoutes[j].channel && busRoutes[i].control == busRoutes[j].control)
        return DS_PANEL_ERROR;
    }
  }
  if (bank && !dsVirtualCvCommitCcRoute(*bank, 3, busRoutes[3])) return DS_PANEL_BUSY;
  DsCcRoute previousCc[4];
  DsCcOutputState previousState[4];
  memcpy(previousCc, engine.ccRoutes, sizeof(previousCc));
  memcpy(previousState, engine.ccState, sizeof(previousState));
  boolean ccChanged = memcmp(previousCc, cc, sizeof(task.cc)) != 0;
  memcpy(engine.routes, routes, sizeof(task.routes));
  memcpy(engine.ccRoutes, cc, sizeof(task.cc));
  if (ccChanged) {
    memset(engine.ccState, 0, sizeof(engine.ccState));
    for (byte i = 0; i < 4; ++i) {
      boolean found = false;
      for (byte pass = 0; pass < 2 && !found; ++pass) for (byte j = 0; j < 4; ++j) {
        if ((previousCc[j].enabled ? 0 : 1) == pass && previousState[j].sent &&
            previousCc[j].channel == cc[i].channel && previousCc[j].control == cc[i].control) {
          engine.ccState[i] = previousState[j];
          found = true;
          break;
        }
      }
    }
  }
  if (bank) for (byte i = 0; i < 3; ++i) dsVirtualCvCommitCcRoute(*bank, i, busRoutes[i]);
  for (byte i = 0; i < 4; ++i) {
    for (byte field = 5; field < DS_PANEL_LFO_FIELDS; ++field) {
      uint16_t slot;
      byte selection = sizeof(dsPanelModTargets) + i * DS_PANEL_LFO_FIELDS + field;
      dsPanelDeferredSlot(DS_PAGE_MOD, selection, slot);
      byte bit = 1u << (slot % 8);
      if (pending.present[slot / 8] & bit) { dsPanelDeferredConsume(pending, slot); ++task.applied; }
    }
    for (byte field = 0; field <= 4; ++field) {
      uint16_t slot;
      byte selection = sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS +
        i * DS_PANEL_BUS_FIELDS + field;
      dsPanelDeferredSlot(DS_PAGE_MOD, selection, slot);
      byte bit = 1u << (slot % 8);
      if (pending.present[slot / 8] & bit) { dsPanelDeferredConsume(pending, slot); ++task.applied; }
    }
  }
  task.routeActive = false;
  return DS_PANEL_APPLIED;
}

// Each budget unit visits one route. Scratch-backed service performs at most
// one storage read per call, irrespective of the caller's budget.
DsPanelDeferredCommitStatus dsPanelDeferredCommitService(DsPanelDeferredCommit& task, uint32_t now, byte budget) {
  if ((task.status != DS_DEFER_COMMIT_RUNNING && task.status != DS_DEFER_COMMIT_WAIT) ||
      !task.pending || !task.engine || task.pending->owner != &task || task.servicing || !budget || budget > 32)
    return task.status;
  if (task.engine->randomOwner) { task.status = DS_DEFER_COMMIT_WAIT; return task.status; }
  task.status = DS_DEFER_COMMIT_RUNNING;
  task.servicing = true;
  boolean scratchRead = false;
  while (budget-- && task.cursor < DS_PANEL_DEFERRED_SLOTS) {
    uint16_t slot = task.cursor;
    byte mask = 1u << (slot % 8);
    if (!(task.pending->present[slot / 8] & mask)) { ++task.cursor; continue; }
    uint16_t remaining = slot;
    byte page = 0;
    while (page < DS_PAGE_COUNT && remaining >= dsPanelTargetCount(page)) remaining -= dsPanelTargetCount(page++);
    uint16_t target;
    byte index, field;
    if (page >= DS_PAGE_COUNT || !dsPanelTargetAt(page, remaining, target)) { task.status = DS_DEFER_COMMIT_ERROR; break; }
    boolean lfo = dsPanelLfoTarget(target, index, field);
    boolean cv = !lfo && dsPanelCvTarget(target, field);
    boolean bus = !lfo && !cv && dsPanelBusTarget(target, index, field);
    if (bus && (!task.engine->virtualCv || task.engine->virtualCv->owner != task.engine)) {
      task.status = DS_DEFER_COMMIT_UNSUPPORTED;
      break;
    }
    if ((lfo && field >= 5) || (bus && field <= 4)) {
      if (task.pending->scratch && scratchRead) break;
      boolean didRead;
      DsPanelResult result = dsPanelDeferredRouteStep(task, didRead);
      scratchRead |= didRead;
      if (result == DS_PANEL_BUSY) { task.status = DS_DEFER_COMMIT_WAIT; break; }
      if (result == DS_PANEL_UNSUPPORTED) { task.status = DS_DEFER_COMMIT_UNSUPPORTED; break; }
      if (result == DS_PANEL_PARTIAL) {
        if (scratchRead) break;
        continue;
      }
      if (result != DS_PANEL_APPLIED) { task.status = DS_DEFER_COMMIT_ERROR; break; }
      ++task.cursor;
      if (!task.pending->count) { task.pending->owner = NULL; task.status = DS_DEFER_COMMIT_DONE; break; }
      if (scratchRead) break;
      continue;
    }
    if (task.pending->scratch && scratchRead) break;
    double value;
    if (!dsPanelDeferredGet(*task.pending, page, remaining, value)) { task.status = DS_DEFER_COMMIT_ERROR; break; }
    if (task.pending->scratch) scratchRead = true;
    if (target == DS_TARGET_TEMPO) task.engine->serviceMicros = now;
    DsPanelResult panelResult = lfo ? dsPanelLfoApplyValue(*task.engine, target, value, now) :
      cv ? dsPanelCvApplyValue(*task.engine, target, value) :
      bus ? dsPanelBusApplyValue(*task.engine, target, value) : DS_PANEL_APPLIED;
    DsParamCall result = (lfo || cv || bus) ? (panelResult == DS_PANEL_APPLIED ? DS_PARAM_READY :
      panelResult == DS_PANEL_BUSY ? DS_PARAM_BUSY : DS_PARAM_ERROR) :
      dsEngineParamSet(task.engine, target, false, value);
    if (result == DS_PARAM_BUSY) { task.status = DS_DEFER_COMMIT_WAIT; break; }
    if (result != DS_PARAM_READY) { task.status = DS_DEFER_COMMIT_ERROR; break; }
    dsPanelDeferredConsume(*task.pending, slot);
    ++task.applied;
    ++task.cursor;
    if (!task.pending->count) {
      task.pending->owner = NULL;
      task.status = DS_DEFER_COMMIT_DONE;
      break;
    }
    if (scratchRead) break;
  }
  if (task.cursor == DS_PANEL_DEFERRED_SLOTS && task.pending->count) task.status = DS_DEFER_COMMIT_ERROR;
  task.servicing = false;
  return task.status;
}

boolean dsPanelDeferredCommitRetry(DsPanelDeferredCommit& task) {
  if ((task.status != DS_DEFER_COMMIT_ERROR && task.status != DS_DEFER_COMMIT_UNSUPPORTED) || task.servicing ||
      !task.pending || task.pending->owner != &task) return false;
  task.status = DS_DEFER_COMMIT_RUNNING;
  return true;
}

// Cancel discards only unapplied values; task.applied reports prior actions.
boolean dsPanelDeferredCommitCancel(DsPanelDeferredCommit& task) {
  if ((task.status != DS_DEFER_COMMIT_RUNNING && task.status != DS_DEFER_COMMIT_WAIT &&
       task.status != DS_DEFER_COMMIT_ERROR && task.status != DS_DEFER_COMMIT_UNSUPPORTED) ||
      task.servicing || !task.pending || task.pending->owner != &task) return false;
  if (!dsPanelDeferredClearOwned(*task.pending, &task)) return false;
  task.status = DS_DEFER_COMMIT_CANCELLED;
  return true;
}

// Detached gesture lifecycle. Its owner must keep the engine and session
// alive and must fence competing engine edits throughout a commit.
boolean dsPanelDeferredSessionInit(DsPanelDeferredSession& session, double* values) {
  if (dsStoreOverlaps(&session, sizeof(session), values, sizeof(double) * DS_PANEL_DEFERRED_SLOTS) ||
      !dsPanelDeferredInit(session.pending, values)) return false;
  dsPanelDeferredCommitInit(session.commit);
  session.preview.valid = false;
  session.engine = NULL;
  session.boundEngine = NULL;
  session.state = DS_DEFER_SESSION_IDLE;
  return true;
}

boolean dsPanelDeferredSessionInitScratch(DsPanelDeferredSession& session, DsPanelScratch& scratch) {
  if (dsStoreOverlaps(&session, sizeof(session), &scratch, sizeof(scratch)) ||
      !dsPanelDeferredInitScratch(session.pending, scratch)) return false;
  dsPanelDeferredCommitInit(session.commit);
  session.preview.valid = false;
  session.engine = NULL;
  session.boundEngine = NULL;
  session.state = DS_DEFER_SESSION_IDLE;
  return true;
}

DsPanelResult dsPanelDeferredSessionBegin(DsPanelDeferredSession& session, const DsPanelState& panel, DsEngine& engine) {
  if ((session.boundEngine && session.boundEngine != &engine) ||
      (!!session.pending.values == !!session.pending.scratch) ||
      session.state == DS_DEFER_SESSION_EDITING || session.state == DS_DEFER_SESSION_COMMITTING ||
      dsStoreOverlaps(&session, sizeof(session), &engine, sizeof(engine)) ||
      (session.pending.values && dsStoreOverlaps(session.pending.values, sizeof(double) * DS_PANEL_DEFERRED_SLOTS, &engine, sizeof(engine))) ||
      (session.pending.scratch && dsStoreOverlaps(session.pending.scratch, sizeof(*session.pending.scratch), &engine, sizeof(engine)))) return DS_PANEL_INVALID;
  DsPanelCorePreview preview = {};
  DsPanelResult result = dsPanelCorePreviewBegin(preview, panel, engine);
  if (result != DS_PANEL_APPLIED) return result;
  if (!dsPanelDeferredClear(session.pending)) return DS_PANEL_BUSY;
  dsPanelDeferredCommitInit(session.commit);
  session.preview = preview;
  session.engine = &engine;
  session.state = DS_DEFER_SESSION_EDITING;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsPanelDeferredSessionSelect(DsPanelDeferredSession& session, const DsPanelState& panel) {
  if (session.state != DS_DEFER_SESSION_EDITING || !session.engine) return DS_PANEL_INVALID;
  DsPanelResult result = dsPanelCorePreviewBegin(session.preview, panel, *session.engine);
  if (result == DS_PANEL_APPLIED) {
    double staged;
    if (dsPanelDeferredHas(session.pending, panel.page, panel.selection[panel.page])) {
      if (!dsPanelDeferredGet(session.pending, panel.page, panel.selection[panel.page], staged)) {
        session.preview.valid = false;
        return DS_PANEL_ERROR;
      }
      session.preview.value = staged;
    }
  }
  return result;
}

DsPanelResult dsPanelDeferredSessionStage(DsPanelDeferredSession& session, const DsPanelState& panel, int16_t delta) {
  if (session.state != DS_DEFER_SESSION_EDITING || !session.engine) return DS_PANEL_INVALID;
  return dsPanelDeferredStageCore(session.pending, session.preview, panel, *session.engine, delta);
}

boolean dsPanelDeferredSessionRelease(DsPanelDeferredSession& session) {
  if (session.state != DS_DEFER_SESSION_EDITING || !session.engine ||
      !dsPanelDeferredCommitBegin(session.commit, session.pending, *session.engine)) return false;
  session.preview.valid = false;
  session.state = session.commit.status == DS_DEFER_COMMIT_DONE ? DS_DEFER_SESSION_FINISHED : DS_DEFER_SESSION_COMMITTING;
  return true;
}

DsPanelDeferredCommitStatus dsPanelDeferredSessionService(DsPanelDeferredSession& session, uint32_t now, byte budget) {
  if (session.state != DS_DEFER_SESSION_COMMITTING) return session.commit.status;
  DsPanelDeferredCommitStatus status = dsPanelDeferredCommitService(session.commit, now, budget);
  if (status == DS_DEFER_COMMIT_DONE) session.state = DS_DEFER_SESSION_FINISHED;
  return status;
}

// Retry resumes from the first unapplied staged value. Applied actions are not
// replayed after a transient storage or validation failure.
boolean dsPanelDeferredSessionRetry(DsPanelDeferredSession& session) {
  return session.state == DS_DEFER_SESSION_COMMITTING && dsPanelDeferredCommitRetry(session.commit);
}

boolean dsPanelDeferredSessionCancel(DsPanelDeferredSession& session) {
  if (session.state == DS_DEFER_SESSION_EDITING) {
    if (!dsPanelDeferredClear(session.pending)) return false;
  }
  else if (session.state == DS_DEFER_SESSION_COMMITTING) {
    if (!dsPanelDeferredCommitCancel(session.commit)) return false;
  }
  else return false;
  session.preview.valid = false;
  session.state = DS_DEFER_SESSION_CANCELLED;
  return true;
}

static void dsPanelUseAlt(DsPanelState& panel) {
  if (panel.alt == DS_ALT_UNUSED) panel.alt = DS_ALT_USED;
}

DsPanelResult dsPanelEditDeltaAt(DsPanelState& panel, DsEngine& engine, int16_t delta, uint32_t nowMicros) {
  if (panel.page >= DS_PAGE_COUNT) return DS_PANEL_INVALID;
  if (panel.held[0] & 7u) { dsPanelUseAlt(panel); return DS_PANEL_UNSUPPORTED; }
  if (engine.randomOwner) return DS_PANEL_BUSY;
  uint16_t target = 0;
  if (!dsPanelCurrentTarget(panel, target)) return DS_PANEL_UNSUPPORTED;
  byte lfoIndex, lfoField;
  if (dsPanelLfoTarget(target, lfoIndex, lfoField)) return dsPanelLfoDelta(engine, target, delta, nowMicros);
  if (dsPanelCvTarget(target, lfoField)) return dsPanelCvDelta(engine, target, delta);
  if (dsPanelBusTarget(target, lfoIndex, lfoField)) return dsPanelBusDelta(panel, engine, target, delta);
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  DsEngineNumberRef numeric;
  boolean isNumber = dsEngineNumberTarget(engine, target, numeric);
  if (!isNumber && !dsEngineOptionTarget(engine, target, maximum, number, muted)) return DS_PANEL_UNSUPPORTED;
  double amount = isNumber && numeric.floatingValue ? delta * dsPanelDecimalStep(panel.decimalPlaces) : delta;
  if (target == DS_TARGET_TEMPO) engine.serviceMicros = nowMicros;
  DsParamCall result = dsEngineParamDelta(&engine, target, amount);
  return result == DS_PARAM_READY ? DS_PANEL_APPLIED : result == DS_PARAM_BUSY ? DS_PANEL_BUSY : DS_PANEL_ERROR;
}

DsPanelResult dsPanelEditDelta(DsPanelState& panel, DsEngine& engine, int16_t delta) {
  return dsPanelEditDeltaAt(panel, engine, delta, micros());
}

// Called with first-down/last-up events produced by dsPanelTouch.
DsPanelResult dsPanelHandleEventAt(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                 uint16_t model, const DsPanelEvent& event, uint32_t nowMicros, uint32_t nowMillis) {
  if (model != 200 || panel.page >= DS_PAGE_COUNT || grid.view > DS_GRID_ARRANGER || grid.track > 2 || grid.offset > 8 || grid.arrangerOffset > 48)
    return DS_PANEL_INVALID;
  if (!event.valid) return DS_PANEL_IGNORED;
  if (event.key == DS_PANEL_INFO) {
    panel.infoHeld = event.down;
    if (event.down) panel.infoStartMillis = nowMillis;
    return DS_PANEL_PARTIAL;
  }
  if (event.key == DS_PANEL_K1) {
    if (event.down) { panel.alt = DS_ALT_UNUSED; return DS_PANEL_APPLIED; }
    return panel.alt != DS_ALT_UNUSED ? DS_PANEL_APPLIED : dsPanelSelectPageAt(panel, grid, DS_PAGE_FILE, nowMillis);
  }
  if (!event.down) return DS_PANEL_IGNORED;
  if (grid.viewHeld && (event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_GRID_DOWN ||
      event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT ||
      event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)) {
    if (grid.view != DS_GRID_SEQUENCE) return DS_PANEL_UNSUPPORTED;
    if (engine.randomOwner || engine.runtime.lattice.pulsing) return DS_PANEL_BUSY;
    DsSeqTrack& sequence = engine.tracks[grid.track].sequence;
    byte pattern = sequence.cursor.activePattern;
    int8_t delta = event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_PREVIOUS ||
      event.key == DS_PANEL_MINUS ? -1 : 1;
    boolean success = event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS ?
      dsSeqShift(sequence, pattern, delta) :
      dsSeqRotate(sequence, pattern, delta, event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT);
    return success ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
  }
  if (panel.held[0] & 7u) {
    dsPanelUseAlt(panel);
    if (event.key == DS_PANEL_K3) {
      panel.syncViews = !panel.syncViews;
      return dsPanelSyncGrid(panel, grid);
    }
    if (panel.page == DS_PAGE_MOD && (event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT) &&
        panel.alt != DS_ALT_EDITING) {
      static const byte starts[] = {0, (byte)sizeof(dsPanelModTargets),
        (byte)(sizeof(dsPanelModTargets) + DS_PANEL_LFO_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 2 * DS_PANEL_LFO_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 3 * DS_PANEL_LFO_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + DS_PANEL_BUS_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 2 * DS_PANEL_BUS_FIELDS),
        (byte)(sizeof(dsPanelModTargets) + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 3 * DS_PANEL_BUS_FIELDS)};
      byte& index = panel.selection[DS_PAGE_MOD];
      if (index >= dsPanelTargetCount(DS_PAGE_MOD)) return DS_PANEL_INVALID;
      const bool next = event.key == DS_PANEL_NEXT;
      byte group = 0;
      while (group < sizeof(starts) && starts[group] < index + next) ++group;
      const int selection = group - (next ? 0 : 1);
      if (selection >= 0 && selection < (int)sizeof(starts)) index = starts[selection];
      if (panel.infoHeld) panel.infoStartMillis = nowMillis;
      return DS_PANEL_APPLIED;
    }
    if (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS || event.key == DS_PANEL_STRIP)
      return DS_PANEL_UNSUPPORTED;
  }
  if (event.key >= DS_PANEL_SONG && event.key <= DS_PANEL_FILE) {
    DsPanelResult result = dsPanelSelectPageAt(panel, grid, event.key - DS_PANEL_SONG, nowMillis);
    if (result == DS_PANEL_APPLIED && panel.page >= DS_PAGE_SEQ1 && panel.page <= DS_PAGE_SEQ3)
      engine.selectedTrack = panel.selectedTrack;
    return result;
  }
  if (event.key == DS_PANEL_PREVIOUS || event.key == DS_PANEL_NEXT) {
    byte count = dsPanelTargetCount(panel.page);
    if (!count) return DS_PANEL_UNSUPPORTED;
    byte& index = panel.selection[panel.page];
    if (index >= count) return DS_PANEL_INVALID;
    if (event.key == DS_PANEL_PREVIOUS && index) --index;
    if (event.key == DS_PANEL_NEXT && index + 1 < count) ++index;
    if (panel.infoHeld) panel.infoStartMillis = nowMillis;
    return DS_PANEL_APPLIED;
  }
  if (event.key == DS_PANEL_GRID_UP || event.key == DS_PANEL_GRID_DOWN) {
    if (grid.view == DS_GRID_ARRANGER) {
      if (event.key == DS_PANEL_GRID_UP && grid.arrangerOffset) --grid.arrangerOffset;
      if (event.key == DS_PANEL_GRID_DOWN && grid.arrangerOffset < 48) ++grid.arrangerOffset;
      return DS_PANEL_APPLIED;
    }
    if (event.key == DS_PANEL_GRID_UP && grid.offset) --grid.offset;
    if (event.key == DS_PANEL_GRID_DOWN && grid.offset < 8) ++grid.offset;
    return DS_PANEL_APPLIED;
  }
  if (event.key == DS_PANEL_MINUS || event.key == DS_PANEL_PLUS)
    return dsPanelEditDeltaAt(panel, engine, event.key == DS_PANEL_MINUS ? -1 : 1, nowMicros);
  return DS_PANEL_UNSUPPORTED;
}

DsPanelResult dsPanelHandleEvent(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                 uint16_t model, const DsPanelEvent& event) {
  return dsPanelHandleEventAt(panel, grid, engine, model, event, micros(), millis());
}

// Motion is consumed only if the corresponding edit succeeds; a busy or
// unsupported parameter retains both the old position and fractional remainder.
DsPanelResult dsPanelEditStripAt(DsPanelState& panel, DsEngine& engine, uint16_t owner,
                               int16_t position, uint16_t sensitivity, uint32_t nowMicros) {
  int16_t oldPosition = panel.stripPosition;
  int16_t oldRemainder = panel.stripRemainder;
  int16_t delta = 0;
  if (!dsPanelStripMove(panel, owner, position, sensitivity, delta)) return DS_PANEL_INVALID;
  if (!delta) return DS_PANEL_IGNORED;
  DsPanelResult result = dsPanelEditDeltaAt(panel, engine, delta, nowMicros);
  if (result != DS_PANEL_APPLIED) {
    panel.stripPosition = oldPosition;
    panel.stripRemainder = oldRemainder;
  }
  return result;
}

DsPanelResult dsPanelEditStrip(DsPanelState& panel, DsEngine& engine, uint16_t owner,
                               int16_t position, uint16_t sensitivity) {
  return dsPanelEditStripAt(panel, engine, owner, position, sensitivity, micros());
}

static DsPanelResult dsPanelEditContextDeltaAt(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                       uint16_t model, int16_t delta, uint32_t nowMicros, uint32_t nowMillis) {
  if (!grid.viewHeld) return dsPanelEditDeltaAt(panel, engine, delta, nowMicros);
  DsPanelEvent event = {delta < 0 ? DS_PANEL_MINUS : DS_PANEL_PLUS, 0, true, true};
  return dsPanelHandleEventAt(panel, grid, engine, model, event, nowMicros, nowMillis);
}

DsPanelResult dsPanelEditContextStripAt(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                      uint16_t model, uint16_t owner, int16_t position, uint16_t sensitivity,
                                      uint32_t nowMicros, uint32_t nowMillis) {
  if (!grid.viewHeld) return dsPanelEditStripAt(panel, engine, owner, position, sensitivity, nowMicros);
  int16_t oldPosition = panel.stripPosition;
  int16_t oldRemainder = panel.stripRemainder;
  int16_t delta = 0;
  if (!dsPanelStripMove(panel, owner, position, sensitivity, delta)) return DS_PANEL_INVALID;
  if (!delta) return DS_PANEL_IGNORED;
  DsPanelResult result = dsPanelEditContextDeltaAt(panel, grid, engine, model, delta, nowMicros, nowMillis);
  if (result != DS_PANEL_APPLIED) {
    panel.stripPosition = oldPosition;
    panel.stripRemainder = oldRemainder;
  }
  return result;
}

DsPanelResult dsPanelEditContextStrip(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                      uint16_t model, uint16_t owner, int16_t position, uint16_t sensitivity) {
  return dsPanelEditContextStripAt(panel, grid, engine, model, owner, position, sensitivity, micros(), millis());
}

static byte dsPanelFileLastSelection(const DsMode& mode) {
  return dsStockFileSurfaceAttached(mode) ? DS_FILE_CAPACITY_SELECTION : DS_FILE_ACTION_START + DS_FILE_DELETE;
}

static byte dsPanelDashboardPad(byte column, byte row) {
  return column >= 17 && column <= 18 && row >= 6 && row <= 7 ? 1 + (7 - row) * 2 + column - 17 : 0;
}

static bool dsPanelFileIsPreference(byte selected) {
  return selected == DS_FILE_STARTUP_SELECTION || (selected >= DS_FILE_SYNC_SELECTION && selected <= DS_FILE_DASHBOARD_LAST);
}

static byte dsPanelFileChoiceLimit(byte selected) {
  if (selected >= DS_FILE_DASHBOARD_FIRST) return DS_DASH_METRO_ELAPSED;
  if (selected >= DS_FILE_ENCODER_FIRST) return 8;
  return selected == DS_FILE_STARTUP_SELECTION ? DS_STOCK_STARTUP_TEMPLATE : selected == DS_FILE_NOTIFICATION_SELECTION ? 4 : 2;
}

static bool dsPanelFileHasDestination(byte selected) {
  return (selected >= DS_FILE_ACTION_START && selected < DS_FILE_STARTUP_SELECTION) || dsPanelFileIsPreference(selected);
}

boolean dsPanelPaintControls(const DsPanelState& panel, const DsGridState& grid,
                              DsEngine& engine, uint16_t model) {
  if (model != 200 || NUMCOLS != MAXCOLS || panel.page >= DS_PAGE_COUNT ||
      grid.view > DS_GRID_ARRANGER || grid.track > 2 || grid.offset > 8 || grid.arrangerOffset > 48) return false;
  uint16_t target = 0;
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  DsEngineNumberRef numeric;
  byte lfoIndex, lfoField;
  boolean editable = dsPanelCurrentTarget(panel, target) &&
    (dsPanelLfoTarget(target, lfoIndex, lfoField) || dsPanelCvTarget(target, lfoField) ||
     (engine.virtualCv && engine.virtualCv->owner == &engine && dsPanelBusTarget(target, lfoIndex, lfoField)) ||
     dsEngineOptionTarget(engine, target, maximum, number, muted) || dsEngineNumberTarget(engine, target, numeric));
  const DsMode* mode = dsSurfaceActive() && dsSurfaceMode->panel == &panel ? dsSurfaceMode : NULL;
  const bool file = mode && panel.page == DS_PAGE_FILE;
  const byte selected = panel.selection[panel.page];
  const byte count = file ? dsPanelFileLastSelection(*mode) + 1 : dsPanelTargetCount(panel.page);
  const bool fileDestination = file && dsPanelFileHasDestination(selected);
  if (count && panel.selection[panel.page] >= count) return false;
  for (byte row = 0; row < 4; ++row) for (byte column = 17; column <= 25; ++column) {
    byte x = column - 17;
    byte color = COLOR_OFF;
    if (row == 3) {
      color = x == panel.page ? COLOR_GREEN : COLOR_BLUE;
    }
    else if (row == 2) {
      if (x < 3 && count && selected) color = COLOR_CYAN;
      else if (x == 3 && (grid.view == DS_GRID_ARRANGER ? grid.arrangerOffset : grid.offset)) color = COLOR_CYAN;
      else if (x == 4 && (grid.view == DS_GRID_ARRANGER ? grid.arrangerOffset < 48 : grid.offset < 8)) color = COLOR_CYAN;
      else if (x == 5) color = COLOR_YELLOW;
      else if (x > 5 && count && selected + 1 < count) color = COLOR_CYAN;
    }
    else if (row == 1 && editable) color = x == 0 || x == 8 ? COLOR_CYAN : COLOR_BLUE;
    else if (row == 1 && (x == 0 || x == 8) && (fileDestination ||
             (dsSurfaceShuffleTarget(target) && engine.generator && engine.generator->bound &&
              engine.generator->adapter))) color = COLOR_CYAN;
    else if (row == 0 && x < 3) color = COLOR_CYAN;
    else if (row == 0 && x >= 6 && (panel.held[0] & 7u)) color = COLOR_YELLOW;
    if (panel.songExit == DS_SONG_EXIT_CHOOSE && row == 0)
      color = x < 3 ? COLOR_CYAN : x < 6 ? COLOR_RED : COLOR_GREEN;
    if (panel.held[row] & (1u << x)) color = COLOR_WHITE;
    setLed(column, row, color, cellOn, LED_LAYER_MAIN);
  }
  return true;
}
