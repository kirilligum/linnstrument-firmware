/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsTimedClockValid(const DsTimedClock& owner) {
  return owner.active && owner.clock &&
    !dsStoreOverlaps(&owner, sizeof(owner), owner.clock, sizeof(*owner.clock)) &&
    owner.maxBacklog && owner.clock->started && !owner.clock->fault &&
    owner.clock->tempo >= 1 && owner.clock->tempo <= 300 &&
    owner.clock->tempo == owner.expectedTempo && owner.clock->beatMicros == owner.expectedBeatMicros &&
    owner.clock->phaseFraction >= 0 && owner.clock->phaseFraction < 1 &&
    owner.queue.active && !owner.queue.fault && dsPulseQueueValid(owner.queue) &&
    !dsStoreOverlaps(&owner, sizeof(owner), owner.queue.slots,
                     (size_t)owner.queue.capacity * sizeof(DsPulseTimeInterval)) &&
    !dsStoreOverlaps(owner.clock, sizeof(*owner.clock), owner.queue.slots,
                     (size_t)owner.queue.capacity * sizeof(DsPulseTimeInterval)) &&
    (!owner.tempoPending || (owner.queuedTempo >= 1 && owner.queuedTempo <= 300 &&
      (uint32_t)(owner.tempoTime - owner.clock->lastMicros) <= 0x7fffffffu)) &&
    owner.queue.lastEnd == owner.clock->lastMicros &&
    owner.clock->phase / 60000000u == owner.pending && owner.pending <= owner.maxBacklog &&
    (!owner.queue.held || owner.pending) && (!owner.pending || owner.queue.count);
}

static DsTimedClockResult dsTimedClockFail(DsTimedClock& owner) {
  owner.fault = true;
  return DS_TIMED_CLOCK_FAULT;
}

boolean dsTimedClockAttach(DsTimedClock& owner, DsInternalClock& clock,
  DsPulseTimeInterval* slots, uint16_t capacity, uint16_t maxBacklog) {
  if (owner.active || owner.beatOwner || !slots || !capacity || !maxBacklog ||
      dsStoreOverlaps(&owner, sizeof(owner), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&owner, sizeof(owner), slots, (size_t)capacity * sizeof(*slots)) ||
      dsStoreOverlaps(&clock, sizeof(clock), slots, (size_t)capacity * sizeof(*slots))) return false;
  if (!clock.started || clock.fault || !(clock.tempo >= 1 && clock.tempo <= 300) ||
      clock.beatMicros != (uint32_t)(60000000.0 / clock.tempo + 0.5) || !(clock.phaseFraction >= 0 && clock.phaseFraction < 1) || clock.phase >= 60000000u ||
      !dsPulseQueueInit(owner.queue, slots, capacity, clock.lastMicros)) return false;
  owner.clock = &clock;
  owner.expectedTempo = clock.tempo;
  owner.expectedBeatMicros = clock.beatMicros;
  owner.pending = 0;
  owner.maxBacklog = maxBacklog;
  owner.fault = owner.tempoPending = false;
  owner.active = true;
  return true;
}

boolean dsTimedClockInit(DsTimedClock& owner, DsInternalClock& clock,
  DsPulseTimeInterval* slots, uint16_t capacity, uint32_t now, double tempo, uint16_t maxBacklog) {
  if (owner.active || owner.beatOwner || !slots || !capacity || !maxBacklog ||
      dsStoreOverlaps(&owner, sizeof(owner), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&owner, sizeof(owner), slots, (size_t)capacity * sizeof(*slots)) ||
      dsStoreOverlaps(&clock, sizeof(clock), slots, (size_t)capacity * sizeof(*slots)) || clock.started) return false;
  DsInternalClock candidate = {};
  if (!dsInternalClockStart(candidate, now, tempo) || !dsPulseQueueInit(owner.queue, slots, capacity, now)) return false;
  clock = candidate;
  owner.clock = &clock;
  owner.expectedTempo = clock.tempo;
  owner.expectedBeatMicros = clock.beatMicros;
  owner.pending = 0;
  owner.maxBacklog = maxBacklog;
  owner.fault = owner.tempoPending = false;
  owner.active = true;
  return true;
}

boolean dsTimedClockDetach(DsTimedClock& owner) {
  if (!owner.active || owner.fault || owner.beatOwner || !dsTimedClockValid(owner) || owner.pending || owner.tempoPending) return false;
  if (!dsPulseQueueClose(owner.queue)) return false;
  owner.clock = NULL;
  owner.active = false;
  return true;
}

boolean dsTimedClockClose(DsTimedClock& owner) {
  if (!owner.active || !owner.clock) return false;
  DsInternalClock* clock = owner.clock;
  if (!dsTimedClockDetach(owner)) return false;
  clock->started = false;
  return true;
}

boolean dsTimedClockAbort(DsTimedClock& owner) {
  if (!owner.active || owner.beatOwner || !dsPulseQueueClose(owner.queue)) return false;
  if (owner.clock) owner.clock->started = false;
  owner.clock = NULL;
  owner.tempoPending = false;
  owner.pending = 0;
  owner.active = false;
  return true;
}

// Caller fences later events when a captured tempo command is pending.
static DsTimedClockResult dsTimedClockAccumulateInternal(DsTimedClock& owner, uint32_t now) {
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  if (now == owner.clock->lastMicros) return DS_TIMED_CLOCK_READY;
  DsInternalClock candidate = *owner.clock;
  if (!dsInternalClockAccumulate(candidate, now, owner.maxBacklog)) {
    // If only the older pending pulses cause overflow, let the owner drain
    // them and retry the same horizon without publishing the candidate.
    DsInternalClock afterDrain = *owner.clock;
    afterDrain.phase %= 60000000u;
    if (owner.pending && dsInternalClockAccumulate(afterDrain, now, owner.maxBacklog))
      return DS_TIMED_CLOCK_BUSY;
    return dsTimedClockFail(owner);
  }
  uint64_t whole = candidate.phase / 60000000u;
  if (whole < owner.pending || whole > owner.maxBacklog) return dsTimedClockFail(owner);
  DsPulseTimeInterval interval = {};
  if (!dsPulseTimeBegin(interval, owner.clock->lastMicros, now,
      (uint32_t)(owner.clock->phase % 60000000u), owner.clock->phaseFraction,
      owner.clock->tempo, owner.maxBacklog) || interval.count != whole - owner.pending)
    return dsTimedClockFail(owner);
  // The last committed pulse can leave its now-exhausted interval in the ring.
  if (!owner.pending && owner.queue.count) {
    boolean available = false;
    uint32_t timestamp = 0;
    uint64_t token = 0;
    if (dsPulseQueuePeek(owner.queue, available, timestamp, token) != DS_PULSE_QUEUE_READY ||
        available || owner.queue.count) return dsTimedClockFail(owner);
  }
  DsPulseQueueResult result = dsPulseQueuePush(owner.queue, owner.clock->lastMicros, now,
    (uint32_t)(owner.clock->phase % 60000000u), owner.clock->phaseFraction,
    owner.clock->tempo, owner.maxBacklog);
  if (result == DS_PULSE_QUEUE_FULL) return DS_TIMED_CLOCK_BUSY;
  if (result != DS_PULSE_QUEUE_READY) return dsTimedClockFail(owner);
  *owner.clock = candidate;
  owner.pending = (uint16_t)whole;
  return DS_TIMED_CLOCK_READY;
}

DsTimedClockResult dsTimedClockAccumulate(DsTimedClock& owner, uint32_t now) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (owner.tempoPending) return DS_TIMED_CLOCK_INVALID;
  if (!dsTouchCaptureAllowsClockHorizon(owner, now)) return DS_TIMED_CLOCK_INVALID;
  return dsTimedClockAccumulateInternal(owner, now);
}

// Advance only as far as the next crossing, so a dispatched pulse can change
// tempo before the remainder of the requested horizon is calculated.
DsTimedClockResult dsTimedClockAdvanceBoundary(DsTimedClock& owner, uint32_t now, boolean& reached) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (owner.tempoPending || dsStoreOverlaps(&owner, sizeof(owner), &reached, sizeof(reached)) ||
      (owner.clock && dsStoreOverlaps(owner.clock, sizeof(*owner.clock), &reached, sizeof(reached))))
    return DS_TIMED_CLOCK_INVALID;
  if (!dsTouchCaptureAllowsClockHorizon(owner, now)) return DS_TIMED_CLOCK_INVALID;
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  if (dsStoreOverlaps(owner.queue.slots, (size_t)owner.queue.capacity * sizeof(DsPulseTimeInterval),
                      &reached, sizeof(reached))) return DS_TIMED_CLOCK_INVALID;
  if (owner.pending) return DS_TIMED_CLOCK_BUSY;
  DsPulseTimeInterval interval = {};
  if (!dsPulseTimeBegin(interval, owner.clock->lastMicros, now, (uint32_t)owner.clock->phase,
                        owner.clock->phaseFraction, owner.clock->tempo, UINT32_MAX))
    return dsTimedClockFail(owner);
  boolean available = false;
  uint32_t boundary = now;
  if (!dsPulseTimeNext(interval, available, boundary)) return dsTimedClockFail(owner);
  if (!available) boundary = now;
  DsTimedClockResult result = dsTimedClockAccumulateInternal(owner, boundary);
  if (result != DS_TIMED_CLOCK_READY) return result;
  if (owner.pending != (available ? 1 : 0)) return dsTimedClockFail(owner);
  reached = boundary == now;
  return DS_TIMED_CLOCK_READY;
}

DsTimedClockResult dsTimedClockSetTempo(DsTimedClock& owner, uint32_t now, double tempo) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (!dsTouchCaptureAllowsClockHorizon(owner, now)) return DS_TIMED_CLOCK_INVALID;
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  if (!(tempo >= 1 && tempo <= 300) ||
      (owner.tempoPending && (owner.tempoTime != now || owner.queuedTempo != tempo)) ||
      (!owner.tempoPending && (uint32_t)(now - owner.clock->lastMicros) > 0x7fffffffu))
    return DS_TIMED_CLOCK_INVALID;
  if (!owner.tempoPending) {
    owner.tempoPending = true;
    owner.tempoTime = now;
    owner.queuedTempo = tempo;
  }
  DsTimedClockResult result = dsTimedClockAccumulateInternal(owner, now);
  if (result != DS_TIMED_CLOCK_READY) return result;
  if (owner.pending) return DS_TIMED_CLOCK_BUSY;
  DsInternalClock candidate = *owner.clock;
  if (!dsInternalClockSetTempo(candidate, now, tempo, owner.maxBacklog)) return dsTimedClockFail(owner);
  *owner.clock = candidate;
  owner.expectedTempo = candidate.tempo;
  owner.expectedBeatMicros = candidate.beatMicros;
  owner.tempoPending = false;
  return DS_TIMED_CLOCK_READY;
}

// The pulse is still held while its ordered automation is applied. No later
// clock advancement can occur until the pulse is committed.
DsTimedClockResult dsTimedClockSetTempoAtHeldPulse(DsTimedClock& owner,
  uint64_t token, uint32_t timestamp, double tempo) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (!dsTouchCaptureAllowsClockHorizon(owner, timestamp)) return DS_TIMED_CLOCK_INVALID;
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  if (owner.tempoPending || owner.pending != 1 || !owner.queue.held ||
      token != owner.queue.serial || timestamp != owner.queue.pending ||
      timestamp != owner.clock->lastMicros || !(tempo >= 1 && tempo <= 300))
    return DS_TIMED_CLOCK_INVALID;
  DsInternalClock candidate = *owner.clock;
  if (!dsInternalClockSetTempo(candidate, timestamp, tempo, owner.maxBacklog))
    return dsTimedClockFail(owner);
  *owner.clock = candidate;
  owner.expectedTempo = candidate.tempo;
  owner.expectedBeatMicros = candidate.beatMicros;
  return DS_TIMED_CLOCK_READY;
}

DsTimedClockResult dsTimedClockPeek(DsTimedClock& owner, boolean& available, uint32_t& timestamp, uint64_t& token) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  size_t slotBytes = (size_t)owner.queue.capacity * sizeof(DsPulseTimeInterval);
  if (dsStoreOverlaps(&owner, sizeof(owner), &available, sizeof(available)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &token, sizeof(token)) ||
      dsStoreOverlaps(owner.clock, sizeof(*owner.clock), &available, sizeof(available)) ||
      dsStoreOverlaps(owner.clock, sizeof(*owner.clock), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(owner.clock, sizeof(*owner.clock), &token, sizeof(token)) ||
      dsStoreOverlaps(owner.queue.slots, slotBytes, &available, sizeof(available)) ||
      dsStoreOverlaps(owner.queue.slots, slotBytes, &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(owner.queue.slots, slotBytes, &token, sizeof(token)) ||
      dsStoreOverlaps(&available, sizeof(available), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&available, sizeof(available), &token, sizeof(token)) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token))) return DS_TIMED_CLOCK_INVALID;
  boolean found = false;
  uint32_t value = 0;
  uint64_t serial = 0;
  DsPulseQueueResult result = dsPulseQueuePeek(owner.queue, found, value, serial);
  if (result != DS_PULSE_QUEUE_READY || found != (owner.pending != 0)) return dsTimedClockFail(owner);
  available = found;
  if (found) { timestamp = value; token = serial; }
  return DS_TIMED_CLOCK_READY;
}

DsTimedClockResult dsTimedClockCommit(DsTimedClock& owner, uint64_t token) {
  if (!owner.active) return DS_TIMED_CLOCK_INVALID;
  if (owner.fault) return DS_TIMED_CLOCK_FAULT;
  if (!dsTimedClockValid(owner)) return dsTimedClockFail(owner);
  if (!owner.pending || !owner.queue.held || token != owner.queue.serial) return DS_TIMED_CLOCK_INVALID;
  if (!dsPulseQueueCommit(owner.queue, token)) return dsTimedClockFail(owner);
  owner.clock->phase -= 60000000u;
  --owner.pending;
  return DS_TIMED_CLOCK_READY;
}
