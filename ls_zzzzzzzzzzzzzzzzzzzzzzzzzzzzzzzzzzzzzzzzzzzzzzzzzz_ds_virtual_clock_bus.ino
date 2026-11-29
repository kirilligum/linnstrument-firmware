/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsVirtualClockBusValid(const DsVirtualClockBus& owner) {
  return owner.bus && owner.deadline && owner.deadline->queue &&
    owner.deadline->queue->deadlineOwner == owner.deadline && owner.stopOwner == owner.deadline->stopOwner &&
    owner.stopOwner == owner.deadline->queue->stopOwner &&
    owner.deadline->context == &owner && owner.deadline->output == dsVirtualClockBusLow &&
    (!owner.ccSink || (owner.ccSink->active && owner.ccSink->owner == &owner)) &&
    !dsStoreOverlaps(&owner, sizeof(owner), owner.bus, sizeof(*owner.bus)) &&
    !dsStoreOverlaps(&owner, sizeof(owner), owner.deadline, sizeof(*owner.deadline));
}
static boolean dsScratchSharedRouteValid(const DsVirtualClockBus& owner) {
  const DsVirtualCvCcRoute* route = owner.scratchSharedRoute;
  if (!route) return true;
  byte low, high;
  return owner.ccSink && route->enabled && route->channel == owner.scratchChannel &&
    route->control == owner.scratchControl && route->minimum == owner.scratchMinimum &&
    route->maximum == owner.scratchMaximum && owner.ccSink->channel == owner.scratchChannel &&
    owner.ccSink->control == owner.scratchControl && dsVirtualCvCcValue(*route, 0, low) &&
    dsVirtualCvCcValue(*route, 655360, high) && low == owner.ccSink->lowValue &&
    high == owner.ccSink->highValue;
}
static DsVirtualClockBusResult dsVirtualClockBusFail(DsVirtualClockBus& owner) {
  if (owner.bus) dsVirtualCvBusGate(*owner.bus, false);
  owner.fault = true; owner.servicing = false; return DS_VCLOCK_BUS_FAULT;
}
boolean dsVirtualClockBusInit(DsVirtualClockBus& owner, DsVirtualCvBus& bus,
                              DsVirtualDeadlineSource& deadline) {
  if (!dsVirtualBankClearAllowsBus(bus)) return false;
  if (owner.stopOwner) return false;
  if (owner.active || owner.servicing || !deadline.active || deadline.fault || deadline.servicing || deadline.stopOwner ||
      deadline.reserved || deadline.phase || deadline.operation.queue || !deadline.queue ||
      !deadline.queue->active || deadline.queue->fault || deadline.queue->busy || deadline.queue->draining ||
      deadline.queue->stopOwner || deadline.queue->deadlineOwner != &deadline || deadline.queue->count ||
      deadline.context != &owner || deadline.output != dsVirtualClockBusLow ||
      bus.voltage || bus.pulseActive ||
      dsStoreOverlaps(&owner, sizeof(owner), &bus, sizeof(bus)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(&owner, sizeof(owner), deadline.queue, sizeof(*deadline.queue)) ||
      dsStoreOverlaps(&owner, sizeof(owner), deadline.queue->device.context, 1) ||
      dsStoreOverlaps(&bus, sizeof(bus), deadline.queue->device.context, 1) ||
      dsStoreOverlaps(&bus, sizeof(bus), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(&bus, sizeof(bus), deadline.queue, sizeof(*deadline.queue))) return false;
  memset(&owner.operation, 0, sizeof(owner.operation));
  owner.bus = &bus; owner.deadline = &deadline; owner.last = deadline.queue->now;
  owner.ccSink = NULL; owner.engineOwner = NULL; owner.highEdgePending = false;
  owner.pendingTime = owner.last; owner.fault = false; owner.active = true; return true;
}
boolean dsVirtualClockBusBindCc(DsVirtualClockBus& owner, DsClockCcSink& sink) {
  if (!dsVirtualBankClearAllowsClock(owner)) return false;
  if (owner.stopOwner) return false;
  if (!owner.active || owner.fault || owner.servicing || !dsVirtualClockBusValid(owner) ||
      owner.ccSink || owner.engineOwner || owner.operation.queue || owner.highEdgePending || owner.bus->voltage || owner.bus->pulseActive ||
      !owner.deadline->active || owner.deadline->fault || owner.deadline->servicing || owner.deadline->reserved ||
      owner.deadline->phase || owner.deadline->operation.queue ||
      !owner.deadline->queue->active || owner.deadline->queue->fault || owner.deadline->queue->busy ||
      owner.deadline->queue->draining || owner.deadline->queue->count ||
      !sink.active || sink.owner || sink.sent || sink.pending || sink.high ||
      dsStoreOverlaps(&owner, sizeof(owner), &sink, sizeof(sink)) ||
      dsStoreOverlaps(owner.bus, sizeof(*owner.bus), &sink, sizeof(sink)) ||
      dsStoreOverlaps(owner.deadline, sizeof(*owner.deadline), &sink, sizeof(sink)) ||
      dsStoreOverlaps(owner.deadline->queue, sizeof(*owner.deadline->queue), &sink, sizeof(sink)) ||
      dsStoreOverlaps(owner.deadline->queue->device.context, 1, &sink, sizeof(sink))) return false;
  owner.ccSink = &sink; sink.owner = &owner;
  return true;
}
DsTimelineDispatch dsVirtualClockBusQuietCc(DsVirtualClockBus& owner, uint32_t timestamp) {
  if (!dsVirtualBankClearAllowsClock(owner)) return DS_TIMELINE_DISPATCH_ERROR;
  if (owner.stopOwner) return DS_TIMELINE_DISPATCH_ERROR;
  if (!owner.active || owner.servicing || !dsVirtualClockBusValid(owner) || !owner.ccSink)
    return DS_TIMELINE_DISPATCH_ERROR;
  DsClockCcSink& sink = *owner.ccSink;
  if (sink.pending && (sink.pendingHigh || !sink.high) && !dsClockCcCancelPending(sink))
    return DS_TIMELINE_DISPATCH_ERROR;
  if (!sink.high) return DS_TIMELINE_ACCEPTED;
  DsTimelineDispatch result = dsClockCcEmit(sink, timestamp, false, sink.pending);
  if (result == DS_TIMELINE_ACCEPTED && owner.scratchSharedRoute && dsScratchSharedRouteValid(owner)) {
    owner.scratchSharedRoute->sent = true;
    owner.scratchSharedRoute->lastValue = sink.lowValue;
    owner.scratchSharedRoute->lastSentMicros = timestamp;
  }
  return result;
}
boolean dsVirtualClockBusClose(DsVirtualClockBus& owner) {
  if (!dsVirtualBankClearAllowsClock(owner)) return false;
  if (owner.stopOwner) return false;
  if (!owner.active || owner.fault || owner.servicing || !dsVirtualClockBusValid(owner) || owner.engineOwner || owner.operation.queue || owner.highEdgePending ||
      (owner.ccSink && (!owner.ccSink->active || owner.ccSink->owner != &owner || owner.ccSink->pending || owner.ccSink->high)) ||
      !owner.deadline->active || owner.deadline->fault || owner.deadline->reserved || owner.deadline->phase ||
      !owner.deadline->queue->active || owner.deadline->queue->fault ||
      owner.deadline->queue->busy || owner.deadline->queue->draining || owner.deadline->queue->count ||
      owner.bus->voltage || owner.bus->pulseActive) return false;
  if (owner.ccSink) owner.ccSink->owner = NULL;
  owner.scratchSharedRoute = NULL;
  owner.active = false; return true;
}
boolean dsVirtualClockBusAbort(DsVirtualClockBus& owner) {
  if (!dsVirtualBankClearAllowsClock(owner)) return false;
  if (!owner.active) return false;
  if (owner.stopOwner || (owner.deadline && (owner.deadline->stopOwner ||
      (owner.deadline->queue && owner.deadline->queue->stopOwner)))) return false;
  if (owner.servicing || !owner.bus ||
      (owner.ccSink && (!owner.ccSink->active || owner.ccSink->owner != &owner || owner.ccSink->pending || owner.ccSink->high))) return false;
  dsVirtualCvBusGate(*owner.bus, false);
  if (owner.operation.queue && !dsVirtualClockAsyncAbort(owner.operation)) { owner.fault = true; return false; }
  if (owner.ccSink) owner.ccSink->owner = NULL;
  owner.scratchSharedRoute = NULL;
  owner.fault = true; owner.active = false; return true;
}
DsVirtualClockBusResult dsVirtualClockBusAdvance(DsVirtualClockBus& owner, uint32_t now) {
  if (!dsVirtualBankClearAllowsClock(owner)) return DS_VCLOCK_BUS_INVALID;
  if (owner.stopOwner) return DS_VCLOCK_BUS_INVALID;
  if (!owner.active || owner.servicing || !dsVirtualClockBusValid(owner) || owner.operation.queue || owner.highEdgePending)
    return DS_VCLOCK_BUS_INVALID;
  if (owner.fault || owner.deadline->fault || owner.deadline->queue->fault) return dsVirtualClockBusFail(owner);
  DsVirtualDeadlineSource* source = owner.deadline;
  DsVirtualClockQueue* queue = source->queue;
  if (!source->active || source->servicing || source->reserved || source->phase || source->operation.queue ||
      !queue->active || queue->busy || queue->draining ||
      (uint32_t)(now - owner.last) > 0x7fffffffu || (uint32_t)(now - queue->now) > 0x7fffffffu)
    return DS_VCLOCK_BUS_INVALID;
  owner.servicing = true;
  DsVirtualClockBus before; DsVirtualDeadlineSource beforeSource; DsVirtualCvBus beforeBus;
  DsClockCcSink beforeSink;
  memcpy(&before, &owner, sizeof(before));
  memcpy(&beforeSource, source, sizeof(beforeSource));
  memcpy(&beforeBus, owner.bus, sizeof(beforeBus));
  if (owner.ccSink) memcpy(&beforeSink, owner.ccSink, sizeof(beforeSink));
  boolean available = false; uint32_t root = 0;
  DsVirtualClockRootResult result = dsVirtualClockQueuePeekRoot(*queue, available, root);
  if (memcmp(&owner, &before, sizeof(before)) || memcmp(source, &beforeSource, sizeof(beforeSource)) ||
      memcmp(before.bus, &beforeBus, sizeof(beforeBus)) ||
      (before.ccSink && memcmp(before.ccSink, &beforeSink, sizeof(beforeSink)))) {
    memcpy(&owner, &before, sizeof(owner));
    memcpy(source, &beforeSource, sizeof(beforeSource));
    if (before.ccSink) memcpy(before.ccSink, &beforeSink, sizeof(beforeSink));
    dsVirtualCvBusGate(*before.bus, false);
    owner.fault = true; owner.servicing = false;
    return DS_VCLOCK_BUS_FAULT;
  }
  if (result == DS_VCLOCK_ROOT_FAULT) return dsVirtualClockBusFail(owner);
  if (result != DS_VCLOCK_ROOT_READY) { owner.servicing = false; return DS_VCLOCK_BUS_INVALID; }
  if (available && (uint32_t)(root - queue->now) <= (uint32_t)(now - queue->now)) {
    owner.servicing = false; return DS_VCLOCK_BUS_DUE;
  }
  queue->now = now;
  owner.servicing = false;
  return DS_VCLOCK_BUS_READY;
}
boolean dsVirtualClockBusRebaseDetached(DsVirtualClockBus& owner, uint32_t now, boolean producersStopped) {
  if (!producersStopped || !owner.active || owner.fault || owner.servicing || owner.engineOwner || owner.stopOwner ||
      !dsVirtualClockBusValid(owner) || owner.operation.queue || owner.highEdgePending || !owner.bus ||
      owner.bus->voltage || owner.bus->pulseActive || !owner.deadline || !owner.deadline->active ||
      owner.deadline->fault || owner.deadline->servicing || owner.deadline->reserved || owner.deadline->phase ||
      owner.deadline->operation.queue || !owner.deadline->queue || owner.deadline->queue->count ||
      (owner.ccSink && (!owner.ccSink->active || owner.ccSink->owner != &owner || owner.ccSink->pending || owner.ccSink->high))) return false;
  if (dsVirtualClockBusAdvance(owner, now) != DS_VCLOCK_BUS_READY) return false;
  owner.last = now;
  return true;
}


DsVirtualClockBusResult dsVirtualClockBusBeginHigh(DsVirtualClockBus& owner, uint32_t now, uint32_t duration) {
  if (!dsVirtualBankClearAllowsClock(owner)) return DS_VCLOCK_BUS_INVALID;
  if (owner.stopOwner) return DS_VCLOCK_BUS_INVALID;
  if (!owner.active || owner.servicing || !dsVirtualClockBusValid(owner) || owner.operation.queue || owner.highEdgePending)
    return DS_VCLOCK_BUS_INVALID;
  if (owner.fault || owner.deadline->fault || owner.deadline->queue->fault) return dsVirtualClockBusFail(owner);
  if (!owner.deadline->active || owner.deadline->servicing || owner.deadline->reserved || owner.deadline->phase ||
      owner.deadline->operation.queue || (uint32_t)(now - owner.last) > 0x7fffffffu ||
      now != owner.deadline->queue->now) return DS_VCLOCK_BUS_INVALID;
  DsVirtualClockAsyncResult result = dsVirtualClockAsyncSchedule(owner.operation, *owner.deadline->queue, now, duration);
  if (result == DS_VCLOCK_ASYNC_FULL) return DS_VCLOCK_BUS_FULL;
  if (result == DS_VCLOCK_ASYNC_FAULT) return dsVirtualClockBusFail(owner);
  if (result != DS_VCLOCK_ASYNC_PENDING) return DS_VCLOCK_BUS_INVALID;
  owner.pendingTime = now;
  return DS_VCLOCK_BUS_PENDING;
}
DsVirtualClockBusResult dsVirtualClockBusPoll(DsVirtualClockBus& owner) {
  if (owner.active && !dsScratchSharedRouteValid(owner)) return dsVirtualClockBusFail(owner);
  if (!dsVirtualBankClearAllowsClock(owner)) return DS_VCLOCK_BUS_INVALID;
  if (owner.stopOwner) return DS_VCLOCK_BUS_INVALID;
  if (!owner.active || owner.servicing || !dsVirtualClockBusValid(owner) ||
      (!owner.operation.queue && !owner.highEdgePending))
    return DS_VCLOCK_BUS_INVALID;
  if (owner.fault) return DS_VCLOCK_BUS_FAULT;
  if (!owner.deadline->active || owner.deadline->fault || owner.deadline->reserved || owner.deadline->phase ||
      owner.deadline->operation.queue || (owner.operation.queue && owner.operation.queue != owner.deadline->queue))
    return dsVirtualClockBusFail(owner);
  owner.servicing = true;
  if (owner.highEdgePending) {
    if (!owner.ccSink || !owner.ccSink->active) return dsVirtualClockBusFail(owner);
    DsTimelineDispatch edge = dsClockCcEmit(*owner.ccSink, owner.pendingTime, true, owner.ccSink->pending);
    if (edge == DS_TIMELINE_PENDING) { owner.servicing = false; return DS_VCLOCK_BUS_PENDING; }
    if (edge != DS_TIMELINE_ACCEPTED) return dsVirtualClockBusFail(owner);
    if (owner.scratchSharedRoute) {
      owner.scratchSharedRoute->sent = true;
      owner.scratchSharedRoute->lastValue = owner.ccSink->highValue;
      owner.scratchSharedRoute->lastSentMicros = owner.pendingTime;
    }
    owner.highEdgePending = false;
    dsVirtualCvBusGate(*owner.bus, true);
    owner.last = owner.pendingTime; owner.servicing = false; return DS_VCLOCK_BUS_READY;
  }
  DsVirtualCvBus* originalBus = owner.bus;
  DsVirtualDeadlineSource* originalDeadline = owner.deadline;
  DsClockCcSink* originalSink = owner.ccSink;
  void* originalEngineOwner = owner.engineOwner;
  uint32_t originalLast = owner.last, originalPending = owner.pendingTime;
  DsVirtualCvBus beforeBus; memcpy(&beforeBus, originalBus, sizeof(beforeBus));
  DsVirtualDeadlineSource beforeDeadline; memcpy(&beforeDeadline, originalDeadline, sizeof(beforeDeadline));
  DsClockCcSink beforeSink; if (originalSink) memcpy(&beforeSink, originalSink, sizeof(beforeSink));
  boolean expired = false; uint32_t deadline = 0;
  DsVirtualClockAsyncResult result = dsVirtualClockAsyncPoll(owner.operation, expired, deadline);
  if (!owner.active || !owner.servicing || owner.fault || owner.bus != originalBus ||
      owner.deadline != originalDeadline || owner.ccSink != originalSink || owner.engineOwner != originalEngineOwner || owner.highEdgePending ||
      owner.last != originalLast || owner.pendingTime != originalPending ||
      memcmp(originalBus, &beforeBus, sizeof(beforeBus)) ||
      memcmp(originalDeadline, &beforeDeadline, sizeof(beforeDeadline)) ||
      (originalSink && memcmp(originalSink, &beforeSink, sizeof(beforeSink)))) {
    if (originalSink) memcpy(originalSink, &beforeSink, sizeof(beforeSink));
    owner.bus = originalBus; owner.deadline = originalDeadline; owner.ccSink = originalSink; owner.engineOwner = originalEngineOwner;
    owner.last = originalLast; owner.pendingTime = originalPending; owner.highEdgePending = false;
    dsVirtualCvBusGate(*originalBus, false); owner.fault = true; owner.servicing = false; return DS_VCLOCK_BUS_FAULT;
  }
  if (result == DS_VCLOCK_ASYNC_PENDING) { owner.servicing = false; return DS_VCLOCK_BUS_PENDING; }
  if (result != DS_VCLOCK_ASYNC_DONE || expired) return dsVirtualClockBusFail(owner);
  if (owner.ccSink) {
    owner.highEdgePending = true;
    owner.servicing = false;
    return DS_VCLOCK_BUS_PENDING;
  }
  dsVirtualCvBusGate(*owner.bus, true);
  owner.last = owner.pendingTime; owner.servicing = false; return DS_VCLOCK_BUS_READY;
}
DsTimelineDispatch dsVirtualClockBusLow(void* context, uint32_t timestamp, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsVirtualClockBus& owner = *(DsVirtualClockBus*)context;
  if (owner.active && !dsScratchSharedRouteValid(owner)) {
    dsVirtualClockBusFail(owner); return DS_TIMELINE_DISPATCH_ERROR;
  }
  if (!dsVirtualBankClearAllowsClock(owner)) return DS_TIMELINE_DISPATCH_ERROR;
  if (owner.stopOwner) return DS_TIMELINE_DISPATCH_ERROR;
  if (!owner.active || owner.fault || owner.servicing || !dsVirtualClockBusValid(owner) || owner.operation.queue ||
      owner.highEdgePending || (uint32_t)(timestamp - owner.last) > 0x7fffffffu) return DS_TIMELINE_DISPATCH_ERROR;
  if (owner.ccSink) {
    DsTimelineDispatch edge = dsClockCcEmit(*owner.ccSink, timestamp, false, resume);
    if (edge != DS_TIMELINE_ACCEPTED) return edge;
  }
  else if (resume) return DS_TIMELINE_DISPATCH_ERROR;
  if (owner.scratchSharedRoute && owner.ccSink) {
    owner.scratchSharedRoute->sent = true;
    owner.scratchSharedRoute->lastValue = owner.ccSink->lowValue;
    owner.scratchSharedRoute->lastSentMicros = timestamp;
  }
  dsVirtualCvBusGate(*owner.bus, false); owner.last = timestamp; return DS_TIMELINE_ACCEPTED;
}
