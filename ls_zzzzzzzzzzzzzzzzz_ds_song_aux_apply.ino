/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Applies masks, the MIDI harmonizer, internal CV source and generator config
// to a stopped, quarantined candidate after core settings have been applied.
// It does not start the engine, trigger a generator or emit MIDI.
boolean dsSongAuxApply(DsSongInspectTask& inspection, DsEngine& candidate, boolean quarantined) {
  if (!dsSongCandidateGuard(inspection, candidate, quarantined) || !candidate.generator ||
      !candidate.generator->bound || !candidate.generator->song) return false;
  const void* objects[] = {&inspection, &candidate, inspection.image, inspection.scratch, inspection.lease, inspection.lease->snapshot};
  const size_t sizes[] = {sizeof(inspection), sizeof(candidate), sizeof(*inspection.image), sizeof(*inspection.scratch),
    sizeof(*inspection.lease), sizeof(*inspection.lease->snapshot)};
  if (dsStoreOverlaps(candidate.generator, sizeof(*candidate.generator), candidate.generator->song, sizeof(*candidate.generator->song))) return false;
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(candidate.generator, sizeof(*candidate.generator), objects[i], sizes[i]) ||
        dsStoreOverlaps(candidate.generator->song, sizeof(*candidate.generator->song), objects[i], sizes[i])) return false;
  return dsSongApplyAux(candidate, *inspection.image, *inspection.scratch);
}

boolean dsSongApplyAux(DsEngine& candidate, const DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (!dsMaskBankValidate(image.masks, sizeof(image.masks)) ||
      !dsCoreSettingsDecode(candidate, scratch.core, image.core, sizeof(image.core))) return false;
  // Dependent duration and harmony configuration requires all core values.
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) {
    double value;
    if (dsCoreSettingsReadValue(candidate, dsCoreSettingsTargets[i], value) != DS_PARAM_READY ||
        value != scratch.core.values[i]) return false;
  }
  DsMidiHarmonizerSettings midi;
  DsCvSourceSettings cv;
  DsGeneratorSettings generator;
  DsNativeSettings native;
  if (!dsMidiHarmonizerSettingsDecode(midi, image.midi, sizeof(image.midi)) ||
      !dsCvSourceSettingsDecode(cv, image.cv, sizeof(image.cv)) ||
      !dsCvSourceSettingsCompatible(cv, scratch.core) ||
      !dsGeneratorSettingsDecode(generator, image.generator, sizeof(image.generator)) ||
      !dsNativeSettingsDecode(native, image.native, sizeof(image.native)) ||
      !dsNativeSettingsMatchMidi(native, midi) || native.selectedTrack != generator.selectedTrack ||
      (midi.voice > 1 && midi.voice < DS_VOICE_SILENT &&
       (!candidate.virtualCv || candidate.virtualCv->owner != &candidate || !candidate.virtualNotes)) ||
      !dsCvSourceSettingsDurationValid(cv, candidate.cvDivisionIndex, candidate.cvDurationIndex)) return false;
  if (!dsMaskBankDecode(candidate, image.masks, sizeof(image.masks))) return false;
  candidate.midiHarmonizer = midi.config;
  candidate.midiVoice = midi.voice;
  candidate.midiDurationIndex = midi.durationIndex;
  candidate.midiInputPort = midi.inputPort;
  candidate.cvCenter = cv.center;
  candidate.cvAmplitude = cv.amplitude;
  candidate.cvSource = cv.source;
  candidate.cvHarmonizer.config.duration = cv.duration;
  candidate.cvHarmonizer.config.enabled = cv.enabled;
  candidate.cvHarmonizer.hasPrevious = false;
  candidate.generator->song->chordAlgorithm = generator.chordAlgorithm;
  candidate.generator->song->sequenceAlgorithm = generator.sequenceAlgorithm;
  candidate.generator->song->previousThird = generator.previousThird;
  candidate.selectedTrack = generator.selectedTrack;
  byte modes[4]; memcpy(modes, candidate.crowOutputMode, sizeof(modes));
  if (!dsEngineReconcileCrowVoices(candidate, modes)) return false;
  return true;
}
