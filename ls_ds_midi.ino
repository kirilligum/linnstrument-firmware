/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

void dsMidiClockOutputInit(DsMidiClockOutput& output) {
  output.secondHalf = false;
}

DsMidiResult dsMidiClockRealtime(MIDIStatus status) {
  if (status != MIDIStart && status != MIDIContinue && status != MIDIStop && status != MIDITimingClock)
    return DS_MIDI_INVALID;
  if (Device.serialMode || !midiQueueHasRoom(4)) return DS_MIDI_BUSY;
  queueMidiMessage(status, 0, 0, 0);
  return DS_MIDI_ACCEPTED;
}

DsMidiResult dsMidiClockPulse(DsMidiClockOutput& output) {
  if (!output.secondHalf) {
    DsMidiResult result = dsMidiClockRealtime(MIDITimingClock);
    if (result != DS_MIDI_ACCEPTED) return result;
  }
  output.secondHalf = !output.secondHalf;
  return DS_MIDI_ACCEPTED;
}

DsMidiResult dsMidiClockSongContinue(uint64_t latticeTransport) {
  uint64_t position = latticeTransport / 12;
  if (position > 16383) return DS_MIDI_INVALID;
  if (Device.serialMode || !midiQueueHasRoom(8)) return DS_MIDI_BUSY;
  queueMidiMessage(MIDISongPositionPointer, position & 127u, (position >> 7) & 127u, 0);
  queueMidiMessage(MIDIContinue, 0, 0, 0);
  return DS_MIDI_ACCEPTED;
}

boolean dsMidiQueueCc(byte channel, byte control, byte value) {
  if (Device.serialMode || channel < 1 || channel > 16 || control > 127 || value > 127 ||
      !midiQueueIsEmpty() || !midiQueueHasRoom(4)) return false;
  queueMidiMessage(MIDIControlChange, control, value, channel - 1);
  return true;
}

// Bank values are sent directly, program values are sent one lower.
// This is an event action, not a parameter-set side effect during song load.
DsMidiResult dsMidiQueuePatchEvent(uint16_t target, byte value) {
  if (target < DS_TARGET_MIDI_EVENT_BASE || target >= DS_TARGET_MIDI_EVENT_END || value < 1 || value > 128)
    return DS_MIDI_INVALID;
  uint16_t offset = target - DS_TARGET_MIDI_EVENT_BASE;
  byte channel = offset / 3;
  byte kind = offset % 3;
  if (kind != 2 && value > 127) return DS_MIDI_INVALID;
  if (Device.serialMode || !midiQueueHasRoom(4)) return DS_MIDI_BUSY;
  if (kind == 2) queueMidiMessage(MIDIProgramChange, value - 1, 0, channel);
  else queueMidiMessage(MIDIControlChange, kind == 0 ? 0 : 32, value, channel);
  return DS_MIDI_ACCEPTED;
}

// DS owns its note lifetimes; these functions only acknowledge queue admission.
boolean dsMidiQueueNote(boolean on, byte note, byte velocity, byte channel) {
  if (Device.serialMode || note > 127 || velocity > 127 || channel < 1 || channel > 16 ||
      (on && velocity == 0) || !midiQueueHasRoom(4)) return false;
  queueMidiMessage(on ? MIDINoteOn : MIDINoteOff, note, velocity, channel - 1);
  return true;
}

boolean dsMidiQueueRetrigger(byte note, byte velocity, byte channel) {
  if (Device.serialMode || note > 127 || velocity < 1 || velocity > 127 ||
      channel < 1 || channel > 16 || !midiQueueHasRoom(8)) return false;
  queueMidiMessage(MIDINoteOff, note, 0, channel - 1);
  queueMidiMessage(MIDINoteOn, note, velocity, channel - 1);
  return true;
}

static DsNoteRequestRouter* dsNoteRouterCurrent = NULL;
static boolean dsNoteRouterOwns(const DsMidiNotes& notes) {
  return dsNoteRouterCurrent && (dsNoteRouterCurrent->physical == &notes || dsNoteRouterCurrent->virtualNotes == &notes);
}

void dsMidiNotesInit(DsMidiNotes& notes) {
  if (dsNoteRouterOwns(notes)) return;
  memset(&notes, 0, sizeof(notes));
}

boolean dsNoteRouterAttach(DsNoteRequestRouter& router, DsMidiNotes& physical, DsMidiNotes& virtualNotes,
                           DsVirtualCvBank& bank, void* context,
                           DsMidiResult (*request)(void*, uint16_t, byte, uint16_t, byte, uint32_t),
                           boolean (*quiescent)(void*), DsNoteDrainResult (*drain)(void*, uint32_t),
                           boolean (*resume)(void*)) {
  if (&physical == &virtualNotes || dsNoteRouterCurrent || router.physical || router.virtualNotes ||
      router.servicing || physical.activeCount || virtualNotes.activeCount || physical.panic || virtualNotes.panic ||
      !context || !request || !quiescent || !drain || !resume) return false;
  DsNoteRequestRouter pin = router;
  router.servicing = true;
  boolean quiet = quiescent(context);
  boolean unchanged = router.physical == pin.physical && router.virtualNotes == pin.virtualNotes && router.bank == pin.bank &&
    router.context == pin.context && router.request == pin.request && router.quiescent == pin.quiescent &&
    router.drain == pin.drain && router.resume == pin.resume && router.draining == pin.draining &&
    router.drained == pin.drained && router.servicing;
  router.servicing = false;
  if (!quiet || !unchanged || dsNoteRouterCurrent || router.physical || router.virtualNotes ||
      physical.activeCount || virtualNotes.activeCount || physical.panic || virtualNotes.panic) return false;
  router.physical = &physical; router.virtualNotes = &virtualNotes; router.bank = &bank;
  router.context = context; router.request = request; router.quiescent = quiescent;
  router.drain = drain; router.resume = resume; router.draining = router.drained = false;
  dsNoteRouterCurrent = &router;
  return true;
}
boolean dsNoteRouterDetach(DsNoteRequestRouter& router) {
  DsMidiNotes* physical = router.physical; DsMidiNotes* virtualNotes = router.virtualNotes;
  if (!physical || !virtualNotes || dsNoteRouterCurrent != &router ||
      router.servicing || router.draining || physical->activeCount || virtualNotes->activeCount || physical->panic || virtualNotes->panic ||
      !router.quiescent) return false;
  DsNoteRequestRouter pin = router;
  router.servicing = true;
  boolean quiet = pin.quiescent(pin.context);
  boolean unchanged = router.physical == pin.physical && router.virtualNotes == pin.virtualNotes && router.bank == pin.bank &&
    router.context == pin.context && router.request == pin.request && router.quiescent == pin.quiescent &&
    router.drain == pin.drain && router.resume == pin.resume && router.draining == pin.draining &&
    router.drained == pin.drained && router.servicing && dsNoteRouterCurrent == &router && !physical->activeCount && !virtualNotes->activeCount &&
    !physical->panic && !virtualNotes->panic;
  router.servicing = false;
  if (!quiet || !unchanged) return false;
  dsNoteRouterCurrent = NULL;
  router.physical = router.virtualNotes = NULL; router.bank = NULL; router.context = NULL;
  router.request = NULL; router.quiescent = NULL; router.drain = NULL; router.resume = NULL;
  router.draining = router.drained = false;
  return true;
}
static DsMidiResult dsNoteRouterRequest(DsMidiNotes& notes, DsVirtualCvBank* bank, uint16_t index,
                                        byte velocity, uint16_t duration, byte dedupeTicks, uint32_t now) {
  DsNoteRequestRouter* router = dsNoteRouterCurrent;
  if (!router || !router->request || !router->physical || !router->virtualNotes) return DS_MIDI_INVALID;
  if (router->servicing || router->draining || router->drained) return DS_MIDI_BUSY;
  if (bank ? (&notes != router->virtualNotes || bank != router->bank) : &notes != router->physical)
    return DS_MIDI_INVALID;
  DsNoteRequestRouter pin = *router;
  router->servicing = true;
  DsMidiResult result = pin.request(pin.context, index + (bank ? 2048 : 0), velocity, duration, dedupeTicks, now);
  boolean unchanged = router->physical == pin.physical && router->virtualNotes == pin.virtualNotes && router->bank == pin.bank &&
    router->context == pin.context && router->request == pin.request && router->quiescent == pin.quiescent &&
    router->drain == pin.drain && router->resume == pin.resume && router->draining == pin.draining &&
    router->drained == pin.drained && router->servicing && dsNoteRouterCurrent == router;
  router->servicing = false;
  return unchanged ? result : DS_MIDI_INVALID;
}

static boolean dsNoteRouterPinned(const DsNoteRequestRouter& router, const DsNoteRequestRouter& pin) {
  return dsNoteRouterCurrent == &router && router.physical == pin.physical && router.virtualNotes == pin.virtualNotes &&
    router.bank == pin.bank && router.context == pin.context && router.request == pin.request &&
    router.quiescent == pin.quiescent && router.drain == pin.drain && router.resume == pin.resume &&
    router.draining == pin.draining && router.drained == pin.drained && router.servicing;
}
DsNoteDrainResult dsNoteRouterDrainGuarded(DsNoteRequestRouter& router, uint32_t now,
                                           boolean (*guard)(void*), void* guardContext) {
  if ((guard && !guard(guardContext)) || dsNoteRouterCurrent != &router || !router.physical || !router.virtualNotes || !router.drain ||
      !router.quiescent || router.servicing) return DS_NOTE_DRAIN_ERROR;
  if (router.drained) return DS_NOTE_DRAIN_READY;
  router.draining = true; router.servicing = true;
  DsNoteRequestRouter pin = router;
  DsNoteDrainResult result = pin.drain(pin.context, now);
  if (!dsNoteRouterPinned(router, pin) || (guard && !guard(guardContext))) { router.servicing = false; return DS_NOTE_DRAIN_ERROR; }
  if (result == DS_NOTE_DRAIN_READY) {
    boolean quiet = pin.quiescent(pin.context);
    if (!dsNoteRouterPinned(router, pin) || (guard && !guard(guardContext))) { router.servicing = false; return DS_NOTE_DRAIN_ERROR; }
    if (!quiet || pin.physical->activeCount || pin.virtualNotes->activeCount) result = DS_NOTE_DRAIN_ERROR;
    else { router.draining = false; router.drained = true; }
  } else if (result != DS_NOTE_DRAIN_WAIT) result = DS_NOTE_DRAIN_ERROR;
  router.servicing = false;
  return result;
}
DsNoteDrainResult dsNoteRouterDrain(DsNoteRequestRouter& router, uint32_t now) {
  return dsNoteRouterDrainGuarded(router, now, NULL, NULL);
}

boolean dsNoteRouterResume(DsNoteRequestRouter& router) {
  if (dsNoteRouterCurrent != &router || !router.drained || router.draining || router.servicing || !router.resume ||
      !router.physical || !router.virtualNotes || router.physical->activeCount || router.virtualNotes->activeCount ||
      router.physical->panic || router.virtualNotes->panic) return false;
  router.servicing = true;
  DsNoteRequestRouter pin = router;
  boolean resumed = pin.resume(pin.context);
  boolean unchanged = dsNoteRouterPinned(router, pin);
  router.servicing = false;
  if (!unchanged || !resumed) return false;
  router.drained = false;
  return true;
}

// Remaining ticks use 11 bits; elapsed saturates at 48, the largest threshold.
uint16_t dsMidiRemaining(const DsMidiNotes& notes, uint16_t index) {
  return notes.packed[index] & 0x07ffu;
}

byte dsMidiElapsed(const DsMidiNotes& notes, uint16_t index) {
  byte high = notes.elapsedHigh[index >> 3] & (1u << (index & 7)) ? 32 : 0;
  return (notes.packed[index] >> 11) | high;
}

void dsMidiSetLifetime(DsMidiNotes& notes, uint16_t index, uint16_t remaining, byte elapsed) {
  notes.packed[index] = remaining | ((uint16_t)(elapsed & 31u) << 11);
  byte mask = 1u << (index & 7);
  if (elapsed & 32u) notes.elapsedHigh[index >> 3] |= mask;
  else notes.elapsedHigh[index >> 3] &= ~mask;
}

static const uint16_t DS_MIDI_ORDER_END = 4096;

static void dsMidiOrderLink(DsMidiOrder& order, uint16_t id, uint16_t next) {
  order.nextLow[id] = next & 255;
  byte shift = (id & 1) * 4;
  byte& high = order.nextHigh[id >> 1];
  high = (high & ~(15u << shift)) | ((next >> 8) << shift);
}

static uint16_t dsMidiOrderNext(const DsMidiOrder& order, uint16_t id) {
  byte high = (order.nextHigh[id >> 1] >> ((id & 1) * 4)) & 15;
  uint16_t next = order.nextLow[id] | ((uint16_t)high << 8);
  // A tail links to itself so a 12-bit link can address all 4096 identities.
  return next == id ? DS_MIDI_ORDER_END : next;
}

void dsMidiOrderAttach(DsMidiOrder& order, DsMidiNotes& physical, DsMidiNotes& virtualNotes, DsVirtualCvBank& bank) {
  order.physical = &physical;
  order.virtualNotes = &virtualNotes;
  order.bank = &bank;
  order.head = order.cursor = order.previous = DS_MIDI_ORDER_END;
  physical.order = virtualNotes.order = &order;
}

static boolean dsMidiAdmissionBlocked(const DsMidiNotes& notes) {
  return notes.panic || (notes.order && notes.order->cursor != DS_MIDI_ORDER_END);
}

static void dsMidiAdmit(DsMidiNotes& notes, uint16_t index) {
  DsMidiOrder* order = notes.order;
  if (order) {
    uint16_t id = index + (&notes == order->virtualNotes ? 2048 : 0);
    dsMidiOrderLink(*order, id, order->head == DS_MIDI_ORDER_END ? id : order->head);
    order->head = id;
  }
  notes.active[index >> 3] |= 1u << (index & 7);
  ++notes.activeCount;
}

static void dsMidiForget(DsMidiNotes& notes, uint16_t index) {
  notes.active[index >> 3] &= ~(1u << (index & 7));
  --notes.activeCount;
}

static boolean dsMidiRelease(uint16_t index) {
  return dsMidiQueueNote(false, index & 127, 0, index / 128 + 1);
}

DsMidiResult dsMidiRequest(DsMidiNotes& notes, int note, byte velocity, byte channel,
                           uint16_t duration, byte dedupeTicks) {
  if (note < 0 || note > 127 || velocity < 1 || velocity > 127 || channel < 1 ||
      channel > 16 || duration < 1 || duration > 1536 || dedupeTicks > 48) return DS_MIDI_INVALID;
  if (dsMidiAdmissionBlocked(notes)) return DS_MIDI_BUSY;
  uint16_t index = (channel - 1) * 128 + note;
  if (dsNoteRouterOwns(notes))
    return dsNoteRouterRequest(notes, NULL, index, velocity, duration, dedupeTicks, micros());
  byte mask = 1u << (index & 7);
  boolean active = notes.active[index >> 3] & mask;
  uint16_t remaining = dsMidiRemaining(notes, index);
  if (active && remaining && dedupeTicks && dsMidiElapsed(notes, index) < dedupeTicks) {
    if (duration > remaining) remaining = duration;
    dsMidiSetLifetime(notes, index, remaining, 0);
    return DS_MIDI_DEDUPED;
  }
  if (active) {
    if (!dsMidiQueueRetrigger(note, velocity, channel)) return DS_MIDI_BUSY;
    if (duration > remaining) remaining = duration;
  }
  else {
    if (!dsMidiQueueNote(true, note, velocity, channel)) return DS_MIDI_BUSY;
    remaining = duration;
    dsMidiAdmit(notes, index);
  }
  dsMidiSetLifetime(notes, index, remaining, 0);
  return DS_MIDI_ACCEPTED;
}

static boolean dsMidiAgeNotesImpl(DsMidiNotes& notes) {
  boolean hasExpired = false;
  if (!notes.activeCount) return false;
  for (uint16_t group = 0; group < 256; ++group) {
    byte mask = notes.active[group];
    if (!mask) continue;
    byte elapsedHigh = notes.elapsedHigh[group];
    for (byte bit = 0; bit < 8; ++bit) {
      byte flag = 1u << bit;
      if (!(mask & flag)) continue;
      uint16_t index = group * 8 + bit;
      uint16_t packed = notes.packed[index];
      uint16_t remaining = packed & 0x07ffu;
      byte elapsed = (packed >> 11) | ((elapsedHigh & flag) ? 32 : 0);
      if (remaining) --remaining;
      if (!remaining) hasExpired = true;
      if (elapsed < 48) ++elapsed;
      notes.packed[index] = remaining | ((uint16_t)(elapsed & 31u) << 11);
      if (elapsed & 32u) elapsedHigh |= flag;
      else elapsedHigh &= ~flag;
    }
    notes.elapsedHigh[group] = elapsedHigh;
  }
  return hasExpired;
}

boolean dsMidiAgeNotes(DsMidiNotes& notes) {
  if (notes.order) return false;
  if (dsNoteRouterOwns(notes)) return false;
  return dsMidiAgeNotesImpl(notes);
}

boolean dsNoteRouterAge(DsNoteRequestRouter& router, DsMidiNotes& notes) {
  if (dsNoteRouterCurrent != &router || !dsNoteRouterOwns(notes)) return false;
  return dsMidiAgeNotesImpl(notes);
}

static void dsMidiOrderScan(DsMidiOrder& order) {
  order.cursor = order.head;
  order.previous = DS_MIDI_ORDER_END;
}

static void dsMidiOrderAge(DsMidiOrder& order) {
  if (order.physical->panic || order.virtualNotes->panic) return;
  boolean physicalExpired = dsMidiAgeNotesImpl(*order.physical);
  boolean virtualExpired = dsMidiAgeNotesImpl(*order.virtualNotes);
  if (physicalExpired || virtualExpired) dsMidiOrderScan(order);
}

static boolean dsMidiOrderService(DsMidiOrder& order, uint16_t budget, uint32_t now) {
  while (budget-- && order.cursor != DS_MIDI_ORDER_END) {
    uint16_t id = order.cursor;
    uint16_t next = dsMidiOrderNext(order, id);
    boolean isVirtual = id >= 2048;
    DsMidiNotes& notes = isVirtual ? *order.virtualNotes : *order.physical;
    uint16_t index = id & 2047;
    if (notes.panic || !dsMidiRemaining(notes, index)) {
      boolean released = isVirtual ? dsVirtualCvPlayerOff(*order.bank, index / 128, now) : dsMidiRelease(index);
      if (!released) return false;
      dsMidiForget(notes, index);
      if (order.previous == DS_MIDI_ORDER_END) order.head = next;
      else dsMidiOrderLink(order, order.previous, next == DS_MIDI_ORDER_END ? order.previous : next);
    }
    else order.previous = id;
    order.cursor = next;
  }
  return order.cursor == DS_MIDI_ORDER_END;
}

void dsMidiBeginPanic(DsMidiNotes& notes) {
  DsMidiOrder* order = notes.order;
  if (order) {
    boolean scan = !notes.panic && notes.activeCount;
    if (&notes == order->physical && !order->virtualNotes->panic) {
      order->virtualNotes->panic = true;
      scan = scan || order->virtualNotes->activeCount;
    }
    if (scan) dsMidiOrderScan(*order);
  }
  notes.panic = true;
  notes.serviceCursor = 0;
}

// scanBudget bounds the work even when all 2048 identities are in use.
boolean dsMidiServiceNotes(DsMidiNotes& notes, uint16_t scanBudget) {
  if (dsNoteRouterOwns(notes)) return false;
  if (!scanBudget || scanBudget > 2048) return false;
  if (notes.order) return !notes.panic || notes.order->cursor == DS_MIDI_ORDER_END;
  for (uint16_t scanned = 0; scanned < scanBudget && notes.activeCount; ++scanned) {
    uint16_t index = notes.serviceCursor;
    byte mask = 1u << (index & 7);
    if ((notes.active[index >> 3] & mask) && (notes.panic || !dsMidiRemaining(notes, index))) {
      if (!dsMidiRelease(index)) return false;
      dsMidiForget(notes, index);
    }
    notes.serviceCursor = (index + 1) & 2047;
  }
  return true;
}

static boolean dsMidiDrainNotes(DsMidiNotes& notes, uint16_t budget, uint32_t now) {
  return notes.order ? dsMidiOrderService(*notes.order, budget, now) : dsMidiServiceNotes(notes, budget);
}

boolean dsMidiEndPanic(DsMidiNotes& notes) {
  if (notes.activeCount) return false;
  notes.panic = false;
  return true;
}
