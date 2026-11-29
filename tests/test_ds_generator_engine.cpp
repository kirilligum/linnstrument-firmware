/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static byte dsGenEngineDraw(void* context, byte maximum) { return dsGeneratorRandomDraw(context, maximum); }

static bool dsGenEngineSetup(DsEngine& engine, DsGeneratorSong& song, DsGeneratorRandom& random) {
  const uint16_t divisions[] = {1, 12, 48, 24, 96, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  if (!dsGeneratorRandomInit(random, 1) || !dsEngineInit(engine, 0, 120, divisions, swings, dsGenEngineDraw, &random)) return false;
  if (dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 15) != DS_PARAM_READY ||
      dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 8) != DS_PARAM_READY) return false;
  song = {};
  song.tempo = 120; song.scale = 1; song.tonic = 0; song.chordOctave = 0;
  song.chordLength = 4; song.chordDivision = 12; song.chordDuration = 15;
  song.chordAlgorithm = 1; song.sequenceAlgorithm = 2; song.selectedTrack = 0;
  song.firstTrackDivision = 8; song.internalClock = true;
  song.sequence.length = 8; song.sequence.division = 8; song.sequence.duration = 8;
  song.sequence.noteMap = 1; song.sequence.poolMode = 1; song.sequence.startMode = 1;
  song.sequence.resetMode = 4; song.sequence.octave = 0;
  return true;
}

static DsGeneratorStatus dsGenEngineRun(DsGeneratorSession& session, DsGeneratorRandom& random) {
  DsGeneratorStatus result = DS_GEN_BUSY;
  while (result == DS_GEN_BUSY) result = dsGeneratorSessionService(session, dsGenEngineDraw, &random, 4);
  return result;
}

static DsCustomChordStatus dsGenResetLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  return *(bool*)raw ? DS_CUSTOM_BUSY : DS_CUSTOM_DEFAULT;
}

struct DsGenResetFaultLookup { DsEngine* engine; DsCustomChordStatus result; byte kind, calls; };

static DsCustomChordStatus dsGenResetFaultLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsGenResetFaultLookup& lookup = *(DsGenResetFaultLookup*)raw;
  ++lookup.calls;
  if (lookup.kind == 0) lookup.engine->runtime.fault = true;
  else if (lookup.kind == 1) dsRuntimeBeginPanic(lookup.engine->runtime);
  else if (lookup.kind == 2) lookup.engine->runtime.lattice.fault = true;
  else lookup.engine->runtime.lattice.pulsing = true;
  return lookup.result;
}

TEST(ds_generator_reset_does_not_commit_after_reentrant_lookup_fault) {
  for (byte i = 0; i < 8; ++i) {
    linn::reset();
    DsEngine engine;
    DsGeneratorSong song;
    DsGeneratorRandom random;
    CHECK(dsGenEngineSetup(engine, song, random));
    engine.chord.position = 3;
    engine.chord.queuedPattern = 2;
    engine.tracks[0].sequence.cursor.position = 4;
    engine.tracks[0].sequence.cursor.queuedPattern = 1;
    engine.arranger.position = 1;
    engine.runtime.lattice.transport = 77;
    DsGenResetFaultLookup lookup = {&engine, i & 1 ? DS_CUSTOM_BUSY : DS_CUSTOM_DEFAULT, (byte)(i / 2), 0};
    engine.chordLookup = dsGenResetFaultLookup;
    engine.chordLookupContext = &lookup;
    CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_ERROR);
    CHECK_EQ(engine.runtime.fault, lookup.kind == 0);
    CHECK_EQ(engine.runtime.notes.panic, lookup.kind == 1);
    CHECK_EQ(engine.runtime.lattice.fault, lookup.kind == 2);
    CHECK_EQ(engine.runtime.lattice.pulsing, lookup.kind == 3);
    CHECK_EQ(engine.chord.position, 3);
    CHECK_EQ(engine.chord.queuedPattern, 2);
    CHECK_EQ(engine.tracks[0].sequence.cursor.position, 4);
    CHECK_EQ(engine.tracks[0].sequence.cursor.queuedPattern, 1);
    CHECK_EQ(engine.arranger.position, 1);
    CHECK_EQ(engine.runtime.lattice.transport, 77u);
    CHECK_EQ(dsGeneratorResetPattern(engine), lookup.kind == 3 ? DS_PARAM_BUSY : DS_PARAM_ERROR);
    CHECK_EQ(lookup.calls, 1);
  }
}

TEST(ds_generator_reset_preserves_arranger_and_applies_queued_patterns) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  engine.arranger.position = 1;
  engine.arranger.queued = 1;
  engine.chord.position = 3;
  engine.chord.queuedPattern = 2;
  engine.chord.steps[0][0] = 4;
  for (byte i = 0; i < 3; ++i) {
    engine.tracks[i].sequence.cursor.position = i + 3;
    engine.tracks[i].sequence.cursor.queuedPattern = i + 1;
    engine.tracks[i].sequence.cursor.playing = true;
  }
  DsSprocket& clock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1];
  clock.phase = 4;
  clock.downbeat = true;
  clock.queuedDivision = 48;
  engine.runtime.lattice.transport = 77;
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_BUSY);
  CHECK_EQ(engine.chord.position, 3);
  engine.runtime.lattice.pulsing = false;
  engine.tracks[2].sequence.rows[3][0] = 0x1000;
  CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_ERROR);
  CHECK_EQ(engine.tracks[0].sequence.cursor.activePattern, 0);
  engine.tracks[2].sequence.rows[3][0] = 0;
  bool lookupBusy = true;
  engine.chordLookup = dsGenResetLookup;
  engine.chordLookupContext = &lookupBusy;
  CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_BUSY);
  CHECK_EQ(engine.chord.position, 3);
  CHECK_EQ(engine.tracks[0].sequence.cursor.activePattern, 0);
  lookupBusy = false;
  CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_READY);
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.arranger.queued, 1);
  CHECK_EQ(engine.chord.position, 0);
  CHECK_EQ(engine.chord.queuedPattern, 255);
  CHECK_EQ(engine.harmony.degree, 4);
  for (byte i = 0; i < 3; ++i) {
    CHECK_EQ(engine.tracks[i].sequence.cursor.activePattern, i + 1);
    CHECK_EQ(engine.tracks[i].sequence.cursor.queuedPattern, 255);
    CHECK_EQ(engine.tracks[i].sequence.cursor.position, 0);
    CHECK(engine.tracks[i].sequence.cursor.playing);
  }
  CHECK_EQ(clock.division, 48);
  CHECK_EQ(clock.queuedDivision, 0);
  CHECK_EQ(clock.phase, 48);
  CHECK(!clock.downbeat);
  CHECK_EQ(engine.runtime.lattice.transport, 0);
}

TEST(ds_generator_engine_commit_changes_next_played_chord) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  CHECK_EQ(engine.chord.steps[0][0], 0);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_APPLIED);
  CHECK_EQ(engine.harmony.scale, session.staged.scale);
  CHECK_EQ(engine.harmony.tonic, session.staged.tonic);
  CHECK_EQ(engine.runtime.clock.tempo, session.staged.tempo);
  CHECK_EQ(song.tempo, engine.runtime.clock.tempo);
  CHECK_EQ(song.previousThird, session.staged.previousThird);
  CHECK_EQ(engine.chord.steps[0][0], session.staged.chordRows[0]);
  CHECK_EQ(engine.chord.lengths[0], session.staged.chordLength);
  CHECK_EQ(engine.chord.durationIndex, session.staged.chordDuration);
  CHECK_EQ(engine.tracks[0].durationIndex, session.staged.sequence.duration);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], session.staged.sequence.rows[0]);
  uint16_t ticks;
  CHECK(dsDivisionLookup(session.staged.chordDivision, ticks));
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].queuedDivision, ticks);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.harmony.degree, session.staged.chordRows[0]);
  linn::drainMidi();
  CHECK(!host::serialOutput().empty());
}

TEST(ds_generator_engine_detects_edits_and_pattern_changes) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_SEQUENCE, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  engine.tracks[0].sequence.rows[0][2] = 4;
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_CONFLICT);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][2], 4);
  engine.tracks[0].sequence.rows[0][2] = 0;
  engine.tracks[0].sequence.cursor.activePattern = 1;
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_CONFLICT);
  CHECK_EQ(engine.tracks[0].sequence.rows[1][0], 0);
}

static DsLatticeAsyncResult dsGenTimelineCallback(void*, DsLattice&, DsLatticePart,
    bool, uint64_t, bool) { return DS_LATTICE_ASYNC_READY; }
static void dsGenTimelineCancel(void*) {}

TEST(ds_generator_engine_commits_tempo_at_owned_clock_boundary) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session; DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  session.staged.tempo = session.original.tempo + 1;
  DsAsyncEngine async = {}; engine.asyncEngine = &async;
  CHECK(dsAsyncRuntimeInit(async.runtime, engine.runtime, dsGenTimelineCallback, dsGenTimelineCancel, &engine));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, slots, 1, 16));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, async.runtime, clock, 0, 10));
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 1, 16), DS_GEN_APPLY_INVALID);
  CHECK_EQ(engine.runtime.clock.tempo, session.original.tempo);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_APPLIED);
  CHECK_EQ(engine.runtime.clock.tempo, session.staged.tempo);
  CHECK(clock.expectedTempo == session.staged.tempo);
  CHECK(dsTimelineRuntimeDetach(bridge)); CHECK(!clock.active);
  engine.runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(async.runtime));
}

TEST(ds_generator_engine_commits_tempo_before_equal_time_pulse) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session; DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  session.staged.tempo = session.original.tempo + 1;
  DsAsyncEngine async = {}; engine.asyncEngine = &async;
  CHECK(dsAsyncRuntimeInit(async.runtime, engine.runtime, dsGenTimelineCallback, dsGenTimelineCancel, &engine));
  DsPulseTimeInterval slots[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, slots, 1, 16));
  DsTimelineRuntime bridge = {}; CHECK(dsTimelineRuntimeAttach(bridge, async.runtime, clock, 0, 10));
  bool reached = false; CHECK_EQ(dsTimedClockAdvanceBoundary(clock, 10417, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(clock.pending, 1);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 10417, 16), DS_GEN_APPLIED);
  CHECK_EQ(engine.runtime.clock.tempo, session.staged.tempo); CHECK_EQ(clock.pending, 1);
  bool available = false; uint32_t timestamp = 0; uint64_t token = 0;
  CHECK_EQ(dsTimedClockPeek(clock, available, timestamp, token), DS_TIMED_CLOCK_READY);
  CHECK(available); CHECK_EQ(timestamp, 10417u); CHECK_EQ(dsTimedClockCommit(clock, token), DS_TIMED_CLOCK_READY);
  CHECK(dsTimelineRuntimeDetach(bridge)); CHECK(!clock.active);
  engine.runtime.lattice.enabled = false; CHECK(dsAsyncRuntimeRelease(async.runtime));
}

TEST(ds_generator_engine_detects_song_metadata_edits) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  song.previousThird = 3;
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_CONFLICT);
  CHECK_EQ(song.previousThird, 3);
  CHECK_EQ(engine.runtime.clock.tempo, 120);
  CHECK_EQ(engine.chord.steps[0][0], 0);
}

TEST(ds_generator_engine_follow_duration_tracks_generated_division) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  song.chordDuration = 0;
  song.chordAlgorithm = 4;
  engine.chord.duration = 96;
  engine.chord.durationIndex = 0;
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_CHORD, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_APPLIED);
  CHECK_EQ(song.chordDuration, 0);
  CHECK_EQ(song.chordDivision, 10);
  CHECK_EQ(engine.chord.duration, 48);
  CHECK_EQ(engine.chord.durationIndex, 0);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].queuedDivision, 48);
}

static DsCustomChordStatus dsGenEngineLookupBusy(void*, byte, byte, byte, byte, uint32_t&) { return DS_CUSTOM_BUSY; }

struct DsGenEngineLookup { bool present; byte scale, pattern, degree, step; };
static DsCustomChordStatus dsGenEngineLookup(void* raw, byte scale, byte pattern, byte degree, byte step, uint32_t& intervals) {
  DsGenEngineLookup& lookup = *(DsGenEngineLookup*)raw;
  lookup.scale = scale; lookup.pattern = pattern; lookup.degree = degree; lookup.step = step;
  intervals = 1u | (1u << 7);
  return lookup.present ? DS_CUSTOM_PRESENT : DS_CUSTOM_DEFAULT;
}

TEST(ds_generator_engine_scale_change_uses_current_custom_chord) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGenEngineLookup lookup = {};
  engine.chordLookup = dsGenEngineLookup;
  engine.chordLookupContext = &lookup;
  engine.chord.steps[0][1] = song.chordRows[1] = 3;
  engine.chord.position = 1;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.lastStep, 1);
  CHECK_EQ(engine.harmony.degree, 3);
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  lookup.present = true;
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_APPLIED);
  CHECK_EQ(lookup.scale, song.scale);
  CHECK_EQ(lookup.pattern, 0);
  CHECK_EQ(lookup.degree, 3);
  CHECK_EQ(lookup.step, 1);
  CHECK_EQ(engine.harmony.rawCount, 2);
  CHECK_EQ(engine.harmony.raw[1] - engine.harmony.raw[0], 7);
}

TEST(ds_generator_engine_custom_chord_busy_keeps_all_state) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  engine.chord.hasCurrentChord = true;
  engine.chord.lastPattern = 0;
  engine.chord.lastStep = 0;
  engine.chordLookup = dsGenEngineLookupBusy;
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  CHECK(session.staged.scale != engine.harmony.scale);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_APPLY_BUSY);
  CHECK_EQ(engine.harmony.scale, 1);
  CHECK_EQ(engine.chord.steps[0][0], 0);
  CHECK_EQ(engine.runtime.clock.tempo, 120);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].queuedDivision, 0);
}
