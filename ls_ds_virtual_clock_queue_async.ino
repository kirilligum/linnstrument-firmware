/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The queue's busy flag is held between polls. Neither the operation nor its
// queue may be modified by the owner until completion or explicit abort.
enum DsVirtualClockAsyncPhase {
  DS_VCA_IDLE, DS_VCA_INSERT_PARENT, DS_VCA_INSERT_SHIFT, DS_VCA_INSERT_FINAL,
  DS_VCA_ROOT, DS_VCA_REPLACEMENT, DS_VCA_CHILD, DS_VCA_RIGHT,
  DS_VCA_SHIFT, DS_VCA_FINAL
};

static DsVirtualClockAsyncResult dsVirtualClockAsyncFail(DsVirtualClockQueueAsync& op) {
  dsVirtualClockQueueFail(*op.queue);
  op.queue = 0;
  op.phase = DS_VCA_IDLE;
  op.polling = false;
  return DS_VCLOCK_ASYNC_FAULT;
}

// Store callbacks may not mutate the continuation. Read into a local first,
// because many callers intentionally write the result into a field of op.
static boolean dsVirtualClockAsyncRead(DsVirtualClockQueueAsync& op, uint32_t index, uint32_t& value) {
  DsVirtualClockQueueAsync before; memcpy(&before, &op, sizeof(op));
  uint32_t result = 0;
  boolean ok = dsVirtualClockQueueRead(*before.queue, index, result);
  if (!ok || memcmp(&op, &before, sizeof(op))) { op.queue = before.queue; return false; }
  value = result; return true;
}
static boolean dsVirtualClockAsyncWrite(DsVirtualClockQueueAsync& op, uint32_t index, uint32_t value) {
  DsVirtualClockQueueAsync before; memcpy(&before, &op, sizeof(op));
  boolean ok = dsVirtualClockQueueWrite(*before.queue, index, value);
  if (!ok || memcmp(&op, &before, sizeof(op))) { op.queue = before.queue; return false; }
  return true;
}

DsVirtualClockAsyncResult dsVirtualClockAsyncSchedule(DsVirtualClockQueueAsync& op,
  DsVirtualClockQueue& queue, uint32_t now, uint32_t duration) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_ASYNC_INVALID;
  if (op.queue || op.polling || dsStoreOverlaps(&op, sizeof(op), &queue, sizeof(queue)) ||
      dsStoreOverlaps(&op, sizeof(op), queue.device.context, 1)) return DS_VCLOCK_ASYNC_INVALID;
  if (queue.active && queue.fault) return DS_VCLOCK_ASYNC_FAULT;
  if (!queue.active || queue.busy || queue.stopOwner) return DS_VCLOCK_ASYNC_INVALID;
  if (!dsVirtualClockQueueValid(queue)) { dsVirtualClockQueueFail(queue); return DS_VCLOCK_ASYNC_FAULT; }
  if (queue.draining || now != queue.now || !duration || duration > 0x7fffffffu)
    return DS_VCLOCK_ASYNC_INVALID;
  if (queue.count == queue.capacity) return DS_VCLOCK_ASYNC_FULL;
  queue.busy = true;
  op.queue = &queue;
  op.value = now + duration;
  op.index = queue.count;
  op.phase = op.index ? DS_VCA_INSERT_PARENT : DS_VCA_INSERT_FINAL;
  return DS_VCLOCK_ASYNC_PENDING;
}

DsVirtualClockAsyncResult dsVirtualClockAsyncService(DsVirtualClockQueueAsync& op,
  DsVirtualClockQueue& queue, uint32_t now, boolean inclusive) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_ASYNC_INVALID;
  if (op.queue || op.polling || dsStoreOverlaps(&op, sizeof(op), &queue, sizeof(queue)) ||
      dsStoreOverlaps(&op, sizeof(op), queue.device.context, 1)) return DS_VCLOCK_ASYNC_INVALID;
  if (queue.active && queue.fault) return DS_VCLOCK_ASYNC_FAULT;
  if (!queue.active || queue.busy || queue.stopOwner) return DS_VCLOCK_ASYNC_INVALID;
  if (!dsVirtualClockQueueValid(queue)) { dsVirtualClockQueueFail(queue); return DS_VCLOCK_ASYNC_FAULT; }
  if (queue.draining && (now != queue.now || inclusive != queue.drainInclusive))
    return DS_VCLOCK_ASYNC_INVALID;
  if ((uint32_t)(now - queue.now) > 0x7fffffffu) {
    dsVirtualClockQueueFail(queue); return DS_VCLOCK_ASYNC_FAULT;
  }
  queue.now = now;
  queue.busy = true;
  op.queue = &queue;
  op.inclusive = inclusive;
  op.phase = DS_VCA_ROOT;
  return DS_VCLOCK_ASYNC_PENDING;
}

// A verified root is reported immediately, before heap repair. A later error
// still faults the queue. No new edge may be raised until repair completes.
DsVirtualClockAsyncResult dsVirtualClockAsyncPoll(DsVirtualClockQueueAsync& op,
  boolean& expired, uint32_t& deadline) {
  if (!op.queue || op.polling || dsStoreOverlaps(&op, sizeof(op), &expired, sizeof(expired)) ||
      dsStoreOverlaps(&op, sizeof(op), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(op.queue, sizeof(*op.queue), &expired, sizeof(expired)) ||
      dsStoreOverlaps(op.queue, sizeof(*op.queue), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(&expired, sizeof(expired), &deadline, sizeof(deadline))) return DS_VCLOCK_ASYNC_INVALID;
  DsVirtualClockQueue& queue = *op.queue;
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_ASYNC_INVALID;
  if (queue.stopOwner) return DS_VCLOCK_ASYNC_INVALID;
  if (!queue.active || !queue.busy || queue.fault || !dsVirtualClockQueueValid(queue))
    return dsVirtualClockAsyncFail(op);
  op.polling = true;
  boolean didIo = false;
  boolean done = false;
  boolean wasExpired = false;
  while (!didIo && !done) {
    switch (op.phase) {
      case DS_VCA_INSERT_PARENT:
        op.parent = (op.index - 1u) / 2u;
        if (!dsVirtualClockAsyncRead(op, op.parent, op.childValue)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        op.phase = dsVirtualClockEarlier(op.value, op.childValue) ? DS_VCA_INSERT_SHIFT : DS_VCA_INSERT_FINAL;
        break;
      case DS_VCA_INSERT_SHIFT:
        if (!dsVirtualClockAsyncWrite(op, op.index, op.childValue)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        op.index = op.parent;
        op.phase = op.index ? DS_VCA_INSERT_PARENT : DS_VCA_INSERT_FINAL;
        break;
      case DS_VCA_INSERT_FINAL:
        if (!dsVirtualClockAsyncWrite(op, op.index, op.value)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        ++queue.count;
        done = true;
        break;
      case DS_VCA_ROOT:
        if (!queue.count) { queue.draining = false; done = true; break; }
        if (!dsVirtualClockAsyncRead(op, 0, op.root)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        if ((uint32_t)(queue.now - op.root) > 0x7fffffffu ||
            (!op.inclusive && queue.now == op.root)) {
          queue.draining = false; done = true; break;
        }
        op.nextCount = queue.count - 1u;
        if (!op.nextCount) {
          queue.count = 0; queue.draining = true; queue.drainInclusive = op.inclusive;
          wasExpired = true; done = true; break;
        }
        op.phase = DS_VCA_REPLACEMENT;
        op.polling = false;
        expired = true;
        deadline = op.root;
        return DS_VCLOCK_ASYNC_DUE;
      case DS_VCA_REPLACEMENT:
        if (!dsVirtualClockAsyncRead(op, op.nextCount, op.value)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        op.index = 0;
        op.phase = op.index < op.nextCount / 2u ? DS_VCA_CHILD : DS_VCA_FINAL;
        break;
      case DS_VCA_CHILD:
        op.child = op.index * 2u + 1u;
        if (!dsVirtualClockAsyncRead(op, op.child, op.childValue)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        op.phase = op.child + 1u < op.nextCount ? DS_VCA_RIGHT :
          (dsVirtualClockEarlier(op.childValue, op.value) ? DS_VCA_SHIFT : DS_VCA_FINAL);
        break;
      case DS_VCA_RIGHT: {
        uint32_t right;
        if (!dsVirtualClockAsyncRead(op, op.child + 1u, right)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        if (dsVirtualClockEarlier(right, op.childValue)) { ++op.child; op.childValue = right; }
        op.phase = dsVirtualClockEarlier(op.childValue, op.value) ? DS_VCA_SHIFT : DS_VCA_FINAL;
        break;
      }
      case DS_VCA_SHIFT:
        if (!dsVirtualClockAsyncWrite(op, op.index, op.childValue)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        op.index = op.child;
        op.phase = op.index < op.nextCount / 2u ? DS_VCA_CHILD : DS_VCA_FINAL;
        break;
      case DS_VCA_FINAL:
        if (!dsVirtualClockAsyncWrite(op, op.index, op.value)) return dsVirtualClockAsyncFail(op);
        didIo = true;
        queue.count = op.nextCount; queue.draining = true; queue.drainInclusive = op.inclusive;
        done = true;
        break;
      default: return dsVirtualClockAsyncFail(op);
    }
  }
  op.polling = false;
  if (!done) return DS_VCLOCK_ASYNC_PENDING;
  queue.busy = false;
  op.queue = 0;
  op.phase = DS_VCA_IDLE;
  expired = wasExpired;
  if (wasExpired) deadline = op.root;
  return DS_VCLOCK_ASYNC_DONE;
}

boolean dsVirtualClockAsyncAbort(DsVirtualClockQueueAsync& op) {
  if (!op.queue || op.polling || op.queue->stopOwner || !dsVirtualBankClearAllowsQueue(*op.queue)) return false;
  dsVirtualClockAsyncFail(op);
  return true;
}
