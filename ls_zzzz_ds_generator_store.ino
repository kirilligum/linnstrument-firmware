/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsGeneratorSettingsValid(const DsGeneratorSettings& settings) {
  return settings.chordAlgorithm >= 1 && settings.chordAlgorithm <= 4 &&
    settings.sequenceAlgorithm >= 1 && settings.sequenceAlgorithm <= 10 &&
    settings.previousThird <= 7 && settings.selectedTrack <= 2;
}

// The generator is pinned while this configuration is captured.
boolean dsGeneratorSettingsCapture(const DsEngine& engine, DsGeneratorSettings& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output)) ||
      !engine.generator || !engine.generator->bound || !engine.generator->song ||
      engine.generator->pending || engine.randomOwner ||
      dsStoreOverlaps(engine.generator, sizeof(*engine.generator), &output, sizeof(output)) ||
      dsStoreOverlaps(engine.generator->song, sizeof(*engine.generator->song), &output, sizeof(output))) return false;
  const DsGeneratorSong& song = *engine.generator->song;
  DsGeneratorSettings next = {song.chordAlgorithm, song.sequenceAlgorithm, song.previousThird, engine.selectedTrack};
  if (!dsGeneratorSettingsValid(next)) return false;
  output = next;
  return true;
}

boolean dsGeneratorSettingsEncode(const DsGeneratorSettings& settings, byte* output, size_t length) {
  if (!output || length != DS_GENERATOR_CONFIG_BYTES ||
      dsStoreOverlaps(&settings, sizeof(settings), output, length) ||
      !dsGeneratorSettingsValid(settings)) return false;
  memcpy(output, "DSG1", 4);
  output[4] = settings.chordAlgorithm;
  output[5] = settings.sequenceAlgorithm;
  output[6] = settings.previousThird;
  output[7] = settings.selectedTrack;
  return true;
}

boolean dsGeneratorSettingsDecode(DsGeneratorSettings& output, const byte* input, size_t length) {
  if (!input || length != DS_GENERATOR_CONFIG_BYTES || memcmp(input, "DSG1", 4) ||
      dsStoreOverlaps(&output, sizeof(output), input, length)) return false;
  DsGeneratorSettings next = {input[4], input[5], input[6], input[7]};
  if (!dsGeneratorSettingsValid(next)) return false;
  output = next;
  return true;
}
