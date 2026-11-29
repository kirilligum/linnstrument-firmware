/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_generator_settings_store_rejects_busy_and_invalid_data) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsGeneratorSong song = {};
  song.chordAlgorithm = 4;
  song.sequenceAlgorithm = 10;
  song.previousThird = 7;
  DsGeneratorEvent generator = {};
  generator.song = &song;
  generator.bound = true;
  engine.generator = &generator;
  engine.selectedTrack = 2;
  DsGeneratorSettings settings;
  CHECK(dsGeneratorSettingsCapture(engine, settings));
  byte data[DS_GENERATOR_CONFIG_BYTES];
  CHECK(dsGeneratorSettingsEncode(settings, data, sizeof(data)));
  DsGeneratorSettings decoded = {};
  CHECK(dsGeneratorSettingsDecode(decoded, data, sizeof(data)));
  CHECK_EQ(decoded.chordAlgorithm, 4);
  CHECK_EQ(decoded.sequenceAlgorithm, 10);
  CHECK_EQ(decoded.previousThird, 7);
  CHECK_EQ(decoded.selectedTrack, 2);
  generator.pending = true;
  song.chordAlgorithm = 1;
  CHECK(!dsGeneratorSettingsCapture(engine, settings));
  CHECK_EQ(settings.chordAlgorithm, 4);
  generator.pending = false;
  data[5] = 11;
  CHECK(!dsGeneratorSettingsDecode(decoded, data, sizeof(data)));
  CHECK_EQ(decoded.sequenceAlgorithm, 10);
  data[5] = 10;
  data[7] = 3;
  CHECK(!dsGeneratorSettingsDecode(decoded, data, sizeof(data)));
  CHECK_EQ(decoded.selectedTrack, 2);
}
