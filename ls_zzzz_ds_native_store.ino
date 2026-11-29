/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsNativeSettingsValid(const DsNativeSettings& settings) {
  return settings.chordPattern < 4 && settings.dedupeIndex <= 10 && settings.selectedTrack < 3 &&
    settings.crowClockIndex >= 1 && settings.crowClockIndex <= 58 &&
    settings.crowOutputMode[0] >= 1 && settings.crowOutputMode[0] <= 4 &&
    settings.crowOutputMode[1] >= 1 && settings.crowOutputMode[1] <= 4 &&
    settings.crowOutputMode[2] >= 1 && settings.crowOutputMode[2] <= 4 &&
    settings.crowOutputMode[3] >= 1 && settings.crowOutputMode[3] <= 5 &&
    settings.sequencePattern[0] < 4 && settings.sequencePattern[1] < 4 && settings.sequencePattern[2] < 4;
}

boolean dsNativeSettingsTicks(const DsNativeSettings& settings, uint16_t& ticks) {
  if (!dsNativeSettingsValid(settings)) return false;
  ticks = 0;
  return !settings.dedupeIndex || dsDivisionLookup(settings.dedupeIndex, ticks);
}

boolean dsNativeSettingsCapture(const DsEngine& engine, DsNativeSettings& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output)) ||
      (engine.asyncEngine && (engine.asyncEngine->engine != &engine ||
       engine.asyncEngine->midiClockEnabled != engine.midiClockOutput ||
       dsStoreOverlaps(engine.asyncEngine, sizeof(*engine.asyncEngine), &output, sizeof(output))))) return false;
  DsNativeSettings next = {};
  next.chordPattern = engine.chord.activePattern;
  next.dedupeIndex = engine.dedupeIndex;
  next.arrangerEnabled = engine.arrangerEnabled;
  for (byte i = 0; i < 3; ++i) next.sequencePattern[i] = engine.tracks[i].sequence.cursor.activePattern;
  next.selectedTrack = engine.selectedTrack;
  next.midiClockOutput = engine.midiClockOutput;
  const DsSprocket& clock = engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK];
  uint16_t division = clock.queuedDivision ? clock.queuedDivision : clock.division;
  byte index = dsDivisionIndex(division);
  next.crowClockIndex = division == 1 ? 1 : index ? index + 1 : 0;
  memcpy(next.crowOutputMode, engine.crowOutputMode, sizeof(next.crowOutputMode));
  uint16_t ticks;
  if (!dsNativeSettingsTicks(next, ticks) || engine.dedupeTicks != ticks ||
      engine.midiHarmonizer.dedupeTicks != ticks || engine.cvHarmonizer.config.dedupeTicks != ticks) return false;
  output = next;
  return true;
}

boolean dsNativeSettingsEncode(const DsNativeSettings& settings, byte* output, size_t length) {
  if (!output || length != DS_NATIVE_SETTINGS_BYTES || dsStoreOverlaps(&settings, sizeof(settings), output, length) ||
      !dsNativeSettingsValid(settings)) return false;
  memcpy(output, "DSA4", 4);
  output[4] = (settings.arrangerEnabled ? 1 : 0) | ((settings.crowOutputMode[0] - 1) << 1) |
    ((settings.crowOutputMode[1] - 1) << 3) | ((settings.crowOutputMode[2] - 1) << 5);
  output[5] = settings.chordPattern;
  output[6] = settings.dedupeIndex;
  for (byte i = 0; i < 3; ++i) output[7 + i] = settings.sequencePattern[i];
  output[10] = settings.selectedTrack | ((settings.crowOutputMode[3] - 1) << 2);
  // DSA4 keeps the DSA3 clock byte: bit 0 is MIDI clock and bits 1-6 carry
  // Crow clock index minus one. Bit 7 remains reserved.
  output[11] = (settings.midiClockOutput ? 1 : 0) | ((settings.crowClockIndex - 1) << 1);
  return true;
}

boolean dsNativeSettingsDecode(DsNativeSettings& output, const byte* input, size_t length) {
  if (!input || length != DS_NATIVE_SETTINGS_BYTES || dsStoreOverlaps(&output, sizeof(output), input, length)) return false;
  boolean old2 = !memcmp(input, "DSA2", 4);
  boolean old3 = !memcmp(input, "DSA3", 4);
  boolean current = !memcmp(input, "DSA4", 4);
  if ((!old2 && !old3 && !current) || (current ? ((input[4] & 0x80) || (input[10] & 0xe0)) : input[4] > 1) ||
      (old2 ? input[11] > 1 : (input[11] & 0x80) != 0)) return false;
  DsNativeSettings next = {};
  next.chordPattern = input[5];
  next.dedupeIndex = input[6];
  next.arrangerEnabled = (input[4] & 1) != 0;
  for (byte i = 0; i < 3; ++i) next.sequencePattern[i] = input[7 + i];
  next.selectedTrack = current ? input[10] & 3 : input[10];
  next.midiClockOutput = (input[11] & 1) != 0;
  next.crowClockIndex = old2 ? 7 : (input[11] >> 1) + 1;
  if (current) {
    next.crowOutputMode[0] = ((input[4] >> 1) & 3) + 1;
    next.crowOutputMode[1] = ((input[4] >> 3) & 3) + 1;
    next.crowOutputMode[2] = ((input[4] >> 5) & 3) + 1;
    next.crowOutputMode[3] = ((input[10] >> 2) & 7) + 1;
  }
  else for (byte i = 0; i < 4; ++i) next.crowOutputMode[i] = i + 2;
  if (!dsNativeSettingsValid(next)) return false;
  output = next;
  return true;
}

boolean dsNativeSettingsMatchMidi(const DsNativeSettings& settings, const DsMidiHarmonizerSettings& midi) {
  uint16_t ticks;
  return dsNativeSettingsTicks(settings, ticks) && dsMidiHarmonizerSettingsValid(midi) && midi.config.dedupeTicks == ticks;
}
