/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsRandomOptionTest {
  byte values[40];
  byte calls;
  byte upper;
};

static byte dsRandomOptionTestDraw(void* raw, byte upper) {
  DsRandomOptionTest& random = *(DsRandomOptionTest*)raw;
  random.upper = upper;
  return random.calls < sizeof(random.values) ? random.values[random.calls++] : 0;
}

TEST(ds_engine_random_option_matches_upstream_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_random_options.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int count, initial, limit, minimum, maximum, highDraw, drawMin, drawMax, selected, actions;
    int fields = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", &count, &initial,
      &limit, &minimum, &maximum, &highDraw, &drawMin, &drawMax, &selected, &actions);
    CHECK_EQ(fields, 10);
    if (fields != 10) continue;
    DsEngine engine;
    DsTestRandom initialRandom = {};
    CHECK(dsTestEngineInit(engine, initialRandom));
    DsRandomOptionTest random = {};
    random.values[0] = highDraw ? drawMax - drawMin + 1 : 1;
    engine.randomDraw = dsRandomOptionTestDraw;
    engine.randomContext = &random;
    uint16_t target = count == 2 ? DS_TARGET_CHORD_MUTE : count == 4 ?
      (highDraw ? DS_TARGET_SEQ_PATTERN_1 : DS_TARGET_SEQ_GRID_1) : DS_TARGET_SEQ_NOTE_MAP_1;
    CHECK_EQ(dsEngineParamSet(&engine, target, false, initial), DS_PARAM_READY);
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsEventRecord record = {};
    record.target = target;
    record.operation = DS_PARAM_RANDOM;
    record.flags = limit ? DS_PARAM_LIMIT_CLAMP << 1 : 0;
    record.minimum = minimum;
    record.maximum = maximum;
    CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
    CHECK_EQ(random.calls, 1);
    CHECK_EQ(random.upper, drawMax - drawMin + 1);
    double result = 0;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, result), DS_PARAM_READY);
    CHECK_EQ(result, selected);
    CHECK_EQ(actions, initial != selected ? 1 : 0);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 48u);
}

TEST(ds_engine_random_option_wide_range_retries_without_bias) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsRandomOptionTest random = {};
  for (byte i = 0; i < 32; ++i) random.values[i] = 1;
  random.values[31] = 2;
  engine.randomDraw = dsRandomOptionTestDraw;
  engine.randomContext = &random;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1, false, 3), DS_PARAM_READY);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_GRID_1;
  record.operation = DS_PARAM_RANDOM;
  record.flags = DS_PARAM_LIMIT_CLAMP << 1;
  record.minimum = 0;
  record.maximum = 256;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  for (byte i = 0; i < 32; ++i) {
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
    CHECK_EQ(random.calls, i + 1);
    CHECK_EQ(engine.tracks[0].sequence.poolMode, 3);
  }
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 1);
  random.calls = 0;
  for (byte i = 0; i < 16; ++i) random.values[i] = 1;
  record.minimum = -9223372036854775808.0;
  record.maximum = -1;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(adapter.randomWidth, 1ull << 63);
  for (byte i = 0; i < 16; ++i) CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  CHECK_EQ(adapter.randomValue, INT64_MIN);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
}

TEST(ds_engine_random_option_invalid_and_cancel_are_safe) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsRandomOptionTest random = {};
  random.values[0] = 2;
  engine.randomDraw = dsRandomOptionTestDraw;
  engine.randomContext = &random;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.operation = DS_PARAM_RANDOM;
  record.target = DS_TARGET_SEQ_GRID_1;
  record.flags = DS_PARAM_LIMIT_CLAMP << 1;
  record.minimum = 1.5;
  record.maximum = 3;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.minimum = 4;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.minimum = -9223372036854775808.0;
  record.maximum = 0;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.minimum = 1;
  record.maximum = 4;
  record.flags = DS_EVENT_PARAM_RAW;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.flags = DS_PARAM_LIMIT_WRAP << 1;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.flags = 0;
  record.target = 123;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.target = DS_TARGET_SEQ_GRID_1;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_BUSY);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  ops.cancel(ops.context);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 1);
  CHECK_EQ(random.calls, 1);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  ops.cancel(ops.context);
}

TEST(ds_engine_random_number_uses_signed_target_bounds) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsRandomOptionTest random = {};
  random.values[0] = 1;
  random.values[1] = 9;
  engine.randomDraw = dsRandomOptionTestDraw;
  engine.randomContext = &random;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_OCTAVE_1 + DS_TARGET_SEQ_STRIDE;
  record.operation = DS_PARAM_RANDOM;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(random.upper, 9);
  CHECK_EQ(engine.tracks[1].sequence.octave, -4);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(engine.tracks[1].sequence.octave, 4);
  CHECK_EQ(engine.tracks[0].sequence.octave, 0);
}

TEST(ds_engine_random_number_matches_upstream_bounds_and_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_random_number_targets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[180];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int minimum, maximum, initial, limit, limitMin, limitMax, highDraw, drawMin, drawMax, expected;
    CHECK_EQ(std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", &minimum, &maximum, &initial,
      &limit, &limitMin, &limitMax, &highDraw, &drawMin, &drawMax, &expected), 10);
    DsEngine engine;
    DsTestRandom initialRandom = {};
    CHECK(dsTestEngineInit(engine, initialRandom));
    DsRandomOptionTest random = {};
    random.values[0] = highDraw ? drawMax - drawMin + 1 : 1;
    engine.randomDraw = dsRandomOptionTestDraw;
    engine.randomContext = &random;
    uint16_t target = minimum == 50 ? DS_TARGET_CHORD_SWING : minimum == -4 ? DS_TARGET_CHORD_OCTAVE : minimum == -100 ? DS_TARGET_SEQ_ACCENT_1 :
                      minimum == 1 ? DS_TARGET_SEQ_POLYPHONY_1 : DS_TARGET_CHORD_DYNAMICS;
    CHECK_EQ(dsEngineParamSet(&engine, target, false, initial), DS_PARAM_READY);
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsEventRecord record = {};
    record.target = target;
    record.operation = DS_PARAM_RANDOM;
    record.flags = limit ? DS_PARAM_LIMIT_CLAMP << 1 : 0;
    record.minimum = limitMin;
    record.maximum = limitMax;
    CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
    CHECK_EQ(random.upper, drawMax - drawMin + 1);
    double actual = 0;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY);
    CHECK_EQ(actual, expected);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 80u);
}

TEST(ds_engine_random_transform_updates_the_live_pattern) {
  linn::reset();
  DsEngine engine;
  DsTestRandom initialRandom = {};
  CHECK(dsTestEngineInit(engine, initialRandom));
  DsRandomOptionTest random = {};
  random.values[0] = 12;
  engine.randomDraw = dsRandomOptionTestDraw;
  engine.randomContext = &random;
  engine.tracks[2].sequence.rows[0][0] = 1;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_SHIFT_1 + 2 * DS_TARGET_SEQ_STRIDE;
  record.operation = DS_PARAM_RANDOM;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(random.upper, 12);
  CHECK_EQ(engine.tracks[2].transforms.shift[0], 11);
  CHECK_EQ(engine.tracks[2].sequence.rows[0][0], 0x800);
  CHECK_EQ(engine.tracks[0].transforms.shift[0], 0);
}
