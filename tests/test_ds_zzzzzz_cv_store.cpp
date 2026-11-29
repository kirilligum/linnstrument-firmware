/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_cv_source_store_preserves_manual_duration_and_cross_checks_core) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.cvSource = 4;
  engine.cvCenter = -2147480000;
  engine.cvAmplitude = 3000;
  engine.cvHarmonizer.config.enabled = true;
  engine.cvDivisionIndex = 0;
  engine.cvDurationIndex = 0;
  engine.cvHarmonizer.config.duration = 32;
  DsCoreSettings core;
  CHECK(dsCoreSettingsCapture(engine, core));
  DsCvSourceSettings settings;
  CHECK(dsCvSourceSettingsCapture(engine, settings));
  CHECK(dsCvSourceSettingsCompatible(settings, core));
  byte bytes[DS_CV_SOURCE_CONFIG_BYTES];
  CHECK(dsCvSourceSettingsEncode(settings, bytes, sizeof(bytes)));
  CHECK(memcmp(bytes, "DSH1", 4) == 0);
  DsCvSourceSettings decoded = {};
  CHECK(dsCvSourceSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.center, -2147480000);
  CHECK_EQ(decoded.amplitude, 3000);
  CHECK_EQ(decoded.duration, 32);
  CHECK_EQ(decoded.source, 4);
  CHECK(decoded.enabled);
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i)
    if (dsCoreSettingsTargets[i] == DS_TARGET_CV_DURATION) core.values[i] = 10;
  CHECK(!dsCvSourceSettingsCompatible(decoded, core));
  decoded.duration = 48;
  CHECK(dsCvSourceSettingsCompatible(decoded, core));
  bytes[15] = 2;
  CHECK(!dsCvSourceSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.duration, 48);
  engine.cvAmplitude = 4000;
  CHECK(!dsCvSourceSettingsCapture(engine, settings));
  CHECK_EQ(settings.amplitude, 3000);
}
