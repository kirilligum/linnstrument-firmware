/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_midi_harmonizer_store_roundtrip_and_rejects_invalid_settings) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.midiVoice = 17;
  engine.midiHarmonizer.channel = 16;
  engine.midiHarmonizer.map = 25;
  engine.midiHarmonizer.octave = -4;
  engine.midiHarmonizer.dynamics = 99;
  engine.midiHarmonizer.enabled = false;
  engine.midiDurationIndex = 57;
  engine.midiHarmonizer.duration = 1536;
  DsMidiHarmonizerSettings settings;
  CHECK(dsMidiHarmonizerSettingsCapture(engine, settings));
  byte bytes[DS_MIDI_HARMONIZER_CONFIG_BYTES];
  CHECK(dsMidiHarmonizerSettingsEncode(settings, bytes, sizeof(bytes)));
  CHECK(memcmp(bytes, "DSI2", 4) == 0);
  DsMidiHarmonizerSettings decoded = {};
  CHECK(dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.voice, 17);
  CHECK_EQ(decoded.config.channel, 16);
  CHECK_EQ(decoded.inputPort, 1);
  CHECK_EQ(decoded.config.map, 25);
  CHECK_EQ(decoded.config.octave, -4);
  CHECK_EQ(decoded.durationIndex, 57);
  CHECK_EQ(decoded.config.duration, 1536);
  CHECK_EQ(decoded.config.dynamics, 99);
  CHECK_EQ(decoded.config.dedupeTicks, 2);
  CHECK(!decoded.config.enabled);
  settings.voice = DS_VOICE_SILENT;
  CHECK(dsMidiHarmonizerSettingsEncode(settings, bytes, sizeof(bytes)));
  CHECK(dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
  CHECK_EQ(decoded.voice, DS_VOICE_SILENT);
  settings.voice = 17;
  CHECK(dsMidiHarmonizerSettingsEncode(settings, bytes, sizeof(bytes)));
  bytes[4] = DS_VOICE_SILENT + 1;
  CHECK(!dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
  bytes[4] = 17;
  const byte fields[] = {4, 5, 6, 7, 8, 9, 18, 19};
  const byte invalid[] = {0, 17, 2, 26, 251, 58, 49, 2};
  for (byte i = 0; i < sizeof(fields); ++i) {
    byte saved = bytes[fields[i]];
    bytes[fields[i]] = invalid[i];
    CHECK(!dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
    CHECK_EQ(decoded.config.duration, 1536);
    CHECK_EQ(decoded.config.octave, -4);
    bytes[fields[i]] = saved;
  }
  dsEventStorePutDouble(bytes + 10, 101.0);
  CHECK(!dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
  dsEventStorePutDouble(bytes + 10, -0.5);
  CHECK(!dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes)));
  dsEventStorePutDouble(bytes + 10, 99.0);
  engine.midiHarmonizer.duration = 48;
  CHECK(!dsMidiHarmonizerSettingsCapture(engine, settings));
  CHECK_EQ(settings.config.duration, 1536);
  CHECK(!dsMidiHarmonizerSettingsDecode(decoded, bytes, sizeof(bytes) - 1));
}
