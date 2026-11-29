/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsTransactionPrepareTest { bool busy; unsigned calls; };
static DsParamCall dsTransactionPrepareTest(void* raw) {
  DsTransactionPrepareTest& state = *(DsTransactionPrepareTest*)raw;
  ++state.calls;
  return state.busy ? DS_PARAM_BUSY : DS_PARAM_READY;
}
TEST(ds_background_generator_transaction_waits_before_song_publication) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsBackgroundGenerator task = {};
  CHECK(dsBackgroundGeneratorBegin(task, engine, song, DS_GEN_FULL, 4096));
  for (int i = 0; i < 5000 && task.status == DS_BG_PENDING; ++i) dsBackgroundGeneratorService(task);
  CHECK_EQ(task.status, DS_BG_READY);
  byte originalScale = engine.harmony.scale;
  byte originalRows[16]; memcpy(originalRows, engine.chord.steps[0], 16);
  DsTransactionPrepareTest prepare = {true, 0};
  for (int i = 0; i < 3; ++i) {
    CHECK_EQ(dsBackgroundGeneratorCommitTransaction(task, 0, 32, NULL, NULL, dsTransactionPrepareTest, &prepare), DS_BG_READY);
    CHECK_EQ(engine.harmony.scale, originalScale);
    CHECK(memcmp(engine.chord.steps[0], originalRows, 16) == 0);
  }
  CHECK_EQ(prepare.calls, 3u);
  prepare.busy = false;
  CHECK_EQ(dsBackgroundGeneratorCommitTransaction(task, 0, 32, NULL, NULL, dsTransactionPrepareTest, &prepare), DS_BG_APPLIED);
  CHECK(!task.active); CHECK_EQ(engine.harmony.scale, task.session.staged.scale);
  CHECK(memcmp(engine.chord.steps[0], task.session.staged.chordRows, 16) == 0);
}
