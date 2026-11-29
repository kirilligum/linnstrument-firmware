/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsVirtualConfigRecordValid(const DsVirtualConfigRecord& item) {
  static const int16_t minimum[] = {0, -50, -60, -500, -5000, 1};
  static const int16_t maximum[] = {1, 100, 120, 1000, 10000, 8};
  for (byte field = 0; field < 6; ++field)
    if (!(item.values[field] >= minimum[field] && item.values[field] <= maximum[field])) return false;
  return dsVirtualEnvelopeConfigValid(item.envelope) && item.tuningMilliHz >= 20000u && item.tuningMilliHz <= 4000000u &&
    item.portamentoMicros <= 1000000u && item.minimum >= -327680 && item.maximum <= 655360 &&
    item.minimum < item.maximum && item.channel >= 1 && item.channel <= 16 && item.control <= 127;
}

boolean dsVirtualConfigValid(const DsVirtualConfigBank& bank) {
  for (byte i = 0; i < 4; ++i) {
    const DsVirtualConfigRecord& item = bank.records[i];
    if (!dsVirtualConfigRecordValid(item)) return false;
    for (byte j = 0; j < i; ++j) {
      const DsVirtualConfigRecord& other = bank.records[j];
      if (item.enabled && other.enabled && item.channel == other.channel && item.control == other.control) return false;
    }
  }
  return true;
}

boolean dsModulationConfigsCompatible(const DsLfoConfigBank& lfos, const DsVirtualConfigBank& buses) {
  if (!dsLfoConfigValid(lfos) || !dsVirtualConfigValid(buses)) return false;
  for (byte i = 0; i < 4; ++i) for (byte j = 0; j < 4; ++j) {
    const DsCcRoute& lfo = lfos.records[i].cc;
    const DsVirtualConfigRecord& bus = buses.records[j];
    if (lfo.enabled && bus.enabled && lfo.channel == bus.channel && lfo.control == bus.control) return false;
  }
  return true;
}

static void dsVirtualConfigCaptureRecord(const DsVirtualCvBank& source, byte index, DsVirtualConfigRecord& output) {
  memcpy(output.values, source.eventValues[index], sizeof(output.values));
  output.envelope = source.envelopes[index].config;
  output.tuningMilliHz = source.tuningMilliHz[index];
  output.portamentoMicros = source.portamentoMicros[index];
  output.minimum = source.ccRoutes[index].minimum;
  output.maximum = source.ccRoutes[index].maximum;
  output.channel = source.ccRoutes[index].channel;
  output.control = source.ccRoutes[index].control;
  output.enabled = source.ccRoutes[index].enabled;
}

// Captures settings without active envelopes, voltages, notes or MIDI history.
// The owner excludes concurrent edits and validates cross-block CC conflicts.
boolean dsVirtualConfigCapture(const DsVirtualCvBank& source, DsVirtualConfigBank& output) {
  if (dsStoreOverlaps(&source, sizeof(source), &output, sizeof(output))) return false;
  for (byte i = 0; i < 4; ++i) {
    DsVirtualConfigRecord item;
    dsVirtualConfigCaptureRecord(source, i, item);
    if (!dsVirtualConfigRecordValid(item)) return false;
    for (byte j = 0; j < i; ++j) {
      const DsVirtualCvCcRoute& other = source.ccRoutes[j];
      if (item.enabled && other.enabled && item.channel == other.channel && item.control == other.control) return false;
    }
  }
  for (byte i = 0; i < 4; ++i) dsVirtualConfigCaptureRecord(source, i, output.records[i]);
  return true;
}

// DSV1 is a provisional payload; its enclosing snapshot supplies integrity.
boolean dsVirtualConfigEncode(const DsVirtualConfigBank& bank, byte* output, size_t length) {
  if (!output || length != DS_VIRTUAL_CONFIG_BYTES || dsStoreOverlaps(&bank, sizeof(bank), output, length) ||
      !dsVirtualConfigValid(bank)) return false;
  memcpy(output, "DSV1", 4);
  for (byte i = 0; i < 4; ++i) {
    const DsVirtualConfigRecord& item = bank.records[i];
    byte* record = output + 4 + i * 85;
    for (byte field = 0; field < 6; ++field) dsEventStorePutDouble(record + field * 8, item.values[field]);
    dsStorePut32(record + 48, item.envelope.attackMicros);
    dsStorePut32(record + 52, item.envelope.decayMicros);
    dsStorePut32(record + 56, item.envelope.releaseMicros);
    record[60] = item.envelope.sustain; record[61] = item.envelope.sustain >> 8;
    record[62] = item.envelope.attackShape; record[63] = item.envelope.decayShape;
    record[64] = item.envelope.releaseShape; record[65] = item.envelope.legato;
    dsStorePut32(record + 66, item.tuningMilliHz); dsStorePut32(record + 70, item.portamentoMicros);
    dsStorePut32(record + 74, (uint32_t)item.minimum); dsStorePut32(record + 78, (uint32_t)item.maximum);
    record[82] = item.channel; record[83] = item.control; record[84] = item.enabled;
  }
  return true;
}

static int32_t dsVirtualConfigSigned32(const byte* input) {
  uint32_t value = dsStoreGet32(input);
  return value <= 0x7fffffffu ? (int32_t)value : (int64_t)value - 4294967296ll;
}

static boolean dsVirtualConfigReadRecord(const byte* record, DsVirtualConfigRecord& item) {
  if (record[65] > 1 || record[84] > 1) return false;
  for (byte field = 0; field < 6; ++field) dsEventStoreGetDouble(record + field * 8, item.values[field]);
  item.envelope.attackMicros = dsStoreGet32(record + 48);
  item.envelope.decayMicros = dsStoreGet32(record + 52);
  item.envelope.releaseMicros = dsStoreGet32(record + 56);
  item.envelope.sustain = record[60] | ((uint16_t)record[61] << 8);
  item.envelope.attackShape = record[62]; item.envelope.decayShape = record[63];
  item.envelope.releaseShape = record[64]; item.envelope.legato = record[65];
  item.tuningMilliHz = dsStoreGet32(record + 66); item.portamentoMicros = dsStoreGet32(record + 70);
  item.minimum = dsVirtualConfigSigned32(record + 74); item.maximum = dsVirtualConfigSigned32(record + 78);
  item.channel = record[82]; item.control = record[83]; item.enabled = record[84];
  return dsVirtualConfigRecordValid(item);
}

// Input remains immutable and output has a single owner during both passes.
boolean dsVirtualConfigDecode(DsVirtualConfigBank& output, const byte* input, size_t length) {
  if (!input || length != DS_VIRTUAL_CONFIG_BYTES || dsStoreOverlaps(&output, sizeof(output), input, length) ||
      memcmp(input, "DSV1", 4)) return false;
  for (byte i = 0; i < 4; ++i) {
    const byte* record = input + 4 + i * 85;
    DsVirtualConfigRecord item;
    if (!dsVirtualConfigReadRecord(record, item)) return false;
    for (byte j = 0; j < i; ++j) {
      const byte* other = input + 4 + j * 85;
      if (item.enabled && other[84] && item.channel == other[82] && item.control == other[83]) return false;
    }
  }
  for (byte i = 0; i < 4; ++i) dsVirtualConfigReadRecord(input + 4 + i * 85, output.records[i]);
  return true;
}
