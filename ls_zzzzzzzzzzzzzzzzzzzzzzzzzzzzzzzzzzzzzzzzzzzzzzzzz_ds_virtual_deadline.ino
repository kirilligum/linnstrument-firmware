/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

enum DsVirtualDeadlinePhase { DS_VD_IDLE, DS_VD_OUTPUT, DS_VD_REPAIR, DS_VD_COMMIT };

static boolean dsVirtualDeadlineStopping(const DsVirtualDeadlineSource& source) {
  return source.stopOwner || (source.queue && (source.queue->stopOwner || !dsVirtualBankClearAllowsQueue(*source.queue))) ||
    (source.output == dsVirtualClockBusLow && source.context &&
    ((const DsVirtualClockBus*)source.context)->stopOwner);
}

static boolean dsVirtualDeadlineValid(const DsVirtualDeadlineSource& source) {
  return source.queue && source.queue->deadlineOwner == &source && source.output && source.context && source.serial && source.source < 8 &&
    source.phase <= DS_VD_COMMIT && (!source.phase || source.reserved) &&
    !dsStoreOverlaps(&source, sizeof(source), source.queue, sizeof(*source.queue));
}
static DsTimelineDispatch dsVirtualDeadlineFail(DsVirtualDeadlineSource& source) {
  source.fault = true; source.servicing = false; return DS_TIMELINE_DISPATCH_ERROR;
}
boolean dsVirtualDeadlineInit(DsVirtualDeadlineSource& source, DsVirtualClockQueue& queue,
    byte sourceIndex, DsVirtualDeadlineOutput output, void* context) {
  if (source.stopOwner || source.active || source.servicing || source.serial == UINT64_MAX || sourceIndex >= 8 || !output || !context ||
      !queue.active || queue.fault || queue.busy || queue.draining || queue.stopOwner || queue.deadlineOwner || !dsVirtualClockQueueValid(queue) ||
      dsStoreOverlaps(&source, sizeof(source), &queue, sizeof(queue)) ||
      dsStoreOverlaps(&source, sizeof(source), context, 1) ||
      dsStoreOverlaps(&source, sizeof(source), queue.device.context, 1)) return false;
  if (!source.serial) source.serial = 1;
  memset(&source.operation, 0, sizeof(source.operation));
  source.queue = &queue; source.output = output; source.context = context; source.source = sourceIndex;
  source.phase = DS_VD_IDLE; source.reserved = source.reported = source.fault = false;
  queue.deadlineOwner = &source; source.active = true; return true;
}
boolean dsVirtualDeadlineClose(DsVirtualDeadlineSource& source) {
  if (!source.active || dsVirtualDeadlineStopping(source) || source.servicing || source.fault || !dsVirtualDeadlineValid(source) ||
      source.reserved || source.phase || source.operation.queue || !source.queue->active ||
      source.queue->fault || source.queue->busy || source.queue->draining || source.queue->count ||
      source.serial == UINT64_MAX) return false;
  ++source.serial; source.queue->deadlineOwner = NULL; source.active = false; return true;
}
boolean dsVirtualDeadlineAbort(DsVirtualDeadlineSource& source) {
  if (!source.active || dsVirtualDeadlineStopping(source) || source.servicing || source.serial == UINT64_MAX ||
      !source.queue || source.queue->deadlineOwner != &source) return false;
  if (source.operation.queue && !dsVirtualClockAsyncAbort(source.operation)) return false;
  ++source.serial; source.queue->deadlineOwner = NULL; source.queue->fault = true;
  source.fault = true; source.active = false; source.reserved = false; return true;
}

DsTimelineProbe dsVirtualDeadlinePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsVirtualDeadlineSource& source = *(DsVirtualDeadlineSource*)context;
  if (!source.active || source.fault || !dsVirtualDeadlineValid(source) ||
      dsStoreOverlaps(&source, sizeof(source), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&source, sizeof(source), &token, sizeof(token)) ||
      dsStoreOverlaps(source.queue, sizeof(*source.queue), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(source.queue, sizeof(*source.queue), &token, sizeof(token)) ||
      dsStoreOverlaps(source.queue->device.context, 1, &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(source.queue->device.context, 1, &token, sizeof(token)) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token))) return DS_TIMELINE_SOURCE_ERROR;
  if (source.servicing || dsVirtualDeadlineStopping(source)) return DS_TIMELINE_SOURCE_BUSY;
  DsVirtualClockQueue& queue = *source.queue;
  if (source.reserved) {
    if (!queue.active || queue.fault || !dsVirtualClockQueueValid(queue) ||
        ((source.phase == DS_VD_IDLE || source.phase == DS_VD_OUTPUT) &&
         (queue.busy || queue.count != source.count || queue.now != source.observedNow ||
          queue.draining != source.observedDraining || queue.drainInclusive != source.observedInclusive)))
      return DS_TIMELINE_SOURCE_ERROR;
    timestamp = source.deadline; token = source.serial; return DS_TIMELINE_ITEM;
  }
  if (!queue.active || queue.fault || !dsVirtualClockQueueValid(queue) || source.operation.queue || source.phase)
    return DS_TIMELINE_SOURCE_ERROR;
  if (queue.busy || (queue.draining && !queue.drainInclusive)) return DS_TIMELINE_SOURCE_BUSY;
  if (!queue.count) { queue.draining = false; return DS_TIMELINE_EMPTY; }
  uint32_t root = 0;
  source.servicing = true;
  DsVirtualDeadlineSource before; memcpy(&before, &source, sizeof(source));
  queue.busy = true;
  if (!dsVirtualClockQueueRead(queue, 0, root) || (uint32_t)(root - queue.now) > 0x7fffffffu ||
      memcmp(&source, &before, sizeof(source))) {
    dsVirtualClockQueueFail(queue); source.fault = true; source.servicing = false; return DS_TIMELINE_SOURCE_ERROR;
  }
  queue.busy = false; source.servicing = false;
  if (queue.draining && root != queue.now) queue.draining = false;
  if (source.serial == UINT64_MAX) { source.fault = true; return DS_TIMELINE_SOURCE_ERROR; }
  source.deadline = root; source.count = queue.count; source.observedNow = queue.now;
  source.observedDraining = queue.draining; source.observedInclusive = queue.drainInclusive; source.reserved = true;
  timestamp = root; token = source.serial; return DS_TIMELINE_ITEM;
}
boolean dsVirtualDeadlineRelease(void* context, uint64_t token) {
  if (!context) return false;
  DsVirtualDeadlineSource& source = *(DsVirtualDeadlineSource*)context;
  if (!source.active || dsVirtualDeadlineStopping(source) || source.fault || source.servicing || !dsVirtualDeadlineValid(source) ||
      !source.reserved || source.phase || token != source.serial || source.serial == UINT64_MAX ||
      !source.queue->active || source.queue->fault || source.queue->busy ||
      source.queue->count != source.count || source.queue->now != source.observedNow ||
      source.queue->draining != source.observedDraining || source.queue->drainInclusive != source.observedInclusive) return false;
  source.reserved = false; ++source.serial; return true;
}
boolean dsVirtualDeadlineCommit(void* context, uint64_t token) {
  if (!context) return false;
  DsVirtualDeadlineSource& source = *(DsVirtualDeadlineSource*)context;
  if (!source.active || dsVirtualDeadlineStopping(source) || source.fault || source.servicing || !dsVirtualDeadlineValid(source) ||
      !source.reserved || source.phase != DS_VD_COMMIT || token != source.serial || source.serial == UINT64_MAX ||
      source.operation.queue || !source.queue->active || source.queue->fault || source.queue->busy ||
      source.queue->now != source.deadline || source.queue->count != source.count - 1u) return false;
  if (!source.queue->count) source.queue->draining = false;
  source.reserved = false; source.phase = DS_VD_IDLE; ++source.serial; return true;
}

// Keep the output callback snapshots out of the heap-repair call chain. Both
// paths can be reached by one dispatch, but their snapshots need not coexist.
static __attribute__((noinline)) DsTimelineDispatch dsVirtualDeadlineOutputAndStart(
    DsVirtualDeadlineSource& source, uint32_t timestamp) {
  DsVirtualDeadlineSource before;
  DsVirtualClockQueue beforeQueue;
  memcpy(&before, &source, sizeof(source)); memcpy(&beforeQueue, source.queue, sizeof(beforeQueue));
  DsTimelineDispatch result = source.output(source.context, timestamp, source.phase == DS_VD_OUTPUT);
  if (memcmp(&source, &before, sizeof(source)) || memcmp(before.queue, &beforeQueue, sizeof(beforeQueue)))
    return dsVirtualDeadlineFail(source);
  if (result == DS_TIMELINE_PENDING) { source.phase = DS_VD_OUTPUT; source.servicing = false; return result; }
  if (result != DS_TIMELINE_ACCEPTED ||
      dsVirtualClockAsyncService(source.operation, *source.queue, timestamp, true) != DS_VCLOCK_ASYNC_PENDING)
    return dsVirtualDeadlineFail(source);
  source.phase = DS_VD_REPAIR;
  return DS_TIMELINE_ACCEPTED;
}

DsTimelineDispatch dsVirtualDeadlineDispatch(void* context, byte sourceIndex, uint32_t timestamp,
                                             uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsVirtualDeadlineSource& source = *(DsVirtualDeadlineSource*)context;
  if (!source.active || dsVirtualDeadlineStopping(source) || source.fault || source.servicing || !dsVirtualDeadlineValid(source) ||
      !source.reserved || sourceIndex != source.source || timestamp != source.deadline || token != source.serial ||
      (resume ? (source.phase != DS_VD_OUTPUT && source.phase != DS_VD_REPAIR) : source.phase != DS_VD_IDLE) ||
      !source.queue->active || source.queue->fault || !dsVirtualClockQueueValid(*source.queue) ||
      ((source.phase == DS_VD_IDLE || source.phase == DS_VD_OUTPUT) &&
       (source.queue->busy || source.queue->count != source.count || source.queue->now != source.observedNow ||
        source.queue->draining != source.observedDraining || source.queue->drainInclusive != source.observedInclusive)) ||
      (source.phase == DS_VD_REPAIR &&
       (!source.queue->busy || source.operation.queue != source.queue)))
    return DS_TIMELINE_DISPATCH_ERROR;
  source.servicing = true;
  if (source.phase == DS_VD_IDLE || source.phase == DS_VD_OUTPUT) {
    DsTimelineDispatch result = dsVirtualDeadlineOutputAndStart(source, timestamp);
    if (result != DS_TIMELINE_ACCEPTED) return result;
  }
  DsVirtualClockQueue* originalQueue = source.queue;
  DsVirtualDeadlineOutput originalOutput = source.output;
  void* originalContext = source.context;
  uint64_t originalSerial = source.serial;
  uint32_t originalDeadline = source.deadline, originalCount = source.count, originalNow = source.observedNow;
  byte originalIndex = source.source;
  boolean originalReported = source.reported, originalDraining = source.observedDraining;
  boolean originalInclusive = source.observedInclusive;
  boolean expired = false; uint32_t deadline = 0;
  DsVirtualClockAsyncResult result = dsVirtualClockAsyncPoll(source.operation, expired, deadline);
  if (!source.active || !source.servicing || source.fault || !source.reserved || source.phase != DS_VD_REPAIR ||
      source.queue != originalQueue || source.output != originalOutput || source.context != originalContext ||
      source.serial != originalSerial || source.deadline != originalDeadline || source.count != originalCount ||
      source.observedNow != originalNow || source.source != originalIndex || source.reported != originalReported ||
      source.observedDraining != originalDraining || source.observedInclusive != originalInclusive)
    return dsVirtualDeadlineFail(source);
  if (result == DS_VCLOCK_ASYNC_DUE || (result == DS_VCLOCK_ASYNC_DONE && expired)) {
    if (!expired || deadline != timestamp || source.reported) return dsVirtualDeadlineFail(source);
    source.reported = true;
  }
  if (result == DS_VCLOCK_ASYNC_PENDING || result == DS_VCLOCK_ASYNC_DUE) {
    source.servicing = false; return DS_TIMELINE_PENDING;
  }
  if (result != DS_VCLOCK_ASYNC_DONE || !source.reported) return dsVirtualDeadlineFail(source);
  source.reported = false; source.phase = DS_VD_COMMIT; source.servicing = false;
  return DS_TIMELINE_ACCEPTED;
}
