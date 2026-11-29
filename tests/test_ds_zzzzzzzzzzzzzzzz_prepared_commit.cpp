/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static DsCustomChordStatus dsPreparedCommitLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  ++*(unsigned*)raw;
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_prepared_reset_commit_matches_regular_reset_without_lookup) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  engine.tracks[1].sequence.cursor.queuedPattern = 2;
  engine.tracks[1].sequence.cursor.position = 5;
  engine.chord.position = 3;
  unsigned calls = 0; engine.chordLookup = dsPreparedCommitLookup; engine.chordLookupContext = &calls;
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
  DsEngine expected = engine; DsGeneratorSong expectedSong = song;
  CHECK_EQ(dsGeneratorEngineApply(expected, expectedSong, session, guard, 0, 32), DS_GEN_APPLIED);
  CHECK_EQ(dsGeneratorResetPattern(expected), DS_PARAM_READY);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 32), DS_GEN_APPLIED);
  unsigned before = calls;
  CHECK_EQ(dsGeneratorCommitPreparedReset(engine, session, guard, plan), DS_PARAM_READY);
  CHECK_EQ(calls, before); CHECK(!plan.ready);
  for (byte i = 0; i < 3; ++i) {
    CHECK(memcmp(&engine.tracks[i].sequence, &expected.tracks[i].sequence, sizeof(DsSeqTrack)) == 0);
    CHECK(memcmp(&engine.tracks[i].transforms, &expected.tracks[i].transforms, sizeof(DsSeqTransforms)) == 0);
  }
  CHECK(memcmp(&engine.harmony, &expected.harmony, sizeof(DsNoteMapContext)) == 0);
  CHECK(memcmp(&engine.arranger, &expected.arranger, sizeof(DsArranger)) == 0);
  CHECK_EQ(engine.chord.position, expected.chord.position);
  CHECK_EQ(engine.runtime.lattice.transport, expected.runtime.lattice.transport);
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) {
    CHECK_EQ(engine.runtime.lattice.parts[i].division, expected.runtime.lattice.parts[i].division);
    CHECK_EQ(engine.runtime.lattice.parts[i].queuedDivision, expected.runtime.lattice.parts[i].queuedDivision);
    CHECK_EQ(engine.runtime.lattice.parts[i].phase, expected.runtime.lattice.parts[i].phase);
    CHECK_EQ(engine.runtime.lattice.parts[i].downbeat, expected.runtime.lattice.parts[i].downbeat);
  }
}

TEST(ds_prepared_reset_commit_rejects_changed_cursor_before_writing) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 32), DS_GEN_APPLIED);
  engine.tracks[2].sequence.cursor.queuedPattern = 2;
  engine.chord.position = 3;
  CHECK_EQ(dsGeneratorCommitPreparedReset(engine, session, guard, plan), DS_PARAM_ERROR);
  CHECK(plan.ready); CHECK_EQ(engine.chord.position, 3);
  CHECK_EQ(engine.tracks[2].sequence.cursor.queuedPattern, 2);
}

TEST(ds_prepared_reset_commit_rejects_corrupt_harmony_before_writing) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 32), DS_GEN_APPLIED);
  plan.harmony.rawCount = 25; engine.chord.position = 3;
  CHECK_EQ(dsGeneratorCommitPreparedReset(engine, session, guard, plan), DS_PARAM_ERROR);
  CHECK(plan.ready); CHECK_EQ(engine.chord.position, 3);
}

TEST(ds_prepared_reset_commit_matches_pattern_and_transform_matrix) {
  linn::reset();
  for (byte selected = 0; selected < 3; ++selected) {
    for (byte queued = 0; queued < 5; ++queued) {
      for (byte seed = 1; seed <= 3; ++seed) {
        DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
        CHECK(dsGenEngineSetup(engine, song, random));
        engine.selectedTrack = selected; song.selectedTrack = selected;
        CHECK(dsGeneratorRandomInit(random, seed));
        for (byte i = 0; i < 3; ++i) {
          engine.tracks[i].sequence.cursor.queuedPattern = queued == 4 ? 255 : queued;
          engine.tracks[i].sequence.cursor.position = 5;
          engine.tracks[i].sequence.lengths[1] = 7;
          engine.tracks[i].sequence.rows[0][0] = 1u << i;
          engine.tracks[i].sequence.rows[1][0] = 1u << (i + 3);
          engine.tracks[i].transforms.patternRotation[0] = i + 1;
          engine.tracks[i].transforms.loopRotation[0] = i;
          engine.tracks[i].transforms.shift[0] = i + 1;
        }
        CHECK(dsGeneratorEngineCapture(engine, song));
        DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
        CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
        CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
        CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
        DsPreparedGeneratorReset plan = {};
        CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_READY);
        DsEngine expected = engine; DsGeneratorSong expectedSong = song;
        CHECK_EQ(dsGeneratorEngineApply(expected, expectedSong, session, guard, 0, 32), DS_GEN_APPLIED);
        CHECK_EQ(dsGeneratorResetPattern(expected), DS_PARAM_READY);
        CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 32), DS_GEN_APPLIED);
        CHECK_EQ(dsGeneratorCommitPreparedReset(engine, session, guard, plan), DS_PARAM_READY);
        for (byte i = 0; i < 3; ++i) {
          CHECK(memcmp(&engine.tracks[i].sequence, &expected.tracks[i].sequence, sizeof(DsSeqTrack)) == 0);
          CHECK(memcmp(&engine.tracks[i].transforms, &expected.tracks[i].transforms, sizeof(DsSeqTransforms)) == 0);
        }
        CHECK(memcmp(&engine.harmony, &expected.harmony, sizeof(DsNoteMapContext)) == 0);
      }
    }
  }
}
