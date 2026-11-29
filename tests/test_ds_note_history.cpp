/* Experimental NETSOL storage tests, GPL-3.0. See licenses/README.md. */
struct DsIndexedLiveAudit {
  DsStoreDevice store;
  DsMidiNotes physical, virtualNotes;
  DsMidiNotes* physicalRef;
  DsMidiNotes* virtualRef;
  DsVirtualCvBank bank;
  DsVirtualCvBank* bankRef;
  DsEventStoreTestDevice memory;
  bool failAfterOn, failAfterOff, blockOn;
  std::vector<uint16_t> offOrder;
};

static void dsIndexedLiveInit(DsIndexedLiveAudit& audit) {
  const uint32_t base = 0x390000;
  const uint32_t bytes = 4096u * 12u;
  audit.memory.data.resize(base + bytes, 0xff);
  audit.store = {&audit.memory, dsEventStoreTestRead, dsEventStoreTestWrite, base, bytes};
}

static DsMidiNotes& dsIndexedLivePhysical(DsIndexedLiveAudit& c) { return c.physicalRef ? *c.physicalRef : c.physical; }
static DsMidiNotes& dsIndexedLiveVirtual(DsIndexedLiveAudit& c) { return c.virtualRef ? *c.virtualRef : c.virtualNotes; }
static DsVirtualCvBank& dsIndexedLiveBank(DsIndexedLiveAudit& c) { return c.bankRef ? *c.bankRef : c.bank; }
static bool dsIndexedLiveRead(void* raw, uint32_t offset, uint8_t* output, uint16_t length) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  if (offset > c.store.size || length > c.store.size - offset) return false;
  return c.store.read(c.store.context, c.store.base + offset, output, length);
}
static bool dsIndexedLiveWrite(void* raw, uint32_t offset, const uint8_t* input, uint16_t length) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  if (offset > c.store.size || length > c.store.size - offset) return false;
  return c.store.write(c.store.context, c.store.base + offset, input, length);
}
static DsIndexedPairResult dsIndexedLivePair(void*, uint16_t id, uint8_t velocity, uint32_t) {
  if (id >= 2048) return DS_INDEXED_PAIR_UNSUPPORTED;
  return dsMidiQueueRetrigger(id & 127, velocity, id / 128 + 1) ? DS_INDEXED_PAIR_ACCEPTED : DS_INDEXED_PAIR_BUSY;
}
static bool dsIndexedLiveOn(void* raw, uint16_t id, uint8_t velocity, uint32_t now) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  if (c.blockOn) return false;
  uint16_t local = id & 2047;
  bool ok = id < 2048 ? dsMidiQueueNote(true, local & 127, velocity, local / 128 + 1)
    : dsVirtualCvPlayerOn(dsIndexedLiveBank(c), local / 128, local & 127, velocity, now);
  if (ok && c.failAfterOn && id >= 2048) { c.failAfterOn = false; c.memory.failWrite = true; }
  return ok;
}
static bool dsIndexedLiveOff(void* raw, uint16_t id, uint32_t now) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  uint16_t local = id & 2047;
  bool ok = id < 2048 ? dsMidiQueueNote(false, local & 127, 0, local / 128 + 1)
    : dsVirtualCvPlayerOff(dsIndexedLiveBank(c), local / 128, now);
  if (ok) {
    c.offOrder.push_back(id);
    if (c.failAfterOff && id >= 2048) { c.failAfterOff = false; c.memory.failWrite = true; }
  }
  return ok;
}
static bool dsIndexedLiveExpired(void* raw, uint16_t id) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  return !dsMidiRemaining(id < 2048 ? dsIndexedLivePhysical(c) : dsIndexedLiveVirtual(c), id & 2047);
}
static uint16_t dsIndexedLiveRemaining(void* raw, uint16_t id) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  return dsMidiRemaining(id < 2048 ? dsIndexedLivePhysical(c) : dsIndexedLiveVirtual(c), id & 2047);
}
static uint8_t dsIndexedLiveElapsed(void* raw, uint16_t id) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  return dsMidiElapsed(id < 2048 ? dsIndexedLivePhysical(c) : dsIndexedLiveVirtual(c), id & 2047);
}
static bool dsIndexedLiveAge(void* raw) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  DsMidiNotes& physicalNotes = dsIndexedLivePhysical(c);
  DsMidiNotes& virtualNoteState = dsIndexedLiveVirtual(c);
  bool physical = dsNoteRouterOwns(physicalNotes) ? dsNoteRouterAge(*dsNoteRouterCurrent, physicalNotes) : dsMidiAgeNotes(physicalNotes);
  bool virtualNotes = dsNoteRouterOwns(virtualNoteState) ? dsNoteRouterAge(*dsNoteRouterCurrent, virtualNoteState) : dsMidiAgeNotes(virtualNoteState);
  return physical || virtualNotes;
}
static void dsIndexedLiveLifetime(void* raw, uint16_t id, uint16_t duration) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  dsMidiSetLifetime(id < 2048 ? dsIndexedLivePhysical(c) : dsIndexedLiveVirtual(c), id & 2047, duration, 0);
}
static void dsIndexedLiveCount(void* raw, uint16_t id, int8_t delta) {
  DsIndexedLiveAudit& c = *(DsIndexedLiveAudit*)raw;
  DsMidiNotes& notes = id < 2048 ? dsIndexedLivePhysical(c) : dsIndexedLiveVirtual(c);
  if (delta < 0) { CHECK(notes.activeCount); --notes.activeCount; }
  else ++notes.activeCount;
}
TEST(ds_indexed_live_midi_virtual_expiry_and_storage_retry_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  dsMidiNotesInit(c.physical); dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, c.physical.active, c.virtualNotes.active, callbacks));
  CHECK_EQ(owner.requestNew(60, 88, 2, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  c.failAfterOn = true;
  CHECK_EQ(owner.requestNew(2112, 88, 2, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::INSERT);
  CHECK_EQ(c.bank.players[0].activeNotes, 1);
  CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::WAIT);
  c.memory.failWrite = false;
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::READY);
  CHECK_EQ(c.virtualNotes.activeCount, 1);
  CHECK_EQ(owner.requestNew(67, 88, 2, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK(owner.beginTick(1000, 2));
  for (int i = 0; i < 300 && owner.tickActive; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK(!owner.tickActive);
  CHECK(owner.beginTick(2000, 2));
  c.failAfterOff = true;
  bool retried = false;
  for (int i = 0; i < 1000 && owner.tickActive; ++i) {
    CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
    if (c.memory.failWrite) {
      CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::REMOVE);
      size_t before = c.offOrder.size();
      CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::WAIT);
      CHECK_EQ(c.offOrder.size(), before);
      c.memory.failWrite = false; retried = true;
    }
  }
  CHECK(retried); CHECK(!owner.tickActive);
  CHECK_EQ(c.offOrder.size(), 3u);
  if (c.offOrder.size() == 3) { CHECK_EQ(c.offOrder[0], 67); CHECK_EQ(c.offOrder[1], 2112); CHECK_EQ(c.offOrder[2], 60); }
  CHECK_EQ(c.physical.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  linn::drainMidi();
  const byte expected[] = {0x80, 67, 0, 0x80, 60, 0};
  const std::vector<byte>& out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK_EQ(owner.request(2112, 90, 4, 0, 3000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  c.blockOn = true;
  CHECK_EQ(owner.request(2112, 100, 5, 0, 3000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::RETRIGGER);
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  CHECK_EQ(c.virtualNotes.activeCount, 1);
  CHECK(!owner.beginTick(4000, 2));
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::WAIT);
  c.blockOn = false;
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::READY);
  CHECK_EQ(c.bank.players[0].activeNotes, 1);
  CHECK_EQ(dsMidiRemaining(c.virtualNotes, 64), 5);
  for (int tick = 0; tick < 5; ++tick) {
    CHECK(owner.beginTick(4000 + tick * 1000, 2));
    for (int i = 0; i < 300 && owner.tickActive; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
    CHECK(!owner.tickActive);
  }
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.offOrder.size(), 5u);
  CHECK_EQ(owner.request(60, 88, 10, 0, 10000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.request(2112, 88, 10, 0, 10000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  c.blockOn = true;
  CHECK_EQ(owner.request(2112, 100, 10, 0, 10000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::RETRIGGER);
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  CHECK(owner.requestStop(11000, 2));
  for (int i = 0; i < 1000 && !owner.stopped; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK(owner.stopped); CHECK_EQ(owner.order.count, 0);
  CHECK_EQ(c.physical.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.bank.players[0].activeNotes, 0);
  CHECK_EQ(c.offOrder.size(), 7u);
  if (c.offOrder.size() == 7) { CHECK_EQ(c.offOrder[5], 2112); CHECK_EQ(c.offOrder[6], 60); }
  CHECK(owner.close());
}

TEST(ds_indexed_live_retrigger_one_queue_slot_retry_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  dsMidiNotesInit(c.physical); dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, c.physical.active, c.virtualNotes.active, callbacks));
  CHECK_EQ(owner.request(60, 88, 10, 2, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(owner.request(60, 90, 3, 2, 0), DsIndexedNoteOwnerPrototype::DEDUPED);
  CHECK_EQ(dsMidiRemaining(c.physical, 60), 10);
  linn::drainMidi(); host::clearSerialOutput();
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(owner.request(60, 100, 12, 0, 1000), DsIndexedNoteOwnerPrototype::BUSY);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::NOTHING);
  CHECK_EQ(dsMidiRemaining(c.physical, 60), 10);
  CHECK(midiQueueHasRoom(4));
  linn::drainMidi();
  const std::vector<byte>& first = host::serialOutput();
  CHECK_EQ(first.size(), 1022u * 3u);
  host::clearSerialOutput();
  CHECK_EQ(owner.request(60, 100, 12, 0, 1000), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK_EQ(dsMidiRemaining(c.physical, 60), 12);
  linn::drainMidi();
  const byte retrigger[] = {0x80, 60, 0, 0x90, 60, 100};
  const std::vector<byte>& second = host::serialOutput();
  CHECK_EQ(second.size(), sizeof(retrigger));
  for (size_t i = 0; i < second.size() && i < sizeof(retrigger); ++i) CHECK_EQ(second[i], retrigger[i]);
  host::clearSerialOutput();
  CHECK(owner.requestStop(2000, 2));
  for (int i = 0; i < 500 && !owner.stopped; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK(owner.stopped); CHECK_EQ(c.physical.activeCount, 0);
  linn::drainMidi();
  const byte off[] = {0x80, 60, 0};
  const std::vector<byte>& final = host::serialOutput();
  CHECK_EQ(final.size(), sizeof(off));
  for (size_t i = 0; i < final.size() && i < sizeof(off); ++i) CHECK_EQ(final[i], off[i]);
  CHECK(owner.close());
}

TEST(ds_indexed_live_detected_history_fault_is_not_retry_wait_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  dsMidiNotesInit(c.physical); dsMidiNotesInit(c.virtualNotes);
  CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, c.physical.active, c.virtualNotes.active, callbacks));
  CHECK_EQ(owner.request(60, 88, 1, 0, 0), DsIndexedNoteOwnerPrototype::ACCEPTED);
  CHECK(owner.beginTick(1000, 2));
  for (int i = 0; i < 200 && owner.order.phase != DsIndexedNoteOrder::SELECTED; ++i)
    CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK_EQ(owner.order.phase, DsIndexedNoteOrder::SELECTED);
  owner.order.planned = 0;
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::WAIT);
  CHECK_EQ(owner.pending, DsIndexedNoteOwnerPrototype::REMOVE);
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::ERROR);
  CHECK_EQ(owner.order.phase, DsIndexedNoteOrder::FAULT);
  CHECK_EQ(owner.service(64), DsIndexedNoteOwnerPrototype::ERROR);
  CHECK_EQ(c.offOrder.size(), 1u);
}

struct DsIndexedRequestRouterAudit { DsIndexedNoteOwnerPrototype* owner; };
static DsMidiResult dsIndexedRequestRouterRequest(void* raw, uint16_t id, byte velocity,
                                                  uint16_t duration, byte dedupe, uint32_t now) {
  DsIndexedNoteOwnerPrototype::Result result = ((DsIndexedRequestRouterAudit*)raw)->owner->request(id, velocity, duration, dedupe, now);
  return result == DsIndexedNoteOwnerPrototype::ACCEPTED ? DS_MIDI_ACCEPTED :
    result == DsIndexedNoteOwnerPrototype::DEDUPED ? DS_MIDI_DEDUPED :
    result == DsIndexedNoteOwnerPrototype::BUSY ? DS_MIDI_BUSY : DS_MIDI_INVALID;
}
static bool dsIndexedRequestRouterQuiet(void* raw) {
  DsIndexedNoteOwnerPrototype& owner = *((DsIndexedRequestRouterAudit*)raw)->owner;
  return !owner.order.count && !owner.tickActive && owner.pending == DsIndexedNoteOwnerPrototype::NOTHING;
}
static DsNoteDrainResult dsIndexedRequestRouterDrain(void* raw, uint32_t now) {
  DsIndexedNoteOwnerPrototype& owner = *((DsIndexedRequestRouterAudit*)raw)->owner;
  if (!owner.requestStop(now, 2)) return DS_NOTE_DRAIN_ERROR;
  if (owner.stopped) return DS_NOTE_DRAIN_READY;
  DsIndexedNoteOwnerPrototype::Progress result = owner.service(64);
  return result == DsIndexedNoteOwnerPrototype::ERROR ? DS_NOTE_DRAIN_ERROR :
    owner.stopped ? DS_NOTE_DRAIN_READY : DS_NOTE_DRAIN_WAIT;
}
static bool dsIndexedRequestRouterResume(void* raw) {
  return ((DsIndexedRequestRouterAudit*)raw)->owner->restart();
}
TEST(ds_indexed_request_router_orders_real_note_producers_audit) {
  linn::reset();
  DsIndexedLiveAudit c = {};
  dsIndexedLiveInit(c);
  dsMidiNotesInit(c.physical); dsMidiNotesInit(c.virtualNotes); CHECK(dsVirtualCvBankInit(c.bank, 0));
  DsIndexedOwnerCallbacks callbacks = {&c, dsIndexedLivePair, dsIndexedLiveOn, dsIndexedLiveOff, dsIndexedLiveExpired,
                                       dsIndexedLiveRemaining, dsIndexedLiveElapsed,
                                       dsIndexedLiveAge, dsIndexedLiveLifetime, dsIndexedLiveCount};
  DsIndexedNoteOwnerPrototype owner = {};
  CHECK(owner.init(&c, dsIndexedLiveRead, dsIndexedLiveWrite, c.physical.active, c.virtualNotes.active, callbacks));
  DsIndexedRequestRouterAudit context = {&owner}; DsNoteRequestRouter router = {};
  CHECK(dsNoteRouterAttach(router, c.physical, c.virtualNotes, c.bank, &context,
                           dsIndexedRequestRouterRequest, dsIndexedRequestRouterQuiet,
                           dsIndexedRequestRouterDrain, dsIndexedRequestRouterResume));
  CHECK_EQ(dsMidiRequest(c.virtualNotes, 60, 88, 1, 1, 0), DS_MIDI_INVALID);
  CHECK_EQ(dsVirtualCvNoteRequest(c.physical, c.bank, 0, 64, 88, 1, 0, 0), DS_MIDI_INVALID);
  DsVirtualCvBank otherBank; CHECK(dsVirtualCvBankInit(otherBank, 0));
  CHECK_EQ(dsVirtualCvNoteRequest(c.virtualNotes, otherBank, 0, 64, 88, 1, 0, 0), DS_MIDI_INVALID);
  CHECK_EQ(dsMidiRequest(c.physical, 60, 88, 1, 1, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(c.virtualNotes, c.bank, 0, 64, 88, 1, 0, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(c.physical, 67, 88, 1, 1, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(owner.order.count, 3); CHECK(!dsNoteRouterDetach(router));
  dsMidiNotesInit(c.physical); dsMidiNotesInit(c.virtualNotes);
  CHECK_EQ(c.physical.activeCount, 2); CHECK_EQ(c.virtualNotes.activeCount, 1);
  CHECK(!dsMidiAgeNotes(c.physical)); CHECK(!dsMidiAgeNotes(c.virtualNotes));
  CHECK_EQ(dsMidiRemaining(c.physical, 60), 1); CHECK_EQ(dsMidiRemaining(c.virtualNotes, 64), 1);
  CHECK(!dsMidiServiceNotes(c.physical, 2048));
  CHECK(!dsVirtualCvNotesService(c.virtualNotes, c.bank, 2048, 0));
  CHECK_EQ(owner.order.count, 3);
  CHECK(owner.beginTick(100, 2));
  for (int i = 0; i < 1000 && owner.tickActive; ++i) CHECK(owner.service(64) != DsIndexedNoteOwnerPrototype::ERROR);
  CHECK(!owner.tickActive); CHECK_EQ(owner.order.count, 0); CHECK_EQ(c.offOrder.size(), 3u);
  if (c.offOrder.size() == 3) { CHECK_EQ(c.offOrder[0], 67); CHECK_EQ(c.offOrder[1], 2112); CHECK_EQ(c.offOrder[2], 60); }
  CHECK_EQ(c.physical.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(dsNoteRouterDrain(router, 200), DS_NOTE_DRAIN_READY); CHECK(router.drained);
  CHECK_EQ(dsMidiRequest(c.physical, 70, 88, 1, 2, 0), DS_MIDI_BUSY);
  CHECK(dsNoteRouterResume(router));
  CHECK_EQ(dsMidiRequest(c.physical, 70, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(c.virtualNotes, c.bank, 0, 64, 88, 2, 0, 200), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(c.physical, 72, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  DsNoteDrainResult drain = DS_NOTE_DRAIN_WAIT;
  for (int i = 0; i < 1000 && drain == DS_NOTE_DRAIN_WAIT; ++i) drain = dsNoteRouterDrain(router, 300);
  CHECK_EQ(drain, DS_NOTE_DRAIN_READY); CHECK_EQ(c.physical.activeCount, 0); CHECK_EQ(c.virtualNotes.activeCount, 0);
  CHECK_EQ(c.offOrder.size(), 6u);
  if (c.offOrder.size() == 6) { CHECK_EQ(c.offOrder[3], 72); CHECK_EQ(c.offOrder[4], 2112); CHECK_EQ(c.offOrder[5], 70); }
  CHECK(dsNoteRouterDetach(router)); CHECK(owner.close());
}
