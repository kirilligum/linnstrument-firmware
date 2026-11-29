/* LinnStrument Dreamsequence integration, GPL-3.0. See licenses/README.md. */

// No live musical state is written. The caller must pin the engine and the
// staged session through preparation and a subsequent atomic commit.
DsParamCall dsGeneratorPrepareReset(DsEngine& engine, const DsGeneratorSession& session,
    const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& result,
    boolean (*ownerCheck)(void*), void* ownerContext) {
  if (result.ready || dsStoreOverlaps(&result, sizeof(result), &engine, sizeof(engine)) ||
      dsStoreOverlaps(&result, sizeof(result), &session, sizeof(session)) ||
      dsStoreOverlaps(&result, sizeof(result), &guard, sizeof(guard)) ||
      session.status != DS_GEN_DONE || session.scope != DS_GEN_FULL ||
      !guard.initialized || session.staged.selectedTrack > 2 ||
      session.staged.selectedTrack != session.original.selectedTrack ||
      session.staged.scale < 1 || session.staged.scale > 9 ||
      session.staged.tonic < -12 || session.staged.tonic > 12 ||
      session.staged.sequence.length < 1 || session.staged.sequence.length > 16 ||
      session.staged.sequence.startMode < 1 || session.staged.sequence.startMode > 6 ||
      session.staged.sequence.resetMode < 1 || session.staged.sequence.resetMode > 5 ||
      engine.runtime.fault || engine.runtime.notes.panic || engine.runtime.lattice.fault ||
      engine.chord.activePattern > 3 || !dsGeneratorEngineMatches(engine, session.original, guard)) return DS_PARAM_ERROR;
  if (engine.runtime.lattice.pulsing) return DS_PARAM_BUSY;
  DsSeqTrack tracks[3]; DsSeqTransforms transforms[3];
  for (byte i = 0; i < 3; ++i) {
    memcpy(&tracks[i], &engine.tracks[i].sequence, sizeof(tracks[i]));
    memcpy(&transforms[i], &engine.tracks[i].transforms, sizeof(transforms[i]));
  }
  DsLattice lattice; DsArranger originalArranger;
  DsInternalClock clock; DsGeneratorSession originalSession;
  DsPreparedGeneratorReset next = {};
  uint16_t masks[8]; byte maskPresets[8];
  memcpy(&lattice, &engine.runtime.lattice, sizeof(lattice));
  memcpy(&clock, &engine.runtime.clock, sizeof(clock));
  memcpy(&originalArranger, &engine.arranger, sizeof(originalArranger));
  memcpy(&next.arranger, &originalArranger, sizeof(next.arranger));
  memcpy(&next.harmony, &engine.harmony, sizeof(next.harmony));
  memcpy(&originalSession, &session, sizeof(originalSession));
  memcpy(masks, engine.scaleMasks[session.staged.scale - 1], sizeof(masks));
  memcpy(maskPresets, engine.scaleMaskPresets[session.staged.scale - 1], sizeof(maskPresets));
  byte pattern = engine.chord.activePattern;
  DsCustomChordLookup lookup = engine.chordLookup; void* lookupContext = engine.chordLookupContext;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    const DsSprocket& part = lattice.parts[i];
    if (part.pulsePending || !part.division || part.division > 19008 || part.queuedDivision > 19008)
      return DS_PARAM_ERROR;
  }
  for (byte i = 0; i < 3; ++i) {
    DsSeqTrack scratch = tracks[i]; DsSeqTransforms transform = transforms[i];
    if (i == session.staged.selectedTrack) {
      byte active = scratch.cursor.activePattern;
      if (active > 3 || active != guard.sequencePattern) return DS_PARAM_ERROR;
      memcpy(scratch.rows[active], session.staged.sequence.rows, sizeof(scratch.rows[active]));
      scratch.lengths[active] = session.staged.sequence.length;
      scratch.cursor.startMode = session.staged.sequence.startMode;
      scratch.cursor.resetMode = session.staged.sequence.resetMode;
    }
    if (!dsSeqValid(scratch.cursor, scratch.lengths)) return DS_PARAM_ERROR;
    next.cursors[i] = scratch.cursor;
    dsSeqResetCursor(next.cursors[i]);
    if (next.cursors[i].activePattern != scratch.cursor.activePattern) {
      byte previous = scratch.cursor.activePattern;
      if (!dsSeqSyncTransforms(scratch, transform, next.cursors[i].activePattern,
          transform.patternRotation[previous], transform.loopRotation[previous], transform.shift[previous]))
        return DS_PARAM_ERROR;
    }
  }
  if (!dsArrangerRebuild(next.arranger, pattern + 1)) return DS_PARAM_ERROR;
  byte degree = session.staged.chordRows[0];
  if (!degree) degree = next.harmony.degree;
  if (degree < 1 || degree > 14) return DS_PARAM_ERROR;
  uint32_t intervals = 0;
  DsCustomChordStatus custom = lookup ? lookup(lookupContext, session.staged.scale, pattern, degree, 0, intervals) : DS_CUSTOM_DEFAULT;
  boolean ownerIntact = !ownerCheck || ownerCheck(ownerContext);
  boolean unchanged = !engine.runtime.fault && !engine.runtime.notes.panic && !engine.runtime.lattice.fault &&
    engine.chord.activePattern == pattern && engine.chordLookup == lookup && engine.chordLookupContext == lookupContext &&
    !memcmp(&engine.runtime.lattice, &lattice, sizeof(lattice)) && !memcmp(&engine.runtime.clock, &clock, sizeof(clock)) &&
    !memcmp(&engine.arranger, &originalArranger, sizeof(originalArranger)) &&
    !memcmp(&engine.harmony, &next.harmony, sizeof(next.harmony)) && !memcmp(&session, &originalSession, sizeof(session)) &&
    !memcmp(engine.scaleMasks[session.staged.scale - 1], masks, sizeof(masks)) &&
    !memcmp(engine.scaleMaskPresets[session.staged.scale - 1], maskPresets, sizeof(maskPresets)) &&
    dsGeneratorEngineMatches(engine, session.original, guard);
  for (byte i = 0; i < 3; ++i)
    if (memcmp(&engine.tracks[i].sequence, &tracks[i], sizeof(tracks[i])) ||
        memcmp(&engine.tracks[i].transforms, &transforms[i], sizeof(transforms[i]))) unchanged = false;
  if (!unchanged || !ownerIntact) return DS_PARAM_ERROR;
  if (custom == DS_CUSTOM_BUSY) return DS_PARAM_BUSY;
  if ((custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) || (intervals & 0xff000000u)) return DS_PARAM_ERROR;
  next.harmony.tonic = session.staged.tonic;
  if (!dsSetChord(next.harmony, session.staged.scale, degree, custom == DS_CUSTOM_PRESENT, intervals)) return DS_PARAM_ERROR;
  if (session.staged.scale != engine.harmony.scale) {
    memcpy(next.harmony.masks, masks, sizeof(next.harmony.masks));
    memcpy(next.harmony.maskPresets, maskPresets, sizeof(next.harmony.maskPresets));
  }
  next.chordPattern = pattern; next.ready = true;
  result = next;
  return DS_PARAM_READY;
}

// Internal-only variant. The transaction owns `scratch` and supplies an
// exact snapshot check, avoiding another copy of all reset inputs on the stack.
DsParamCall dsGeneratorPrepareResetPinned(DsEngine& engine, const DsGeneratorSession& session,
    const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& scratch,
    boolean (*snapshotCheck)(void*), void* snapshotContext) {
  if (!snapshotCheck || scratch.ready || dsStoreOverlaps(&scratch, sizeof(scratch), &engine, sizeof(engine)) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &session, sizeof(session)) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &guard, sizeof(guard)) ||
      session.status != DS_GEN_DONE || session.scope != DS_GEN_FULL || !guard.initialized ||
      session.staged.selectedTrack > 2 || session.staged.selectedTrack != session.original.selectedTrack ||
      session.staged.scale < 1 || session.staged.scale > 9 || session.staged.tonic < -12 || session.staged.tonic > 12 ||
      session.staged.sequence.length < 1 || session.staged.sequence.length > 16 ||
      session.staged.sequence.startMode < 1 || session.staged.sequence.startMode > 6 ||
      session.staged.sequence.resetMode < 1 || session.staged.sequence.resetMode > 5 ||
      engine.runtime.fault || engine.runtime.notes.panic || engine.runtime.lattice.fault ||
      engine.chord.activePattern > 3 || !snapshotCheck(snapshotContext) ||
      !dsGeneratorEngineMatches(engine, session.original, guard)) return DS_PARAM_ERROR;
  if (engine.runtime.lattice.pulsing) return DS_PARAM_BUSY;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    const DsSprocket& part = engine.runtime.lattice.parts[i];
    if (part.pulsePending || !part.division || part.division > 19008 || part.queuedDivision > 19008)
      return DS_PARAM_ERROR;
  }
  byte pattern = engine.chord.activePattern;
  for (byte i = 0; i < 3; ++i) {
    DsSeqTrack track = engine.tracks[i].sequence; DsSeqTransforms transform = engine.tracks[i].transforms;
    if (i == session.staged.selectedTrack) {
      byte active = track.cursor.activePattern;
      if (active > 3 || active != guard.sequencePattern) return DS_PARAM_ERROR;
      memcpy(track.rows[active], session.staged.sequence.rows, sizeof(track.rows[active]));
      track.lengths[active] = session.staged.sequence.length;
      track.cursor.startMode = session.staged.sequence.startMode;
      track.cursor.resetMode = session.staged.sequence.resetMode;
    }
    if (!dsSeqValid(track.cursor, track.lengths)) return DS_PARAM_ERROR;
    scratch.cursors[i] = track.cursor;
    dsSeqResetCursor(scratch.cursors[i]);
    if (scratch.cursors[i].activePattern != track.cursor.activePattern) {
      byte previous = track.cursor.activePattern;
      if (!dsSeqSyncTransforms(track, transform, scratch.cursors[i].activePattern,
          transform.patternRotation[previous], transform.loopRotation[previous], transform.shift[previous]))
        return DS_PARAM_ERROR;
    }
  }
  // Validate before invoking the lookup, but keep the original arranger intact
  // until the caller's post-lookup snapshot check has completed.
  for (byte i = 0; i < 64; ++i) if (scratch.arranger.raw[i] > 4) return DS_PARAM_ERROR;
  byte degree = session.staged.chordRows[0];
  if (!degree) degree = scratch.harmony.degree;
  if (degree < 1 || degree > 14) return DS_PARAM_ERROR;
  uint32_t intervals = 0;
  DsCustomChordStatus custom = engine.chordLookup ? engine.chordLookup(engine.chordLookupContext,
    session.staged.scale, pattern, degree, 0, intervals) : DS_CUSTOM_DEFAULT;
  if (!snapshotCheck(snapshotContext) || engine.runtime.fault || engine.runtime.notes.panic ||
      engine.runtime.lattice.fault || engine.runtime.lattice.pulsing ||
      !dsGeneratorEngineMatches(engine, session.original, guard)) return DS_PARAM_ERROR;
  if (custom == DS_CUSTOM_BUSY) return DS_PARAM_BUSY;
  if ((custom != DS_CUSTOM_DEFAULT && custom != DS_CUSTOM_PRESENT) || (intervals & 0xff000000u)) return DS_PARAM_ERROR;
  if (!dsArrangerRebuild(scratch.arranger, pattern + 1)) return DS_PARAM_ERROR;
  scratch.harmony.tonic = session.staged.tonic;
  if (!dsSetChord(scratch.harmony, session.staged.scale, degree, custom == DS_CUSTOM_PRESENT, intervals))
    return DS_PARAM_ERROR;
  if (session.staged.scale != engine.harmony.scale) {
    memcpy(scratch.harmony.masks, engine.scaleMasks[session.staged.scale - 1], sizeof(scratch.harmony.masks));
    memcpy(scratch.harmony.maskPresets, engine.scaleMaskPresets[session.staged.scale - 1], sizeof(scratch.harmony.maskPresets));
  }
  scratch.chordPattern = pattern; scratch.ready = true;
  return DS_PARAM_READY;
}

// Caller must not yield or invoke an external callback after preparing this
// plan. All validation precedes writes; the following cursor operations are
// the same deterministic operations just validated on private scratch.
DsParamCall dsGeneratorCommitPreparedReset(DsEngine& engine, const DsGeneratorSession& session,
    const DsGeneratorEngineGuard& guard, DsPreparedGeneratorReset& plan) {
  if (!plan.ready || dsStoreOverlaps(&plan, sizeof(plan), &engine, sizeof(engine)) ||
      dsStoreOverlaps(&plan, sizeof(plan), &session, sizeof(session)) ||
      dsStoreOverlaps(&plan, sizeof(plan), &guard, sizeof(guard)) ||
      session.status != DS_GEN_DONE || session.scope != DS_GEN_FULL ||
      plan.harmony.rawCount > 24 || plan.harmony.denseCount > 24 || plan.harmony.extendedCount > 47 ||
      plan.chordPattern != engine.chord.activePattern || engine.runtime.fault ||
      engine.runtime.notes.panic || engine.runtime.lattice.fault ||
      !dsGeneratorEngineMatches(engine, session.staged, guard) ||
      plan.harmony.scale != session.staged.scale || plan.harmony.tonic != session.staged.tonic ||
      plan.harmony.degree != (session.staged.chordRows[0] ? session.staged.chordRows[0] : engine.harmony.degree))
    return DS_PARAM_ERROR;
  if (engine.runtime.lattice.pulsing) return DS_PARAM_BUSY;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    const DsSprocket& part = engine.runtime.lattice.parts[i];
    if (part.pulsePending || !part.division || part.division > 19008 || part.queuedDivision > 19008)
      return DS_PARAM_ERROR;
  }
  DsArranger arranger = engine.arranger;
  if (!dsArrangerRebuild(arranger, engine.chord.activePattern + 1) ||
      memcmp(&arranger, &plan.arranger, sizeof(arranger))) return DS_PARAM_ERROR;
  for (byte i = 0; i < 3; ++i) {
    DsSeqTrack scratch = engine.tracks[i].sequence;
    DsSeqTransforms transforms = engine.tracks[i].transforms;
    if (!dsSeqValid(scratch.cursor, scratch.lengths)) return DS_PARAM_ERROR;
    DsSeqCursor cursor = scratch.cursor;
    dsSeqResetCursor(cursor);
    if (memcmp(&cursor, &plan.cursors[i], sizeof(cursor))) return DS_PARAM_ERROR;
    if (cursor.activePattern != scratch.cursor.activePattern) {
      byte previous = scratch.cursor.activePattern;
      if (!dsSeqSyncTransforms(scratch, transforms, cursor.activePattern,
          transforms.patternRotation[previous], transforms.loopRotation[previous], transforms.shift[previous]))
        return DS_PARAM_ERROR;
    }
  }
  for (byte i = 0; i < 3; ++i)
    if (!dsEngineSeqCommitCursor(engine.tracks[i], plan.cursors[i])) return DS_PARAM_ERROR;
  engine.arranger = plan.arranger;
  engine.chord.queuedPattern = 255;
  engine.chord.position = 0;
  engine.chord.lastPattern = engine.chord.activePattern;
  engine.chord.lastStep = 0;
  engine.chord.hasCurrentChord = true;
  engine.harmony = plan.harmony;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    DsSprocket& part = engine.runtime.lattice.parts[i];
    if (part.queuedDivision) part.division = part.queuedDivision;
    part.queuedDivision = 0; part.phase = part.division; part.downbeat = false;
  }
  engine.runtime.lattice.transport = 0;
  plan.ready = false;
  return DS_PARAM_READY;
}
