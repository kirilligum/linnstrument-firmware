/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsLeaseTestSource { DsEventRecord record; bool busy; bool corrupt; bool present; byte reads; };
static DsEventRead dsLeaseTestRead(void* raw, byte, byte, byte lane, DsEventRecord& record) {
  DsLeaseTestSource& source = *(DsLeaseTestSource*)raw;
  ++source.reads;
  if (source.busy) return DS_EVENT_BUSY;
  if (source.corrupt) return DS_EVENT_CORRUPT;
  if (lane != 1 || !source.present) return DS_EVENT_ABSENT;
  record = source.record;
  return DS_EVENT_READY;
}

TEST(ds_engine_event_lease_serializes_random_phase) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1, false, 2), DS_PARAM_READY);
  DsLeaseTestSource first = {};
  first.busy = first.present = true;
  first.record.target = DS_TARGET_SEQ_GRID_1;
  first.record.operation = DS_PARAM_WANDER;
  first.record.value = 1;
  first.record.order = 1;
  first.record.probability = 50;
  DsLeaseTestSource second = {};
  DsEngineEventAdapter a, b;
  dsEngineEventAdapterInitState(a);
  dsEngineEventAdapterInitState(b);
  CHECK(dsEngineEventAdapterInit(a, engine, dsLeaseTestRead, &first));
  CHECK(dsEngineEventAdapterInit(b, engine, dsLeaseTestRead, &second));
  DsEventAsyncOps opsA = dsEngineEventOperations(a), opsB = dsEngineEventOperations(b);
  DsEventAsyncTask phaseA, phaseB;
  dsEventAsyncInit(phaseA);
  dsEventAsyncInit(phaseB);
  CHECK(dsEventAsyncBegin(phaseA, opsA, 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(phaseA, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK(engine.randomOwner == &a);
  CHECK(dsEventAsyncBegin(phaseB, opsB, 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(phaseB, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(second.reads, 0);
  byte value = 0;
  CHECK(!dsEngineDraw(engine, 2, value));
  CHECK_EQ(dsEngineParamDraw(&engine, 2, value), DS_PARAM_BUSY);
  CHECK_EQ(random.calls, 0);
  CHECK(dsLfoAdvance(engine.lfos[0], 1000000));
  CHECK_EQ(random.calls, 0);
  first.busy = false;
  for (int i = 0; i < 100 && phaseA.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(phaseA, engine, 1);
  CHECK_EQ(phaseA.status, DS_EVENT_ASYNC_DONE);
  CHECK(engine.randomOwner == NULL);
  CHECK_EQ(random.calls, 2);
  CHECK_EQ(random.upper[0], 100);
  CHECK_EQ(random.upper[1], 2);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 1);
  CHECK_EQ(dsEventAsyncService(phaseB, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK(engine.randomOwner == &b);
  dsEventAsyncCancel(phaseB);
  CHECK(engine.randomOwner == NULL);
}

TEST(ds_engine_event_lease_cancel_releases_inflight_action) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsLeaseTestSource source = {};
  source.present = true;
  source.record.target = DS_TARGET_SEQ_SHUFFLE_1;
  source.record.operation = DS_EVENT_INVOKE;
  source.record.order = 1;
  source.record.probability = 100;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsLeaseTestRead, &source));
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  for (byte i = 0; i < 100 && task.stage != 3; ++i) dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.stage, 3);
  CHECK(adapter.shufflePending);
  dsEventAsyncCancel(task);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK(!adapter.shufflePending);
  CHECK(engine.randomOwner == NULL);
  byte value = 0;
  CHECK(dsEngineDraw(engine, 2, value));
}

TEST(ds_engine_event_lease_failure_releases_owner) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsLeaseTestSource source = {};
  source.corrupt = true;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsLeaseTestRead, &source));
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(task, engine, 1), DS_EVENT_ASYNC_FAILED);
  CHECK(engine.randomOwner == NULL);
  source.corrupt = false;
  source.present = true;
  source.record.target = 65535;
  source.record.operation = DS_PARAM_SET;
  source.record.order = 1;
  source.record.probability = 100;
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  for (byte i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_FAILED);
  CHECK(engine.randomOwner == NULL);
  byte value = 0;
  CHECK(dsEngineDraw(engine, 2, value));
}

TEST(ds_engine_event_lease_rejects_wrong_engine) {
  linn::reset();
  DsEngine engine, other;
  DsTestRandom random = {}, otherRandom = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsTestEngineInit(other, otherRandom));
  DsLeaseTestSource source = {};
  source.busy = true;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsLeaseTestRead, &source));
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(task, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(source.reads, 1);
  CHECK_EQ(dsEventAsyncService(task, other, 1), DS_EVENT_ASYNC_FAILED);
  CHECK_EQ(source.reads, 1);
  CHECK(engine.randomOwner == NULL);
  CHECK(other.randomOwner == NULL);
}

TEST(ds_engine_event_lease_standalone_excludes_other_adapters) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsLeaseTestSource source = {};
  DsEngineEventAdapter a, b;
  dsEngineEventAdapterInitState(a);
  dsEngineEventAdapterInitState(b);
  CHECK(dsEngineEventAdapterInit(a, engine, dsLeaseTestRead, &source));
  CHECK(dsEngineEventAdapterInit(b, engine, dsLeaseTestRead, &source));
  DsEventAsyncOps opsA = dsEngineEventOperations(a), opsB = dsEngineEventOperations(b);
  DsEventRecord record = {};
  record.operation = DS_PARAM_TRIGGER;
  record.target = DS_TARGET_SEQ_START_1;
  CHECK_EQ(opsA.begin(opsA.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(opsB.begin(opsB.context, engine, record), DS_EVENT_OP_BUSY);
  CHECK_EQ(opsA.poll(opsA.context, engine), DS_EVENT_OP_DONE);
  CHECK(engine.randomOwner == NULL);
  CHECK_EQ(opsB.begin(opsB.context, engine, record), DS_EVENT_OP_ACCEPTED);
  opsB.cancel(opsB.context);
  CHECK(engine.randomOwner == NULL);
}

TEST(ds_engine_event_lease_prevents_runtime_release) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsLeaseTestSource source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsLeaseTestRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 1));
  engine.runtime.lattice.enabled = false;
  CHECK_EQ(ops.lease(ops.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK(!dsAsyncEngineRelease(task));
  CHECK_EQ(ops.lease(ops.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsAsyncEngineRelease(task));
}
