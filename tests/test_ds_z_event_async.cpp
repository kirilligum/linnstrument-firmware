/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsAsyncEventTest {
  DsParamEventTest parameter;
  DsEventParamAdapter adapter;
  DsEventRecord records[15];
  bool present[15];
  byte busyLane;
  byte corruptLane;
  byte probabilityDraws;
  byte begins;
  byte cancels;
  bool beginBusy;
};

static DsEventRead dsAsyncTestRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  DsAsyncEventTest& test = *(DsAsyncEventTest*)raw;
  if (segment != 2 || step != 3 || lane == test.corruptLane) return DS_EVENT_CORRUPT;
  if (lane == test.busyLane) return DS_EVENT_BUSY;
  if (!test.present[lane - 1]) return DS_EVENT_ABSENT;
  event = test.records[lane - 1];
  return DS_EVENT_READY;
}

static byte dsAsyncTestDraw(void* raw, byte maximum) {
  DsAsyncEventTest& test = *(DsAsyncEventTest*)raw;
  if (maximum != 100) return 0;
  ++test.probabilityDraws;
  return 1;
}

static DsEventOperationResult dsAsyncTestBegin(void* raw, DsEngine&, const DsEventRecord& event) {
  DsAsyncEventTest& test = *(DsAsyncEventTest*)raw;
  if (test.beginBusy) return DS_EVENT_OP_BUSY;
  ++test.begins;
  return dsEventParamBegin(test.adapter, event);
}

static DsEventOperationProgress dsAsyncTestPoll(void* raw, DsEngine&) {
  return dsEventParamPoll(((DsAsyncEventTest*)raw)->adapter);
}

static void dsAsyncTestCancel(void* raw) {
  DsAsyncEventTest& test = *(DsAsyncEventTest*)raw;
  ++test.cancels;
  dsEventParamCancel(test.adapter);
}

static void dsAsyncTestInit(DsAsyncEventTest& test) {
  test.parameter.value = 2;
  test.parameter.draw = 2;
  dsParamEventInit(test.adapter.task);
  test.adapter.ops = dsParamTestOps(test.parameter);
}

static DsEventAsyncOps dsAsyncTestOps(DsAsyncEventTest& test) {
  DsEventAsyncOps ops = {&test, dsAsyncTestRead, dsAsyncTestDraw,
    dsAsyncTestBegin, dsAsyncTestPoll, dsAsyncTestCancel};
  return ops;
}

TEST(ds_async_events_preserve_lane_order_and_probability_on_retry) {
  linn::reset();
  DsAsyncEventTest test = {};
  dsAsyncTestInit(test);
  test.present[0] = test.present[1] = test.present[2] = test.present[14] = true;
  test.records[0].target = 42;
  test.records[0].order = 1;
  test.records[0].probability = 50;
  test.records[0].operation = DS_PARAM_INCREMENT;
  test.records[0].flags = DS_PARAM_LIMIT_WRAP << 1;
  test.records[0].value = 3;
  test.records[0].minimum = 2;
  test.records[0].maximum = 4;
  test.records[1] = test.records[0];
  test.records[1].probability = 0;
  test.records[2] = test.records[0];
  test.records[2].probability = 100;
  test.records[2].operation = DS_PARAM_SET;
  test.records[2].value = 7;
  test.records[14] = test.records[2];
  test.records[14].order = 2;
  test.busyLane = 15;
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  DsEngine engine = {};
  CHECK(dsEventAsyncBegin(task, dsAsyncTestOps(test), 2, 3, 1));
  CHECK_EQ(dsEventAsyncService(task, engine, 40), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(test.parameter.actions, 0);
  CHECK_EQ(test.probabilityDraws, 0);
  test.busyLane = 0;
  test.beginBusy = true;
  for (byte i = 0; i < 8 && task.stage != 2; ++i) dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.stage, 2);
  CHECK_EQ(test.probabilityDraws, 1);
  CHECK_EQ(dsEventAsyncService(task, engine, 10), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(test.probabilityDraws, 1);
  CHECK_EQ(test.begins, 0);
  test.beginBusy = false;
  for (int i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 3);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(test.begins, 2);
  CHECK_EQ(test.probabilityDraws, 2);
  CHECK(test.parameter.trace == "D=3|D=4|S=2|S=7");
}

TEST(ds_async_events_validate_before_applying_any_lane) {
  linn::reset();
  DsAsyncEventTest test = {};
  dsAsyncTestInit(test);
  test.present[0] = true;
  test.records[0].order = 1;
  test.records[0].probability = 100;
  test.corruptLane = 15;
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  DsEngine engine = {};
  CHECK(dsEventAsyncBegin(task, dsAsyncTestOps(test), 2, 3, 1));
  CHECK_EQ(dsEventAsyncService(task, engine, 40), DS_EVENT_ASYNC_FAILED);
  CHECK_EQ(test.begins, 0);
  CHECK_EQ(test.parameter.actions, 0);
  CHECK_EQ(test.probabilityDraws, 0);
}

TEST(ds_async_events_cancel_in_flight_without_replaying_actions) {
  linn::reset();
  DsAsyncEventTest test = {};
  dsAsyncTestInit(test);
  test.present[0] = true;
  test.records[0].target = 42;
  test.records[0].order = 1;
  test.records[0].probability = 100;
  test.records[0].operation = DS_PARAM_INCREMENT;
  test.records[0].flags = DS_PARAM_LIMIT_WRAP << 1;
  test.records[0].value = 3;
  test.records[0].minimum = 2;
  test.records[0].maximum = 4;
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  DsEngine engine = {};
  CHECK(dsEventAsyncBegin(task, dsAsyncTestOps(test), 2, 3, 1));
  for (byte i = 0; i < 50 && test.parameter.actions == 0; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(test.parameter.actions, 1);
  dsEventAsyncCancel(task);
  CHECK_EQ(test.cancels, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK_EQ(test.adapter.task.status, DS_PARAM_EVENT_CANCELLED);
  CHECK_EQ(dsEventAsyncService(task, engine, 10), DS_EVENT_ASYNC_CANCELLED);
  CHECK_EQ(test.parameter.actions, 1);
}

TEST(ds_async_events_reject_unknown_parameter_flags) {
  linn::reset();
  DsAsyncEventTest test = {};
  dsAsyncTestInit(test);
  test.present[0] = true;
  test.records[0].target = 42;
  test.records[0].order = 1;
  test.records[0].probability = 100;
  test.records[0].operation = DS_PARAM_SET;
  test.records[0].flags = 0x80;
  test.records[0].value = 7;
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  DsEngine engine = {};
  CHECK(dsEventAsyncBegin(task, dsAsyncTestOps(test), 2, 3, 1));
  for (byte i = 0; i < 50 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_FAILED);
  CHECK_EQ(test.parameter.actions, 0);
}

TEST(ds_async_events_cancel_operation_on_callback_failure) {
  linn::reset();
  DsAsyncEventTest test = {};
  dsAsyncTestInit(test);
  test.parameter.failAction = 1;
  test.present[0] = true;
  test.records[0].target = 42;
  test.records[0].order = 1;
  test.records[0].probability = 100;
  test.records[0].operation = DS_PARAM_SET;
  test.records[0].value = 7;
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  DsEngine engine = {};
  CHECK(dsEventAsyncBegin(task, dsAsyncTestOps(test), 2, 3, 1));
  for (byte i = 0; i < 50 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_FAILED);
  CHECK_EQ(test.parameter.actions, 0);
  CHECK_EQ(test.cancels, 1);
}
