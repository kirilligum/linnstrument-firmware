/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsVirtualBankClearTask* dsBankClearTask = NULL;
static DsVirtualCvBank* dsBankClearBank = NULL;

boolean dsVirtualBankClearAllows(const DsVirtualCvBank& bank) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  return dsBankClearTask && dsBankClearBank && dsBankClearBank != &bank;
}

boolean dsVirtualBankClearAllowsBus(const DsVirtualCvBus& bus) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  if (!dsBankClearTask || !dsBankClearBank) return false;
  for (byte i = 0; i < 4; ++i) if (&dsBankClearBank->buses[i] == &bus)
    return false;
  return true;
}
boolean dsVirtualBankClearAllowsEnvelope(const DsVirtualEnvelope& envelope) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  if (!dsBankClearTask || !dsBankClearBank) return false;
  for (byte i = 0; i < 4; ++i) if (&dsBankClearBank->envelopes[i] == &envelope) return false;
  return true;
}
boolean dsVirtualBankClearAllowsClock(const DsVirtualClockBus& clock) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  if (!dsBankClearTask || !dsBankClearBank) return false;
  if (dsBankClearTask->clock == &clock) return false;
  for (byte i = 0; i < 4; ++i) if (clock.bus == &dsBankClearBank->buses[i]) return false;
  return true;
}

boolean dsVirtualBankClearAllowsSink(const DsClockCcSink& sink) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  if (!dsBankClearTask || !dsBankClearBank) return false;
  if (dsBankClearTask->clock && dsBankClearTask->clock->ccSink != dsBankClearTask->clockSink) return false;
  return dsBankClearTask->clockSink != &sink;
}
boolean dsVirtualBankClearAllowsQueue(const DsVirtualClockQueue& queue) {
  if (!dsBankClearTask && !dsBankClearBank) return true;
  if (!dsBankClearTask || !dsBankClearBank) return false;
  const DsVirtualClockBus* clock = dsBankClearTask->clock;
  if (clock && (clock->deadline != dsBankClearTask->deadline ||
      (dsBankClearTask->deadline && dsBankClearTask->deadline->queue != dsBankClearTask->queue))) return false;
  return dsBankClearTask->queue != &queue;
}

static boolean dsBankClearSameBus(const DsVirtualCvBus& a, const DsVirtualCvBus& b) {
  return a.voltage == b.voltage && a.pulseStart == b.pulseStart &&
    a.pulseDuration == b.pulseDuration && a.pulseActive == b.pulseActive;
}
static boolean dsBankClearSameRoute(const DsVirtualCvCcRoute& a, const DsVirtualCvCcRoute& b) {
  return a.minimum == b.minimum && a.maximum == b.maximum && a.lastSentMicros == b.lastSentMicros &&
    a.channel == b.channel && a.control == b.control && a.lastValue == b.lastValue &&
    a.enabled == b.enabled && a.sent == b.sent;
}
static boolean dsBankClearClockQuiet(const DsVirtualBankClearTask& task) {
  if (!task.clock) return !task.engine || !task.engine->asyncEngine || !task.engine->asyncEngine->virtualClock;
  const DsVirtualClockBus& clock = *task.clock;
  if (!task.engine || !task.engine->asyncEngine || task.engine->asyncEngine->virtualClock != &clock ||
      task.engine->asyncEngine->runtime.timelineDependent != &clock || clock.engineOwner != task.engine->asyncEngine || !clock.active || clock.fault || clock.servicing ||
      !dsVirtualClockBusValid(clock) || clock.stopOwner || clock.operation.queue || clock.highEdgePending || clock.bus != &task.bank->buses[3] ||
      !clock.deadline || clock.deadline != task.deadline || !clock.deadline->active || clock.deadline->fault ||
      clock.deadline->serial != task.deadlineSerial || clock.deadline->servicing || clock.deadline->reserved ||
      clock.deadline->reported || clock.deadline->phase || clock.deadline->operation.queue || clock.deadline->stopOwner ||
      clock.deadline->context != &clock || clock.deadline->output != dsVirtualClockBusLow ||
      !clock.deadline->queue || clock.deadline->queue != task.queue || !dsVirtualDeadlineValid(*clock.deadline) ||
      !dsVirtualClockQueueValid(*clock.deadline->queue) ||
      !clock.deadline->queue->active || clock.deadline->queue->fault ||
      clock.deadline->queue->stopOwner || clock.deadline->queue->busy ||
      clock.deadline->queue->draining || clock.deadline->queue->count ||
      clock.deadline->queue->deadlineOwner != clock.deadline || clock.deadline->queue->now != task.timestamp ||
      clock.last != task.timestamp || clock.bus->voltage || clock.bus->pulseActive || clock.ccSink != task.clockSink ||
      (clock.ccSink && (!clock.ccSink->active || clock.ccSink->owner != &clock || clock.ccSink->pending || clock.ccSink->high ||
       clock.ccSink->channel < 1 || clock.ccSink->channel > 16 || clock.ccSink->control > 127 ||
       clock.ccSink->lowValue > 127 || clock.ccSink->highValue > 127 || clock.ccSink->lowValue == clock.ccSink->highValue ||
       (clock.ccSink->sent && (uint32_t)(task.timestamp - clock.ccSink->lastTime) > 0x7fffffffu) ||
       clock.ccSink->channel != task.sinkSnapshot.channel || clock.ccSink->control != task.sinkSnapshot.control ||
       clock.ccSink->lowValue != task.sinkSnapshot.lowValue || clock.ccSink->highValue != task.sinkSnapshot.highValue ||
       clock.ccSink->sent != task.sinkSnapshot.sent || clock.ccSink->lastTime != task.sinkSnapshot.lastTime)))
    return false;
  return true;
}
static boolean dsBankClearValid(const DsVirtualBankClearTask& task) {
  if (!task.active || !task.bank || dsBankClearTask != &task || dsBankClearBank != task.bank ||
      task.bank->owner != task.engine || task.next > 4 || !dsBankClearClockQuiet(task) ||
      (task.engine && (task.engine->virtualCv != task.bank || task.engine->runtime.fault ||
       task.engine->runtime.lattice.enabled || task.engine->runtime.lattice.pulsing ||
       (task.engine->virtualNotes && (task.engine->virtualNotes->activeCount || task.engine->virtualNotes->panic))))) return false;
  byte expected = 0;
  for (byte i = 0; i < 4; ++i) {
    if (task.bank->envelopes[i].activeNotes || !dsBankClearSameBus(task.buses[i], task.bank->buses[i]) ||
        !dsBankClearSameRoute(task.routes[i], task.bank->ccRoutes[i])) return false;
    if (i < task.next && task.routes[i].enabled) expected |= (byte)(1u << i);
  }
  if (task.sent != expected) return false;
  for (byte i = 0; i < 16; ++i) if (task.bank->players[i].activeNotes) return false;
  return true;
}
boolean dsVirtualBankClearBegin(DsVirtualBankClearTask& task, DsVirtualCvBank& bank,
    DsVirtualClockBus* clock, uint32_t timestamp, boolean producersStopped) {
  if (!producersStopped || task.active || task.servicing || task.fault || dsBankClearTask || dsBankClearBank ||
      dsStoreOverlaps(&task, sizeof(task), &bank, sizeof(bank)) ||
      (bank.owner && (dsStoreOverlaps(&task, sizeof(task), bank.owner, sizeof(*bank.owner)) ||
       (bank.owner->asyncEngine && dsStoreOverlaps(&task, sizeof(task), bank.owner->asyncEngine, sizeof(*bank.owner->asyncEngine))) ||
       (bank.owner->virtualNotes && dsStoreOverlaps(&task, sizeof(task), bank.owner->virtualNotes, sizeof(*bank.owner->virtualNotes))))) ||
      (clock && (dsStoreOverlaps(&task, sizeof(task), clock, sizeof(*clock)) || !clock->deadline ||
       dsStoreOverlaps(&task, sizeof(task), clock->deadline, sizeof(*clock->deadline)) ||
       !clock->deadline->queue || dsStoreOverlaps(&task, sizeof(task), clock->deadline->queue, sizeof(*clock->deadline->queue)) ||
       dsStoreOverlaps(&task, sizeof(task), clock->deadline->queue->device.context, 1) ||
       (clock->ccSink && dsStoreOverlaps(&task, sizeof(task), clock->ccSink, sizeof(*clock->ccSink))))) ||
      !dsVirtualPulseAllowsBankTrigger(bank)) return false;
  if (bank.owner && (bank.owner->virtualCv != &bank || bank.owner->runtime.lattice.enabled ||
      bank.owner->runtime.lattice.pulsing || bank.owner->runtime.fault ||
      (bank.owner->virtualNotes && (bank.owner->virtualNotes->activeCount || bank.owner->virtualNotes->panic)))) return false;
  for (byte i = 0; i < 16; ++i) if (bank.players[i].activeNotes) return false;
  if (bank.owner && bank.owner->virtualNotes)
    for (uint16_t i = 0; i < 256; ++i) if (bank.owner->virtualNotes->active[i]) return false;
  for (byte i = 0; i < 4; ++i) {
    byte low;
    if (bank.envelopes[i].activeNotes) return false;
    if (bank.ccRoutes[i].enabled && (!dsVirtualCvCcValue(bank.ccRoutes[i], 0, low) ||
        (bank.ccRoutes[i].sent && (uint32_t)(timestamp - bank.ccRoutes[i].lastSentMicros) > 0x7fffffffu))) return false;
  }
  task.bank = &bank; task.engine = bank.owner; task.clock = clock; task.timestamp = timestamp;
  task.deadline = clock ? clock->deadline : NULL;
  task.queue = task.deadline ? task.deadline->queue : NULL;
  task.deadlineSerial = task.deadline ? task.deadline->serial : 0;
  task.clockSink = clock ? clock->ccSink : NULL;
  if (task.clockSink) task.sinkSnapshot = *task.clockSink;
  task.next = task.sent = task.abortNext = task.abortSent = 0; task.aborting = task.abortClockSent = false;
  for (byte i = 0; i < 4; ++i) { task.buses[i] = bank.buses[i]; task.routes[i] = bank.ccRoutes[i]; }
  task.active = true; dsBankClearTask = &task; dsBankClearBank = &bank;
  if (!dsBankClearValid(task)) { task.active = false; dsBankClearTask = NULL; dsBankClearBank = NULL; return false; }
  return true;
}
DsTimelineDispatch dsVirtualBankClearPoll(DsVirtualBankClearTask& task) {
  if (!task.active || task.servicing || task.fault || task.aborting) return DS_TIMELINE_DISPATCH_ERROR;
  if (!dsBankClearValid(task)) { task.fault = true; return DS_TIMELINE_DISPATCH_ERROR; }
  while (task.next < 4 && !task.routes[task.next].enabled) ++task.next;
  if (task.next == 4) {
    for (byte i = 0; i < 4; ++i) {
      dsVirtualCvBusSetCore(task.bank->buses[i], 0);
      task.bank->envelopeActive[i] = false; task.bank->slews[i].active = false;
    }
    dsBankClearTask = NULL; dsBankClearBank = NULL; task.active = false;
    return DS_TIMELINE_ACCEPTED;
  }
  DsVirtualCvCcRoute& route = task.bank->ccRoutes[task.next]; byte low;
  if (!dsVirtualCvCcValue(route, 0, low)) { task.fault = true; return DS_TIMELINE_DISPATCH_ERROR; }
  byte next = task.next; uint32_t timestamp = task.timestamp;
  task.servicing = true;
  boolean admitted = dsMidiQueueCc(route.channel, route.control, low);
  if (!task.servicing || task.fault || task.next != next || task.timestamp != timestamp || !dsBankClearValid(task)) {
    task.servicing = false; task.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
  }
  task.servicing = false;
  if (!admitted) return DS_TIMELINE_PENDING;
  route.sent = true; route.lastValue = low; route.lastSentMicros = task.timestamp;
  task.routes[task.next] = route; task.sent |= (byte)(1u << task.next); ++task.next;
  return DS_TIMELINE_PENDING;
}
boolean dsVirtualBankClearAbortBegin(DsVirtualBankClearTask& task, DsVirtualCvBank& bank,
    const DsVirtualCvCcRoute* savedRoutes, uint32_t timestamp, boolean producersStopped) {
  if (!producersStopped || task.active || task.servicing || task.fault || dsBankClearTask || dsBankClearBank ||
      dsStoreOverlaps(&task, sizeof(task), &bank, sizeof(bank)) ||
      (savedRoutes && dsStoreOverlaps(&task, sizeof(task), savedRoutes, 4 * sizeof(*savedRoutes))) ||
      (bank.owner && (dsStoreOverlaps(&task, sizeof(task), bank.owner, sizeof(*bank.owner)) ||
       bank.owner->virtualCv != &bank || bank.owner->runtime.lattice.enabled || bank.owner->runtime.lattice.pulsing ||
       (bank.owner->asyncEngine && (bank.owner->asyncEngine->virtualClock ||
        dsStoreOverlaps(&task, sizeof(task), bank.owner->asyncEngine, sizeof(*bank.owner->asyncEngine)))) ||
       (bank.owner->virtualNotes && (bank.owner->virtualNotes->activeCount ||
        dsStoreOverlaps(&task, sizeof(task), bank.owner->virtualNotes, sizeof(*bank.owner->virtualNotes)))))) ||
      !dsVirtualPulseAllowsBankTrigger(bank)) return false;
  for (byte i = 0; i < 16; ++i) if (bank.players[i].activeNotes) return false;
  if (bank.owner && bank.owner->virtualNotes)
    for (uint16_t i = 0; i < 256; ++i) if (bank.owner->virtualNotes->active[i]) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsVirtualCvCcRoute& route = savedRoutes ? savedRoutes[i] : bank.ccRoutes[i];
    byte low; if (route.enabled && !dsVirtualCvCcValue(route, 0, low)) return false;
  }
  task.bank = &bank; task.engine = bank.owner; task.clock = NULL; task.deadline = NULL; task.queue = NULL;
  task.clockSink = NULL; task.deadlineSerial = 0; task.timestamp = timestamp;
  task.next = task.sent = task.abortNext = task.abortSent = 0; task.aborting = task.abortClockSent = false;
  for (byte i = 0; i < 4; ++i) { task.buses[i] = bank.buses[i]; task.routes[i] = savedRoutes ? savedRoutes[i] : bank.ccRoutes[i]; }
  task.active = true; dsBankClearTask = &task; dsBankClearBank = &bank;
  return true;
}
DsTimelineDispatch dsVirtualBankClearAbortPoll(DsVirtualBankClearTask& task, boolean brokerStopped) {
  if (!brokerStopped || !task.active || task.servicing || !task.bank ||
      dsBankClearTask != &task || dsBankClearBank != task.bank || task.abortNext > 4)
    return DS_TIMELINE_DISPATCH_ERROR;
  byte expected = 0;
  for (byte i = 0; i < task.abortNext; ++i) if (task.routes[i].enabled) expected |= (byte)(1u << i);
  if (task.abortSent != expected || (!task.abortClockSent && task.abortNext)) return DS_TIMELINE_DISPATCH_ERROR;
  task.aborting = true;
  if (!task.abortClockSent) {
    if (task.clockSink) {
      const DsClockCcSink& sink = task.sinkSnapshot;
      if (!sink.active || sink.channel < 1 || sink.channel > 16 || sink.control > 127 || sink.lowValue > 127)
        return DS_TIMELINE_DISPATCH_ERROR;
      task.servicing = true;
      boolean admitted = dsMidiQueueCc(sink.channel, sink.control, sink.lowValue);
      if (!task.servicing || !task.active || !task.aborting || dsBankClearTask != &task || dsBankClearBank != task.bank) {
        task.servicing = false; task.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
      }
      task.servicing = false;
      if (!admitted) return DS_TIMELINE_PENDING;
    }
    task.abortClockSent = true;
    return DS_TIMELINE_PENDING;
  }
  while (task.abortNext < 4 && !task.routes[task.abortNext].enabled) ++task.abortNext;
  if (task.abortNext < 4) {
    const DsVirtualCvCcRoute& route = task.routes[task.abortNext]; byte low;
    if (!dsVirtualCvCcValue(route, 0, low)) return DS_TIMELINE_DISPATCH_ERROR;
    byte next = task.abortNext; task.servicing = true;
    boolean admitted = dsMidiQueueCc(route.channel, route.control, low);
    if (!task.servicing || !task.active || !task.aborting || task.abortNext != next ||
        dsBankClearTask != &task || dsBankClearBank != task.bank) {
      task.servicing = false; task.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
    }
    task.servicing = false;
    if (!admitted) return DS_TIMELINE_PENDING;
    task.abortSent |= (byte)(1u << task.abortNext); ++task.abortNext; return DS_TIMELINE_PENDING;
  }
  if (!midiQueueIsEmpty()) return DS_TIMELINE_PENDING;
  // A corrupted or reassigned bank must not be reset on behalf of its old owner.
  if (task.bank->owner != task.engine) return DS_TIMELINE_DISPATCH_ERROR;
  for (byte i = 0; i < 4; ++i) {
    dsVirtualCvBusSetCore(task.bank->buses[i], 0);
    task.bank->envelopeActive[i] = false; task.bank->slews[i].active = false;
  }
  dsBankClearTask = NULL; dsBankClearBank = NULL; task.active = false; task.fault = true;
  return DS_TIMELINE_ACCEPTED;
}
boolean dsVirtualBankClearAbandon(DsVirtualBankClearTask& task, boolean brokerStopped, boolean outputsQuiet) {
  if (!brokerStopped || !outputsQuiet || !task.active || task.servicing ||
      dsBankClearTask != &task || dsBankClearBank != task.bank) return false;
  dsBankClearTask = NULL; dsBankClearBank = NULL; task.active = false; task.fault = true;
  return true;
}
