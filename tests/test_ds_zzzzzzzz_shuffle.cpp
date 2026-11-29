/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsShuffleTestRandom { byte variant; byte calls; byte upper[16]; bool invalid; };
static byte dsShuffleTestDraw(void* raw, byte upper) {
  DsShuffleTestRandom& random = *(DsShuffleTestRandom*)raw;
  if (random.calls < sizeof(random.upper)) random.upper[random.calls] = upper;
  ++random.calls;
  if (random.invalid) return 0;
  return random.variant ? (upper + 1) / 2 : (upper % 2 == 0 ? 1 : upper);
}

TEST(ds_engine_shuffle_events_match_upstream_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_shuffle.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned values[21], count = 0;
    for (char* token = std::strtok(line, ",\n"); token && count < 21; token = std::strtok(NULL, ",\n"))
      values[count++] = std::strtoul(token, NULL, 10);
    CHECK_EQ(count, 21u);
    if (count != 21 || values[0] < 1 || values[0] > 3) continue;
    DsEngine engine;
    DsTestRandom initialRandom = {};
    CHECK(dsTestEngineInit(engine, initialRandom));
    DsShuffleTestRandom random = {};
    random.variant = values[3];
    engine.randomDraw = dsShuffleTestDraw;
    engine.randomContext = &random;
    DsSeqTrack& track = engine.tracks[values[0] - 1].sequence;
    track.cursor.activePattern = 1;
    track.lengths[1] = values[2];
    uint16_t before[16];
    for (byte row = 0; row < 16; ++row) before[row] = track.rows[1][row] = 1u << (row % 12);
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsEventRecord record = {};
    record.operation = DS_EVENT_INVOKE;
    record.target = (values[1] ? DS_TARGET_SEQ_SHUFFLE_LOOP_1 : DS_TARGET_SEQ_SHUFFLE_1) +
      (values[0] - 1) * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (byte i = 0; i < 20 && progress == DS_EVENT_OP_PENDING; ++i) {
      progress = ops.poll(ops.context, engine);
      if (progress == DS_EVENT_OP_PENDING) CHECK(std::memcmp(track.rows[1], before, sizeof(before)) == 0);
    }
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    CHECK_EQ(random.calls, values[4]);
    for (byte i = 0; i < random.calls; ++i) CHECK_EQ(random.upper[i], random.calls + 1 - i);
    for (byte row = 0; row < 16; ++row) CHECK_EQ(track.rows[1][row], values[5 + row]);
    CHECK_EQ(track.cursor.activePattern, 1);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 48u);
}

TEST(ds_engine_shuffle_conflict_cancel_and_invalid_are_safe) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsShuffleTestRandom random = {};
  engine.randomDraw = dsShuffleTestDraw;
  engine.randomContext = &random;
  DsSeqTrack& track = engine.tracks[0].sequence;
  for (byte row = 0; row < 16; ++row) track.rows[0][row] = 1u << (row % 12);
  uint16_t before[16];
  std::memcpy(before, track.rows[0], sizeof(before));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.operation = DS_EVENT_INVOKE;
  record.target = DS_TARGET_SEQ_SHUFFLE_1;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_BUSY);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  ops.cancel(ops.context);
  CHECK(std::memcmp(track.rows[0], before, sizeof(before)) == 0);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  track.rows[0][0] = 77;
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_ERROR);
  CHECK_EQ(track.rows[0][0], 77);
  CHECK_EQ(track.rows[0][1], before[1]);
  record.flags = DS_EVENT_PARAM_RAW;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.flags = 0;
  record.target = DS_TARGET_SEQ_SHUFFLE_1 + 2;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.target = DS_TARGET_SEQ_SHUFFLE_1;
  track.rows[0][15] = 0x1000;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  track.rows[0][15] = before[15];
  random.invalid = true;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_ERROR);
  CHECK_EQ(track.rows[0][0], 77);
}

TEST(ds_engine_shuffle_runs_through_async_event_lanes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsShuffleTestRandom random = {};
  engine.randomDraw = dsShuffleTestDraw;
  engine.randomContext = &random;
  DsSeqTrack& track = engine.tracks[2].sequence;
  track.lengths[0] = 3;
  track.rows[0][0] = 1;
  track.rows[0][1] = 2;
  track.rows[0][2] = 4;
  DsRegistryEventTest source = {};
  source.count = 1;
  source.records[0].target = DS_TARGET_SEQ_SHUFFLE_LOOP_1 + 2 * DS_TARGET_SEQ_STRIDE;
  source.records[0].operation = DS_EVENT_INVOKE;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  for (byte i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(random.calls, 2);
  CHECK_EQ(track.rows[0][0], 2);
  CHECK_EQ(track.rows[0][1], 1);
  CHECK_EQ(track.rows[0][2], 4);
}
