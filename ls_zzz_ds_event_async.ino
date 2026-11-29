/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

void dsEventAsyncInit(DsEventAsyncTask& task) {
  memset(&task, 0, sizeof(task));
}

// The caller pins a coherent, immutable step snapshot for the task lifetime.
// Begin must have no side effects when busy. Poll may do work when pending.
boolean dsEventAsyncBegin(DsEventAsyncTask& task, const DsEventAsyncOps& ops,
                          byte segment, byte step, byte order) {
  if (task.status == DS_EVENT_ASYNC_RUNNING || !ops.read || !ops.draw || !ops.begin ||
      !ops.poll || !ops.cancel || segment < 1 || segment > 64 || step < 1 || step > 16 ||
      order < 1 || order > 2) return false;
  task.ops = ops;
  task.leaseEngine = NULL;
  task.segment = segment;
  task.step = step;
  task.order = order;
  task.present = 0;
  task.lane = 0;
  task.stage = 0;
  task.status = DS_EVENT_ASYNC_RUNNING;
  return true;
}

void dsEventAsyncCancel(DsEventAsyncTask& task) {
  if (task.status != DS_EVENT_ASYNC_RUNNING) return;
  if (task.stage == 3) task.ops.cancel(task.ops.context);
  if (task.leaseEngine) {
    task.ops.lease(task.ops.context, *task.leaseEngine, false);
    task.leaseEngine = NULL;
  }
  task.status = DS_EVENT_ASYNC_CANCELLED;
}

DsEventAsyncStatus dsEventAsyncService(DsEventAsyncTask& task, DsEngine& engine, byte budget) {
  if (task.status != DS_EVENT_ASYNC_RUNNING || !budget) return task.status;
  if (task.leaseEngine && task.leaseEngine != &engine) {
    dsEventAsyncCancel(task);
    task.status = DS_EVENT_ASYNC_FAILED;
    return task.status;
  }
  if (task.ops.lease && !task.leaseEngine) {
    DsEventOperationResult result = task.ops.lease(task.ops.context, engine, true);
    if (result == DS_EVENT_OP_BUSY) return task.status;
    if (result != DS_EVENT_OP_ACCEPTED) { task.status = DS_EVENT_ASYNC_FAILED; return task.status; }
    task.leaseEngine = &engine;
  }
  for (byte work = 0; work < budget && task.status == DS_EVENT_ASYNC_RUNNING; ++work) {
    if (task.stage == 0) {
      DsEventRead result = task.ops.read(task.ops.context, task.segment, task.step, task.lane + 1, task.record);
      if (result == DS_EVENT_BUSY) break;
      if (result == DS_EVENT_READY) {
        if (task.record.order < 1 || task.record.order > 2 || task.record.probability > 100) {
          task.status = DS_EVENT_ASYNC_FAILED;
          break;
        }
        task.present |= 1u << task.lane;
      }
      else if (result != DS_EVENT_ABSENT) { task.status = DS_EVENT_ASYNC_FAILED; break; }
      if (++task.lane == 15) { task.lane = 0; task.stage = 1; }
    }
    else if (task.stage == 1) {
      if (task.lane == 15) { task.status = DS_EVENT_ASYNC_DONE; continue; }
      if (!(task.present & (1u << task.lane))) { ++task.lane; continue; }
      DsEventRead result = task.ops.read(task.ops.context, task.segment, task.step, task.lane + 1, task.record);
      if (result == DS_EVENT_BUSY) break;
      if (result != DS_EVENT_READY || task.record.order < 1 || task.record.order > 2 ||
          task.record.probability > 100) { task.status = DS_EVENT_ASYNC_FAILED; break; }
      if (task.record.order != task.order) { ++task.lane; continue; }
      if (task.record.probability != 100) {
        byte draw = task.ops.draw(task.ops.context, 100);
        if (draw < 1 || draw > 100) { task.status = DS_EVENT_ASYNC_FAILED; break; }
        if (draw > task.record.probability) { ++task.lane; continue; }
      }
      task.stage = 2;
    }
    else if (task.stage == 2) {
      DsEventOperationResult result = task.ops.begin(task.ops.context, engine, task.record);
      if (result == DS_EVENT_OP_BUSY) break;
      if (result != DS_EVENT_OP_ACCEPTED) { task.status = DS_EVENT_ASYNC_FAILED; break; }
      task.stage = 3;
    }
    else {
      DsEventOperationProgress result = task.ops.poll(task.ops.context, engine);
      if (result == DS_EVENT_OP_PENDING) break;
      if (result != DS_EVENT_OP_DONE) {
        task.ops.cancel(task.ops.context);
        task.status = DS_EVENT_ASYNC_FAILED;
        break;
      }
      ++task.lane;
      task.stage = 1;
    }
  }
  if (task.status != DS_EVENT_ASYNC_RUNNING && task.leaseEngine) {
    if (task.ops.lease(task.ops.context, *task.leaseEngine, false) != DS_EVENT_OP_ACCEPTED)
      task.status = DS_EVENT_ASYNC_FAILED;
    task.leaseEngine = NULL;
  }
  return task.status;
}

DsEventOperationResult dsEventParamBegin(DsEventParamAdapter& adapter, const DsEventRecord& event) {
  byte limit = (event.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1;
  if ((event.flags & ~(DS_EVENT_PARAM_RAW | DS_EVENT_PARAM_LIMIT_MASK)) || limit > DS_PARAM_LIMIT_WRAP ||
      event.operation > DS_PARAM_WANDER) return DS_EVENT_OP_FAILED;
  if (!dsParamEventBegin(adapter.task, adapter.ops, event.target, event.operation, limit,
                         event.flags & DS_EVENT_PARAM_RAW, event.value, event.minimum, event.maximum))
    return DS_EVENT_OP_FAILED;
  return DS_EVENT_OP_ACCEPTED;
}

DsEventOperationProgress dsEventParamPoll(DsEventParamAdapter& adapter) {
  DsParamEventStatus status = dsParamEventService(adapter.task, 1);
  if (status == DS_PARAM_EVENT_RUNNING) return DS_EVENT_OP_PENDING;
  return status == DS_PARAM_EVENT_DONE ? DS_EVENT_OP_DONE : DS_EVENT_OP_ERROR;
}

void dsEventParamCancel(DsEventParamAdapter& adapter) {
  dsParamEventCancel(adapter.task);
}
