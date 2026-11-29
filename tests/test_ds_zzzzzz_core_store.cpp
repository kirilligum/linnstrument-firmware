/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_core_settings_store_roundtrips_and_rejects_invalid_values) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 137.125), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_OCTAVE_1 + 2 * DS_TARGET_SEQ_STRIDE, false, -3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 7), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY);
  DsCoreSettings saved;
  CHECK(dsCoreSettingsCapture(engine, saved));
  byte encoded[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsEncode(engine, saved, encoded, sizeof(encoded)));
  DsCoreSettings restored = {};
  CHECK(dsCoreSettingsDecode(engine, restored, encoded, sizeof(encoded)));
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) CHECK_EQ(saved.values[i], restored.values[i]);
  CHECK_EQ(restored.values[2], 137.125);
  bool foundSilent = false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i)
    if (dsCoreSettingsTargets[i] == DS_TARGET_CHORD_VOICE) { CHECK_EQ(restored.values[i], (double)DS_VOICE_SILENT); foundSilent = true; }
  CHECK(foundSilent);
  byte copy[DS_CORE_SETTINGS_BYTES];
  memcpy(copy, encoded, sizeof(copy));
  double invalid = 0.5;
  dsEventStorePutDouble(copy + 4, invalid); // tonic must be an integer
  CHECK(!dsCoreSettingsDecode(engine, restored, copy, sizeof(copy)));
  CHECK_EQ(restored.values[0], saved.values[0]);
  memcpy(copy, encoded, sizeof(copy));
  invalid = 301;
  dsEventStorePutDouble(copy + 4 + 2 * 8, invalid);
  CHECK(!dsCoreSettingsDecode(engine, restored, copy, sizeof(copy)));
  CHECK_EQ(restored.values[2], 137.125);
  copy[0] = 'X';
  CHECK(!dsCoreSettingsDecode(engine, restored, copy, sizeof(copy)));
  saved.values[0] = 13;
  CHECK(!dsCoreSettingsEncode(engine, saved, encoded, sizeof(encoded)));
}
