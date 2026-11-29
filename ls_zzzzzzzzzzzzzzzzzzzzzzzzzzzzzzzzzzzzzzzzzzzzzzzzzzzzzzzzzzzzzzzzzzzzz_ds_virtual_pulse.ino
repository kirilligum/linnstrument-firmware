/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsVirtualPulseSource* dsVirtualPulseBinding = NULL;
static DsVirtualCvBank* dsVirtualPulseBoundBank = NULL;

static boolean dsVirtualPulseSameBus(const DsVirtualCvBus& a, const DsVirtualCvBus& b) {
  return a.voltage == b.voltage && a.pulseStart == b.pulseStart &&
    a.pulseDuration == b.pulseDuration && a.pulseActive == b.pulseActive;
}
static boolean dsVirtualPulseSameRoute(const DsVirtualCvCcRoute& a, const DsVirtualCvCcRoute& b) {
  return a.minimum == b.minimum && a.maximum == b.maximum && a.lastSentMicros == b.lastSentMicros &&
    a.channel == b.channel && a.control == b.control && a.lastValue == b.lastValue &&
    a.enabled == b.enabled && a.sent == b.sent;
}
static boolean dsVirtualPulseStateUnchanged(const DsVirtualPulseSource& source) {
  if (!source.bank || source.bank != source.reservedBank) return false;
  for (byte i = 0; i < 4; ++i) {
    if (!dsVirtualPulseSameBus(source.buses[i], source.bank->buses[i]) ||
        !dsVirtualPulseSameRoute(source.routes[i], source.bank->ccRoutes[i])) return false;
    if (source.buses[i].pulseActive &&
        (source.bank->envelopeActive[i] || source.bank->slews[i].active)) return false;
  }
  return true;
}
static boolean dsVirtualPulseSnapshotValid(const DsVirtualPulseSource& source) {
  return source.reserved && source.selected < 4 && dsVirtualPulseStateUnchanged(source);
}
static DsTimelineProbe dsVirtualPulseProbeFail(DsVirtualPulseSource& source) {
  source.fault = true; source.servicing = false; return DS_TIMELINE_SOURCE_ERROR;
}
static DsTimelineDispatch dsVirtualPulseDispatchFail(DsVirtualPulseSource& source) {
  source.fault = true; source.servicing = false; return DS_TIMELINE_DISPATCH_ERROR;
}
static boolean dsVirtualPulseDeadlineValid(const DsVirtualCvBank& bank, byte bus, uint32_t last, uint32_t& deadline) {
  const DsVirtualCvBus& pulse = bank.buses[bus];
  if (!pulse.pulseActive || pulse.voltage != 655360 || !pulse.pulseDuration || pulse.pulseDuration > 0x7fffffffu ||
      bank.envelopeActive[bus] || bank.slews[bus].active) return false;
  deadline = pulse.pulseStart + pulse.pulseDuration;
  return (uint32_t)(deadline - last) <= 0x7fffffffu;
}

boolean dsVirtualPulseAllowsBankService(const DsVirtualCvBank& bank, uint32_t timestamp) {
  if (!dsVirtualPulseBinding && !dsVirtualPulseBoundBank) return true;
  if (!dsVirtualPulseBoundBank) return false;
  if (dsVirtualPulseBoundBank != &bank) return true;
  const DsVirtualPulseSource* source = dsVirtualPulseBinding;
  if (source && source->clearOwner) return false;
  if (source && source->quietMode) return false;
  if (!source || !source->active || source->fault || source->servicing || source->reserved ||
      source->pending || source->delivered || source->highPending || source->bank != &bank ||
      (uint32_t)(timestamp - source->last) > 0x7fffffffu) return false;
  uint32_t distance = timestamp - source->last;
  for (byte i = 0; i < 4; ++i) if (bank.buses[i].pulseActive) {
    uint32_t deadline;
    if (!dsVirtualPulseDeadlineValid(bank, i, source->last, deadline) ||
        (uint32_t)(deadline - source->last) <= distance) return false;
  }
  return true;
}

boolean dsVirtualPulseAllowsBankTrigger(const DsVirtualCvBank& bank) {
  if (!dsVirtualPulseBinding && !dsVirtualPulseBoundBank) return true;
  if (!dsVirtualPulseBoundBank) return false;
  return dsVirtualPulseBoundBank != &bank;
}

boolean dsVirtualPulseBoundTo(const DsVirtualPulseSource& source, const DsVirtualCvBank& bank) {
  return dsVirtualPulseBinding == &source && dsVirtualPulseBoundBank == &bank &&
    source.active && source.bank == &bank;
}

static boolean dsVirtualPulseInitCore(DsVirtualPulseSource& source, DsVirtualCvBank& bank, byte sourceIndex, uint32_t start, boolean shared) {
  if (!dsVirtualBankClearAllows(bank)) return false;
  if (source.clearOwner) return false;
  if (source.quietMode) return false;
#if !defined(LINN_DESKTOP) && !defined(DS_ORDERED_CAPTURE_ENABLED)
  (void)source; (void)bank; (void)sourceIndex; (void)start;
  return false;
#else
  if (dsVirtualPulseBinding || dsVirtualPulseBoundBank ||
      source.active || source.fault || source.servicing || source.reserved || source.pending || source.delivered ||
      source.highPending || source.serial >= UINT64_MAX - 1 || sourceIndex >= 8 ||
      dsStoreOverlaps(&source, sizeof(source), &bank, sizeof(bank))) return false;
  // A clock owner may directly gate bus four and has a separate CC state.
  // Until those writers share an ordered sink, reject either binding order.
  if (bank.owner && bank.owner->asyncEngine && bank.owner->asyncEngine->virtualClock && !shared) return false;
  for (byte i = 0; i < 4; ++i) {
    uint32_t deadline;
    if (bank.buses[i].pulseActive &&
        ((uint32_t)(start - bank.buses[i].pulseStart) > 0x7fffffffu ||
         !dsVirtualPulseDeadlineValid(bank, i, start, deadline))) return false;
  }
  uint64_t nextSerial = source.serial ? source.serial + 1 : 1;
  memset(&source, 0, sizeof(source));
  source.bank = &bank; source.source = sourceIndex; source.last = start;
  source.serial = nextSerial; source.active = true;
  dsVirtualPulseBinding = &source; dsVirtualPulseBoundBank = &bank;
  return true;
#endif
}


boolean dsVirtualPulseInit(DsVirtualPulseSource& source, DsVirtualCvBank& bank, byte sourceIndex, uint32_t start) {
  return dsVirtualPulseInitCore(source, bank, sourceIndex, start, false);
}
boolean dsVirtualPulseInitOwned(DsVirtualPulseSource& source, DsVirtualCvBank& bank, byte sourceIndex,
    uint32_t start, DsSurfaceOrderedOwner& owner) {
  if (!owner.active || owner.fault || !owner.servicing || !owner.mode || !owner.mode->engine ||
      !owner.mode->asyncEngine || owner.mode->engine != bank.owner || owner.mode->engine->virtualCv != &bank ||
      !owner.composition.deadline || owner.composition.pulse || !owner.timeline.active || owner.timeline.fault ||
      owner.timeline.servicing || owner.timeline.count != sourceIndex || owner.timeline.last != start ||
      !dsTouchCaptureCompositionValid(owner.replay, owner.timeline) ||
      !owner.mode->asyncEngine->virtualClock || owner.mode->asyncEngine->virtualClock->deadline != owner.composition.deadline ||
      owner.mode->asyncEngine->virtualClock->bus != &bank.buses[3]) return false;
  return dsVirtualPulseInitCore(source, bank, sourceIndex, start, true);
}

boolean dsVirtualPulseAdvance(DsVirtualPulseSource& source, uint32_t watermark) {
  if (source.clearOwner) return false;
  if (source.quietMode) return false;
  if (!source.active || source.fault || source.servicing || source.reserved || source.pending || source.delivered ||
      source.highPending || !source.bank || dsVirtualPulseBinding != &source || dsVirtualPulseBoundBank != source.bank ||
      (uint32_t)(watermark - source.last) > 0x7fffffffu) return false;
  for (byte i = 0; i < 4; ++i) if (source.bank->buses[i].pulseActive) {
    uint32_t deadline;
    if (!dsVirtualPulseDeadlineValid(*source.bank, i, source.last, deadline) ||
        !(uint32_t)(deadline - watermark) || (uint32_t)(deadline - watermark) > 0x7fffffffu) return false;
  }
  source.last = watermark; source.sealed = true; return true;
}

boolean dsVirtualPulseClose(DsVirtualPulseSource& source) {
  if (source.clearOwner) return false;
  if (source.quietMode) return false;
  if (!source.active || source.fault || source.servicing || source.reserved || source.pending || source.delivered || source.highPending || !source.bank ||
      dsVirtualPulseBinding != &source || dsVirtualPulseBoundBank != source.bank) return false;
  for (byte i = 0; i < 4; ++i) if (source.bank->buses[i].pulseActive) return false;
  dsVirtualPulseBinding = NULL; dsVirtualPulseBoundBank = NULL;
  source.scratchSharedClock = NULL; source.scratchPinnedQuiet = false;
  source.active = false; return true;
}
boolean dsVirtualPulseAbort(DsVirtualPulseSource& source, boolean brokerStopped, boolean outputsQuiet) {
  if (source.clearOwner) return false;
  if (!source.active || source.servicing || !brokerStopped || !outputsQuiet || dsVirtualPulseBinding != &source) return false;
  dsVirtualPulseBinding = NULL; dsVirtualPulseBoundBank = NULL;
  source.active = false; source.fault = true; source.reserved = source.pending = source.delivered = source.highPending = false;
  source.scratchSharedClock = NULL; source.scratchPinnedQuiet = false;
  source.reservedBank = NULL; source.quietMode = 0;
  return true;
}

DsTimelineDispatch dsVirtualPulseQuietCc(DsVirtualPulseSource& source, uint32_t timestamp, boolean brokerStopped) {
  if (source.clearOwner) return DS_TIMELINE_DISPATCH_ERROR;
  if (!brokerStopped || !source.active || source.servicing || !source.bank ||
      dsVirtualPulseBinding != &source || dsVirtualPulseBoundBank != source.bank || source.quietMode > 2)
    return DS_TIMELINE_DISPATCH_ERROR;
  if (!source.quietMode) {
    for (byte i = 0; i < 4; ++i) {
      byte low;
      if (source.bank->ccRoutes[i].enabled && !dsVirtualCvCcValue(source.bank->ccRoutes[i], 0, low))
        return DS_TIMELINE_DISPATCH_ERROR;
    }
    for (byte i = 0; i < 4; ++i) source.routes[i] = source.bank->ccRoutes[i];
    source.reservedBank = source.bank; source.quietTimestamp = timestamp;
    source.quietNext = source.quietSent = 0; source.quietMode = 1;
  }
  if (source.quietTimestamp != timestamp || source.reservedBank != source.bank || source.quietNext > 4)
    return DS_TIMELINE_DISPATCH_ERROR;
  for (byte i = 0; i < 4; ++i)
    if (!source.scratchPinnedQuiet && !dsVirtualPulseSameRoute(source.routes[i], source.bank->ccRoutes[i]))
      return DS_TIMELINE_DISPATCH_ERROR;
  byte expectedSent = 0;
  for (byte i = 0; i < source.quietNext; ++i)
    if (source.routes[i].enabled) expectedSent |= (byte)(1u << i);
  if (source.quietSent != expectedSent || (source.quietMode == 2 && source.quietNext != 4))
    return DS_TIMELINE_DISPATCH_ERROR;
  if (source.quietMode == 2) return DS_TIMELINE_ACCEPTED;
  while (source.quietNext < 4 && !source.routes[source.quietNext].enabled) ++source.quietNext;
  if (source.quietNext == 4) { source.quietMode = 2; return DS_TIMELINE_ACCEPTED; }
  DsVirtualCvCcRoute& route = source.scratchPinnedQuiet ? source.routes[source.quietNext] : source.bank->ccRoutes[source.quietNext];
  byte low;
  if (!dsVirtualCvCcValue(route, 0, low)) return DS_TIMELINE_DISPATCH_ERROR;
  source.servicing = true;
  boolean admitted = dsMidiQueueCc(route.channel, route.control, low);
  source.servicing = false;
  if (!admitted) return DS_TIMELINE_PENDING;
  route.sent = true; route.lastValue = low; route.lastSentMicros = timestamp;
  if (source.scratchPinnedQuiet) {
    DsVirtualCvCcRoute& live = source.bank->ccRoutes[source.quietNext];
    if (live.enabled == route.enabled && live.channel == route.channel && live.control == route.control &&
        live.minimum == route.minimum && live.maximum == route.maximum) {
      live.sent = true; live.lastValue = low; live.lastSentMicros = timestamp;
    }
  }
  source.routes[source.quietNext] = route; source.quietSent |= (byte)(1u << source.quietNext); ++source.quietNext;
  return DS_TIMELINE_PENDING;
}

boolean dsVirtualPulseClearBegin(DsVirtualPulseClearTask& task, DsVirtualPulseSource& source, uint32_t timestamp) {
  if (task.active || task.fault || !source.active || source.fault || source.servicing || source.clearOwner ||
      source.quietMode || source.reserved || source.pending || source.delivered || source.highPending || !source.bank ||
      !dsVirtualPulseBoundTo(source, *source.bank) || (source.sealed && timestamp == source.last) ||
      (uint32_t)(timestamp - source.last) > 0x7fffffffu ||
      dsStoreOverlaps(&task, sizeof(task), &source, sizeof(source)) ||
      dsStoreOverlaps(&task, sizeof(task), source.bank, sizeof(*source.bank)) ||
      !dsVirtualPulseAllowsBankService(*source.bank, timestamp)) return false;
  for (byte i = 0; i < 4; ++i) {
    byte low;
    if (source.bank->ccRoutes[i].enabled && !dsVirtualCvCcValue(source.bank->ccRoutes[i], 0, low)) return false;
  }
  for (byte i = 0; i < 4; ++i) {
    source.buses[i] = source.bank->buses[i]; source.routes[i] = source.bank->ccRoutes[i];
  }
  source.reservedBank = source.bank; source.highTimestamp = timestamp; source.clearOwner = &task;
  task.source = &source; task.timestamp = timestamp; task.next = task.sent = 0; task.active = true;
  return true;
}

DsTimelineDispatch dsVirtualPulseClearPoll(DsVirtualPulseClearTask& task) {
  if (!task.active || task.fault || !task.source) return DS_TIMELINE_DISPATCH_ERROR;
  DsVirtualPulseSource& source = *task.source;
  if (source.servicing) return DS_TIMELINE_DISPATCH_ERROR;
  if (!source.active || source.fault || source.clearOwner != &task || task.timestamp != source.highTimestamp || source.quietMode || source.reserved ||
      source.pending || source.delivered || source.highPending || !source.bank ||
      !dsVirtualPulseBoundTo(source, *source.bank) || !dsVirtualPulseStateUnchanged(source) || task.next > 4) {
    task.fault = true; source.fault = true; return DS_TIMELINE_DISPATCH_ERROR;
  }
  byte expected = 0;
  for (byte i = 0; i < task.next; ++i) if (source.routes[i].enabled) expected |= (byte)(1u << i);
  if (task.sent != expected) { task.fault = true; source.fault = true; return DS_TIMELINE_DISPATCH_ERROR; }
  while (task.next < 4 && !source.routes[task.next].enabled) ++task.next;
  if (task.next == 4) {
    for (byte i = 0; i < 4; ++i) {
      dsVirtualCvBusSet(source.bank->buses[i], 0);
      source.bank->envelopeActive[i] = false; source.bank->slews[i].active = false;
    }
    source.clearOwner = NULL; source.reservedBank = NULL; task.active = false;
    return DS_TIMELINE_ACCEPTED;
  }
  DsVirtualCvCcRoute& route = source.bank->ccRoutes[task.next]; byte low;
  if (!dsVirtualCvCcValue(route, 0, low)) { task.fault = true; source.fault = true; return DS_TIMELINE_DISPATCH_ERROR; }
  source.servicing = true;
  boolean admitted = dsMidiQueueCc(route.channel, route.control, low);
  source.servicing = false;
  if (!admitted) return DS_TIMELINE_PENDING;
  route.sent = true; route.lastValue = low; route.lastSentMicros = task.timestamp;
  source.routes[task.next] = route; task.sent |= (byte)(1u << task.next); ++task.next;
  return DS_TIMELINE_PENDING;
}

boolean dsVirtualPulseClearCancel(DsVirtualPulseClearTask& task, boolean brokerStopped) {
  if (!brokerStopped || !task.active || !task.source || task.source->servicing ||
      task.source->clearOwner != &task || !task.source->bank ||
      !dsVirtualPulseBoundTo(*task.source, *task.source->bank) ||
      !dsVirtualPulseStateUnchanged(*task.source)) return false;
  task.source->clearOwner = NULL; task.source->reservedBank = NULL; task.source->fault = true;
  task.active = false; task.fault = true;
  return true;
}

boolean dsVirtualPulseClearAbandon(DsVirtualPulseClearTask& task, boolean brokerStopped, boolean outputsQuiet) {
  if (!brokerStopped || !outputsQuiet || !task.active || !task.source || task.source->servicing ||
      task.source->clearOwner != &task || !task.source->bank ||
      !dsVirtualPulseBoundTo(*task.source, *task.source->bank)) return false;
  task.source->clearOwner = NULL; task.source->reservedBank = NULL; task.source->fault = true;
  task.active = false; task.fault = true;
  return true;
}

DsTimelineDispatch dsVirtualPulseTrigger(DsVirtualPulseSource& source, byte bus, uint32_t timestamp, boolean resume) {
  if (source.clearOwner) return DS_TIMELINE_DISPATCH_ERROR;
  if (source.quietMode) return DS_TIMELINE_DISPATCH_ERROR;
  if (!source.active || source.fault || source.servicing || !source.bank || bus >= 4 || source.reserved ||
      source.pending || source.delivered || dsVirtualPulseBinding != &source || dsVirtualPulseBoundBank != source.bank ||
      resume != source.highPending || (source.sealed && timestamp == source.last) ||
      (uint32_t)(timestamp - source.last) > 0x7fffffffu)
    return dsVirtualPulseDispatchFail(source);
  if (resume) {
    if (bus != source.highBus || timestamp != source.highTimestamp || !dsVirtualPulseStateUnchanged(source))
      return dsVirtualPulseDispatchFail(source);
  }
  else {
    byte value;
    if ((source.bank->ccRoutes[bus].enabled && !dsVirtualCvCcValue(source.bank->ccRoutes[bus], 655360, value)) ||
        !dsVirtualPulseAllowsBankService(*source.bank, timestamp) ||
        !dsVirtualCvBankTriggerCore(*source.bank, bus, timestamp)) return dsVirtualPulseDispatchFail(source);
    for (byte i = 0; i < 4; ++i) {
      source.buses[i] = source.bank->buses[i]; source.routes[i] = source.bank->ccRoutes[i];
    }
    source.reservedBank = source.bank; source.highBus = bus; source.highTimestamp = timestamp; source.highPending = true;
  }
  DsVirtualCvCcRoute& route = source.bank->ccRoutes[bus];
  source.servicing = true;
  if (route.enabled) {
    byte high;
    if (!dsVirtualCvCcValue(route, 655360, high)) return dsVirtualPulseDispatchFail(source);
    if (!dsMidiQueueCc(route.channel, route.control, high)) {
      source.servicing = false; return DS_TIMELINE_PENDING;
    }
    route.sent = true; route.lastValue = high; route.lastSentMicros = timestamp;
  }
  if (bus == 3 && source.scratchSharedClock && source.scratchSharedClock->ccSink && route.enabled) {
    DsClockCcSink& sink = *source.scratchSharedClock->ccSink;
    sink.sent = true; sink.high = true; sink.lastTime = timestamp;
  }
  source.highPending = false; source.reservedBank = NULL; source.servicing = false;
  return DS_TIMELINE_ACCEPTED;
}

DsTimelineProbe dsVirtualPulsePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsVirtualPulseSource& source = *(DsVirtualPulseSource*)context;
  if (source.quietMode) return DS_TIMELINE_SOURCE_ERROR;
  if (!source.active || source.fault || source.servicing || !source.bank || source.delivered ||
      dsVirtualPulseBinding != &source || dsVirtualPulseBoundBank != source.bank)
    return dsVirtualPulseProbeFail(source);
  if (source.clearOwner) return DS_TIMELINE_SOURCE_BUSY;
  if (source.highPending) {
    if (source.reserved || source.pending || !dsVirtualPulseStateUnchanged(source)) return dsVirtualPulseProbeFail(source);
    return DS_TIMELINE_SOURCE_BUSY;
  }
  if (source.reserved) {
    if (!dsVirtualPulseSnapshotValid(source)) return dsVirtualPulseProbeFail(source);
    timestamp = source.deadline; token = source.serial; return DS_TIMELINE_ITEM;
  }
  if (source.pending || source.serial == UINT64_MAX) return dsVirtualPulseProbeFail(source);
  boolean found = false; uint32_t best = 0; byte selected = 0;
  for (byte i = 0; i < 4; ++i) if (source.bank->buses[i].pulseActive) {
    uint32_t deadline;
    if (!dsVirtualPulseDeadlineValid(*source.bank, i, source.last, deadline)) return dsVirtualPulseProbeFail(source);
    uint32_t distance = deadline - source.last;
    if (!found || distance < best) { found = true; best = distance; selected = i; }
  }
  if (!found) return DS_TIMELINE_EMPTY;
  for (byte i = 0; i < 4; ++i) {
    source.buses[i] = source.bank->buses[i]; source.routes[i] = source.bank->ccRoutes[i];
  }
  source.selected = selected; source.deadline = source.last + best; source.reservedBank = source.bank; source.reserved = true;
  timestamp = source.deadline; token = source.serial; return DS_TIMELINE_ITEM;
}

boolean dsVirtualPulseRelease(void* context, uint64_t token) {
  if (!context) return false;
  DsVirtualPulseSource& source = *(DsVirtualPulseSource*)context;
  if (source.clearOwner) return false;
  if (source.quietMode) return false;
  if (!source.active || source.fault || source.servicing || source.pending || source.delivered || source.highPending ||
      source.serial == UINT64_MAX || token != source.serial || !dsVirtualPulseSnapshotValid(source)) return false;
  source.reserved = false; source.reservedBank = NULL; ++source.serial; return true;
}
boolean dsVirtualPulseCommit(void* context, uint64_t token) {
  if (!context) return false;
  DsVirtualPulseSource& source = *(DsVirtualPulseSource*)context;
  if (source.clearOwner) return false;
  if (source.quietMode) return false;
  if (!source.active || source.fault || source.servicing || !source.reserved || source.pending || !source.delivered || source.highPending ||
      !source.bank || source.bank != source.reservedBank || source.selected >= 4 || source.serial == UINT64_MAX ||
      token != source.serial) return false;
  DsVirtualCvBus expectedBus = source.buses[source.selected];
  dsVirtualCvBusSet(expectedBus, 0);
  DsVirtualCvCcRoute expectedRoute = source.routes[source.selected];
  if (expectedRoute.enabled) {
    byte low;
    if (!dsVirtualCvCcValue(expectedRoute, 0, low)) return false;
    expectedRoute.sent = true; expectedRoute.lastValue = low; expectedRoute.lastSentMicros = source.deadline;
  }
  for (byte i = 0; i < 4; ++i) {
    const DsVirtualCvBus& bus = i == source.selected ? expectedBus : source.buses[i];
    const DsVirtualCvCcRoute& route = i == source.selected ? expectedRoute : source.routes[i];
    if (source.buses[i].pulseActive &&
        (source.bank->envelopeActive[i] || source.bank->slews[i].active)) return false;
    if (!dsVirtualPulseSameBus(bus, source.bank->buses[i]) ||
        !dsVirtualPulseSameRoute(route, source.bank->ccRoutes[i])) return false;
  }
  source.last = source.deadline; source.sealed = false; source.reserved = source.delivered = false; source.reservedBank = NULL; ++source.serial; return true;
}

DsTimelineDispatch dsVirtualPulseDispatch(void* context, byte sourceIndex, uint32_t timestamp, uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsVirtualPulseSource& source = *(DsVirtualPulseSource*)context;
  if (source.clearOwner) return DS_TIMELINE_DISPATCH_ERROR;
  if (source.quietMode) return DS_TIMELINE_DISPATCH_ERROR;
  if (!source.active || source.fault || source.servicing || source.delivered || source.highPending || !source.reserved ||
      sourceIndex != source.source || timestamp != source.deadline || token != source.serial ||
      resume != source.pending || !dsVirtualPulseSnapshotValid(source)) return dsVirtualPulseDispatchFail(source);
  DsVirtualCvBank& bank = *source.bank; byte index = source.selected;
  DsVirtualCvCcRoute& route = bank.ccRoutes[index];
  source.servicing = true;
  if (route.enabled) {
    byte high, low;
    if (!dsVirtualCvCcValue(route, source.buses[index].voltage, high) || !dsVirtualCvCcValue(route, 0, low) ||
        !route.sent || route.lastValue != high || route.lastSentMicros != source.buses[index].pulseStart)
      return dsVirtualPulseDispatchFail(source);
    if (!dsMidiQueueCc(route.channel, route.control, low)) {
      source.pending = true; source.servicing = false; return DS_TIMELINE_PENDING;
    }
    route.sent = true; route.lastValue = low; route.lastSentMicros = timestamp;
  }
  if (index == 3 && source.scratchSharedClock && source.scratchSharedClock->ccSink && route.enabled) {
    DsClockCcSink& sink = *source.scratchSharedClock->ccSink;
    sink.sent = true; sink.high = false; sink.lastTime = timestamp;
  }
  dsVirtualCvBusSet(bank.buses[index], 0);
  source.pending = false; source.delivered = true; source.servicing = false;
  return DS_TIMELINE_ACCEPTED;
}
