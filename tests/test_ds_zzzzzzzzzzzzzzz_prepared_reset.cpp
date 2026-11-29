/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static bool dsPrepareResetFixture(DsEngine& engine, DsGeneratorSong& song, DsGeneratorRandom& random,
                                  DsGeneratorSession& session, DsGeneratorEngineGuard& guard) {
  if (!dsGenEngineSetup(engine, song, random) || !dsGeneratorEngineCapture(engine, song) ||
      !dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096) ||
      !dsGeneratorEngineGuardInit(engine, session, guard)) return false;
  return dsGenEngineRun(session, random) == DS_GEN_DONE;
}

TEST(ds_prepared_generator_reset_matches_applied_reset) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  engine.tracks[1].sequence.cursor.queuedPattern = 2;
  engine.tracks[1].sequence.cursor.position = 5;
  engine.chord.position = 3;
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
  CHECK(plan.ready); CHECK_EQ(engine.chord.position, 3); CHECK_EQ(engine.tracks[1].sequence.cursor.position, 5);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 32), DS_GEN_APPLIED);
  CHECK_EQ(dsGeneratorResetPattern(engine), DS_PARAM_READY);
  for (byte i = 0; i < 3; ++i) {
    CHECK_EQ(engine.tracks[i].sequence.cursor.activePattern, plan.cursors[i].activePattern);
    CHECK_EQ(engine.tracks[i].sequence.cursor.queuedPattern, plan.cursors[i].queuedPattern);
    CHECK_EQ(engine.tracks[i].sequence.cursor.position, plan.cursors[i].position);
  }
  CHECK_EQ(engine.harmony.scale, plan.harmony.scale); CHECK_EQ(engine.harmony.degree, plan.harmony.degree);
  CHECK_EQ(engine.harmony.tonic, plan.harmony.tonic); CHECK_EQ(engine.arranger.position, plan.arranger.position);
  CHECK_EQ(engine.harmony.rawCount, plan.harmony.rawCount);
  CHECK_EQ(engine.harmony.extendedCount, plan.harmony.extendedCount);
  CHECK_EQ(engine.harmony.denseCount, plan.harmony.denseCount);
  CHECK(memcmp(engine.harmony.triad, plan.harmony.triad, sizeof(plan.harmony.triad)) == 0);
  CHECK(memcmp(engine.harmony.raw, plan.harmony.raw, sizeof(plan.harmony.raw)) == 0);
  CHECK(memcmp(engine.harmony.extended, plan.harmony.extended, sizeof(plan.harmony.extended)) == 0);
  CHECK(memcmp(engine.harmony.dense, plan.harmony.dense, sizeof(plan.harmony.dense)) == 0);
  CHECK(memcmp(engine.harmony.masks, plan.harmony.masks, sizeof(plan.harmony.masks)) == 0);
  CHECK(memcmp(engine.harmony.maskPresets, plan.harmony.maskPresets, sizeof(plan.harmony.maskPresets)) == 0);
  CHECK(memcmp(engine.arranger.raw, plan.arranger.raw, sizeof(plan.arranger.raw)) == 0);
  CHECK(memcmp(engine.arranger.padded, plan.arranger.padded, sizeof(plan.arranger.padded)) == 0);
  CHECK_EQ(engine.chord.activePattern, plan.chordPattern);
}

TEST(ds_prepared_generator_reset_waits_without_live_changes) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  bool busy = true; engine.chordLookup = dsGenResetLookup; engine.chordLookupContext = &busy;
  engine.tracks[1].sequence.cursor.position = 5; engine.chord.position = 3;
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_BUSY);
  CHECK(!plan.ready); CHECK_EQ(engine.chord.position, 3); CHECK_EQ(engine.tracks[1].sequence.cursor.position, 5);
  busy = false;
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
  CHECK(plan.ready); CHECK_EQ(engine.chord.position, 3); CHECK_EQ(engine.tracks[1].sequence.cursor.position, 5);
}

static DsCustomChordStatus dsPrepareResetChangesOtherTrack(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsEngine& engine = *(DsEngine*)raw;
  engine.tracks[2].sequence.rows[0][0] ^= 1;
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_prepared_generator_reset_rejects_reentrant_track_edit) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  engine.chordLookup = dsPrepareResetChangesOtherTrack; engine.chordLookupContext = &engine;
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_ERROR);
  CHECK(!plan.ready); CHECK_EQ(engine.tracks[2].sequence.rows[0][0], 1);
}

static bool dsPrepareResetOwnerChangesOtherTrack(void* raw) {
  DsEngine& engine = *(DsEngine*)raw;
  engine.tracks[2].sequence.rows[0][0] ^= 1;
  return true;
}
TEST(ds_prepared_generator_reset_rejects_owner_guard_edit) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, dsPrepareResetOwnerChangesOtherTrack, &engine), DS_PARAM_ERROR);
  CHECK(!plan.ready); CHECK_EQ(engine.tracks[2].sequence.rows[0][0], 1);
}

static bool dsPinnedResetTestSnapshot(void*) { return true; }
static DsCustomChordStatus dsPinnedResetCountLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  ++*(unsigned*)raw;
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_pinned_generator_reset_rejects_invalid_arranger_before_lookup) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  engine.arranger.raw[63] = 5;
  unsigned calls = 0;
  engine.chordLookup = dsPinnedResetCountLookup;
  engine.chordLookupContext = &calls;
  DsPreparedGeneratorReset plan = {};
  plan.harmony = engine.harmony;
  plan.arranger = engine.arranger;
  CHECK_EQ(dsGeneratorPrepareResetPinned(engine, session, guard, plan, dsPinnedResetTestSnapshot, NULL), DS_PARAM_ERROR);
  CHECK_EQ(calls, 0u);
  CHECK(!plan.ready);
}
