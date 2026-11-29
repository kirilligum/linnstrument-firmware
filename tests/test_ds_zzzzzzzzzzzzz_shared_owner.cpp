/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_scratch_shared_owner_attaches_clock_and_pulse) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {};
  CHECK(!dsVirtualPulseInitOwned(pulse, bank, owner.timeline.count, owner.timeline.last, owner));
  owner.servicing = true;
  CHECK(!dsVirtualPulseInitOwned(pulse, bank, owner.timeline.count - 1, owner.timeline.last, owner));
  CHECK(!dsVirtualPulseInitOwned(pulse, bank, owner.timeline.count, owner.timeline.last + 1, owner));
  bus.bus = &bank.buses[2];
  CHECK(!dsVirtualPulseInitOwned(pulse, bank, owner.timeline.count, owner.timeline.last, owner));
  bus.bus = &bank.buses[3];
  owner.composition.touch = NULL;
  CHECK(!dsVirtualPulseInitOwned(pulse, bank, owner.timeline.count, owner.timeline.last, owner));
  owner.composition.touch = &owner.replay; owner.servicing = false;
  bool attached = dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true);
  CHECK(attached);
  CHECK_EQ(owner.timeline.count, attached ? 5 : 4);
  CHECK(dsTouchCaptureCompositionValid(owner.replay, owner.timeline));
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(pulse.scratchSharedClock == NULL);
  CHECK(dsVirtualClockBusClose(bus));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_scratch_shared_owner_one_shot_stops_both) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, clockBlocked = false, bankBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !clockBlocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 5); CHECK(owner.endClock.active);
        CHECK(sink.high); clockBlocked = true;
      }
      if (owner.endStage == 6 && owner.endClear.active && result == DS_TIMELINE_WAIT) bankBlocked = true;
      linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(injected && clockBlocked && bankBlocked);
  CHECK(mode.engine->arrangementEnded); CHECK(owner.start.restartAsStart); CHECK_EQ(queue.count, 0u);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!sink.high);
  CHECK_EQ(virtualNotes.activeCount, 0); CHECK(!virtualNotes.panic); CHECK_EQ(bank.players[4].activeNotes, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  size_t stopAt = output.size(), noteOffAt = output.size(), clockLowAt = output.size(), bankLowAt = output.size();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) stopAt = i;
    if (i + 2 < output.size() && output[i] == 0x8f && output[i + 1] == 127 && output[i + 2] == 0) noteOffAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLowAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLowAt = i;
  }
  CHECK(stopAt < noteOffAt); CHECK(noteOffAt < clockLowAt); CHECK(clockLowAt < bankLowAt); CHECK(bankLowAt < output.size());
  CHECK(!owner.run.active); CHECK(!owner.timeline.fenced);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_scratch_shared_owner_one_shot_stops_shared_route) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi(); host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, clockBlocked = false, bankBlocked = false; uint32_t endHorizon = 0;
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; endHorizon = horizon; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && !clockBlocked) {
        CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK_EQ(owner.endStage, 5); CHECK(owner.endClock.active);
        CHECK(sink.high); clockBlocked = true;
      }
      if (owner.endStage == 6 && owner.endClear.active && result == DS_TIMELINE_WAIT) bankBlocked = true;
      linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, endHorizon, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(injected && clockBlocked && bankBlocked);
  CHECK(mode.engine->arrangementEnded); CHECK(owner.start.restartAsStart); CHECK_EQ(queue.count, 0u);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!sink.high);
  CHECK_EQ(virtualNotes.activeCount, 0); CHECK(!virtualNotes.panic); CHECK_EQ(bank.players[4].activeNotes, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  size_t stopAt = output.size(), noteOffAt = output.size(), clockLowAt = output.size(), bankLowAt = output.size();
  for (size_t i = 0; i < output.size(); ++i) {
    if (output[i] == 0xfc) stopAt = i;
    if (i + 2 < output.size() && output[i] == 0x8f && output[i + 1] == 127 && output[i + 2] == 0) noteOffAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0 && clockLowAt == output.size()) clockLowAt = i;
    if (i + 2 < output.size() && output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLowAt = i;
  }
  CHECK(stopAt < noteOffAt); CHECK(noteOffAt < clockLowAt); CHECK(clockLowAt < bankLowAt); CHECK(bankLowAt < output.size());
  CHECK(!owner.run.active); CHECK(!owner.timeline.fenced);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}



TEST(ds_scratch_shared_owner_abort_during_clock_low) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endClock.active) { dsSurfaceOrderedOwnerFault(owner); faulted = true; break; }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endClock.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK(pulse.scratchSharedClock == NULL);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
  }
  CHECK(clockLow); CHECK(bankLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_scratch_shared_owner_abort_during_bank_clear) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endClear.active) { dsSurfaceOrderedOwnerFault(owner); faulted = true; break; }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endClear.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK(pulse.scratchSharedClock == NULL);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
  }
  CHECK(clockLow); CHECK(bankLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_scratch_shared_owner_abort_uses_pinned_routes) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(dsAsyncEngineSetArranger(async, true)); CHECK(mode.midiTransportActive);
  owner.start.restartAsStart = false;
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  linn::drainMidi(); CHECK_EQ(dsMidiRequest(mode.engine->runtime.notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, owner.timeline.last + 1));
  CHECK(dsVirtualCvBankServiceCc(bank, owner.timeline.last + 1)); linn::drainMidi();
  host::clearSerialOutput();
  bool lookupBusy = true; mode.engine->chordLookup = dsGeneratorEventLookup; mode.engine->chordLookupContext = &lookupBusy;
  mode.engine->arranger.position = 1;
  mode.engine->chord.position = mode.engine->chord.lengths[mode.engine->chord.activePattern];
  bool injected = false, faulted = false;
  for (int tick = 0; tick < 300 && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (owner.endStage == 4 && result == DS_TIMELINE_WAIT && lookupBusy) {
        lookupBusy = false; linn::drainMidi();
        while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 70, 1, 0);
        injected = true; continue;
      }
      if (injected && owner.endClock.active) {
        bank.ccRoutes[0].control = 75;
        CHECK_EQ(dsSurfaceOrderedOwnerService(owner, horizon, true), DS_TIMELINE_FAULT);
        faulted = true; break;
      }
      linn::drainMidi();
    }
  }
  CHECK(injected && faulted); CHECK(owner.fault); CHECK(owner.endClock.active);
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
    result = dsSurfaceOrderedOwnerAbort(owner, true); linn::drainMidi();
  }
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!owner.active); CHECK(!sink.high);
  CHECK(pulse.scratchSharedClock == NULL);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(bank.buses[3].voltage, 0);
  const std::vector<uint8_t>& output = host::serialOutput();
  bool clockLow = false, bankLow = false, wrongLow = false;
  for (size_t i = 0; i + 2 < output.size(); ++i) {
    if (output[i] == 0xb1 && output[i + 1] == 77 && output[i + 2] == 0) clockLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 74 && output[i + 2] == 0) bankLow = true;
    if (output[i] == 0xb1 && output[i + 1] == 75 && output[i + 2] == 0) wrongLow = true;
  }
  CHECK(clockLow); CHECK(bankLow); CHECK(!wrongLow);
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualClockQueueClose(queue));
  dsSurfaceTestFinish(mode, transfer);
}



TEST(ds_scratch_shared_owner_rejects_mismatched_mapping) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 77;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  bank.ccRoutes[3].minimum = -327680; // Simulate a route change after clock attachment.
  DsVirtualPulseSource pulse = {};
  bool attached = dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true);
  CHECK(!attached); CHECK(!pulse.active); CHECK(adapter.pulseSource == NULL); CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]);
  CHECK_EQ(owner.timeline.count, 4);
  CHECK(dsTouchCaptureCompositionValid(owner.replay, owner.timeline));
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_scratch_shared_owner_rejects_mapping_before_clock_attach) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[3]; route.enabled = true; route.channel = 2; route.control = 77; route.minimum = -327680;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  bool attached = dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true);
  CHECK(!attached); CHECK(async.virtualClock == NULL); CHECK(bus.scratchSharedRoute == NULL);
  CHECK_EQ(owner.timeline.count, 3);
  CHECK(dsTouchCaptureCompositionValid(owner.replay, owner.timeline));
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus));
  CHECK(dsClockCcClose(sink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  dsSurfaceTestFinish(mode, transfer);
}


TEST(ds_scratch_shared_owner_explicit_stop_clears_clock_and_pulse) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(mode.midiTransportActive);
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  host::advanceMicros(10); uint32_t pulseAt = micros();
  DsTimelineDispatch trigger = dsVirtualPulseTrigger(pulse, 3, pulseAt, false);
  if (trigger == DS_TIMELINE_PENDING) { linn::drainMidi(); trigger = dsVirtualPulseTrigger(pulse, 3, pulseAt, true); }
  CHECK_EQ(trigger, DS_TIMELINE_ACCEPTED); CHECK(bank.buses[3].pulseActive);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, pulseAt + 1), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(queue.count, 0u); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!bank.buses[3].pulseActive);
  CHECK(!sink.high); CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue)); dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_scratch_shared_owner_event_pulse_then_explicit_stop) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(mode.midiTransportActive);
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  host::advanceMicros(10); uint32_t pulseAt = micros();
  mode.engine->serviceMicros = pulseAt;
  DsEventAsyncOps ops = dsEngineEventOperations(adapter); DsEventRecord record = {};
  record.target = 144; record.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(ops.begin(ops.context, *mode.engine, record), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress trigger = ops.poll(ops.context, *mode.engine);
  if (trigger == DS_EVENT_OP_PENDING) { linn::drainMidi(); trigger = ops.poll(ops.context, *mode.engine); }
  CHECK_EQ(trigger, DS_EVENT_OP_DONE); CHECK(bank.buses[3].pulseActive);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, pulseAt + 1), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(queue.count, 0u); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!bank.buses[3].pulseActive);
  CHECK(!sink.high); CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue)); dsSurfaceTestFinish(mode, transfer);
}

static DsEventRead dsScratchArrangerRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& record) {
  DsAsyncEngineTest& events = *(DsAsyncEngineTest*)raw; ++events.reads;
  if (segment == 1 && step == 1 && lane == 1) { record = events.records[0]; return DS_EVENT_READY; }
  return DS_EVENT_ABSENT;
}

TEST(ds_scratch_shared_owner_arranger_event_then_explicit_stop) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
  DsMidiNotes virtualNotes; dsMidiNotesInit(virtualNotes); CHECK(dsEngineAttachVirtualNotes(*mode.engine, virtualNotes));
  DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsAsyncEngineTest events = {};
  DsEngineEventAdapter& adapter = dsWorkspaceArena.dreamsequence.eventAdapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsScratchArrangerRead, &events));
  DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4)); CHECK(dsModeAttachAsyncEngine(mode, async));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  mode.engine->chord.muted = true; for (byte i = 0; i < 3; ++i) mode.engine->tracks[i].sequence.muted = true;
  CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clockSlots, 1, touchSlots, 2, 1, 1));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, owner.timeline.last));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 3, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  route.control = 77; CHECK(dsVirtualCvBankSetCcRoute(bank, 3, route));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(owner, bus, true));
  DsVirtualPulseSource pulse = {}; CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
  CHECK(bus.scratchSharedRoute == &bank.ccRoutes[3]); CHECK(pulse.scratchSharedClock == &bus);
  CHECK_EQ(dsEngineParamSet(mode.engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 4), DS_PARAM_READY);
  mode.engine->serviceMicros = owner.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(owner.start, mode, owner.quarter, 2, owner.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!owner.run.active);
  CHECK(mode.midiTransportActive);
  CHECK_EQ(dsVirtualClockBusAdvance(bus, owner.timeline.last), DS_VCLOCK_BUS_READY);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, owner.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); CHECK_EQ(queue.count, 1u);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 4, 60, 100, 1536, 0, owner.timeline.last + 1), DS_MIDI_ACCEPTED);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  events.records[0].target = 144; events.records[0].operation = DS_PARAM_TRIGGER;
  events.records[0].probability = 100; events.records[0].order = 1;
  events.records[1] = events.records[0]; events.records[1].probability = 0; events.records[1].order = 2;
  CHECK(dsAsyncEngineSetArranger(async, true));
  bool pulseObserved = false;
  for (int tick = 0; tick < 300 && !pulseObserved && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT) && !pulseObserved; ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
      pulseObserved = bank.buses[3].pulseActive;
    }
  }
  CHECK(pulseObserved); CHECK(events.reads > 0);
  if (!midiQueueIsEmpty()) linn::drainMidi();
  CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 100 && dsSurfacePlayback != DS_SURFACE_STOPPED && !owner.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(owner, horizon, true);
      if (!midiQueueIsEmpty()) linn::drainMidi();
    }
  }
  for (int i = 0; i < 10000 && owner.run.active && !owner.fault; ++i) {
    dsSurfaceOrderedOwnerService(owner, owner.run.target, true); if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(!owner.fault); CHECK(!owner.run.active); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  CHECK_EQ(queue.count, 0u); CHECK_EQ(bank.buses[3].voltage, 0); CHECK(!bank.buses[3].pulseActive);
  CHECK(!sink.high); CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(dsSurfaceOrderedOwnerClose(owner)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue)); dsSurfaceTestFinish(mode, transfer);
}
