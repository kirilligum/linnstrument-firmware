/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsVirtualClockStopValid(const DsVirtualClockStopTask& task, boolean lowCommitted) {
  if (!task.active || !task.owner || !task.bus || !task.source || !task.queue ||
      task.owner->stopOwner != &task || task.source->stopOwner != &task || task.queue->stopOwner != &task ||
      !task.owner->active || task.owner->fault || task.owner->servicing ||
      task.owner->bus != task.bus || task.owner->deadline != task.source || task.owner->ccSink != task.sink ||
      task.owner->engineOwner != task.engineOwner || task.owner->operation.queue || task.owner->highEdgePending ||
      task.owner->last != task.ownerLast || !task.source->active || task.source->fault || task.source->servicing ||
      task.source->reserved || task.source->reported || task.source->phase || task.source->operation.queue ||
      task.source->queue != task.queue || task.queue->deadlineOwner != task.source || task.source->context != task.owner ||
      task.source->output != dsVirtualClockBusLow || task.source->source != task.sourceIndex ||
      task.source->serial != task.serial || !task.queue->active || task.queue->fault || task.queue->busy ||
      task.queue->draining || task.queue->drainInclusive != task.queueInclusive ||
      task.queue->count != task.count || task.queue->capacity != task.capacity ||
      task.queue->now != task.timestamp || task.queue->device.context != task.device.context ||
      task.queue->device.read != task.device.read || task.queue->device.write != task.device.write ||
      task.queue->device.base != task.device.base || task.queue->device.size != task.device.size ||
      task.bus->voltage != task.voltage || task.bus->pulseStart != task.pulseStart ||
      task.bus->pulseDuration != task.pulseDuration || task.bus->pulseActive != task.pulseActive)
    return false;
  if (!task.sink) return true;
  const DsClockCcSink& sink = *task.sink;
  if (!sink.active || sink.owner != task.owner || sink.channel != task.channel || sink.control != task.control ||
      sink.lowValue != task.lowValue || sink.highValue != task.highValue) return false;
  if (lowCommitted)
    return sink.sent && !sink.high && !sink.pending && sink.lastTime == task.timestamp;
  return sink.sent == task.sinkSent && sink.high == task.sinkHigh && sink.lastTime == task.sinkLast &&
    (!sink.pending || (task.sinkHigh && !sink.pendingHigh && sink.pendingTime == task.timestamp));
}

boolean dsVirtualClockStopBegin(DsVirtualClockStopTask& task, DsVirtualClockBus& owner, uint32_t timestamp) {
  if (!dsVirtualBankClearAllowsClock(owner)) return false;
  if (task.active || task.fault || owner.stopOwner || !owner.active || owner.fault || owner.servicing ||
      !dsVirtualClockBusValid(owner) || owner.operation.queue || owner.highEdgePending ||
      !owner.deadline->active || owner.deadline->fault || owner.deadline->servicing || owner.deadline->stopOwner ||
      owner.deadline->reserved || owner.deadline->reported || owner.deadline->phase || owner.deadline->operation.queue ||
      owner.deadline->serial >= UINT64_MAX - 1 || !owner.deadline->queue->active ||
      owner.deadline->queue->fault || owner.deadline->queue->busy || owner.deadline->queue->draining ||
      owner.deadline->queue->stopOwner ||
      !dsVirtualClockQueueValid(*owner.deadline->queue) ||
      (owner.ccSink && (!owner.ccSink->active || owner.ccSink->owner != &owner || owner.ccSink->pending ||
       owner.ccSink->channel < 1 || owner.ccSink->channel > 16 || owner.ccSink->control > 127 ||
       owner.ccSink->lowValue > 127 || owner.ccSink->highValue > 127 ||
       owner.ccSink->lowValue == owner.ccSink->highValue ||
       (owner.ccSink->high && !owner.ccSink->sent) ||
       (owner.ccSink->sent && (uint32_t)(timestamp - owner.ccSink->lastTime) > 0x7fffffffu) ||
       (owner.ccSink->high != (owner.bus->voltage == 655360)))) ||
      owner.bus->pulseActive || (owner.bus->voltage != 0 && owner.bus->voltage != 655360) ||
      dsStoreOverlaps(&task, sizeof(task), &owner, sizeof(owner)) ||
      dsStoreOverlaps(&task, sizeof(task), owner.bus, sizeof(*owner.bus)) ||
      dsStoreOverlaps(&task, sizeof(task), owner.deadline, sizeof(*owner.deadline)) ||
      dsStoreOverlaps(&task, sizeof(task), owner.deadline->queue, sizeof(*owner.deadline->queue)) ||
      dsStoreOverlaps(&task, sizeof(task), owner.deadline->queue->device.context, 1) ||
      (owner.ccSink && dsStoreOverlaps(&task, sizeof(task), owner.ccSink, sizeof(*owner.ccSink))))
    return false;
  if (dsVirtualClockBusAdvance(owner, timestamp) != DS_VCLOCK_BUS_READY) return false;
  if (task.active || task.fault) { owner.fault = true; return false; }
  task.owner = &owner; task.bus = owner.bus; task.source = owner.deadline; task.queue = owner.deadline->queue;
  task.sink = owner.ccSink; task.engineOwner = owner.engineOwner; task.device = task.queue->device;
  task.serial = task.source->serial; task.timestamp = timestamp; task.count = task.queue->count;
  task.capacity = task.queue->capacity; task.ownerLast = owner.last; task.sourceIndex = task.source->source;
  task.queueInclusive = task.queue->drainInclusive;
  task.voltage = task.bus->voltage; task.pulseStart = task.bus->pulseStart;
  task.pulseDuration = task.bus->pulseDuration; task.pulseActive = task.bus->pulseActive;
  if (task.sink) {
    task.channel = task.sink->channel; task.control = task.sink->control;
    task.lowValue = task.sink->lowValue; task.highValue = task.sink->highValue;
    task.sinkLast = task.sink->lastTime; task.sinkSent = task.sink->sent; task.sinkHigh = task.sink->high;
  }
  task.active = true; owner.stopOwner = &task; task.source->stopOwner = &task; task.queue->stopOwner = &task;
  return true;
}

DsTimelineDispatch dsVirtualClockStopPoll(DsVirtualClockStopTask& task) {
  if (!task.active || task.fault || !task.owner) return DS_TIMELINE_DISPATCH_ERROR;
  if (!dsVirtualClockStopValid(task, false)) {
    task.fault = true; if (task.owner) task.owner->fault = true;
    return DS_TIMELINE_DISPATCH_ERROR;
  }
  if (task.sink && task.sinkHigh) {
    task.owner->servicing = true;
    DsTimelineDispatch result = dsClockCcEmit(*task.sink, task.timestamp, false, task.sink->pending);
    task.owner->servicing = false;
    if (result == DS_TIMELINE_PENDING) {
      if (!dsVirtualClockStopValid(task, false)) { task.fault = true; task.owner->fault = true; return DS_TIMELINE_DISPATCH_ERROR; }
      return result;
    }
    if (result != DS_TIMELINE_ACCEPTED || !dsVirtualClockStopValid(task, true)) {
      task.fault = true; task.owner->fault = true; return DS_TIMELINE_DISPATCH_ERROR;
    }
  }
  dsVirtualCvBusGate(*task.bus, false);
  task.queue->count = 0; task.queue->draining = false; task.queue->now = task.timestamp;
  task.owner->last = task.timestamp; ++task.source->serial;
  task.owner->stopOwner = NULL; task.source->stopOwner = NULL; task.queue->stopOwner = NULL; task.active = false;
  return DS_TIMELINE_ACCEPTED;
}

boolean dsVirtualClockStopCancel(DsVirtualClockStopTask& task, boolean brokerStopped) {
  if (!brokerStopped || !dsVirtualClockStopValid(task, false)) return false;
  if (task.sink && task.sink->pending && !dsClockCcCancelPending(*task.sink)) return false;
  task.owner->stopOwner = NULL; task.source->stopOwner = NULL; task.queue->stopOwner = NULL;
  task.owner->fault = true; task.source->fault = true; task.queue->fault = true;
  task.active = false; task.fault = true; return true;
}

boolean dsVirtualClockStopAbandon(DsVirtualClockStopTask& task, boolean brokerStopped, boolean outputsQuiet) {
  if (!brokerStopped || !outputsQuiet || !task.active || !task.owner || !task.source || !task.queue ||
      task.owner->servicing || task.owner->stopOwner != &task || task.source->stopOwner != &task ||
      task.queue->stopOwner != &task) return false;
  if (task.sink && task.sink->pending && !dsClockCcCancelPending(*task.sink)) return false;
  task.owner->stopOwner = NULL; task.source->stopOwner = NULL; task.queue->stopOwner = NULL;
  task.owner->fault = true; task.source->fault = true; task.queue->fault = true;
  task.active = false; task.fault = true; return true;
}
