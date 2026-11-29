/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_background_generator_matches_reference_and_yields_random_lease) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSong snapshot = song;
  CHECK(dsGeneratorEngineCapture(engine, snapshot));
  DsGeneratorSession expected = {};
  CHECK(dsGeneratorSessionBegin(expected, snapshot, DS_GEN_CHORD_LITE, 4096));
  DsGeneratorRandom referenceRandom = random;
  CHECK_EQ(dsGenEngineRun(expected, referenceRandom), DS_GEN_DONE);
  DsBackgroundGenerator task = {};
  CHECK(dsBackgroundGeneratorBegin(task, engine, song, DS_GEN_CHORD_LITE, 4096));
  byte stage = task.session.stage;
  int other = 1; engine.randomOwner = &other;
  for (int i = 0; i < 5; ++i) {
    CHECK_EQ(dsBackgroundGeneratorService(task), DS_BG_PENDING);
    CHECK(engine.randomOwner == &other); CHECK_EQ(task.session.stage, stage);
  }
  engine.randomOwner = NULL;
  for (int i = 0; i < 5000 && task.status == DS_BG_PENDING; ++i) {
    CHECK_EQ(engine.chord.steps[0][0], snapshot.chordRows[0]);
    dsBackgroundGeneratorService(task);
    CHECK(engine.randomOwner == NULL);
  }
  CHECK_EQ(task.status, DS_BG_READY);
  CHECK(dsGeneratorSongEqual(task.session.staged, expected.staged));
  CHECK_EQ(random.state, referenceRandom.state);
  CHECK_EQ(dsBackgroundGeneratorCommit(task, engine.runtime.clock.lastMicros, 32, NULL, NULL), DS_BG_APPLIED);
  CHECK(!task.active);
  CHECK_EQ(engine.chord.lengths[0], expected.staged.chordLength);
  CHECK(memcmp(engine.chord.steps[0], expected.staged.chordRows, 16) == 0);
}

TEST(ds_background_generator_does_not_overwrite_concurrent_edit) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsBackgroundGenerator task = {};
  CHECK(dsBackgroundGeneratorBegin(task, engine, song, DS_GEN_SEQUENCE, 4096));
  for (int i = 0; i < 5000 && task.status == DS_BG_PENDING; ++i) dsBackgroundGeneratorService(task);
  CHECK_EQ(task.status, DS_BG_READY);
  engine.tracks[0].sequence.rows[0][0] ^= 1;
  uint16_t edited = engine.tracks[0].sequence.rows[0][0];
  CHECK_EQ(dsBackgroundGeneratorCommit(task, engine.runtime.clock.lastMicros, 32, NULL, NULL), DS_BG_CONFLICT);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], edited);
  CHECK(!task.active);
}

TEST(ds_background_generator_yields_to_clock_during_long_random_run) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  engine.randomDraw = dsChordAlwaysFirst; engine.randomContext = NULL; song.chordAlgorithm = 3;
  DsBackgroundGenerator task = {};
  CHECK(dsBackgroundGeneratorBegin(task, engine, song, DS_GEN_CHORD, 4096));
  for (uint32_t i = 1; i <= 512; ++i) {
    CHECK_EQ(dsBackgroundGeneratorService(task), DS_BG_PENDING);
    CHECK(engine.randomOwner == NULL);
    CHECK(dsRuntimeService(engine.runtime, i * 1000, 4, 32, dsRuntimeTestNoop, NULL));
  }
  CHECK_EQ(engine.runtime.clock.lastMicros, 512000u);
  CHECK_EQ(task.status, DS_BG_PENDING);
  CHECK(dsBackgroundGeneratorCancel(task));
  CHECK(!task.active); CHECK(engine.randomOwner == NULL);
}

struct DsBgForeignOwner { DsEngine* engine; int foreign; };
static byte dsBgStealRandom(void* raw, byte) {
  DsBgForeignOwner& attack = *(DsBgForeignOwner*)raw;
  attack.engine->randomOwner = &attack.foreign;
  return 1;
}
TEST(ds_background_generator_does_not_release_foreign_owner_on_fault) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsBgForeignOwner attack = {&engine, 1};
  engine.randomDraw = dsBgStealRandom; engine.randomContext = &attack;
  DsBackgroundGenerator task = {};
  CHECK(dsBackgroundGeneratorBegin(task, engine, song, DS_GEN_CHORD_LITE, 4096));
  CHECK_EQ(dsBackgroundGeneratorService(task), DS_BG_FAILED);
  CHECK(engine.randomOwner == &attack.foreign);
  CHECK(dsBackgroundGeneratorCancel(task));
  CHECK(engine.randomOwner == &attack.foreign);
}
