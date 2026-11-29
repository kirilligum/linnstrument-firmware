/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Conflicts with virtual-bus CC routes require validation by the song owner.
boolean dsLfoConfigValid(const DsLfoConfigBank& bank) {
  for (byte i = 0; i < 4; ++i) {
    const DsLfoConfigRecord& item = bank.records[i];
    const DsModRoute& route = item.route;
    const DsCcRoute& cc = item.cc;
    if (item.rateMilliHz < 10 || item.rateMilliHz > 20000 || item.syncDivision > 1536 ||
        item.wave > DS_LFO_RANDOM_GLIDE || item.resetPolicy > DS_LFO_RESET_MEASURE ||
        !dsModTargetValid(route.target) || route.depth > 100 || route.amount < -100 ||
        route.amount > 100 || route.offset < -32767 ||
        (route.enabled && (route.target == DS_MOD_OFF || cc.enabled)) ||
        cc.depth > 100 || cc.amount < -127 || cc.offset < -32767 ||
        cc.channel < 1 || cc.channel > 16 || cc.control > 127 || cc.base > 127) return false;
    for (byte j = 0; j < i; ++j) {
      const DsCcRoute& other = bank.records[j].cc;
      if (cc.enabled && other.enabled && cc.channel == other.channel && cc.control == other.control && cc.base != other.base)
        return false;
    }
  }
  return true;
}

// Captures editable configuration only. Phase, RNG and MIDI send history are
// runtime state. The owner must exclude concurrent edits while capturing.
boolean dsLfoConfigCapture(const DsEngine& engine, DsLfoConfigBank& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output))) return false;
  DsLfoConfigBank next;
  for (byte i = 0; i < 4; ++i) {
    const DsLfo& lfo = engine.lfos[i];
    DsLfoConfigRecord& item = next.records[i];
    item.phaseOffset = lfo.phaseOffset;
    item.rateMilliHz = lfo.rateMilliHz;
    item.syncDivision = lfo.syncDivision;
    item.wave = lfo.wave;
    item.resetPolicy = lfo.resetPolicy;
    item.route = engine.routes[i];
    item.cc = engine.ccRoutes[i];
  }
  if (!dsLfoConfigValid(next)) return false;
  output = next;
  return true;
}

boolean dsLfoConfigEncode(const DsLfoConfigBank& bank, byte* output, size_t length) {
  if (!output || length != DS_LFO_CONFIG_BYTES || dsStoreOverlaps(&bank, sizeof(bank), output, length) ||
      !dsLfoConfigValid(bank)) return false;
  memcpy(output, "DSL1", 4);
  for (byte i = 0; i < 4; ++i) {
    const DsLfoConfigRecord& item = bank.records[i];
    byte* record = output + 4 + i * 24;
    record[0] = item.wave; record[1] = item.resetPolicy;
    dsStorePut32(record + 2, item.phaseOffset);
    record[6] = item.rateMilliHz; record[7] = item.rateMilliHz >> 8;
    record[8] = item.syncDivision; record[9] = item.syncDivision >> 8;
    record[10] = item.route.target; record[11] = item.route.depth; record[12] = item.route.amount;
    record[13] = item.route.offset; record[14] = (uint16_t)item.route.offset >> 8;
    record[15] = item.route.enabled;
    record[16] = item.cc.depth; record[17] = item.cc.amount;
    record[18] = item.cc.offset; record[19] = (uint16_t)item.cc.offset >> 8;
    record[20] = item.cc.channel; record[21] = item.cc.control; record[22] = item.cc.base;
    record[23] = item.cc.enabled;
  }
  return true;
}

static int16_t dsLfoConfigSigned16(const byte* input) {
  uint16_t value = input[0] | ((uint16_t)input[1] << 8);
  return value <= 32767 ? value : (int32_t)value - 65536;
}

static int8_t dsLfoConfigSigned8(byte value) { return value <= 127 ? value : (int)value - 256; }

boolean dsLfoConfigDecode(DsLfoConfigBank& output, const byte* input, size_t length) {
  if (!input || length != DS_LFO_CONFIG_BYTES || dsStoreOverlaps(&output, sizeof(output), input, length) ||
      memcmp(input, "DSL1", 4)) return false;
  DsLfoConfigBank next = {};
  for (byte i = 0; i < 4; ++i) {
    const byte* record = input + 4 + i * 24;
    if (record[15] > 1 || record[23] > 1) return false;
    DsLfoConfigRecord& item = next.records[i];
    item.wave = record[0]; item.resetPolicy = record[1];
    item.phaseOffset = dsStoreGet32(record + 2);
    item.rateMilliHz = record[6] | ((uint16_t)record[7] << 8);
    item.syncDivision = record[8] | ((uint16_t)record[9] << 8);
    item.route.target = record[10]; item.route.depth = record[11]; item.route.amount = dsLfoConfigSigned8(record[12]);
    item.route.offset = dsLfoConfigSigned16(record + 13); item.route.enabled = record[15];
    item.cc.depth = record[16]; item.cc.amount = dsLfoConfigSigned8(record[17]);
    item.cc.offset = dsLfoConfigSigned16(record + 18); item.cc.channel = record[20];
    item.cc.control = record[21]; item.cc.base = record[22]; item.cc.enabled = record[23];
  }
  if (!dsLfoConfigValid(next)) return false;
  output = next;
  return true;
}
