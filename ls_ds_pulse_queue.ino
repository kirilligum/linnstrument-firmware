/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsPulseQueueValid(const DsPulseQueue& queue) {
  return queue.slots && queue.capacity && queue.head < queue.capacity &&
    queue.count <= queue.capacity && (!queue.held || queue.count) &&
    !dsStoreOverlaps(&queue, sizeof(queue), queue.slots,
                     (size_t)queue.capacity * sizeof(DsPulseTimeInterval));
}

boolean dsPulseQueueInit(DsPulseQueue& queue, DsPulseTimeInterval* slots, uint16_t capacity, uint32_t start) {
  if (queue.active || !slots || !capacity || queue.serial == UINT64_MAX ||
      dsStoreOverlaps(&queue, sizeof(queue), slots, (size_t)capacity * sizeof(*slots))) return false;
  queue.slots = slots;
  queue.lastEnd = start;
  queue.capacity = capacity;
  queue.head = queue.count = 0;
  queue.held = queue.fault = false;
  queue.active = true;
  return true;
}

boolean dsPulseQueueClose(DsPulseQueue& queue) {
  if (!queue.active) return false;
  if (queue.serial != UINT64_MAX) ++queue.serial;
  queue.active = false;
  queue.held = false;
  queue.count = 0;
  return true;
}

DsPulseQueueResult dsPulseQueuePush(DsPulseQueue& queue, uint32_t start, uint32_t end,
  uint32_t phase, double fraction, double tempo, uint32_t maxPulses) {
  if (!queue.active) return DS_PULSE_QUEUE_INVALID;
  if (queue.fault) return DS_PULSE_QUEUE_FAULT;
  if (!dsPulseQueueValid(queue)) { queue.fault = true; return DS_PULSE_QUEUE_FAULT; }
  if (start != queue.lastEnd) return DS_PULSE_QUEUE_INVALID;
  // Do not let the oldest live interval fall outside the unambiguous
  // half-cycle window used by timestamp ordering.
  if (queue.count && (uint32_t)(end - queue.slots[queue.head].start) > 0x7fffffffu)
    return DS_PULSE_QUEUE_FULL;
  if (queue.count == queue.capacity) return DS_PULSE_QUEUE_FULL;
  DsPulseTimeInterval interval = {};
  if (!dsPulseTimeBegin(interval, start, end, phase, fraction, tempo, maxPulses))
    return DS_PULSE_QUEUE_INVALID;
  if (interval.count) {
    uint16_t tail = (uint16_t)(((uint32_t)queue.head + queue.count) % queue.capacity);
    queue.slots[tail] = interval;
    ++queue.count;
  }
  queue.lastEnd = end;
  return DS_PULSE_QUEUE_READY;
}

DsPulseQueueResult dsPulseQueuePeek(DsPulseQueue& queue, boolean& available,
  uint32_t& timestamp, uint64_t& token) {
  if (!queue.active) return DS_PULSE_QUEUE_INVALID;
  if (queue.fault) return DS_PULSE_QUEUE_FAULT;
  if (!dsPulseQueueValid(queue)) { queue.fault = true; return DS_PULSE_QUEUE_FAULT; }
  size_t slotBytes = (size_t)queue.capacity * sizeof(DsPulseTimeInterval);
  if (dsStoreOverlaps(&queue, sizeof(queue), &available, sizeof(available)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &token, sizeof(token)) ||
      dsStoreOverlaps(queue.slots, slotBytes, &available, sizeof(available)) ||
      dsStoreOverlaps(queue.slots, slotBytes, &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(queue.slots, slotBytes, &token, sizeof(token)) ||
      dsStoreOverlaps(&available, sizeof(available), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&available, sizeof(available), &token, sizeof(token)) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token))) return DS_PULSE_QUEUE_INVALID;
  if (!queue.held && queue.count) {
    boolean found = false;
    uint32_t value = 0;
    if (!queue.slots[queue.head].active || !queue.slots[queue.head].count ||
        queue.slots[queue.head].next > queue.slots[queue.head].count ||
        !dsPulseTimeNext(queue.slots[queue.head], found, value)) {
      queue.fault = true; return DS_PULSE_QUEUE_FAULT;
    }
    if (!found) {
      queue.head = (uint16_t)(((uint32_t)queue.head + 1u) % queue.capacity);
      --queue.count;
      if (queue.count && (!queue.slots[queue.head].active || !queue.slots[queue.head].count ||
          queue.slots[queue.head].next > queue.slots[queue.head].count ||
          !dsPulseTimeNext(queue.slots[queue.head], found, value))) {
        queue.fault = true; return DS_PULSE_QUEUE_FAULT;
      }
      if (queue.count && !found) { queue.fault = true; return DS_PULSE_QUEUE_FAULT; }
    }
    if (found) { queue.pending = value; queue.held = true; }
  }
  available = queue.held;
  if (queue.held) { timestamp = queue.pending; token = queue.serial; }
  return DS_PULSE_QUEUE_READY;
}

boolean dsPulseQueueCommit(DsPulseQueue& queue, uint64_t token) {
  if (!queue.active || queue.fault || !dsPulseQueueValid(queue) || !queue.held || token != queue.serial)
    return false;
  if (queue.serial == UINT64_MAX) { queue.fault = true; return false; }
  ++queue.serial;
  queue.held = false;
  return true;
}
