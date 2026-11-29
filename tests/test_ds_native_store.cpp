/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_native_song_settings_preserve_arranger_pattern_and_dedupe) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.arrangerEnabled = true;
  engine.chord.activePattern = 3;
  engine.tracks[0].sequence.cursor.activePattern = 3;
  engine.tracks[1].sequence.cursor.activePattern = 1;
  engine.tracks[2].sequence.cursor.activePattern = 2;
  engine.selectedTrack = 2;
  DsAsyncEngine async = {};
  async.engine = &engine;
  async.midiClockEnabled = true;
  engine.midiClockOutput = true;
  engine.asyncEngine = &async;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 58), DS_PARAM_READY);
  DsNativeSettings settings;
  CHECK(dsNativeSettingsCapture(engine, settings));
  byte bytes[DS_NATIVE_SETTINGS_BYTES];
  CHECK(dsNativeSettingsEncode(settings, bytes, sizeof(bytes)));
  CHECK(!memcmp(bytes, "DSA4", 4));
  DsNativeSettings decoded = {};
  CHECK(dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK(decoded.arrangerEnabled);
  CHECK_EQ(decoded.chordPattern, 3);
  CHECK_EQ(decoded.dedupeIndex, 10);
  CHECK_EQ(decoded.sequencePattern[0], 3);
  CHECK_EQ(decoded.sequencePattern[1], 1);
  CHECK_EQ(decoded.sequencePattern[2], 2);
  CHECK_EQ(decoded.selectedTrack, 2);
  CHECK(decoded.midiClockOutput);
  CHECK_EQ(decoded.crowClockIndex, 58);
  for (byte i = 0; i < 4; ++i) CHECK_EQ(decoded.crowOutputMode[i], i + 2);
  for (byte index = 1; index <= 58; ++index) {
    settings.crowClockIndex = index;
    CHECK(dsNativeSettingsEncode(settings, bytes, sizeof(bytes)));
    CHECK(dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
    CHECK_EQ(decoded.crowClockIndex, index); CHECK(decoded.midiClockOutput);
  }
  settings.crowClockIndex = 58;
  for (byte a = 1; a <= 4; ++a) for (byte b = 1; b <= 4; ++b)
    for (byte c = 1; c <= 4; ++c) for (byte d = 1; d <= 5; ++d) {
      settings.crowOutputMode[0] = a; settings.crowOutputMode[1] = b;
      settings.crowOutputMode[2] = c; settings.crowOutputMode[3] = d;
      CHECK(dsNativeSettingsEncode(settings, bytes, sizeof(bytes)));
      CHECK(dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
      CHECK_EQ(decoded.crowOutputMode[0], a); CHECK_EQ(decoded.crowOutputMode[1], b);
      CHECK_EQ(decoded.crowOutputMode[2], c); CHECK_EQ(decoded.crowOutputMode[3], d);
    }
  for (byte i = 0; i < 4; ++i) settings.crowOutputMode[i] = i + 2;
  CHECK(dsNativeSettingsEncode(settings, bytes, sizeof(bytes)));
  CHECK(dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  byte legacy[DS_NATIVE_SETTINGS_BYTES]; memcpy(legacy, bytes, sizeof(legacy));
  memcpy(legacy, "DSA3", 4); legacy[4] = 1; legacy[10] = 2;
  DsNativeSettings previous = {}; CHECK(dsNativeSettingsDecode(previous, legacy, sizeof(legacy)));
  CHECK_EQ(previous.crowClockIndex, 58); CHECK(previous.midiClockOutput);
  for (byte i = 0; i < 4; ++i) CHECK_EQ(previous.crowOutputMode[i], i + 2);
  memcpy(legacy, "DSA2", 4); legacy[11] = 1;
  DsNativeSettings older = {}; CHECK(dsNativeSettingsDecode(older, legacy, sizeof(legacy)));
  CHECK_EQ(older.crowClockIndex, 7); CHECK(older.midiClockOutput);
  legacy[11] = 2; CHECK(!dsNativeSettingsDecode(older, legacy, sizeof(legacy)));
  async.engine = NULL;
  CHECK(!dsNativeSettingsCapture(engine, settings));
  async.engine = &engine;
  DsMidiHarmonizerSettings midi;
  CHECK(dsMidiHarmonizerSettingsCapture(engine, midi));
  CHECK(dsNativeSettingsMatchMidi(decoded, midi));
  midi.config.dedupeTicks = 2;
  CHECK(!dsNativeSettingsMatchMidi(decoded, midi));
  engine.cvHarmonizer.config.dedupeTicks = 2;
  CHECK(!dsNativeSettingsCapture(engine, settings));
  CHECK_EQ(settings.dedupeIndex, 10);
  byte savedFlags = bytes[4]; bytes[4] = 128;
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.chordPattern, 3);
  bytes[4] = savedFlags;
  bytes[7] = 4;
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  bytes[7] = 3;
  byte savedTrack = bytes[10]; bytes[10] = 0x80;
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes))); bytes[10] = savedTrack;
  bytes[10] = (bytes[10] & 3) | (5 << 2);
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes))); bytes[10] = savedTrack;
  bytes[11] = 116;
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  bytes[11] = 128;
  CHECK(!dsNativeSettingsDecode(decoded, bytes, sizeof(bytes)));
  byte tiny = 'D'; CHECK(!dsNativeSettingsDecode(decoded, &tiny, 1));
}
