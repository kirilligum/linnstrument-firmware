/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsTouchQueueValid(const DsTouchQueue& queue) {
  return queue.slots && queue.capacity && queue.head < queue.capacity && queue.count <= queue.capacity &&
    (queue.stopPending ? queue.stopAhead <= queue.count : queue.stopAhead == 0) &&
    queue.serial && !dsStoreOverlaps(&queue, sizeof(queue), queue.slots,
                                    (size_t)queue.capacity * sizeof(*queue.slots));
}

boolean dsTouchQueueInit(DsTouchQueue& queue, DsTouchEvent* slots, uint16_t capacity, uint32_t start) {
  if (queue.active || !slots || !capacity || queue.serial == UINT64_MAX ||
      dsStoreOverlaps(&queue, sizeof(queue), slots, (size_t)capacity * sizeof(*slots))) return false;
  if (!queue.serial) queue.serial = 1;
  queue.slots = slots; queue.capacity = capacity; queue.head = queue.count = 0;
  queue.lastMicros = start; queue.stopAhead = 0; queue.stopPending = false; queue.fault = false; queue.active = true;
  return true;
}

boolean dsTouchQueueClose(DsTouchQueue& queue) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue) || queue.count || queue.stopPending || queue.serial == UINT64_MAX)
    return false;
  ++queue.serial; queue.active = false; return true;
}

boolean dsTouchQueueAbort(DsTouchQueue& queue) {
  if (!queue.active || queue.serial == UINT64_MAX) return false;
  ++queue.serial; queue.count = 0; queue.stopAhead = 0; queue.stopPending = false; queue.active = false; return true;
}

boolean dsTouchQueueAdvanceWatermark(DsTouchQueue& queue, uint32_t now) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue) || queue.count || queue.stopPending ||
      (uint32_t)(now - queue.lastMicros) > 0x7fffffffu) return false;
  queue.lastMicros = now;
  return true;
}

static boolean dsTouchQueueEventValid(const DsTouchEvent& event) {
  if (event.kind == DS_TOUCH_MIDI_NOTE)
    return event.column == 1 && event.row == 0 && event.x < 128 && event.millis > 0 && event.millis < 128;
  return event.column >= 1 && event.column <= 25 && event.row <= 7 && event.x <= 4095 &&
    event.kind >= DS_TOUCH_DOWN && event.kind <= DS_TOUCH_UP;
}

boolean dsTouchQueuePush(DsTouchQueue& queue, const DsTouchEvent& event) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue) ||
      dsStoreOverlaps(&queue, sizeof(queue), &event, sizeof(event)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), &event, sizeof(event)))
    return false;
  if (!dsTouchQueueEventValid(event) ||
      (uint32_t)(event.micros - queue.lastMicros) > 0x7fffffffu ||
      (queue.count && (uint32_t)(event.micros - queue.slots[queue.head].micros) > 0x7fffffffu) ||
      (queue.stopPending && (uint32_t)(event.micros - queue.stopMicros) > 0x7fffffffu) ||
      queue.count == queue.capacity) {
    queue.fault = true; return false;
  }
  uint16_t index = (uint32_t(queue.head) + queue.count) % queue.capacity;
  queue.slots[index] = event;
  queue.lastMicros = event.micros;
  ++queue.count;
  return true;
}

// A reserved stop does not consume ordinary touch slots.
static boolean dsTouchQueueStopFirst(const DsTouchQueue& queue) {
  return queue.stopPending && queue.stopAhead == 0;
}
static boolean dsTouchQueueRequestStop(DsTouchQueue& queue, uint32_t nowMicros, uint32_t nowMillis) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue)) return false;
  if (queue.stopPending) return true;
  if ((uint32_t)(nowMicros - queue.lastMicros) > 0x7fffffffu ||
      (queue.count && (uint32_t)(nowMicros - queue.slots[queue.head].micros) > 0x7fffffffu)) {
    queue.fault = true; return false;
  }
  queue.stopMicros = nowMicros; queue.stopMillis = nowMillis;
  queue.stopAhead = queue.count; queue.stopPending = true; queue.lastMicros = nowMicros; return true;
}


static boolean dsTouchQueueCancelStop(DsTouchQueue& queue) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue)) return false;
  if (!queue.stopPending || queue.stopAhead) return true;
  if (queue.serial == UINT64_MAX) { queue.fault = true; return false; }
  queue.stopPending = false; queue.stopAhead = 0; ++queue.serial; return true;
}

boolean dsTouchQueuePeek(const DsTouchQueue& queue, DsTouchEvent& event, uint64_t& token) {
  size_t bytes = (size_t)queue.capacity * sizeof(*queue.slots);
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue) || (!queue.count && !queue.stopPending) ||
      dsStoreOverlaps(&queue, sizeof(queue), &event, sizeof(event)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &token, sizeof(token)) ||
      dsStoreOverlaps(queue.slots, bytes, &event, sizeof(event)) ||
      dsStoreOverlaps(queue.slots, bytes, &token, sizeof(token)) ||
      dsStoreOverlaps(&event, sizeof(event), &token, sizeof(token))) return false;
  if (dsTouchQueueStopFirst(queue)) {
    event = {}; event.micros = queue.stopMicros; event.millis = queue.stopMillis;
    event.column = 1; event.kind = DS_TOUCH_STOP; token = queue.serial; return true;
  }
  const DsTouchEvent& head = queue.slots[queue.head];
  if (!dsTouchQueueEventValid(head)) return false;
  event = head; token = queue.serial; return true;
}

boolean dsTouchQueueCommit(DsTouchQueue& queue, uint64_t token) {
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue) ||
      (!queue.count && !queue.stopPending) || token != queue.serial) return false;
  if (queue.serial == UINT64_MAX) { queue.fault = true; return false; }
  if (dsTouchQueueStopFirst(queue)) queue.stopPending = false;
  else {
    queue.head = (queue.head + 1u) % queue.capacity; --queue.count;
    if (queue.stopPending && queue.stopAhead) --queue.stopAhead;
  }
  ++queue.serial; return true;
}

DsTimelineProbe dsTouchTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsTouchQueue& queue = *(DsTouchQueue*)context;
  if (!queue.active || queue.fault || !dsTouchQueueValid(queue)) return DS_TIMELINE_SOURCE_ERROR;
  if (!queue.count && !queue.stopPending) return DS_TIMELINE_EMPTY;
  DsTouchEvent event; uint64_t next = 0;
  if (!dsTouchQueuePeek(queue, event, next) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &token, sizeof(token)) ||
      dsStoreOverlaps(queue.slots, (size_t)queue.capacity * sizeof(*queue.slots), &token, sizeof(token)))
    return DS_TIMELINE_SOURCE_ERROR;
  timestamp = event.micros; token = next; return DS_TIMELINE_ITEM;
}

boolean dsTouchTimelineCommit(void* context, uint64_t token) {
  return context && dsTouchQueueCommit(*(DsTouchQueue*)context, token);
}
