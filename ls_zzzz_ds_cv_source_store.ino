/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsCvSourceSettingsValid(const DsCvSourceSettings& settings) {
  return settings.source <= 4 && settings.duration >= 1 && settings.duration <= 1536 &&
    settings.amplitude >= 0 && (int64_t)settings.center - settings.amplitude >= INT32_MIN &&
    (int64_t)settings.center + settings.amplitude <= INT32_MAX;
}

// A manual trigger with step duration retains its previous valid duration.
static boolean dsCvSourceSettingsDurationValid(const DsCvSourceSettings& settings, byte division, byte duration) {
  if (division > 57 || duration > 57) return false;
  if (!duration && !division) return true;
  uint16_t ticks;
  return dsDivisionLookup(duration ? duration : division, ticks) && settings.duration == ticks;
}

boolean dsCvSourceSettingsCompatible(const DsCvSourceSettings& settings, const DsCoreSettings& core) {
  if (!dsCvSourceSettingsValid(settings)) return false;
  double division = -1, duration = -1;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) {
    if (dsCoreSettingsTargets[i] == DS_TARGET_CV_DIVISION) division = core.values[i];
    if (dsCoreSettingsTargets[i] == DS_TARGET_CV_DURATION) duration = core.values[i];
  }
  if (!(division >= 0 && division <= 57 && duration >= 0 && duration <= 57) ||
      division != (int)division || duration != (int)duration) return false;
  return dsCvSourceSettingsDurationValid(settings, division, duration);
}

boolean dsCvSourceSettingsCapture(const DsEngine& engine, DsCvSourceSettings& output) {
  if (dsStoreOverlaps(&engine, sizeof(engine), &output, sizeof(output))) return false;
  DsCvSourceSettings next = {engine.cvCenter, engine.cvAmplitude, engine.cvHarmonizer.config.duration,
                             engine.cvSource, engine.cvHarmonizer.config.enabled};
  if (!dsCvSourceSettingsValid(next) ||
      !dsCvSourceSettingsDurationValid(next, engine.cvDivisionIndex, engine.cvDurationIndex)) return false;
  output = next;
  return true;
}

boolean dsCvSourceSettingsEncode(const DsCvSourceSettings& settings, byte* output, size_t length) {
  if (!output || length != DS_CV_SOURCE_CONFIG_BYTES ||
      dsStoreOverlaps(&settings, sizeof(settings), output, length) ||
      !dsCvSourceSettingsValid(settings)) return false;
  memcpy(output, "DSH1", 4);
  dsStorePut32(output + 4, (uint32_t)settings.center);
  dsStorePut32(output + 8, (uint32_t)settings.amplitude);
  output[12] = settings.duration;
  output[13] = settings.duration >> 8;
  output[14] = settings.source;
  output[15] = settings.enabled;
  return true;
}

static int32_t dsCvSourceSettingsSigned(uint32_t value) {
  return value <= INT32_MAX ? (int32_t)value : (int64_t)value - 4294967296LL;
}

boolean dsCvSourceSettingsDecode(DsCvSourceSettings& output, const byte* input, size_t length) {
  if (!input || length != DS_CV_SOURCE_CONFIG_BYTES || memcmp(input, "DSH1", 4) || input[15] > 1 ||
      dsStoreOverlaps(&output, sizeof(output), input, length)) return false;
  DsCvSourceSettings next = {dsCvSourceSettingsSigned(dsStoreGet32(input + 4)),
    dsCvSourceSettingsSigned(dsStoreGet32(input + 8)),
    (uint16_t)(input[12] | ((uint16_t)input[13] << 8)), input[14], input[15] != 0};
  if (!dsCvSourceSettingsValid(next)) return false;
  output = next;
  return true;
}
