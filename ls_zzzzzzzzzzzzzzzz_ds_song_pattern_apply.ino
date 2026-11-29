/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Applies DSP1 and native settings only to a fresh, exclusively owned and quarantined
// candidate. Persisted rows already include their transform histories, so
// selecting a saved pattern must not rotate or shift them a second time.
boolean dsSongApplyPatterns(DsEngine& candidate, const DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (!dsPatternBankDecode(scratch.pattern, image.pattern, sizeof(image.pattern))) return false;
  DsNativeSettings native;
  uint16_t ticks;
  if (!dsNativeSettingsDecode(native, image.native, sizeof(image.native)) ||
      !dsNativeSettingsTicks(native, ticks)) return false;
  DsPatternBank& bank = scratch.pattern;
  for (byte i = 0; i < 3; ++i) {
    DsSeqCursor cursor = candidate.tracks[i].sequence.cursor;
    cursor.activePattern = native.sequencePattern[i];
    cursor.queuedPattern = 255;
    cursor.position = 0;
    cursor.playing = false;
    if (!dsSeqValid(cursor, bank.sequenceLengths[i])) return false;
  }
  DsArranger arranger;
  dsArrangerInit(arranger);
  memcpy(arranger.raw, bank.arranger, sizeof(arranger.raw));
  arranger.loop = bank.arrangerLoop;
  if (!dsArrangerRebuild(arranger, native.chordPattern + 1)) return false;
  if (candidate.asyncEngine) {
    if (candidate.asyncEngine->engine != &candidate ||
        !dsAsyncEngineSetMidiClockOutput(*candidate.asyncEngine, native.midiClockOutput)) return false;
  }
  else candidate.midiClockOutput = native.midiClockOutput;
  memcpy(candidate.crowOutputMode, native.crowOutputMode, sizeof(candidate.crowOutputMode));
  if (dsEngineParamSet(&candidate, DS_TARGET_CROW_CLOCK_DIVISION, false, native.crowClockIndex) != DS_PARAM_READY)
    return false;
  memcpy(candidate.chord.steps, bank.chord, sizeof(bank.chord));
  memcpy(candidate.chord.lengths, bank.chordLengths, sizeof(bank.chordLengths));
  candidate.chord.activePattern = native.chordPattern;
  candidate.chord.queuedPattern = 255;
  candidate.chord.position = 0;
  for (byte i = 0; i < 3; ++i) {
    DsEngineTrack& track = candidate.tracks[i];
    memcpy(track.sequence.rows, bank.sequence[i], sizeof(bank.sequence[i]));
    memcpy(track.sequence.lengths, bank.sequenceLengths[i], sizeof(bank.sequenceLengths[i]));
    track.transforms = bank.transforms[i];
    track.sequence.cursor.activePattern = native.sequencePattern[i];
    track.sequence.cursor.queuedPattern = 255;
    track.sequence.cursor.position = 0;
    track.sequence.cursor.playing = false;
  }
  candidate.arranger = arranger;
  candidate.arrangerEnabled = native.arrangerEnabled;
  candidate.arrangementEnded = false;
  candidate.selectedTrack = native.selectedTrack;
  candidate.dedupeIndex = native.dedupeIndex;
  candidate.dedupeTicks = ticks;
  candidate.midiHarmonizer.dedupeTicks = ticks;
  candidate.cvHarmonizer.config.dedupeTicks = ticks;
  return true;
}

boolean dsSongPatternApply(DsSongInspectTask& inspection, DsEngine& candidate, boolean quarantined) {
  return dsSongCandidateGuard(inspection, candidate, quarantined) &&
    dsSongApplyPatterns(candidate, *inspection.image, *inspection.scratch);
}
