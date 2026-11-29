/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// DSC1 ordering is immutable. Stateful actions, per-pattern data, MIDI input,
// LFOs, virtual buses and generator settings belong to their own blocks.
#define DS_CORE_TRACK(base) (base)+0,(base)+1,(base)+2,(base)+3,(base)+4,(base)+5,(base)+6,(base)+7,(base)+8, \
  (base)+12,(base)+18,(base)+19,(base)+20,(base)+21,(base)+22,(base)+23,(base)+24
static const uint16_t dsCoreSettingsTargets[] = {
  1,2,3,9,16,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
  DS_CORE_TRACK(32), DS_CORE_TRACK(57), DS_CORE_TRACK(82),
  114,115,116,117,118,119,120,121,122,241,242,243
};
#undef DS_CORE_TRACK
static_assert(sizeof(dsCoreSettingsTargets) / sizeof(dsCoreSettingsTargets[0]) == DS_CORE_SETTINGS_COUNT,
              "core settings count must match DSC1");

// Validate independently of a parameter's current value. Cross-block resource
// checks and safe application remain the responsibility of the song owner.
static boolean dsCoreSettingsValueValid(DsEngine& engine, uint16_t target, double value) {
  byte* voice = NULL;
  if (dsEngineVoiceTarget(engine, target, voice))
    return value >= 1 && value <= DS_VOICE_SILENT && value == (int32_t)value;
  DsEngineNumberRef numeric;
  if (dsEngineNumberTarget(engine, target, numeric)) {
    if (!(value >= numeric.minimum && value <= numeric.maximum)) return false;
    return numeric.floatingValue || value == (int32_t)value;
  }
  byte maximum = 0;
  byte* number = NULL;
  bool* flag = NULL;
  return dsEngineOptionTarget(engine, target, maximum, number, flag) &&
    value >= 1 && value <= maximum && value == (int32_t)value;
}

static DsParamCall dsCoreSettingsReadValue(DsEngine& engine, uint16_t target, double& value) {
  byte* voice = NULL;
  if (dsEngineVoiceTarget(engine, target, voice)) { value = *voice; return DS_PARAM_READY; }
  return dsEngineParamGet(&engine, target, false, value);
}

boolean dsCoreSettingsValid(DsEngine& engine, const DsCoreSettings& settings) {
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i)
    if (!dsCoreSettingsValueValid(engine, dsCoreSettingsTargets[i], settings.values[i])) return false;
  return true;
}

// Capture in two passes. The caller must exclude concurrent engine edits.
boolean dsCoreSettingsCapture(DsEngine& engine, DsCoreSettings& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output))) return false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) {
    double value;
    if (dsCoreSettingsReadValue(engine, dsCoreSettingsTargets[i], value) != DS_PARAM_READY ||
        !dsCoreSettingsValueValid(engine, dsCoreSettingsTargets[i], value)) return false;
  }
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i)
    if (dsCoreSettingsReadValue(engine, dsCoreSettingsTargets[i], output.values[i]) != DS_PARAM_READY) return false;
  return true;
}

boolean dsCoreSettingsEncode(DsEngine& engine, const DsCoreSettings& settings, byte* output, size_t length) {
  if (!output || length != DS_CORE_SETTINGS_BYTES ||
      dsStoreOverlaps(&engine, sizeof(engine), output, length) ||
      dsStoreOverlaps(&settings, sizeof(settings), output, length) ||
      !dsCoreSettingsValid(engine, settings)) return false;
  memcpy(output, "DSC1", 4);
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) dsEventStorePutDouble(output + 4 + i * 8, settings.values[i]);
  return true;
}

// The input remains immutable across both passes. Invalid data never alters output.
boolean dsCoreSettingsDecode(DsEngine& engine, DsCoreSettings& output, const byte* input, size_t length) {
  if (!input || length != DS_CORE_SETTINGS_BYTES || memcmp(input, "DSC1", 4) ||
      dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output)) ||
      dsStoreOverlaps(&output, sizeof(output), input, length)) return false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) {
    double value;
    dsEventStoreGetDouble(input + 4 + i * 8, value);
    if (!dsCoreSettingsValueValid(engine, dsCoreSettingsTargets[i], value)) return false;
  }
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) dsEventStoreGetDouble(input + 4 + i * 8, output.values[i]);
  return true;
}
