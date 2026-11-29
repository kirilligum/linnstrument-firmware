/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static bool dsTestPreparePatternSync(DsEngineTrack& track) {
  track.sequence.lengths[1] = 3;
  track.sequence.rows[1][0] = 1;
  track.sequence.rows[1][1] = 2;
  track.sequence.rows[1][2] = 4;
  track.sequence.rows[1][3] = 8;
  return dsSeqSyncTransforms(track.sequence, track.transforms, 0, 1, 1, 1);
}

static void dsTestCheckPatternSync(const DsEngineTrack& track) {
  CHECK_EQ(track.sequence.rows[1][0], 4);
  CHECK_EQ(track.sequence.rows[1][1], 0);
  CHECK_EQ(track.sequence.rows[1][2], 2);
  CHECK_EQ(track.sequence.rows[1][3], 8);
  CHECK_EQ(track.transforms.patternRotation[1], 1);
  CHECK_EQ(track.transforms.loopRotation[1], 1);
  CHECK_EQ(track.transforms.shift[1], 1);
}

TEST(ds_engine_pattern_sync_grid_selection) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  DsGridState grid = {};
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 0, 0));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 6, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 6, false), DS_GRID_APPLIED);
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(track);
}

TEST(ds_engine_pattern_sync_reset_signals) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.queuedPattern = 1;
  CHECK(dsEngineParamTrigger(engine, DS_TARGET_SEQ_RESET_1));
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(track);
  DsEngineTrack& measureTrack = engine.tracks[1];
  CHECK(dsTestPreparePatternSync(measureTrack));
  measureTrack.sequence.cursor.queuedPattern = 1;
  measureTrack.sequence.cursor.resetMode = 4;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_MEASURE, false, 0));
  CHECK_EQ(measureTrack.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(measureTrack);
  DsEngineTrack& chordTrack = engine.tracks[2];
  CHECK(dsTestPreparePatternSync(chordTrack));
  chordTrack.sequence.cursor.queuedPattern = 1;
  chordTrack.sequence.cursor.resetMode = 2;
  engine.chord.steps[0][0] = 1;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(chordTrack.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(chordTrack);
}

TEST(ds_engine_pattern_sync_loop_boundary) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.queuedPattern = 1;
  track.sequence.cursor.changeMode = 2;
  track.sequence.cursor.position = track.sequence.lengths[0];
  track.sequence.cursor.playing = true;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_SEQ_1, false, 0));
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  CHECK_EQ(track.sequence.cursor.position, 1);
  dsTestCheckPatternSync(track);
}

TEST(ds_engine_pattern_sync_invalid_is_atomic) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.queuedPattern = 1;
  track.sequence.rows[1][15] = 0x1000;
  DsSeqCursor before = track.sequence.cursor;
  DsSeqTransforms transforms = track.transforms;
  CHECK(!dsEngineParamTrigger(engine, DS_TARGET_SEQ_RESET_1));
  CHECK(std::memcmp(&track.sequence.cursor, &before, sizeof(before)) == 0);
  CHECK(std::memcmp(&track.transforms, &transforms, sizeof(transforms)) == 0);
  CHECK_EQ(track.sequence.rows[1][0], 1);
}

TEST(ds_engine_pattern_change_matches_norns_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_change_mode.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned track, initial, queued, operation, selected, active, remaining, actions;
    double value;
    int fields = std::sscanf(line, "%u,%u,%u,%u,%lf,%u,%u,%u,%u", &track, &initial,
      &queued, &operation, &value, &selected, &active, &remaining, &actions);
    CHECK_EQ(fields, 9);
    if (fields != 9 || track < 1 || track > 3) continue;
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    DsSeqCursor& cursor = engine.tracks[track - 1].sequence.cursor;
    cursor.changeMode = initial;
    cursor.queuedPattern = queued ? queued - 1 : 255;
    cursor.position = 5;
    uint16_t target = DS_TARGET_SEQ_CHANGE_1 + (track - 1) * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(operation ? dsEngineParamDelta(&engine, target, value) :
                         dsEngineParamSet(&engine, target, false, value), DS_PARAM_READY);
    CHECK_EQ(cursor.changeMode, selected);
    CHECK_EQ(cursor.activePattern, active - 1);
    CHECK_EQ(cursor.queuedPattern, remaining ? remaining - 1 : 255);
    CHECK_EQ(cursor.position, 5);
    CHECK_EQ(actions, initial != selected ? 1u : 0u);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 288u);
}

TEST(ds_engine_pattern_change_sync_and_invalid_are_atomic) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.changeMode = 3;
  track.sequence.cursor.queuedPattern = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANGE_1, false, 1), DS_PARAM_READY);
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(track);
  track.sequence.cursor.changeMode = 3;
  track.sequence.cursor.queuedPattern = 0;
  track.sequence.rows[0][15] = 0x1000;
  DsSeqCursor before = track.sequence.cursor;
  DsSeqTransforms history = track.transforms;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_CHANGE_1, false, 1), DS_PARAM_ERROR);
  CHECK(std::memcmp(&track.sequence.cursor, &before, sizeof(before)) == 0);
  CHECK(std::memcmp(&track.transforms, &history, sizeof(history)) == 0);
}

TEST(ds_engine_pattern_change_event_switches_queued_pattern) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[2];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.changeMode = 2;
  track.sequence.cursor.queuedPattern = 1;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_CHANGE_1 + 2 * DS_TARGET_SEQ_STRIDE;
  record.operation = DS_PARAM_SET;
  record.value = 1;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  dsTestCheckPatternSync(track);
}

TEST(ds_engine_pattern_option_matches_upstream_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_pattern.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    double fields[29];
    unsigned count = 0;
    for (char* token = std::strtok(line, ",\n"); token && count < 29; token = std::strtok(NULL, ",\n"))
      fields[count++] = std::strtod(token, NULL);
    CHECK_EQ(count, 29u);
    if (count != 29) continue;
    unsigned index = fields[0] - 1, initial = fields[1] - 1, queued = fields[2];
    CHECK(index < 3 && initial < 4);
    if (index >= 3 || initial >= 4) continue;
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    DsEngineTrack& track = engine.tracks[index];
    for (byte pattern = 0; pattern < 4; ++pattern) {
      track.sequence.lengths[pattern] = pattern + 3;
      for (byte row = 0; row < 16; ++row) track.sequence.rows[pattern][row] = 1u << (row % 12);
    }
    track.sequence.cursor.activePattern = initial;
    track.sequence.cursor.queuedPattern = queued ? queued - 1 : 255;
    track.sequence.cursor.position = 5;
    track.transforms.patternRotation[initial] = 1;
    track.transforms.loopRotation[initial] = 1;
    track.transforms.shift[initial] = 1;
    uint16_t target = DS_TARGET_SEQ_PATTERN_1 + index * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(fields[3] ? dsEngineParamDelta(&engine, target, fields[4]) :
                         dsEngineParamSet(&engine, target, false, fields[4]), DS_PARAM_READY);
    double selected = 0;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, selected), DS_PARAM_READY);
    CHECK_EQ(selected, fields[5]);
    CHECK_EQ(track.sequence.cursor.activePattern, fields[6] - 1);
    CHECK_EQ(track.sequence.cursor.queuedPattern, fields[7] ? fields[7] - 1 : 255);
    CHECK_EQ(track.sequence.cursor.position, fields[8]);
    unsigned pattern = selected - 1;
    CHECK_EQ(track.sequence.lengths[pattern], fields[9]);
    CHECK_EQ(track.transforms.patternRotation[pattern], fields[10]);
    CHECK_EQ(track.transforms.loopRotation[pattern], fields[11]);
    CHECK_EQ(track.transforms.shift[pattern], fields[12]);
    for (byte row = 0; row < 16; ++row) CHECK_EQ(track.sequence.rows[pattern][row], fields[13 + row]);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 168u);
}

TEST(ds_engine_pattern_option_invalid_destination_is_atomic) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.queuedPattern = 2;
  track.sequence.rows[1][15] = 0x1000;
  DsSeqCursor before = track.sequence.cursor;
  DsSeqTransforms history = track.transforms;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_PATTERN_1, false, 2), DS_PARAM_ERROR);
  CHECK(std::memcmp(&track.sequence.cursor, &before, sizeof(before)) == 0);
  CHECK(std::memcmp(&track.transforms, &history, sizeof(history)) == 0);
}

TEST(ds_engine_pattern_option_event_preserves_queue) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[1];
  CHECK(dsTestPreparePatternSync(track));
  track.sequence.cursor.queuedPattern = 2;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_PATTERN_1 + DS_TARGET_SEQ_STRIDE;
  record.operation = DS_PARAM_SET;
  record.value = 2;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(track.sequence.cursor.activePattern, 1);
  CHECK_EQ(track.sequence.cursor.queuedPattern, 2);
  dsTestCheckPatternSync(track);
}
