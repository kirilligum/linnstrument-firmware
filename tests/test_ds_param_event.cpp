/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsParamEventTest {
  double value;
  std::string trace;
  byte draw;
  byte draws;
  byte actions;
  byte failAction;
  bool busy;
  bool raw;
};

static DsParamCall dsParamTestGet(void* raw, uint16_t target, bool isRaw, double& value) {
  DsParamEventTest& test = *(DsParamEventTest*)raw;
  if (test.busy) return DS_PARAM_BUSY;
  if (target != 42 || isRaw != test.raw) return DS_PARAM_ERROR;
  value = test.value;
  return DS_PARAM_READY;
}

static DsParamCall dsParamTestWrite(DsParamEventTest& test, char kind, double value) {
  if (test.busy) return DS_PARAM_BUSY;
  if (test.failAction && test.actions + 1 == test.failAction) return DS_PARAM_ERROR;
  ++test.actions;
  test.value = value;
  char text[48];
  std::snprintf(text, sizeof(text), "%c=%g", kind, value);
  if (!test.trace.empty()) test.trace += '|';
  test.trace += text;
  return DS_PARAM_READY;
}

static DsParamCall dsParamTestSet(void* raw, uint16_t target, bool isRaw, double value) {
  DsParamEventTest& test = *(DsParamEventTest*)raw;
  if (target != 42 || isRaw != test.raw) return DS_PARAM_ERROR;
  return dsParamTestWrite(test, isRaw ? 'R' : 'S', value);
}

static DsParamCall dsParamTestDelta(void* raw, uint16_t target, double amount) {
  DsParamEventTest& test = *(DsParamEventTest*)raw;
  if (target != 42) return DS_PARAM_ERROR;
  return dsParamTestWrite(test, 'D', test.value + amount);
}

static DsParamCall dsParamTestDraw(void* raw, byte maximum, byte& value) {
  DsParamEventTest& test = *(DsParamEventTest*)raw;
  if (test.busy) return DS_PARAM_BUSY;
  if (maximum != 2) return DS_PARAM_ERROR;
  ++test.draws;
  value = test.draw;
  return DS_PARAM_READY;
}

static DsParamEventOps dsParamTestOps(DsParamEventTest& test) {
  DsParamEventOps ops = {&test, dsParamTestGet, dsParamTestSet, dsParamTestDelta, dsParamTestDraw};
  return ops;
}

TEST(ds_param_events_match_upstream_action_traces) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_ops.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int operation, limit, draw, raw;
    double initial, value, minimum, maximum;
    char expected[256];
    int count = std::sscanf(line, "%d,%d,%lf,%lf,%lf,%lf,%d,%d,%255s", &operation,
      &limit, &initial, &value, &minimum, &maximum, &draw, &raw, expected);
    CHECK_EQ(count, 9);
    if (count != 9) continue;
    DsParamEventTest test = {};
    test.value = initial;
    test.draw = draw;
    test.raw = raw;
    DsParamEventTask task;
    dsParamEventInit(task);
    CHECK(dsParamEventBegin(task, dsParamTestOps(test), 42, operation, limit, raw,
                            value, minimum, maximum));
    for (byte i = 0; i < 32 && task.status == DS_PARAM_EVENT_RUNNING; ++i)
      dsParamEventService(task, 1);
    CHECK_EQ(task.status, DS_PARAM_EVENT_DONE);
    CHECK_EQ(test.draws, operation == DS_PARAM_WANDER ? 1 : 0);
    CHECK(test.trace == (std::string(expected) == "-" ? "" : expected));
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 864);
}

TEST(ds_param_events_busy_is_retryable_and_work_is_bounded) {
  linn::reset();
  DsParamEventTest test = {};
  test.value = 2;
  test.draw = 2;
  test.busy = true;
  DsParamEventTask task;
  dsParamEventInit(task);
  CHECK(dsParamEventBegin(task, dsParamTestOps(test), 42, DS_PARAM_WANDER,
                          DS_PARAM_LIMIT_WRAP, false, 3, 2, 4));
  CHECK_EQ(dsParamEventService(task, 4), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.draws, 0);
  CHECK(!dsParamEventBegin(task, dsParamTestOps(test), 42, DS_PARAM_SET,
                           DS_PARAM_LIMIT_OFF, false, 0, 0, 0));
  test.busy = false;
  CHECK_EQ(dsParamEventService(task, 1), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.draws, 1);
  CHECK_EQ(test.actions, 0);
  CHECK_EQ(dsParamEventService(task, 1), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.actions, 0);
  CHECK_EQ(dsParamEventService(task, 1), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.actions, 1);
  test.busy = true;
  CHECK_EQ(dsParamEventService(task, 4), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.actions, 1);
  test.busy = false;
  for (byte i = 0; i < 8 && task.status == DS_PARAM_EVENT_RUNNING; ++i) dsParamEventService(task, 1);
  CHECK_EQ(task.status, DS_PARAM_EVENT_DONE);
  CHECK(test.trace == "D=3|D=4|S=2");
}

TEST(ds_param_events_reject_invalid_draw_and_callback_failure) {
  linn::reset();
  DsParamEventTest test = {};
  test.draw = 3;
  DsParamEventTask task;
  dsParamEventInit(task);
  CHECK(dsParamEventBegin(task, dsParamTestOps(test), 42, DS_PARAM_WANDER,
                          DS_PARAM_LIMIT_OFF, false, 1, 0, 1));
  CHECK_EQ(dsParamEventService(task, 1), DS_PARAM_EVENT_FAILED);
  CHECK_EQ(test.actions, 0);
  test.value = 2;
  test.failAction = 2;
  CHECK(dsParamEventBegin(task, dsParamTestOps(test), 42, DS_PARAM_INCREMENT,
                          DS_PARAM_LIMIT_WRAP, false, 3, 2, 4));
  for (byte i = 0; i < 8 && task.status == DS_PARAM_EVENT_RUNNING; ++i) dsParamEventService(task, 1);
  CHECK_EQ(task.status, DS_PARAM_EVENT_FAILED);
  CHECK_EQ(test.actions, 1);
  CHECK(test.trace == "D=3");
}

TEST(ds_param_events_cancel_preserves_completed_actions) {
  linn::reset();
  DsParamEventTest test = {};
  test.value = 2;
  DsParamEventTask task;
  dsParamEventInit(task);
  CHECK(dsParamEventBegin(task, dsParamTestOps(test), 42, DS_PARAM_INCREMENT,
                          DS_PARAM_LIMIT_WRAP, false, 3, 2, 4));
  CHECK_EQ(dsParamEventService(task, 3), DS_PARAM_EVENT_RUNNING);
  CHECK_EQ(test.actions, 1);
  dsParamEventCancel(task);
  CHECK_EQ(task.status, DS_PARAM_EVENT_CANCELLED);
  CHECK_EQ(dsParamEventService(task, 10), DS_PARAM_EVENT_CANCELLED);
  CHECK_EQ(test.actions, 1);
  CHECK(test.trace == "D=3");
}

TEST(ds_param_events_count_preserves_full_binary64_magnitude) {
  linn::reset();
  DsParamEventTask task;
  dsParamEventInit(task);
  task.value = 9007199254740992.0;
  dsParamEventInitCount(task);
  CHECK_EQ(task.highest, 1);
  CHECK_EQ(task.remaining[1], 1u << 21);
  CHECK_EQ(task.remaining[0], 0u);
  dsParamEventConsumeCount(task);
  CHECK_EQ(task.remaining[1], (1u << 21) - 1);
  CHECK_EQ(task.remaining[0], 0xffffffffu);
  task.value = -2.5;
  dsParamEventInitCount(task);
  CHECK_EQ(task.remaining[0], 2u);
  dsParamEventConsumeCount(task);
  dsParamEventConsumeCount(task);
  CHECK_EQ(task.highest, 255);
  task.value = 1.7976931348623157e308;
  dsParamEventInitCount(task);
  CHECK_EQ(task.highest, 31);
  CHECK_EQ(task.remaining[31], 0xffffffffu);
  CHECK_EQ(task.remaining[0], 0u);
  CHECK(!task.infinite);
  uint64_t infinity = 0x7ff0000000000000ull;
  memcpy(&task.value, &infinity, sizeof(infinity));
  dsParamEventInitCount(task);
  CHECK(task.infinite);
  dsParamEventConsumeCount(task);
  CHECK(task.infinite);
}
