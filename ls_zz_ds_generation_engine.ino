/* LinnStrument Dreamsequence integration, GPL-3.0. See licenses/README.md. */

boolean dsGeneratorDurationTicks(byte duration, byte division, uint16_t& ticks) {
  return dsDivisionLookup(duration ? duration : division, ticks);
}

DsParamCall dsGeneratorResetPattern(DsEngine& engine) {
  DsLattice& lattice = engine.runtime.lattice;
  if (engine.runtime.fault || engine.runtime.notes.panic || lattice.fault) return DS_PARAM_ERROR;
  if (lattice.pulsing) return DS_PARAM_BUSY;
  if (engine.chord.activePattern > 3) return DS_PARAM_ERROR;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    const DsSprocket& part = lattice.parts[i];
    if (part.pulsePending || !part.division || part.division > 19008 || part.queuedDivision > 19008)
      return DS_PARAM_ERROR;
  }
  DsSeqCursor cursors[3];
  for (byte i = 0; i < 3; ++i) {
    DsEngineTrack& track = engine.tracks[i];
    if (!dsSeqValid(track.sequence.cursor, track.sequence.lengths)) return DS_PARAM_ERROR;
    cursors[i] = track.sequence.cursor;
    dsSeqResetCursor(cursors[i]);
    if (cursors[i].activePattern != track.sequence.cursor.activePattern) {
      DsSeqTrack scratch = track.sequence;
      DsSeqTransforms transforms = track.transforms;
      byte previous = track.sequence.cursor.activePattern;
      if (!dsSeqSyncTransforms(scratch, transforms, cursors[i].activePattern,
          transforms.patternRotation[previous], transforms.loopRotation[previous], transforms.shift[previous]))
        return DS_PARAM_ERROR;
    }
  }
  DsArranger arranger = engine.arranger;
  if (!dsArrangerRebuild(arranger, engine.chord.activePattern + 1)) return DS_PARAM_ERROR;
  byte degree = engine.chord.steps[engine.chord.activePattern][0];
  if (!degree) degree = engine.harmony.degree;
  if (degree < 1 || degree > 14) return DS_PARAM_ERROR;
  uint32_t intervals = 0;
  DsCustomChordStatus custom = engine.chordLookup ? engine.chordLookup(engine.chordLookupContext,
    engine.harmony.scale, engine.chord.activePattern, degree, 0, intervals) : DS_CUSTOM_DEFAULT;
  if (engine.runtime.fault || engine.runtime.notes.panic || lattice.fault || lattice.pulsing) return DS_PARAM_ERROR;
  if (custom == DS_CUSTOM_BUSY) return DS_PARAM_BUSY;
  if ((custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) || (intervals & 0xff000000u)) return DS_PARAM_ERROR;
  DsNoteMapContext harmony = engine.harmony;
  if (!dsSetChord(harmony, harmony.scale, degree, custom == DS_CUSTOM_PRESENT, intervals)) return DS_PARAM_ERROR;
  for (byte i = 0; i < 3; ++i) if (!dsEngineSeqCommitCursor(engine.tracks[i], cursors[i])) return DS_PARAM_ERROR;
  engine.arranger = arranger;
  engine.chord.queuedPattern = 255;
  engine.chord.position = 0;
  engine.chord.lastPattern = engine.chord.activePattern;
  engine.chord.lastStep = 0;
  engine.chord.hasCurrentChord = true;
  engine.harmony = harmony;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    DsSprocket& part = lattice.parts[i];
    if (part.queuedDivision) part.division = part.queuedDivision;
    part.queuedDivision = 0;
    part.phase = part.division;
    part.downbeat = false;
  }
  lattice.transport = 0;
  return DS_PARAM_READY;
}

boolean dsGeneratorEngineCapture(const DsEngine& engine, DsGeneratorSong& song) {
  if (song.selectedTrack > 2 || engine.chord.activePattern > 3) return false;
  const DsEngineTrack& track = engine.tracks[song.selectedTrack];
  byte chordPattern = engine.chord.activePattern;
  byte sequencePattern = track.sequence.cursor.activePattern;
  if (sequencePattern > 3) return false;
  const DsSprocket& chordClock = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  const DsSprocket& seqClock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + song.selectedTrack];
  const DsSprocket& firstClock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1];
  byte chordDivision = dsDivisionIndex(chordClock.queuedDivision ? chordClock.queuedDivision : chordClock.division);
  byte seqDivision = dsDivisionIndex(seqClock.queuedDivision ? seqClock.queuedDivision : seqClock.division);
  byte firstDivision = dsDivisionIndex(firstClock.queuedDivision ? firstClock.queuedDivision : firstClock.division);
  if (!chordDivision || !seqDivision || !firstDivision) return false;
  song.tempo = engine.runtime.clock.tempo;
  song.scale = engine.harmony.scale;
  song.tonic = engine.harmony.tonic;
  song.chordOctave = engine.chord.octave;
  song.chordLength = engine.chord.lengths[chordPattern];
  song.chordDivision = chordDivision;
  song.chordDuration = engine.chord.durationIndex;
  song.firstTrackDivision = firstDivision;
  memcpy(song.chordRows, engine.chord.steps[chordPattern], sizeof(song.chordRows));
  song.sequence.length = track.sequence.lengths[sequencePattern];
  song.sequence.division = seqDivision;
  song.sequence.duration = track.durationIndex;
  song.sequence.noteMap = track.sequence.noteMap;
  song.sequence.poolMode = track.sequence.poolMode;
  song.sequence.startMode = track.sequence.cursor.startMode;
  song.sequence.resetMode = track.sequence.cursor.resetMode;
  song.sequence.octave = track.sequence.octave;
  memcpy(song.sequence.rows, track.sequence.rows[sequencePattern], sizeof(song.sequence.rows));
  return true;
}

boolean dsGeneratorSongEqual(const DsGeneratorSong& a, const DsGeneratorSong& b) {
  return a.tempo == b.tempo && a.scale == b.scale && a.tonic == b.tonic && a.chordOctave == b.chordOctave &&
    a.chordLength == b.chordLength && a.chordDivision == b.chordDivision && a.chordDuration == b.chordDuration &&
    a.chordAlgorithm == b.chordAlgorithm && a.sequenceAlgorithm == b.sequenceAlgorithm &&
    a.selectedTrack == b.selectedTrack && a.firstTrackDivision == b.firstTrackDivision &&
    a.previousThird == b.previousThird && a.internalClock == b.internalClock &&
    a.sequence.length == b.sequence.length && a.sequence.division == b.sequence.division &&
    a.sequence.duration == b.sequence.duration && a.sequence.noteMap == b.sequence.noteMap &&
    a.sequence.poolMode == b.sequence.poolMode && a.sequence.startMode == b.sequence.startMode &&
    a.sequence.resetMode == b.sequence.resetMode && a.sequence.octave == b.sequence.octave &&
    a.sequence.algorithm == b.sequence.algorithm &&
    memcmp(a.chordRows, b.chordRows, sizeof(a.chordRows)) == 0 &&
    memcmp(a.sequence.rows, b.sequence.rows, sizeof(a.sequence.rows)) == 0;
}

boolean dsGeneratorEngineMatches(const DsEngine& engine, const DsGeneratorSong& song,
                                  const DsGeneratorEngineGuard& guard) {
  if (!guard.initialized || song.selectedTrack > 2 || guard.chordPattern > 3 || guard.sequencePattern > 3 ||
      engine.chord.activePattern != guard.chordPattern ||
      engine.tracks[song.selectedTrack].sequence.cursor.activePattern != guard.sequencePattern) return false;
  const DsEngineTrack& track = engine.tracks[song.selectedTrack];
  const DsSprocket& chordClock = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  const DsSprocket& seqClock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + song.selectedTrack];
  const DsSprocket& firstClock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1];
  uint16_t chordDivision, chordDuration, seqDivision, seqDuration, firstDivision;
  if (!dsDivisionLookup(song.chordDivision, chordDivision) ||
      !dsGeneratorDurationTicks(song.chordDuration, song.chordDivision, chordDuration) ||
      !dsDivisionLookup(song.sequence.division, seqDivision) ||
      !dsGeneratorDurationTicks(song.sequence.duration, song.sequence.division, seqDuration) ||
      !dsDivisionLookup(song.firstTrackDivision, firstDivision)) return false;
  return engine.runtime.clock.tempo == song.tempo && engine.harmony.scale == song.scale &&
    engine.harmony.tonic == song.tonic && engine.chord.octave == song.chordOctave &&
    engine.chord.lengths[guard.chordPattern] == song.chordLength && engine.chord.duration == chordDuration &&
    engine.chord.durationIndex == song.chordDuration &&
    (chordClock.queuedDivision ? chordClock.queuedDivision : chordClock.division) == chordDivision &&
    track.sequence.lengths[guard.sequencePattern] == song.sequence.length && track.duration == seqDuration &&
    track.durationIndex == song.sequence.duration &&
    track.sequence.noteMap == song.sequence.noteMap && track.sequence.poolMode == song.sequence.poolMode &&
    track.sequence.cursor.startMode == song.sequence.startMode && track.sequence.cursor.resetMode == song.sequence.resetMode &&
    track.sequence.octave == song.sequence.octave &&
    (seqClock.queuedDivision ? seqClock.queuedDivision : seqClock.division) == seqDivision &&
    (firstClock.queuedDivision ? firstClock.queuedDivision : firstClock.division) == firstDivision &&
    memcmp(engine.chord.steps[guard.chordPattern], song.chordRows, sizeof(song.chordRows)) == 0 &&
    memcmp(track.sequence.rows[guard.sequencePattern], song.sequence.rows, sizeof(song.sequence.rows)) == 0;
}

boolean dsGeneratorEngineGuardInit(const DsEngine& engine, const DsGeneratorSession& session,
                                    DsGeneratorEngineGuard& guard) {
  if (session.status != DS_GEN_BUSY || session.original.selectedTrack > 2) return false;
  DsGeneratorEngineGuard next = {engine.chord.activePattern,
    engine.tracks[session.original.selectedTrack].sequence.cursor.activePattern, true};
  if (!dsGeneratorEngineMatches(engine, session.original, next)) return false;
  guard = next;
  return true;
}

static __attribute__((noinline)) DsGeneratorApplyResult dsGeneratorEngineApplyTransactionScratch(
    DsEngine& engine, DsGeneratorSong& songState, const DsGeneratorSession& session,
    const DsGeneratorEngineGuard& guard, uint32_t now, uint16_t maxBacklog,
    boolean (*check)(void*), void* checkContext, DsParamCall (*prepare)(void*), void* prepareContext,
    DsNoteMapContext& harmony, DsNoteMapContext* harmonySnapshot) {
  if (session.status != DS_GEN_DONE || !guard.initialized || engine.runtime.fault ||
      engine.runtime.notes.panic || engine.runtime.lattice.fault) return DS_GEN_APPLY_INVALID;
  if (!dsGeneratorSongEqual(songState, session.original) || !dsGeneratorEngineMatches(engine, session.original, guard)) return DS_GEN_CONFLICT;
  const DsGeneratorSong& song = session.staged;
#ifdef DS_EXPERIMENTAL_ORDERED_RUNTIME
  DsAsyncRuntime* timedTask = engine.asyncEngine && engine.asyncEngine->runtime.timelineOwned ?
    &engine.asyncEngine->runtime : NULL;
  if (timedTask && (timedTask->runtime != &engine.runtime || !timedTask->timelineClock ||
      timedTask->timelineClock->clock != &engine.runtime.clock || timedTask->servicing ||
      timedTask->continuation.active || timedTask->timelineClock->pending > 1 ||
      timedTask->timelineClock->tempoPending || now != engine.runtime.clock.lastMicros))
    return DS_GEN_APPLY_INVALID;
#else
  DsAsyncRuntime* const timedTask = NULL;
#endif
  if (song.selectedTrack != session.original.selectedTrack || song.scale < 1 || song.scale > 9 ||
      song.tonic < -12 || song.tonic > 12 || song.chordLength < 1 || song.chordLength > 16 ||
      song.chordOctave < -4 || song.chordOctave > 4 || song.sequence.length < 1 || song.sequence.length > 16 ||
      song.sequence.noteMap < 1 || song.sequence.noteMap > 25 || song.sequence.poolMode < 1 || song.sequence.poolMode > 4 ||
      song.sequence.startMode < 1 || song.sequence.startMode > 6 || song.sequence.resetMode < 1 || song.sequence.resetMode > 5 ||
      song.sequence.octave < -4 || song.sequence.octave > 4 || !(song.tempo >= 1 && song.tempo <= 300) ||
      (!song.internalClock && song.tempo != session.original.tempo)) return DS_GEN_APPLY_INVALID;
  for (byte i = 0; i < 16; ++i) if (song.chordRows[i] > 14 || song.sequence.rows[i] & 0xf000u) return DS_GEN_APPLY_INVALID;
  uint16_t chordDivision, chordDuration, seqDivision, seqDuration;
  if (!dsDivisionLookup(song.chordDivision, chordDivision) ||
      !dsGeneratorDurationTicks(song.chordDuration, song.chordDivision, chordDuration) ||
      !dsDivisionLookup(song.sequence.division, seqDivision) ||
      !dsGeneratorDurationTicks(song.sequence.duration, song.sequence.division, seqDuration)) return DS_GEN_APPLY_INVALID;
  DsInternalClock clock = engine.runtime.clock;
  if (song.tempo != session.original.tempo && !dsInternalClockSetTempo(clock, now, song.tempo, maxBacklog)) return DS_GEN_APPLY_INVALID;
  DsSprocket chordClock = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  DsSprocket seqClock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + song.selectedTrack];
  if (song.chordDivision != session.original.chordDivision && !dsSprocketQueueDivision(chordClock, chordDivision)) return DS_GEN_APPLY_INVALID;
  if (song.sequence.division != session.original.sequence.division && !dsSprocketQueueDivision(seqClock, seqDivision)) return DS_GEN_APPLY_INVALID;
  harmony = engine.harmony;
  if (song.scale != harmony.scale) {
    DsParamCall result = dsEnginePrepareScale(engine, song.scale, harmony);
    if (result == DS_PARAM_BUSY) return DS_GEN_APPLY_BUSY;
    if (result != DS_PARAM_READY) return DS_GEN_APPLY_INVALID;
  }
  // A lookup above can re-enter the instrument. A guarded owner revalidates
  // itself and its snapshot before any clock or song state is published.
  if (check && (!check(checkContext) || engine.runtime.fault || engine.runtime.notes.panic ||
      engine.runtime.lattice.fault || !dsGeneratorSongEqual(songState, session.original) ||
      !dsGeneratorEngineMatches(engine, session.original, guard))) return DS_GEN_APPLY_INVALID;
  if (prepare) {
    if (harmonySnapshot) *harmonySnapshot = harmony;
    DsParamCall prepared = prepare(prepareContext);
    if (prepared == DS_PARAM_BUSY) return DS_GEN_APPLY_BUSY;
    if (prepared != DS_PARAM_READY || (harmonySnapshot && memcmp(&harmony, harmonySnapshot, sizeof(harmony))) ||
        (check && !check(checkContext)) || engine.runtime.fault ||
        engine.runtime.notes.panic || engine.runtime.lattice.fault ||
        !dsGeneratorSongEqual(songState, session.original) ||
        !dsGeneratorEngineMatches(engine, session.original, guard)) return DS_GEN_APPLY_INVALID;
  }
  // All other validation is complete. Publish a tempo change through the
  // clock owner immediately before committing the rest of the staged song.
  if (timedTask && song.tempo != session.original.tempo) {
    DsTimedClock& owner = *timedTask->timelineClock;
    if (owner.pending) {
      boolean available = false;
      uint32_t timestamp = 0;
      uint64_t token = 0;
      if (dsTimedClockPeek(owner, available, timestamp, token) != DS_TIMED_CLOCK_READY ||
          !available || timestamp != now ||
          dsTimedClockSetTempoAtHeldPulse(owner, token, timestamp, song.tempo) != DS_TIMED_CLOCK_READY)
        return DS_GEN_APPLY_INVALID;
    }
    else if (dsTimedClockSetTempo(owner, now, song.tempo) != DS_TIMED_CLOCK_READY)
      return DS_GEN_APPLY_INVALID;
  }
  harmony.tonic = song.tonic;
  DsEngineTrack& track = engine.tracks[song.selectedTrack];
  memcpy(engine.chord.steps[guard.chordPattern], song.chordRows, sizeof(song.chordRows));
  engine.chord.lengths[guard.chordPattern] = song.chordLength;
  engine.chord.octave = song.chordOctave;
  engine.chord.duration = chordDuration;
  engine.chord.durationIndex = song.chordDuration;
  memcpy(track.sequence.rows[guard.sequencePattern], song.sequence.rows, sizeof(song.sequence.rows));
  track.sequence.lengths[guard.sequencePattern] = song.sequence.length;
  track.sequence.noteMap = song.sequence.noteMap;
  track.sequence.poolMode = song.sequence.poolMode;
  track.sequence.cursor.startMode = song.sequence.startMode;
  track.sequence.cursor.resetMode = song.sequence.resetMode;
  track.sequence.octave = song.sequence.octave;
  track.duration = seqDuration;
  track.durationIndex = song.sequence.duration;
  engine.harmony = harmony;
  if (!timedTask) engine.runtime.clock = clock;
  engine.runtime.lattice.parts[DS_LATTICE_CHORD] = chordClock;
  engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + song.selectedTrack] = seqClock;
  songState = song;
  return DS_GEN_APPLIED;
}

__attribute__((noinline)) DsGeneratorApplyResult dsGeneratorEngineApplyTransaction(DsEngine& engine, DsGeneratorSong& songState,
    const DsGeneratorSession& session, const DsGeneratorEngineGuard& guard, uint32_t now,
    uint16_t maxBacklog, boolean (*check)(void*), void* checkContext,
    DsParamCall (*prepare)(void*), void* prepareContext) {
  DsNoteMapContext harmony;
  return dsGeneratorEngineApplyTransactionScratch(engine, songState, session, guard, now, maxBacklog,
    check, checkContext, prepare, prepareContext, harmony, NULL);
}

DsGeneratorApplyResult dsGeneratorEngineApplyTransactionBorrowed(DsEngine& engine, DsGeneratorSong& songState,
    const DsGeneratorSession& session, const DsGeneratorEngineGuard& guard, uint32_t now,
    uint16_t maxBacklog, boolean (*check)(void*), void* checkContext,
    DsParamCall (*prepare)(void*), void* prepareContext, DsGenerationHarmonyScratch& scratch) {
  if (dsStoreOverlaps(&scratch, sizeof(scratch), &engine, sizeof(engine)) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &songState, sizeof(songState)) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &session, sizeof(session)) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &guard, sizeof(guard))) return DS_GEN_APPLY_INVALID;
  return dsGeneratorEngineApplyTransactionScratch(engine, songState, session, guard, now, maxBacklog,
    check, checkContext, prepare, prepareContext, scratch.prepared, &scratch.verified);
}

DsGeneratorApplyResult dsGeneratorEngineApplyChecked(DsEngine& engine, DsGeneratorSong& songState, const DsGeneratorSession& session,
    const DsGeneratorEngineGuard& guard, uint32_t now, uint16_t maxBacklog,
    boolean (*check)(void*), void* checkContext) {
  return dsGeneratorEngineApplyTransaction(engine, songState, session, guard, now, maxBacklog,
    check, checkContext, NULL, NULL);
}

DsGeneratorApplyResult dsGeneratorEngineApply(DsEngine& engine, DsGeneratorSong& songState, const DsGeneratorSession& session,
                                               const DsGeneratorEngineGuard& guard, uint32_t now,
                                               uint16_t maxBacklog) {
  return dsGeneratorEngineApplyChecked(engine, songState, session, guard, now, maxBacklog, NULL, NULL);
}
