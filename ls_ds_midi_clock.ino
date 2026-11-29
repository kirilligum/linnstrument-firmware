/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// These bounds allow jitter around 1 to 300 BPM. An unmeasured source gets
// eight maximum intervals to establish tempo, so slow clocks do not time out.
static const uint32_t DS_MIDI_CLOCK_MIN_INTERVAL = 6000;
static const uint32_t DS_MIDI_CLOCK_MAX_INTERVAL = 3000000;

static boolean dsMidiClockInputQueue(DsMidiClockInput& clock, uint16_t count) {
  if (count > clock.maxBacklog - clock.pending) {
    clock.pending = 0;
    clock.halfPending = false;
    clock.status = DS_MIDI_CLOCK_INPUT_FAULT;
    return false;
  }
  clock.pending += count;
  return true;
}

boolean dsMidiClockInputStart(DsMidiClockInput& clock, uint32_t now, uint16_t maxBacklog) {
  if (maxBacklog < 2) return false;
  memset(&clock, 0, sizeof(clock));
  clock.lastMicros = now;
  clock.maxBacklog = maxBacklog;
  clock.status = DS_MIDI_CLOCK_INPUT_RUNNING;
  return true;
}

boolean dsMidiClockInputService(DsMidiClockInput& clock, uint32_t now) {
  if (clock.status != DS_MIDI_CLOCK_INPUT_RUNNING) return false;
  uint32_t elapsed = now - clock.lastMicros;
  uint32_t timeout = clock.intervalMicros ? clock.intervalMicros * 8u : DS_MIDI_CLOCK_MAX_INTERVAL * 8u;
  if (timeout < 500000u) timeout = 500000u;
  if (elapsed > 0x7fffffffu || elapsed > timeout) {
    clock.pending = 0;
    clock.halfPending = false;
    clock.status = DS_MIDI_CLOCK_INPUT_LOST;
    return false;
  }
  if (clock.halfPending && clock.intervalMicros && (int32_t)(now - clock.midpointMicros) >= 0) {
    if (!dsMidiClockInputQueue(clock, 1)) return false;
    clock.halfPending = false;
  }
  return true;
}

boolean dsMidiClockInputEdge(DsMidiClockInput& clock, uint32_t now) {
  if (!dsMidiClockInputService(clock, now)) return false;
  if (!clock.seenEdge) {
    if (!dsMidiClockInputQueue(clock, 1)) return false;
    clock.seenEdge = true;
    clock.halfPending = true;
    clock.lastMicros = now;
    return true;
  }
  uint32_t interval = now - clock.lastMicros;
  // Ignore duplicate or implausibly close edges without moving the phase.
  if (interval < DS_MIDI_CLOCK_MIN_INTERVAL) return true;
  if (interval > DS_MIDI_CLOCK_MAX_INTERVAL) {
    clock.pending = 0;
    clock.halfPending = false;
    clock.status = DS_MIDI_CLOCK_INPUT_LOST;
    return false;
  }
  // If an early edge overtakes the midpoint, deliver the midpoint first.
  // Before the second edge the interval is unknown, so it establishes the
  // first midpoint retroactively at that edge.
  uint16_t count = clock.halfPending ? 2 : 1;
  if (!dsMidiClockInputQueue(clock, count)) return false;
  clock.intervalMicros = clock.intervalMicros ? (clock.intervalMicros * 3u + interval) / 4u : interval;
  clock.lastMicros = now;
  clock.midpointMicros = now + clock.intervalMicros / 2u;
  clock.halfPending = true;
  return true;
}

uint16_t dsMidiClockInputTake(DsMidiClockInput& clock, uint16_t budget) {
  if (clock.status != DS_MIDI_CLOCK_INPUT_RUNNING || !budget) return 0;
  uint16_t count = clock.pending < budget ? clock.pending : budget;
  clock.pending -= count;
  return count;
}

void dsMidiClockInputStop(DsMidiClockInput& clock) {
  clock.pending = 0;
  clock.halfPending = false;
  clock.status = DS_MIDI_CLOCK_INPUT_STOPPED;
}

// The owner may initialize only while stopped and with no event in flight.
void dsMidiTransportQueueInit(DsMidiTransportQueue& queue) {
  memset(&queue, 0, sizeof(queue));
  queue.readSerial = 1;
  queue.active = true;
}

boolean dsMidiTransportQueuePush(DsMidiTransportQueue& queue, byte kind, uint16_t data, uint32_t now,
                                byte cell, uint32_t touchMillis) {
  if (!queue.active || queue.fault || kind < DS_MIDI_INPUT_CLOCK || kind > DS_INPUT_TOUCH_UP ||
      (kind >= DS_MIDI_INPUT_SPP ? data > 16383 : data != 0)) return false;
  if (queue.count >= DS_MIDI_INPUT_QUEUE_CAPACITY) {
    // An unknown prefix may already have been acted on. Do not replay it.
    queue.count = 0;
    queue.active = false;
    queue.fault = true;
    return false;
  }
  byte index = (queue.head + queue.count) % DS_MIDI_INPUT_QUEUE_CAPACITY;
  queue.events[index] = {now, data, kind, cell, touchMillis};
  ++queue.count;
  return true;
}

boolean dsMidiTransportQueuePeek(const DsMidiTransportQueue& queue, DsMidiTransportEvent& event, uint64_t& token) {
  if (!queue.active || queue.fault || !queue.count || queue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      queue.count > DS_MIDI_INPUT_QUEUE_CAPACITY ||
      dsStoreOverlaps(&queue, sizeof(queue), &event, sizeof(event)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &token, sizeof(token)) ||
      dsStoreOverlaps(&event, sizeof(event), &token, sizeof(token))) return false;
  event = queue.events[queue.head];
  token = queue.readSerial;
  return true;
}

boolean dsMidiTransportQueueCommit(DsMidiTransportQueue& queue, uint64_t token) {
  if (!queue.active || queue.fault || !queue.count || queue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      queue.count > DS_MIDI_INPUT_QUEUE_CAPACITY || token != queue.readSerial) return false;
  if (queue.readSerial == UINT64_MAX) {
    queue.count = 0;
    queue.active = false;
    queue.fault = true;
    return false;
  }
  queue.head = (queue.head + 1) % DS_MIDI_INPUT_QUEUE_CAPACITY;
  --queue.count;
  ++queue.readSerial;
  return true;
}

// The caller advances the external clock no farther than the first queued
// input event. Intervals of half a micros() cycle or more are ambiguous.
boolean dsMidiTransportServiceHorizon(const DsMidiTransportQueue& queue, uint32_t previous,
                                      uint32_t now, uint32_t& horizon) {
  if (!queue.active || queue.fault || queue.servicing || queue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      queue.count > DS_MIDI_INPUT_QUEUE_CAPACITY || dsStoreOverlaps(&queue, sizeof(queue), &horizon, sizeof(horizon)))
    return false;
  uint32_t elapsed = now - previous;
  if (elapsed > 0x7fffffffu) return false;
  uint32_t next = queue.count ? queue.events[queue.head].timestamp : now;
  if ((uint32_t)(next - previous) > elapsed) return false;
  horizon = next;
  return true;
}

// BUSY must have no side effects. ACCEPTED means the event was acted on once.
// Producers may append during a callback, but a second consumer may not run.
DsMidiTransportService dsMidiTransportQueueService(DsMidiTransportQueue& queue, byte budget,
                                                   DsMidiTransportCallback callback, void* context) {
  if (!queue.active || queue.fault || queue.servicing || !callback || !budget ||
      budget > DS_MIDI_INPUT_QUEUE_CAPACITY) return DS_MIDI_TRANSPORT_INVALID;
  queue.servicing = true;
  DsMidiTransportService result = DS_MIDI_TRANSPORT_READY;
  for (byte i = 0; i < budget && queue.count; ++i) {
    DsMidiTransportEvent event;
    uint64_t token;
    if (!dsMidiTransportQueuePeek(queue, event, token)) {
      result = DS_MIDI_TRANSPORT_FAULT;
      break;
    }
    DsMidiTransportDispatch dispatched = callback(context, event);
    if (queue.fault || !queue.active || !queue.servicing || queue.readSerial != token) {
      result = DS_MIDI_TRANSPORT_FAULT;
      break;
    }
    if (dispatched == DS_MIDI_TRANSPORT_BUSY) {
      result = DS_MIDI_TRANSPORT_WAIT;
      break;
    }
    if (dispatched != DS_MIDI_TRANSPORT_ACCEPTED || !dsMidiTransportQueueCommit(queue, token)) {
      result = DS_MIDI_TRANSPORT_FAULT;
      break;
    }
  }
  if (result == DS_MIDI_TRANSPORT_FAULT) {
    queue.count = 0;
    queue.active = false;
    queue.fault = true;
  }
  queue.servicing = false;
  return result;
}

boolean dsMidiTransportSppTicks(uint16_t position, uint32_t& ticks) {
  if (position > 16383) return false;
  ticks = (uint32_t)position * 12u;
  return true;
}

// Command callbacks must return BUSY without effects. ACCEPTED means the mode
// has completed that command once and is ready for the next ordered event.
boolean dsMidiTransportDriverInit(DsMidiTransportDriver& driver, DsMidiClockInput& clock,
                                   uint16_t maxBacklog, DsMidiTransportCommandCallback command, void* context) {
  if (!command || maxBacklog < 2 || dsStoreOverlaps(&driver, sizeof(driver), &clock, sizeof(clock))) return false;
  if (clock.status != DS_MIDI_CLOCK_INPUT_STOPPED && clock.status != DS_MIDI_CLOCK_INPUT_RUNNING) return false;
  if (clock.seenEdge || clock.halfPending || clock.intervalMicros || clock.pending) return false;
  memset(&driver, 0, sizeof(driver));
  driver.clock = &clock;
  driver.command = command;
  driver.context = context;
  driver.maxBacklog = maxBacklog;
  return true;
}

static void dsMidiTransportDriverFail(DsMidiTransportDriver& driver) {
  driver.failed = true;
  if (driver.clock) {
    driver.clock->pending = 0;
    driver.clock->halfPending = false;
    if (driver.clock->status == DS_MIDI_CLOCK_INPUT_RUNNING)
      driver.clock->status = DS_MIDI_CLOCK_INPUT_FAULT;
  }
}

static boolean dsMidiClockInputEqual(const DsMidiClockInput& a, const DsMidiClockInput& b) {
  return a.lastMicros == b.lastMicros && a.intervalMicros == b.intervalMicros &&
    a.midpointMicros == b.midpointMicros && a.pending == b.pending && a.maxBacklog == b.maxBacklog &&
    a.status == b.status && a.seenEdge == b.seenEdge && a.halfPending == b.halfPending;
}

DsMidiTransportDispatch dsMidiTransportDriverDispatch(void* raw, const DsMidiTransportEvent& event) {
  if (!raw) return DS_MIDI_TRANSPORT_ERROR;
  DsMidiTransportDriver& driver = *(DsMidiTransportDriver*)raw;
  if (!driver.clock || !driver.command || driver.failed || driver.servicing || driver.maxBacklog < 2 ||
      dsStoreOverlaps(&driver, sizeof(driver), &event, sizeof(event)) ||
      dsStoreOverlaps(driver.clock, sizeof(*driver.clock), &event, sizeof(event))) return DS_MIDI_TRANSPORT_ERROR;
  if (event.kind < DS_MIDI_INPUT_CLOCK || event.kind > DS_MIDI_INPUT_SPP ||
      (event.kind == DS_MIDI_INPUT_SPP ? event.data > 16383 : event.data != 0)) {
    dsMidiTransportDriverFail(driver);
    return DS_MIDI_TRANSPORT_ERROR;
  }
  driver.servicing = true;
  if (event.kind == DS_MIDI_INPUT_CLOCK) {
    boolean ok = !driver.running || dsMidiClockInputEdge(*driver.clock, event.timestamp);
    if (!ok) dsMidiTransportDriverFail(driver);
    driver.servicing = false;
    return ok ? DS_MIDI_TRANSPORT_ACCEPTED : DS_MIDI_TRANSPORT_ERROR;
  }
  byte command = event.kind == DS_MIDI_INPUT_START ? DS_MIDI_COMMAND_START :
    event.kind == DS_MIDI_INPUT_CONTINUE ? DS_MIDI_COMMAND_CONTINUE :
    event.kind == DS_MIDI_INPUT_STOP ? DS_MIDI_COMMAND_STOP : DS_MIDI_COMMAND_SEEK;
  uint32_t ticks = 0;
  if (event.kind == DS_MIDI_INPUT_SPP && !dsMidiTransportSppTicks(event.data, ticks)) {
    dsMidiTransportDriverFail(driver);
    driver.servicing = false;
    return DS_MIDI_TRANSPORT_ERROR;
  }
  DsMidiClockInput* clock = driver.clock;
  DsMidiClockInput before = *clock;
  DsMidiTransportCommandCallback callback = driver.command;
  void* context = driver.context;
  uint16_t maxBacklog = driver.maxBacklog;
  boolean wasRunning = driver.running;
  DsMidiTransportDispatch result = callback(context, command, ticks);
  if (driver.clock != clock || driver.command != callback || driver.context != context || driver.failed ||
      driver.maxBacklog != maxBacklog || driver.running != wasRunning || !driver.servicing ||
      (result == DS_MIDI_TRANSPORT_BUSY && !dsMidiClockInputEqual(*clock, before))) {
    driver.clock = clock;
    driver.command = callback;
    driver.context = context;
    driver.maxBacklog = maxBacklog;
    dsMidiTransportDriverFail(driver);
    driver.servicing = false;
    return DS_MIDI_TRANSPORT_ERROR;
  }
  if (result == DS_MIDI_TRANSPORT_ACCEPTED) {
    if (command == DS_MIDI_COMMAND_START || command == DS_MIDI_COMMAND_CONTINUE) {
      // A reset cannot silently discard pulses already accepted by the source.
      // The owner must finish or explicitly stop them before accepting it.
      if (clock->pending || clock->halfPending || !dsMidiClockInputStart(*clock, event.timestamp, driver.maxBacklog)) {
        dsMidiTransportDriverFail(driver);
        result = DS_MIDI_TRANSPORT_ERROR;
      }
      else driver.running = true;
    }
    else if (command == DS_MIDI_COMMAND_STOP) {
      dsMidiClockInputStop(*clock);
      driver.running = false;
    }
  }
  else if (result != DS_MIDI_TRANSPORT_BUSY) {
    dsMidiTransportDriverFail(driver);
    result = DS_MIDI_TRANSPORT_ERROR;
  }
  driver.servicing = false;
  return result;
}
