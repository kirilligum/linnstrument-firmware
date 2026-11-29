/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsMidiHarmonizerSettingsValid(const DsMidiHarmonizerSettings& settings) {
  uint16_t duration;
  return settings.voice >= 1 && settings.voice <= DS_VOICE_SILENT && settings.inputPort == 1 &&
    dsHarmonizerValid(settings.config) && dsDivisionLookup(settings.durationIndex, duration) &&
    settings.config.duration == duration;
}

// Caller excludes concurrent changes; only editable configuration is captured.
boolean dsMidiHarmonizerSettingsCapture(const DsEngine& engine, DsMidiHarmonizerSettings& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output))) return false;
  DsMidiHarmonizerSettings next = {engine.midiHarmonizer, engine.midiVoice,
                                  engine.midiDurationIndex, engine.midiInputPort};
  if (!dsMidiHarmonizerSettingsValid(next)) return false;
  output = next;
  return true;
}

// DSI2 has fixed byte order; the enclosing snapshot provides integrity.
boolean dsMidiHarmonizerSettingsEncode(const DsMidiHarmonizerSettings& settings, byte* output, size_t length) {
  if (!output || length != DS_MIDI_HARMONIZER_CONFIG_BYTES ||
      dsStoreOverlaps(&settings, sizeof(settings), output, length) ||
      !dsMidiHarmonizerSettingsValid(settings)) return false;
  memcpy(output, "DSI2", 4);
  output[4] = settings.voice;
  output[5] = settings.config.channel;
  output[6] = settings.inputPort;
  output[7] = settings.config.map;
  output[8] = settings.config.octave;
  output[9] = settings.durationIndex;
  dsEventStorePutDouble(output + 10, settings.config.dynamics);
  output[18] = settings.config.dedupeTicks;
  output[19] = settings.config.enabled;
  return true;
}

boolean dsMidiHarmonizerSettingsDecode(DsMidiHarmonizerSettings& output, const byte* input, size_t length) {
  if (!input || length != DS_MIDI_HARMONIZER_CONFIG_BYTES ||
      dsStoreOverlaps(&output, sizeof(output), input, length) ||
      memcmp(input, "DSI2", 4) || input[19] > 1) return false;
  DsMidiHarmonizerSettings next = {};
  next.voice = input[4];
  next.config.channel = input[5];
  next.inputPort = input[6];
  next.config.map = input[7];
  next.config.octave = input[8] <= 127 ? input[8] : (int)input[8] - 256;
  next.durationIndex = input[9];
  dsEventStoreGetDouble(input + 10, next.config.dynamics);
  next.config.dedupeTicks = input[18];
  next.config.enabled = input[19];
  if (!dsDivisionLookup(next.durationIndex, next.config.duration) || !dsMidiHarmonizerSettingsValid(next)) return false;
  output = next;
  return true;
}
