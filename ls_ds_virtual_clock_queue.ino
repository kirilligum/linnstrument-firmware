/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The caller serializes this queue with all other users of its exclusive store.
// A failed read or write makes the heap untrustworthy and latches a fault.
// Callback snapshots omit flags already required to have fixed values, and
// derive capacity from the validated device size. Queue I/O is only entered
// with no stop owner, so a newly set stop owner also fails the check. This
// keeps the reentrancy check while reducing nested asynchronous stack use.
static DsVirtualClockQueueSnapshot dsVirtualClockQueueSnapshot(const DsVirtualClockQueue& queue) {
  const DsVirtualClockQueueSnapshot before = {queue.device, queue.deadlineOwner,
    queue.count, queue.now, queue.draining, queue.drainInclusive};
  return before;
}
static boolean dsVirtualClockQueueIntact(const DsVirtualClockQueue& queue,
                                          const DsVirtualClockQueueSnapshot& before) {
  return queue.active && queue.busy && !queue.fault && queue.count == before.count &&
    !queue.stopOwner && queue.deadlineOwner == before.deadlineOwner &&
    queue.capacity == before.device.size / DS_VCLOCK_TIMER_RECORD_BYTES &&
    queue.now == before.now && queue.draining == before.draining &&
    queue.drainInclusive == before.drainInclusive &&
    queue.device.context == before.device.context && queue.device.read == before.device.read &&
    queue.device.write == before.device.write && queue.device.base == before.device.base &&
    queue.device.size == before.device.size;
}

static boolean dsVirtualClockQueueRead(DsVirtualClockQueue& queue, uint32_t index, uint32_t& value) {
  if (queue.stopOwner || index >= queue.capacity) return false;
  DsVirtualClockQueueSnapshot before = dsVirtualClockQueueSnapshot(queue);
  byte bytes[DS_VCLOCK_TIMER_RECORD_BYTES];
  boolean ok = before.device.read(before.device.context,
    before.device.base + index * DS_VCLOCK_TIMER_RECORD_BYTES, bytes, sizeof(bytes));
  if (!ok || !dsVirtualClockQueueIntact(queue, before)) return false;
  if (dsStoreGet32(bytes + 4) != ~dsStoreCrc(0xffffffffu, bytes, 4)) return false;
  value = dsStoreGet32(bytes);
  return true;
}

static boolean dsVirtualClockQueueWrite(DsVirtualClockQueue& queue, uint32_t index, uint32_t value) {
  if (queue.stopOwner || index >= queue.capacity) return false;
  DsVirtualClockQueueSnapshot before = dsVirtualClockQueueSnapshot(queue);
  byte bytes[DS_VCLOCK_TIMER_RECORD_BYTES];
  dsStorePut32(bytes, value);
  dsStorePut32(bytes + 4, ~dsStoreCrc(0xffffffffu, bytes, 4));
  boolean ok = before.device.write(before.device.context,
    before.device.base + index * DS_VCLOCK_TIMER_RECORD_BYTES, bytes, sizeof(bytes));
  return ok && dsVirtualClockQueueIntact(queue, before);
}

static DsVirtualClockQueueResult dsVirtualClockQueueFail(DsVirtualClockQueue& queue) {
  queue.fault = true;
  queue.busy = false;
  return DS_VCLOCK_QUEUE_FAULT;
}

static boolean dsVirtualClockQueueValid(const DsVirtualClockQueue& queue) {
  return queue.device.context && queue.device.read && queue.device.write &&
    queue.device.size >= DS_VCLOCK_TIMER_RECORD_BYTES &&
    queue.device.size % DS_VCLOCK_TIMER_RECORD_BYTES == 0 &&
    queue.device.base <= UINT32_MAX - queue.device.size &&
    queue.capacity == queue.device.size / DS_VCLOCK_TIMER_RECORD_BYTES && queue.count <= queue.capacity;
}

// All live deadlines lie within the same half-cycle window. The owner must
// drain an earlier horizon before scheduling an event at a later one.
static boolean dsVirtualClockEarlier(uint32_t first, uint32_t second) {
  return (uint32_t)(first - second) > 0x7fffffffu;
}

boolean dsVirtualClockQueueInit(DsVirtualClockQueue& queue, const DsStoreDevice& device, uint32_t now) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return false;
  if (queue.stopOwner || queue.deadlineOwner || queue.active || queue.busy || !device.read || !device.write || !device.context ||
      device.size < DS_VCLOCK_TIMER_RECORD_BYTES || (device.size % DS_VCLOCK_TIMER_RECORD_BYTES) ||
      device.base > UINT32_MAX - device.size ||
      dsStoreOverlaps(&queue, sizeof(queue), &device, sizeof(device)) ||
      dsStoreOverlaps(&queue, sizeof(queue), device.context, 1)) return false;
  DsStoreDevice checked = device;
  memset(&queue, 0, sizeof(queue));
  queue.device = checked;
  queue.capacity = checked.size / DS_VCLOCK_TIMER_RECORD_BYTES;
  queue.now = now;
  queue.active = true;
  return true;
}

// Closing discards pending deadlines. The owner first lowers the bus and
// delivers its final output; this function does not touch musical state.
boolean dsVirtualClockQueueClose(DsVirtualClockQueue& queue) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return false;
  if (!queue.active || queue.busy || queue.stopOwner || queue.deadlineOwner) return false;
  queue.count = 0;
  queue.active = false;
  queue.draining = false;
  return true;
}

DsVirtualClockRootResult dsVirtualClockQueuePeekRoot(DsVirtualClockQueue& queue,
                                                     boolean& available, uint32_t& deadline) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_ROOT_BUSY;
  if (!queue.active || dsStoreOverlaps(&queue, sizeof(queue), &available, sizeof(available)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(&available, sizeof(available), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(queue.device.context, 1, &available, sizeof(available)) ||
      dsStoreOverlaps(queue.device.context, 1, &deadline, sizeof(deadline))) return DS_VCLOCK_ROOT_INVALID;
  if (queue.fault) return DS_VCLOCK_ROOT_FAULT;
  if (!dsVirtualClockQueueValid(queue)) { dsVirtualClockQueueFail(queue); return DS_VCLOCK_ROOT_FAULT; }
  if (queue.busy || queue.draining || queue.stopOwner) return DS_VCLOCK_ROOT_BUSY;
  if (!queue.count) { available = false; return DS_VCLOCK_ROOT_READY; }
  uint32_t root = 0;
  queue.busy = true;
  if (!dsVirtualClockQueueRead(queue, 0, root) || (uint32_t)(root - queue.now) > 0x7fffffffu) {
    dsVirtualClockQueueFail(queue); return DS_VCLOCK_ROOT_FAULT;
  }
  queue.busy = false;
  available = true; deadline = root; return DS_VCLOCK_ROOT_READY;
}

// A successful insertion must precede raising the clock bus. FULL means no
// timer was inserted; FAULT means the heap may have been partially written.
DsVirtualClockQueueResult dsVirtualClockQueueSchedule(DsVirtualClockQueue& queue,
                                                       uint32_t now, uint32_t duration) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_QUEUE_INVALID;
  if (queue.active && queue.fault) return DS_VCLOCK_QUEUE_FAULT;
  if (!queue.active || queue.busy || queue.stopOwner) return DS_VCLOCK_QUEUE_INVALID;
  if (!dsVirtualClockQueueValid(queue)) return dsVirtualClockQueueFail(queue);
  if (queue.draining || now != queue.now || !duration || duration > 0x7fffffffu)
    return DS_VCLOCK_QUEUE_INVALID;
  if (queue.count == queue.capacity) return DS_VCLOCK_QUEUE_FULL;
  queue.busy = true;
  uint32_t value = now + duration;
  uint32_t index = queue.count;
  while (index) {
    uint32_t parent = (index - 1u) / 2u;
    uint32_t previous;
    if (!dsVirtualClockQueueRead(queue, parent, previous)) return dsVirtualClockQueueFail(queue);
    if (!dsVirtualClockEarlier(value, previous)) break;
    if (!dsVirtualClockQueueWrite(queue, index, previous)) return dsVirtualClockQueueFail(queue);
    index = parent;
  }
  if (!dsVirtualClockQueueWrite(queue, index, value)) return dsVirtualClockQueueFail(queue);
  ++queue.count;
  queue.busy = false;
  return DS_VCLOCK_QUEUE_READY;
}

// Pop at most one due timer. MORE requires another call at the same horizon;
// no new rising edge may be scheduled until READY has confirmed the drain.
DsVirtualClockQueueResult dsVirtualClockQueueService(DsVirtualClockQueue& queue,
                                                      uint32_t now, boolean inclusive, boolean& expired,
                                                      uint32_t& deadline) {
  if (!dsVirtualBankClearAllowsQueue(queue)) return DS_VCLOCK_QUEUE_INVALID;
  if (queue.active && queue.fault) return DS_VCLOCK_QUEUE_FAULT;
  if (!queue.active || queue.busy || queue.stopOwner) return DS_VCLOCK_QUEUE_INVALID;
  if (!dsVirtualClockQueueValid(queue)) return dsVirtualClockQueueFail(queue);
  if ((queue.draining && (now != queue.now || inclusive != queue.drainInclusive)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &expired, sizeof(expired)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &deadline, sizeof(deadline)) ||
      dsStoreOverlaps(&expired, sizeof(expired), &deadline, sizeof(deadline))) return DS_VCLOCK_QUEUE_INVALID;
  if ((uint32_t)(now - queue.now) > 0x7fffffffu) {
    queue.fault = true;
    return DS_VCLOCK_QUEUE_FAULT;
  }
  queue.now = now;
  if (!queue.count) {
    queue.draining = false;
    expired = false;
    return DS_VCLOCK_QUEUE_READY;
  }
  queue.busy = true;
  uint32_t root;
  if (!dsVirtualClockQueueRead(queue, 0, root)) return dsVirtualClockQueueFail(queue);
  uint32_t overdue = now - root;
  if (overdue > 0x7fffffffu || (!inclusive && !overdue)) {
    queue.busy = false;
    queue.draining = false;
    expired = false;
    return DS_VCLOCK_QUEUE_READY;
  }
  uint32_t nextCount = queue.count - 1u;
  if (nextCount) {
    uint32_t replacement;
    if (!dsVirtualClockQueueRead(queue, nextCount, replacement)) return dsVirtualClockQueueFail(queue);
    uint32_t index = 0;
    while (index < nextCount / 2u) {
      uint32_t child = index * 2u + 1u;
      uint32_t childValue;
      if (!dsVirtualClockQueueRead(queue, child, childValue)) return dsVirtualClockQueueFail(queue);
      if (child + 1u < nextCount) {
        uint32_t right;
        if (!dsVirtualClockQueueRead(queue, child + 1u, right)) return dsVirtualClockQueueFail(queue);
        if (dsVirtualClockEarlier(right, childValue)) { ++child; childValue = right; }
      }
      if (!dsVirtualClockEarlier(childValue, replacement)) break;
      if (!dsVirtualClockQueueWrite(queue, index, childValue)) return dsVirtualClockQueueFail(queue);
      index = child;
    }
    if (!dsVirtualClockQueueWrite(queue, index, replacement)) return dsVirtualClockQueueFail(queue);
  }
  queue.count = nextCount;
  queue.busy = false;
  queue.draining = true;
  queue.drainInclusive = inclusive;
  expired = true;
  deadline = root;
  return DS_VCLOCK_QUEUE_MORE;
}
