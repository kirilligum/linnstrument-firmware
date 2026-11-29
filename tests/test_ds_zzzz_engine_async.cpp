/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsAsyncEngineTest {
  DsEngine* engine;
  DsEventParamAdapter adapter;
  DsEventRecord records[2];
  byte busyLane;
  byte corruptLane;
  byte preActions;
  byte postActions;
  byte otherPre;
  byte otherPost;
  unsigned reads;
  DsAsyncEngine* reenter;
  bool nestedResult;
  bool pendingKept;
  DsMode* exitMode;
  DsAsyncEngine* exitTask;
  bool exitRequested;
  bool cancellationDeferred;
  bool earlyRelease;
};

static DsEventRead dsAsyncEngineTestRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& record) {
  DsAsyncEngineTest& test = *(DsAsyncEngineTest*)raw;
  ++test.reads;
  if (segment != 1 || step != 1 || lane == test.corruptLane) return DS_EVENT_CORRUPT;
  if (lane == test.busyLane) return DS_EVENT_BUSY;
  if (lane > 2) return DS_EVENT_ABSENT;
  record = test.records[lane - 1];
  return DS_EVENT_READY;
}

static byte dsAsyncEngineTestDraw(void*, byte) { return 1; }
static DsParamCall dsAsyncEngineParamGet(void*, uint16_t, bool, double&) { return DS_PARAM_ERROR; }
static DsParamCall dsAsyncEngineParamDelta(void*, uint16_t, double) { return DS_PARAM_ERROR; }
static DsParamCall dsAsyncEngineParamDraw(void*, byte, byte&) { return DS_PARAM_ERROR; }

static DsParamCall dsAsyncEngineParamSet(void* raw, uint16_t target, bool isRaw, double value) {
  DsAsyncEngineTest& test = *(DsAsyncEngineTest*)raw;
  if (isRaw) return DS_PARAM_ERROR;
  if (target == 1 && value == 4) {
    if (test.exitMode) {
      test.exitRequested = dsModeRequestExit(*test.exitMode);
      test.cancellationDeferred = test.exitTask->events.status == DS_EVENT_ASYNC_RUNNING;
      test.earlyRelease = dsModeServiceExit(*test.exitMode, 2048);
      return DS_PARAM_READY;
    }
    if (!test.engine->runtime.lattice.parts[DS_LATTICE_CHORD].pulsePending || test.engine->chord.position != 0)
      return DS_PARAM_ERROR;
    ++test.preActions;
    return dsSprocketQueueDivision(test.engine->runtime.lattice.parts[DS_LATTICE_CHORD], 4)
      ? DS_PARAM_READY : DS_PARAM_ERROR;
  }
  if (target == 2 && value == 5) {
    if (test.engine->chord.position != 1 || test.engine->harmony.degree != 1) return DS_PARAM_ERROR;
    ++test.postActions;
    test.engine->chord.steps[0][0] = 5;
    return DS_PARAM_READY;
  }
  return DS_PARAM_ERROR;
}

static DsEventOperationResult dsAsyncEngineTestBegin(void* raw, DsEngine&, const DsEventRecord& record) {
  return dsEventParamBegin(((DsAsyncEngineTest*)raw)->adapter, record);
}
static DsEventOperationProgress dsAsyncEngineTestPoll(void* raw, DsEngine&) {
  return dsEventParamPoll(((DsAsyncEngineTest*)raw)->adapter);
}
static void dsAsyncEngineTestCancel(void* raw) {
  dsEventParamCancel(((DsAsyncEngineTest*)raw)->adapter);
}
static bool dsAsyncEngineOther(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsAsyncEngineTest& test = *(DsAsyncEngineTest*)raw;
  if (part == DS_LATTICE_NOTES && !pre && test.reenter) {
    DsAsyncEngine* task = test.reenter;
    test.reenter = NULL;
    DsEngineChord& chord = test.engine->chord;
    chord.pendingCount = 1;
    chord.pendingNext = 0;
    chord.pendingNotes[0] = 60;
    chord.pendingVelocities[0] = 100;
    chord.pendingChannel = 1;
    chord.pendingDuration = 1;
    chord.pendingDedupe = 0;
    test.nestedResult = dsAsyncEngineService(*task, 10417, 1, 100, 16);
    test.pendingKept = chord.pendingCount == 1;
    chord.pendingCount = chord.pendingNext = 0;
  }
  if (part == DS_LATTICE_CHORD) {
    if (pre) ++test.otherPre;
    else ++test.otherPost;
  }
  return true;
}

static DsEventAsyncOps dsAsyncEngineTestInit(DsAsyncEngineTest& test, DsEngine& engine) {
  test.engine = &engine;
  dsParamEventInit(test.adapter.task);
  DsParamEventOps paramOps = {&test, dsAsyncEngineParamGet, dsAsyncEngineParamSet,
    dsAsyncEngineParamDelta, dsAsyncEngineParamDraw};
  test.adapter.ops = paramOps;
  for (byte i = 0; i < 2; ++i) {
    test.records[i].target = i + 1;
    test.records[i].order = i + 1;
    test.records[i].probability = 100;
    test.records[i].operation = DS_PARAM_SET;
    test.records[i].value = i ? 5 : 4;
  }
  DsEventAsyncOps ops = {&test, dsAsyncEngineTestRead, dsAsyncEngineTestDraw,
    dsAsyncEngineTestBegin, dsAsyncEngineTestPoll, dsAsyncEngineTestCancel};
  return ops;
}

TEST(ds_async_engine_midi_clock_loss_discards_pending_onsets_and_ages_notes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  DsMidiNotes virtualNotes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualEnvelopeConfig envelope = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = envelope;
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, virtualNotes));
  DsAsyncEngineTest events = {};
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  engine.runtime.lattice.enabled = false;
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsAsyncEngineAttachMidiClock(task, clock));
  task.runtime.midiRestartRequired = true;
  engine.runtime.lattice.enabled = true;
  uint32_t serviceBeforeRestart = engine.serviceMicros;
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 100, 1, 100), DS_ASYNC_MIDI_CLOCK_INVALID);
  CHECK_EQ(clock.pending, 0);
  CHECK_EQ(engine.serviceMicros, serviceBeforeRestart);
  engine.runtime.lattice.enabled = false;
  task.runtime.midiRestartRequired = false;
  engine.chord.pendingCount = 1;
  engine.runtime.asyncOwned = false;
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 100, 1, 100), DS_ASYNC_MIDI_CLOCK_INVALID);
  CHECK_EQ(clock.pending, 0);
  CHECK_EQ(engine.chord.pendingCount, 1);
  engine.chord.pendingCount = 0;
  engine.runtime.asyncOwned = true;
  engine.runtime.lattice.enabled = true;
  engine.midiHarmonizer.enabled = true;
  CHECK(dsEngineMidiInput(engine, 36, 100));
  CHECK_EQ(engine.midiPendingCount, 1);
  engine.midiPendingHead = engine.midiPendingCount = 0;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 1, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 2, 0, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();
  engine.chord.pendingCount = 1;
  engine.chord.pendingNext = 0;
  engine.chord.strum.active = true;
  engine.tracks[0].pending.count = 1;
  engine.cvPending.active = true;
  engine.midiPendingCount = 1;
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 520001, 1, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK_EQ(engine.chord.pendingCount, 0);
  CHECK(!engine.chord.strum.active);
  CHECK_EQ(engine.tracks[0].pending.count, 0);
  CHECK(!engine.cvPending.active);
  CHECK_EQ(engine.midiPendingCount, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  CHECK_EQ(dsAsyncEngineResolveMidiClockLoss(task, 520001), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK(dsEngineMidiInput(engine, 36, 100));
  CHECK_EQ(engine.midiPendingCount, 0);
  // A new queued action during the loss cannot escape through normal service.
  engine.chord.pendingCount = 1;
  engine.tracks[1].pending.count = 1;
  engine.midiPendingCount = 1;
  CHECK(dsAsyncEngineService(task, 530001, 1, 100, 8));
  CHECK_EQ(engine.chord.pendingCount, 0);
  CHECK_EQ(engine.tracks[1].pending.count, 0);
  CHECK_EQ(engine.midiPendingCount, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(virtualNotes.activeCount, 1);
  CHECK(!dsAsyncEngineClearMidiClockLoss(task, 530001));
  CHECK(dsAsyncEngineService(task, 540001, 1, 100, 8));
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(virtualNotes.activeCount, 0);
  CHECK(!dsAsyncEngineClearMidiClockLoss(task, 540001));
  linn::drainMidi();
  std::vector<uint8_t> output = host::serialOutput();
  for (size_t i = 0; i < output.size(); ++i) CHECK((output[i] & 0xf0) != 0x90);
  bool virtualStopped = false;
  for (uint32_t now = 540001; now < 10540001 && !virtualStopped; now += 10000)
    virtualStopped = dsEngineShutdownVirtual(engine, now, 2048, true);
  CHECK(virtualStopped);
  CHECK(dsAsyncEngineClearMidiClockLoss(task, 10540001));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_midi_clock_advances_only_from_external_pulses) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest events = {};
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  engine.runtime.lattice.enabled = false;
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsAsyncEngineAttachMidiClock(task, clock));
  engine.runtime.lattice.enabled = true;
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 10000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(engine.runtime.lattice.transport, 0u);
  CHECK(dsMidiClockInputEdge(clock, 10000));
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 10000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 20000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(engine.runtime.lattice.transport, 1u);
  CHECK(dsMidiClockInputEdge(clock, 30000));
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 30000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(engine.runtime.clock.tempo, 125.0);
  CHECK_EQ(engine.runtime.clock.beatMicros, 480000u);
  CHECK_EQ(engine.runtime.lattice.transport, 2u);
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 30000, 1, 100), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK_EQ(engine.runtime.lattice.transport, 3u);
  engine.runtime.lattice.enabled = false;
  CHECK(dsAsyncEngineDetachMidiClock(task, 30000));
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_midi_clock_switch_waits_for_virtual_voices) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  DsMidiNotes virtualNotes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, virtualNotes));
  DsAsyncEngineTest events = {};
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  task.midiTransportPending = DS_MIDI_TRANSPORT_START;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  task.midiTransportPending = DS_MIDI_TRANSPORT_NONE;
  task.awaitingEvents = true;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  task.awaitingEvents = false;
  engine.chord.pendingCount = 1;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  engine.chord.pendingCount = 0;
  engine.tracks[0].pending.count = 1;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  engine.tracks[0].pending.count = 0;
  engine.cvPending.active = true;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  engine.cvPending.active = false;
  engine.runtime.notes.active[0] = 1;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  engine.runtime.notes.active[0] = 0;
  virtualNotes.active[0] = 1;
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  virtualNotes.active[0] = 0;
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 48, 0, 0), DS_MIDI_ACCEPTED);
  CHECK(!dsAsyncEngineAttachMidiClock(task, clock));
  uint32_t now = 0;
  bool stopped = false;
  for (unsigned i = 0; i < 1000 && !stopped; ++i, now += 10000)
    stopped = dsEngineShutdownVirtual(engine, now, 2048, true);
  CHECK(stopped);
  CHECK(dsAsyncEngineAttachMidiClock(task, clock));
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 48, 0, now), DS_MIDI_ACCEPTED);
  CHECK(!dsAsyncEngineDetachMidiClock(task, now));
  stopped = false;
  for (unsigned i = 0; i < 1000 && !stopped; ++i, now += 10000)
    stopped = dsEngineShutdownVirtual(engine, now, 2048, true);
  CHECK(stopped);
  CHECK(dsAsyncEngineDetachMidiClock(task, now));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_midi_clock_loss_during_partial_pulse_panics_without_replay) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  DsMidiNotes virtualNotes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(virtualNotes);
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, virtualNotes));
  DsAsyncEngineTest events = {};
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  engine.runtime.lattice.enabled = false;
  DsMidiClockInput clock = {};
  CHECK(dsMidiClockInputStart(clock, 0, 8));
  CHECK(dsAsyncEngineAttachMidiClock(task, clock));
  engine.runtime.lattice.enabled = true;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 48, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsVirtualCvNoteRequest(virtualNotes, bank, 1, 69, 127, 48, 0, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsMidiClockInputEdge(clock, 0));
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 0, 1, 1), DS_ASYNC_MIDI_CLOCK_READY);
  CHECK(task.runtime.continuation.active);
  CHECK(dsMidiClockInputEdge(clock, 20000));
  CHECK_EQ(dsAsyncEngineServiceMidiClock(task, 520001, 1, 100), DS_ASYNC_MIDI_CLOCK_LOST);
  CHECK_EQ(dsAsyncEngineResolveMidiClockLoss(task, 520001), DS_ASYNC_MIDI_CLOCK_ERROR);
  CHECK(engine.runtime.fault);
  CHECK(engine.runtime.notes.panic);
  CHECK(virtualNotes.panic);
  CHECK(!task.runtime.continuation.active);
  CHECK(!engine.runtime.lattice.enabled);
  CHECK(dsMidiServiceNotes(engine.runtime.notes, 2048));
  CHECK(dsMidiEndPanic(engine.runtime.notes));
  bool virtualStopped = false;
  for (uint32_t now = 520001; now < 10520001 && !virtualStopped; now += 10000)
    virtualStopped = dsEngineShutdownVirtual(engine, now, 2048, true);
  CHECK(virtualStopped);
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK(dsAsyncEngineDetachMidiClock(task, 520001));
  CHECK(dsAsyncEngineRelease(task));
  linn::drainMidi();
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[0] & 0xf0, 0x80);
}

TEST(ds_async_engine_pause_finishes_boundary_and_resumes_without_reset) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase = 1;
  DsAsyncEngineTest events = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(events, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  CHECK(dsEngineRequestPause(engine));
  for (uint32_t pulse = 1; pulse <= 12; ++pulse)
    CHECK(dsAsyncEngineService(task, pulse * 10417, 1, 100, 32));
  CHECK(engine.transportPaused);
  CHECK(!task.runtime.continuation.active);
  CHECK(!engine.runtime.lattice.enabled);
  CHECK_EQ(engine.runtime.lattice.transport, 11u);
  engine.runtime.lattice.pulsing = true;
  CHECK(!dsEngineResumePause(engine));
  engine.runtime.lattice.pulsing = false;
  CHECK(dsEngineResumePause(engine));
  CHECK(engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].enabled);
  CHECK(dsAsyncEngineService(task, 13 * 10417, 1, 100, 32));
  CHECK_EQ(engine.runtime.lattice.transport, 12u);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase, 1);
  CHECK(!engine.transportPaused);
  engine.runtime.lattice.enabled = false;
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_schedules_midi_transport_at_musical_boundaries) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest events = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(events, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  CHECK(dsAsyncEngineScheduleMidiTransport(task, false, false));
  CHECK(!dsAsyncEngineScheduleMidiTransport(task, false, false));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 32));
  CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi();
  const uint8_t initial[] = {0xf8, 0xfa};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(initial));
  for (size_t i = 0; i < out.size() && i < sizeof(initial); ++i) CHECK_EQ(out[i], initial[i]);
  host::clearSerialOutput();
  CHECK(dsAsyncEngineScheduleMidiTransport(task, true, true));
  for (uint32_t pulse = 2; pulse <= 12; ++pulse) {
    CHECK(dsAsyncEngineService(task, pulse * 10417, 1, 100, 32));
    CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_SONG_CONTINUE);
  }
  CHECK(dsAsyncEngineService(task, 13 * 10417, 1, 100, 32));
  CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  CHECK_EQ(dsAsyncEngineStopMidiTransport(task), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  out = host::serialOutput();
  const uint8_t expected[] = {0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf2, 1, 0, 0xfb, 0xfc};
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  host::clearSerialOutput();
  CHECK(dsAsyncEngineScheduleMidiTransport(task, true, false));
  for (uint32_t pulse = 14; pulse <= 48; ++pulse) {
    CHECK(dsAsyncEngineService(task, pulse * 10417, 1, 100, 32));
    CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_START);
  }
  CHECK(dsAsyncEngineService(task, 49 * 10417, 1, 100, 32));
  CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 19u);
  if (out.size() == 19) {
    for (size_t i = 0; i < 18; ++i) CHECK_EQ(out[i], 0xf8);
    CHECK_EQ(out[18], 0xfa);
  }
  engine.runtime.lattice.enabled = false;
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_pause_precedes_and_clears_pending_midi_transport) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest events = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  for (int songMode = 0; songMode < 2; ++songMode) {
    CHECK(dsAsyncEngineScheduleMidiTransport(task, true, songMode != 0));
    engine.runtime.lattice.enabled = true;
    engine.runtime.lattice.transport = 12;
    DsSprocket& part = engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH];
    part.phase = 1;
    CHECK(dsEngineRequestPause(engine));
    if (songMode) {
      while (midiQueueHasRoom(4)) CHECK(dsMidiQueueNote(true, 60, 100, 1));
      CHECK(!midiQueueHasRoom(4));
    }
    CHECK_EQ(dsAsyncEngineDispatch(&task, engine.runtime.lattice, DS_LATTICE_SIXTEENTH,
                                   false, 12, false), DS_LATTICE_ASYNC_READY);
    CHECK(engine.transportPaused); CHECK(!engine.transportPauseRequested);
    CHECK_EQ(engine.runtime.lattice.transport, 11u); CHECK_EQ(part.phase, part.division);
    CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
    if (songMode) while (!midiOutQueue.empty()) midiOutQueue.pop();
    CHECK(dsEngineResumePause(engine));
  }
  linn::drainMidi(); CHECK(host::serialOutput().empty());
  engine.runtime.lattice.enabled = false; CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_first_pulse_pause_does_not_emit_transport_start) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest events = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  CHECK(dsAsyncEngineScheduleMidiTransport(task, false, false));
  CHECK(dsEngineRequestPause(engine));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 32));
  CHECK(engine.transportPaused); CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi(); std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1u); if (out.size() == 1) CHECK_EQ(out[0], 0xf8);
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_midi_transport_waits_for_queue_without_duplicate) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest events = {};
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(events, engine), 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  CHECK(dsAsyncEngineScheduleMidiTransport(task, false, false));
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(dsAsyncEngineDispatch(&task, engine.runtime.lattice, DS_LATTICE_MEASURE, false, 0, false), DS_LATTICE_ASYNC_PENDING);
  CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_START);
  CHECK_EQ(dsAsyncEngineDispatch(&task, engine.runtime.lattice, DS_LATTICE_MEASURE, false, 0, true), DS_LATTICE_ASYNC_PENDING);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsAsyncEngineDispatch(&task, engine.runtime.lattice, DS_LATTICE_MEASURE, false, 0, true), DS_LATTICE_ASYNC_READY);
  CHECK_EQ(task.midiTransportPending, DS_MIDI_TRANSPORT_NONE);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1u);
  if (out.size() == 1) CHECK_EQ(out[0], 0xfa);
  engine.runtime.lattice.enabled = false;
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_midi_clock_retries_pulse_without_reaging_notes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(events, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  engine.runtime.notes.active[0] = 1;
  engine.runtime.notes.activeCount = 1;
  dsMidiSetLifetime(engine.runtime.notes, 0, 100, 0);
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  unsigned dropped = midiMessagesDropped;
  CHECK(dsAsyncEngineService(task, 10417, 1, 16, 32));
  CHECK(task.runtime.continuation.active);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 0), 99);
  CHECK(!task.midiClock.secondHalf);
  CHECK(!dsAsyncEngineSetMidiClockOutput(task, false));
  for (byte i = 0; i < 3; ++i) CHECK(dsAsyncEngineService(task, 10417, 1, 16, 32));
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 0), 99);
  CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsAsyncEngineService(task, 10417, 1, 16, 32));
  CHECK(!task.runtime.continuation.active);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 0), 99);
  for (uint32_t pulse = 2; pulse <= 48; ++pulse)
    CHECK(dsAsyncEngineService(task, pulse * 10417, 1, 16, 32));
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 0), 52);
  linn::drainMidi();
  const std::vector<uint8_t>& out = host::serialOutput();
  CHECK_EQ(out.size(), 24u);
  for (size_t i = 0; i < out.size(); ++i) CHECK_EQ(out[i], 0xf8);
  CHECK(dsAsyncEngineSetMidiClockOutput(task, false));
  engine.runtime.notes.active[0] = 0;
  engine.runtime.notes.activeCount = 0;
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_retries_busy_chord_after_events_without_replaying_them) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  DsTestChordLookup lookup = {DS_CUSTOM_BUSY, 0, 0, 0, 0};
  engine.chordLookup = dsTestLookup;
  engine.chordLookupContext = &lookup;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  engine.otherCallback = dsAsyncEngineOther;
  engine.otherContext = &test;
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  CHECK(dsAsyncEngineSetArranger(task, true));
  for (int i = 0; i < 100 && !task.awaitingChord; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingChord);
  CHECK(!task.awaitingEvents);
  CHECK_EQ(test.preActions, 1);
  CHECK_EQ(test.postActions, 1);
  CHECK_EQ(test.otherPre, 1);
  CHECK_EQ(test.otherPost, 1);
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  for (int i = 0; i < 3; ++i) CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(test.preActions, 1);
  CHECK_EQ(test.postActions, 1);
  CHECK_EQ(test.otherPost, 1);
  CHECK_EQ(engine.runtime.lattice.transport, 0);
  CHECK(!engine.runtime.fault);
  lookup.status = DS_CUSTOM_PRESENT;
  for (int i = 0; i < 10 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK(!task.awaitingChord);
  CHECK_EQ(engine.harmony.degree, 5);
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  CHECK_EQ(test.preActions, 1);
  CHECK_EQ(test.postActions, 1);
}

TEST(ds_async_engine_busy_chord_without_arranger_and_panic_cancellation) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  DsTestChordLookup lookup = {DS_CUSTOM_BUSY, 0, 0, 0, 0};
  engine.chordLookup = dsTestLookup;
  engine.chordLookupContext = &lookup;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  engine.otherCallback = dsAsyncEngineOther;
  engine.otherContext = &test;
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingChord);
  CHECK_EQ(engine.chord.position, 0);
  CHECK_EQ(test.otherPost, 1);
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(test.otherPost, 1);
  lookup.status = DS_CUSTOM_DEFAULT;
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
  CHECK_EQ(test.otherPost, 1);

  linn::reset();
  DsEngine second;
  DsTestRandom nextRandom = {};
  CHECK(dsTestEngineInit(second, nextRandom));
  second.chord.steps[0][0] = 1;
  lookup.status = DS_CUSTOM_BUSY;
  second.chordLookup = dsTestLookup;
  second.chordLookupContext = &lookup;
  DsAsyncEngineTest nextTest = {};
  DsEventAsyncOps nextOps = dsAsyncEngineTestInit(nextTest, second);
  DsAsyncEngine nextTask;
  dsAsyncEngineInitState(nextTask);
  CHECK(dsAsyncEngineInit(nextTask, second, nextOps, 4));
  CHECK(dsAsyncEngineService(nextTask, 10417, 1, 100, 16));
  CHECK(nextTask.awaitingChord);
  dsRuntimeBeginPanic(second.runtime);
  CHECK(!dsAsyncEngineService(nextTask, 10417, 1, 100, 16));
  CHECK(!nextTask.awaitingChord);
  CHECK(second.runtime.fault);
  CHECK_EQ(second.chord.position, 0);
  CHECK_EQ(second.runtime.notes.activeCount, 0);
}

TEST(ds_async_engine_retries_real_snapshot_chord_lookup) {
  linn::reset();
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  CHECK(dsChordStoreEncode(2, 1u | (1u << 7) | (1u << 16), source.data(), 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 0));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  engine.chordLookup = dsChordSnapshotLookup;
  engine.chordLookupContext = &reader;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 4));
  fake.blocked = true;
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingChord);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  fake.blocked = false;
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(!task.awaitingChord);
  CHECK_EQ(engine.harmony.rawCount, 3);
  CHECK_EQ(engine.harmony.raw[1], 7);
  CHECK_EQ(engine.harmony.raw[2], 16);
  CHECK_EQ(engine.runtime.notes.activeCount, 3);
}

TEST(ds_async_engine_orders_real_pre_post_events_before_chord_midi) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.lengths[0] = 2;
  engine.chord.steps[0][0] = 1;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  engine.otherCallback = dsAsyncEngineOther;
  engine.otherContext = &test;
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(!dsAsyncEngineRelease(task));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  CHECK(!task.afterChordEvents);
  CHECK_EQ(engine.chord.position, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  for (int i = 0; i < 100 && !(task.awaitingEvents && task.afterChordEvents); ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  CHECK(task.afterChordEvents);
  CHECK_EQ(test.preActions, 1);
  CHECK_EQ(test.postActions, 0);
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK_EQ(test.preActions, 1);
  CHECK_EQ(test.postActions, 1);
  CHECK_EQ(test.otherPre, 1);
  CHECK_EQ(test.otherPost, 1);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].division, 4);
  CHECK_EQ(engine.harmony.degree, 5);
  CHECK_EQ(engine.chord.position, 1);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 55, 88, 0x90, 59, 88, 0x90, 62, 88};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_async_engine_release_requires_no_pending_onsets) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  engine.runtime.lattice.enabled = false;
  engine.chord.pendingCount = 1;
  CHECK(!dsAsyncEngineRelease(task));
  engine.chord.pendingCount = 0;
  engine.cvPending.active = true;
  CHECK(!dsAsyncEngineRelease(task));
  engine.cvPending.active = false;
  engine.tracks[2].pending.count = 1;
  CHECK(!dsAsyncEngineRelease(task));
  engine.tracks[2].pending.count = 0;
  CHECK(dsAsyncEngineRelease(task));
}

TEST(ds_async_engine_invalid_budget_does_not_flush_pending_notes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  engine.chord.pendingCount = 1;
  engine.chord.pendingNext = 0;
  engine.chord.pendingNotes[0] = 60;
  engine.chord.pendingVelocities[0] = 100;
  engine.chord.pendingChannel = 1;
  engine.chord.pendingDuration = 1;
  CHECK(!dsAsyncEngineService(task, 10417, 1, 0, 16));
  CHECK_EQ(engine.chord.pendingCount, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.serviceMicros, 0u);
}

TEST(ds_async_engine_faults_before_chord_on_bad_event_snapshot) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  test.corruptLane = 15;
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  bool ok = true;
  for (int i = 0; i < 100 && ok; ++i) ok = dsAsyncEngineService(task, 10417, 1, 100, 16);
  CHECK(!ok);
  CHECK(engine.runtime.fault);
  CHECK(engine.runtime.notes.panic);
  CHECK_EQ(engine.chord.position, 0);
  CHECK_EQ(test.preActions, 0);
  CHECK_EQ(test.postActions, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
}

TEST(ds_async_engine_panic_cancels_pending_events_before_chord) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  dsRuntimeBeginPanic(engine.runtime);
  CHECK(!dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(task.events.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK(!task.awaitingEvents);
  CHECK(engine.runtime.fault);
  CHECK_EQ(engine.chord.position, 0);
  CHECK_EQ(test.preActions, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
}

TEST(ds_async_engine_matches_sync_midi_when_arranger_is_off) {
  std::vector<uint8_t> expected;
  for (bool async : {false, true}) {
    linn::reset();
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    engine.chord.steps[0][0] = 1;
    engine.chord.duration = 1;
    engine.tracks[0].sequence.cursor.startMode = 3;
    engine.tracks[0].sequence.rows[0][0] = 1;
    engine.tracks[0].channel = 2;
    engine.tracks[0].duration = 1;
    DsAsyncEngineTest test = {};
    DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
    DsAsyncEngine task;
    dsAsyncEngineInitState(task);
    if (async) CHECK(dsAsyncEngineInit(task, engine, ops, 2));
    for (uint32_t i = 1; i <= 4; ++i) {
      if (async) CHECK(dsAsyncEngineService(task, 10417 * i, 1, 100, 16));
      else CHECK(dsEngineService(engine, 10417 * i, 1, 16));
    }
    CHECK_EQ(engine.runtime.lattice.transport, 4);
    CHECK_EQ(test.reads, 0u);
    linn::drainMidi();
    std::vector<uint8_t> output = host::serialOutput();
    if (!async) expected = output;
    else CHECK(output == expected);
  }
  CHECK(!expected.empty());
}

TEST(ds_async_engine_reentry_does_not_flush_pending_notes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  engine.otherCallback = dsAsyncEngineOther;
  engine.otherContext = &test;
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  test.reenter = &task;
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(!test.nestedResult);
  CHECK(test.pendingKept);
  CHECK(!engine.runtime.fault);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
}

TEST(ds_async_engine_rejects_reinitialization_until_pending_work_is_cancelled) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  CHECK(!dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(task.engine == &engine);
  CHECK(!dsAsyncEngineRelease(task));
  dsAsyncRuntimeAbort(task.runtime);
  CHECK_EQ(task.events.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK(dsAsyncEngineRelease(task));
  CHECK(task.engine == NULL);
}

TEST(ds_async_engine_arranger_change_waits_for_pending_pulse) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  CHECK(!dsAsyncEngineSetArranger(task, false));
  CHECK(engine.arrangerEnabled);
}

TEST(ds_async_engine_arranger_change_rejected_after_fault) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  dsAsyncRuntimeAbort(task.runtime);
  CHECK(!dsAsyncEngineSetArranger(task, true));
  CHECK(!engine.arrangerEnabled);
}

TEST(ds_async_engine_arranger_one_shot_stops_without_fault) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.lengths[0] = 1;
  engine.chord.steps[0][0] = 1;
  engine.chord.duration = 1;
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 20));
  CHECK(dsAsyncEngineSetArranger(task, true));
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK(dsAsyncEngineService(task, 52084, 4, 100, 16));
  CHECK(engine.arrangementEnded);
  CHECK(engine.runtime.notes.panic);
  CHECK(!engine.runtime.fault);
  CHECK(!task.awaitingEvents);
}

TEST(ds_async_engine_mode_exit_cancels_events_and_waits_for_note_off) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsGridState grid = {};
  DsPanelState panel = {};
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(dsModeAttachAsyncEngine(mode, task));
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 24, 0), DS_MIDI_ACCEPTED);
  CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(task.events.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK(mode.asyncEngine == &task);
  CHECK(task.engine == &engine);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK(task.engine == NULL);
  CHECK(!engine.runtime.asyncOwned);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 60, 0};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_async_engine_exclusive_runtime_prevents_sync_service) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(engine.runtime.asyncOwned);
  engine.chord.pendingCount = 1;
  engine.chord.pendingNext = 0;
  engine.chord.pendingNotes[0] = 60;
  engine.chord.pendingVelocities[0] = 100;
  engine.chord.pendingChannel = 1;
  engine.chord.pendingDuration = 1;
  CHECK(!dsEngineService(engine, 10417, 1, 16));
  CHECK_EQ(engine.chord.pendingCount, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(engine.serviceMicros, 0u);
  engine.chord.pendingCount = 0;
  engine.runtime.lattice.enabled = false;
  CHECK(dsAsyncEngineRelease(task));
  CHECK(!engine.runtime.asyncOwned);
  CHECK(dsEngineService(engine, 0, 1, 16));
}

TEST(ds_async_engine_mode_exit_inside_event_defers_cancellation) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsGridState grid = {};
  DsPanelState panel = {};
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  CHECK(dsModeAttachAsyncEngine(mode, task));
  test.exitMode = &mode;
  test.exitTask = &task;
  bool ok = true;
  for (int i = 0; i < 100 && ok; ++i) ok = dsAsyncEngineService(task, 10417, 1, 100, 16);
  CHECK(!ok);
  CHECK(test.exitRequested);
  CHECK(test.cancellationDeferred);
  CHECK(!test.earlyRelease);
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK_EQ(task.events.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(task.engine == NULL);
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
}

TEST(ds_async_engine_mode_exit_requires_attached_owner) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsGridState grid = {};
  DsPanelState panel = {};
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(!dsModeRequestExit(mode));
  CHECK_EQ(mode.phase, DS_MODE_ACTIVE);
  CHECK(!engine.runtime.notes.panic);
  CHECK(dsModeAttachAsyncEngine(mode, task));
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(!engine.runtime.asyncOwned);
}

TEST(ds_async_engine_attached_owner_cannot_release_itself) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsGridState grid = {};
  DsPanelState panel = {};
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  DsAsyncEngineTest test = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(test, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsModeAttachAsyncEngine(mode, task));
  dsRuntimeBeginPanic(engine.runtime);
  CHECK(!dsAsyncEngineRelease(task));
  CHECK(task.engine == &engine);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(task.engine == NULL);
}

TEST(ds_async_engine_inherits_and_updates_saved_midi_clock_setting) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  engine.midiClockOutput = true;
  DsAsyncEngineTest events = {};
  DsEventAsyncOps ops = dsAsyncEngineTestInit(events, engine);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  linn::drainMidi();
  CHECK(dsAsyncEngineInit(task, engine, ops, 1));
  CHECK(task.midiClockEnabled);
  CHECK(engine.midiClockOutput);
  CHECK(dsAsyncEngineSetMidiClockOutput(task, false));
  CHECK(!task.midiClockEnabled);
  CHECK(!engine.midiClockOutput);
  CHECK(dsAsyncEngineSetMidiClockOutput(task, true));
  CHECK(task.midiClockEnabled);
  CHECK(engine.midiClockOutput);
  CHECK(midiOutQueue.empty());
  CHECK(dsAsyncEngineRelease(task));
}

struct DsAsyncCrowTimelineTest {
  DsEngine* engine; DsTimelineRuntime* runtime; DsVirtualDeadlineSource* deadline;
  DsVirtualCvBus* bus; byte highs, lows; uint32_t highTime, lowTime;
  uint32_t firstLowTime; bool highSawLow;
};
static DsTimelineDispatch dsAsyncCrowTimelineAction(void* raw, byte source, uint32_t timestamp,
                                                   uint64_t token, bool resume) {
  DsAsyncCrowTimelineTest& test = *(DsAsyncCrowTimelineTest*)raw;
  test.engine->serviceMicros = timestamp;
  if (source == 0) {
    DsTimelineDispatch result = dsTimelineRuntimePulse(test.runtime, source, timestamp, token, resume);
    if (result == DS_TIMELINE_ACCEPTED && test.bus->voltage && test.engine->crowOutputMode[3] == 5) {
      ++test.highs; test.highTime = timestamp; test.highSawLow = test.lows != 0;
    }
    return result;
  }
  if (source != 1) return DS_TIMELINE_DISPATCH_ERROR;
  DsTimelineDispatch result = dsVirtualDeadlineDispatch(test.deadline, source, timestamp, token, resume);
  if (!resume && result != DS_TIMELINE_DISPATCH_ERROR && !test.bus->voltage) {
    if (!test.lows) test.firstLowTime = timestamp;
    ++test.lows; test.lowTime = timestamp;
  }
  return result;
}

TEST(ds_async_engine_virtual_clock_pulse_is_ordered_with_its_deadline) {
  for (byte trial = 0; trial < 2; ++trial) {
    linn::reset();
    DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
    engine.runtime.lattice.enabled = false;
    DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
    CHECK(dsEngineAttachVirtualCv(engine, virtualCv));
    DsAsyncEngineTest eventTest = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
    CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) engine.runtime.lattice.parts[i].enabled = false;
    dsSprocketInit(engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK], 1, 50);
    engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK].enabled = true;
    DsPulseTimeInterval pulses[1] = {}; DsTimedClock clock = {};
    CHECK(dsTimedClockAttach(clock, engine.runtime.clock, pulses, 1, 1));
    DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, task.runtime, clock, 0, 100));
    byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
    CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
    DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
    DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
    CHECK(dsVirtualDeadlineInit(deadline, queue, 1, dsVirtualClockBusLow, &bus));
    CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
    queue.deadlineOwner = NULL; CHECK(!dsAsyncEngineAttachVirtualClock(task, bus)); queue.deadlineOwner = &deadline;
    DsVirtualClockStopTask stop = {}; CHECK(dsVirtualClockStopBegin(stop, bus, 0));
    CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    bus.stopOwner = NULL; queue.stopOwner = NULL; CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    bus.stopOwner = &stop; queue.stopOwner = &stop;
    deadline.stopOwner = NULL; queue.stopOwner = NULL; CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    deadline.stopOwner = &stop; queue.stopOwner = &stop;
    bus.stopOwner = NULL; deadline.stopOwner = NULL; CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    bus.stopOwner = &stop; deadline.stopOwner = &stop;
    CHECK_EQ(dsVirtualClockStopPoll(stop), DS_TIMELINE_ACCEPTED);
    if (trial) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 1), DS_PARAM_READY);
    dsVirtualCvBusGate(virtualCv.buses[3], true);
    CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    dsVirtualCvBusGate(virtualCv.buses[3], false);
    engine.runtime.notes.panic = true;
    CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    engine.runtime.notes.panic = false;
    DsVirtualPulseSource pulse = {}; CHECK(dsVirtualPulseInit(pulse, virtualCv, 2, 0));
    CHECK(!dsAsyncEngineAttachVirtualClock(task, bus)); CHECK(dsVirtualPulseClose(pulse));
    CHECK(dsAsyncEngineAttachVirtualClock(task, bus));
    queue.deadlineOwner = NULL; CHECK(!dsAsyncEngineDetachVirtualClock(task)); queue.deadlineOwner = &deadline;
    CHECK(dsVirtualClockStopBegin(stop, bus, 0)); CHECK(!dsAsyncEngineDetachVirtualClock(task));
    bus.stopOwner = NULL; queue.stopOwner = NULL; CHECK(!dsAsyncEngineDetachVirtualClock(task));
    bus.stopOwner = &stop; queue.stopOwner = &stop;
    deadline.stopOwner = NULL; queue.stopOwner = NULL; CHECK(!dsAsyncEngineDetachVirtualClock(task));
    deadline.stopOwner = &stop; queue.stopOwner = &stop;
    bus.stopOwner = NULL; deadline.stopOwner = NULL; CHECK(!dsAsyncEngineDetachVirtualClock(task));
    bus.stopOwner = &stop; deadline.stopOwner = &stop;
    CHECK_EQ(dsVirtualClockStopPoll(stop), DS_TIMELINE_ACCEPTED);
    CHECK(!dsVirtualPulseInit(pulse, virtualCv, 2, 0));
    CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
    CHECK(!dsTimelineRuntimeDetach(runtime));
    DsTimelineSource sources[] = {
      {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 1},
      {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease}
    };
    DsAsyncCrowTimelineTest action = {&engine, &runtime, &deadline, &virtualCv.buses[3], 0, 0, 0, 0};
    DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsAsyncCrowTimelineAction, &action, 0));
    engine.runtime.lattice.enabled = true;
    DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, 20000));
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsTimelineClockRunService(run);
    CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.highs, trial ? 0 : 1); CHECK_EQ(action.lows, trial ? 0 : 1);
    if (!trial) { CHECK_EQ(action.highTime, 10417u); CHECK_EQ(action.lowTime, 15625u); }
    CHECK_EQ(virtualCv.buses[3].voltage, 0); CHECK_EQ(queue.count, 0u);
    CHECK(dsTimelineClose(timeline)); CHECK(dsAsyncEngineDetachVirtualClock(task));
    CHECK(dsVirtualClockBusClose(bus)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
    CHECK(dsTimelineRuntimeDetach(runtime)); engine.runtime.lattice.enabled = false;
    CHECK(dsAsyncEngineRelease(task)); CHECK(dsEngineDetachVirtualCv(engine));
  }
}

TEST(ds_async_engine_virtual_clock_abort_lowers_bus_during_heap_insertion) {
  for (byte trial = 0; trial < 4; ++trial) {
    linn::reset();
    DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
    engine.runtime.lattice.enabled = false;
    DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
    CHECK(dsEngineAttachVirtualCv(engine, virtualCv));
    DsAsyncEngineTest eventTest = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
    CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
    for (byte i = 1; i < DS_LATTICE_PARTS; ++i) engine.runtime.lattice.parts[i].enabled = false;
    dsSprocketInit(engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK], 1, 50);
    engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK].enabled = true;
    DsPulseTimeInterval pulses[1] = {}; DsTimedClock clock = {};
    CHECK(dsTimedClockAttach(clock, engine.runtime.clock, pulses, 1, 1));
    DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, task.runtime, clock, 0, 100));
    byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
    CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
    DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
    DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
    CHECK(dsVirtualDeadlineInit(deadline, queue, 1, dsVirtualClockBusLow, &bus));
    CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
    CHECK(dsAsyncEngineAttachVirtualClock(task, bus));
    DsClockCcSink lateSink = {}; CHECK(dsClockCcInit(lateSink, 2, 74, 0, 127));
    CHECK(!dsVirtualClockBusBindCc(bus, lateSink)); CHECK(dsClockCcClose(lateSink));
    CHECK_EQ(dsVirtualClockBusBeginHigh(bus, 0, trial == 2 ? 10417 : trial == 3 ? 15625 : 500000), DS_VCLOCK_BUS_PENDING);
    CHECK_EQ(dsVirtualClockBusPoll(bus), DS_VCLOCK_BUS_READY); CHECK_EQ(virtualCv.buses[3].voltage, 655360);
    if (trial == 3) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 3, false, 1), DS_PARAM_READY);
    DsTimelineSource sources[] = {
      {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 1},
      {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease}
    };
    DsAsyncCrowTimelineTest action = {&engine, &runtime, &deadline, &virtualCv.buses[3], 0, 0, 0, 0};
    DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsAsyncCrowTimelineAction, &action, 0));
    engine.runtime.lattice.enabled = true;
    DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, clock, 20000));
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 100 && (trial >= 2 || !bus.operation.queue) &&
         (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
      result = dsTimelineClockRunService(run);
    if (trial == 2) {
      CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.highs, 1); CHECK_EQ(action.lows, 2);
      CHECK_EQ(action.firstLowTime, 10417u); CHECK(action.highSawLow);
      CHECK_EQ(action.highTime, 10417u); CHECK_EQ(action.lowTime, 15625u); CHECK_EQ(queue.count, 0u);
    }
    else if (trial == 3) {
      CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.highs, 0); CHECK_EQ(action.lows, 1);
      CHECK_EQ(action.firstLowTime, 15625u); CHECK_EQ(queue.count, 0u);
    }
    else {
      CHECK_EQ(result, DS_TIMELINE_WAIT); CHECK(bus.operation.queue == &queue); CHECK(task.runtime.continuation.active);
      CHECK(!dsAsyncEngineDetachVirtualClock(task));
    }
    if (trial == 1) {
      for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
        result = dsTimelineClockRunService(run);
      CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.highs, 1); CHECK_EQ(action.lows, 1);
      CHECK_EQ(action.highTime, 10417u); CHECK_EQ(action.lowTime, 15625u);
      CHECK_EQ(queue.count, 1u); CHECK_EQ(virtualCv.buses[3].voltage, 0);
      CHECK(!dsAsyncEngineDetachVirtualClock(task));
    }
    CHECK(dsTimelineRuntimeAbort(runtime)); CHECK(engine.runtime.fault); CHECK_EQ(virtualCv.buses[3].voltage, 0);
    CHECK(!bus.active); CHECK_EQ(queue.fault, trial == 0); CHECK(dsTimelineAbort(timeline));
    if (!trial) CHECK(dsTimelineClockRunAbort(run)); else CHECK(!run.active);
    CHECK(!task.virtualClock); CHECK(!task.runtime.timelineDependent);
    CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  }
}

TEST(ds_async_engine_abort_quiets_virtual_clock_cc_before_release) {
  for (byte trial = 0; trial < 2; ++trial) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualCv));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval pulses[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, pulses, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, task.runtime, clock, 0, 100));
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 1, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  DsVirtualCvCcRoute cvRoute = virtualCv.ccRoutes[0]; cvRoute.enabled = true; cvRoute.channel = 2; cvRoute.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(virtualCv, 0, cvRoute));
  CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
  cvRoute.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(virtualCv, 0, cvRoute));
  DsCcRoute lfoRoute = engine.ccRoutes[0]; lfoRoute.enabled = true; lfoRoute.channel = 2; lfoRoute.control = 74;
  CHECK(dsEngineSetCcRoute(engine, 0, lfoRoute));
  CHECK(!dsAsyncEngineAttachVirtualClock(task, bus));
  lfoRoute.enabled = false; CHECK(dsEngineSetCcRoute(engine, 0, lfoRoute));
  CHECK(dsAsyncEngineAttachVirtualClock(task, bus));
  CHECK(dsEngineClockCcReserved(engine, 2, 74)); CHECK(!dsEngineClockCcReserved(engine, 2, 75));
  sink.owner = NULL; CHECK(dsEngineClockCcReserved(engine, 2, 75));
  CHECK(!dsAsyncEngineDetachVirtualClock(task)); sink.owner = &bus;
  sink.channel = 0; CHECK(dsEngineClockCcReserved(engine, 2, 75)); sink.channel = 2;
  bus.engineOwner = NULL; CHECK(dsEngineClockCcReserved(engine, 2, 75)); bus.engineOwner = &task;
  cvRoute.enabled = true; CHECK(!dsVirtualCvBankSetCcRoute(virtualCv, 0, cvRoute));
  lfoRoute.enabled = true; CHECK(!dsEngineSetCcRoute(engine, 0, lfoRoute));
  DsPanelDeferred pending; double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  const byte firstBus = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS;
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, firstBus, 1));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, firstBus + 1, 2));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, firstBus + 2, 74));
  DsPanelDeferredCommit deferred; dsPanelDeferredCommitInit(deferred);
  CHECK(dsPanelDeferredCommitBegin(deferred, pending, engine));
  for (byte i = 0; i < 12 && deferred.status == DS_DEFER_COMMIT_RUNNING; ++i)
    dsPanelDeferredCommitService(deferred, 0, 32);
  CHECK_EQ(deferred.status, DS_DEFER_COMMIT_ERROR); CHECK(!virtualCv.ccRoutes[0].enabled);
  CHECK(dsPanelDeferredCommitCancel(deferred));
  CHECK(!dsSongCandidateIdle(engine));
  CHECK_EQ(dsAsyncEngineQuietAbortedClock(task, 100), DS_TIMELINE_DISPATCH_ERROR);
  if (trial) CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, 0, 5000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (byte i = 0; i < 20 && !bus.highEdgePending; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK(bus.highEdgePending); high = dsVirtualClockBusPoll(bus);
  if (trial) { CHECK_EQ(high, DS_VCLOCK_BUS_PENDING); CHECK(sink.pending); CHECK(!sink.high); }
  else { CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(sink.high); }
  CHECK(!dsTimelineRuntimeAbort(runtime)); CHECK(task.runtime.cancelled); CHECK(task.virtualClock == &bus);
  if (!trial) {
    CHECK_EQ(dsAsyncEngineQuietAbortedClock(task, 100), DS_TIMELINE_PENDING);
    CHECK(task.virtualClock == &bus); CHECK(bus.active);
    linn::drainMidi();
  }
  CHECK_EQ(dsAsyncEngineQuietAbortedClock(task, 100), DS_TIMELINE_ACCEPTED);
  CHECK(!task.virtualClock); CHECK(!task.runtime.timelineDependent); CHECK(!bus.active); CHECK(!sink.high);
  CHECK(dsTimelineRuntimeAbort(runtime)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  linn::drainMidi();
  const uint8_t expectedLow[] = {0xb1, 74, 127, 0xb1, 74, 0};
  const uint8_t expectedCancelled[] = {0x90, 60, 100};
  const uint8_t* expected = trial ? expectedCancelled : expectedLow;
  size_t count = trial ? sizeof(expectedCancelled) : sizeof(expectedLow);
  std::vector<uint8_t> out = host::serialOutput(); CHECK_EQ(out.size(), count);
  for (size_t i = 0; i < out.size() && i < count; ++i) CHECK_EQ(out[i], expected[i]);
  }
}

TEST(ds_async_engine_ordered_stop_quiets_clock_without_fault) {
  for (byte trial = 0; trial < 2; ++trial) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank virtualCv = {}; CHECK(dsVirtualCvBankInit(virtualCv, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualCv));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval pulses[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, pulses, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, task.runtime, clock, 0, 100));
  byte memory[8] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 1, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, virtualCv.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 74, 0, 127));
  if (!trial) CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsAsyncEngineAttachVirtualClock(task, bus));
  DsTimelineSource sources[] = {
    {&clock, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 1},
    {&deadline, dsVirtualDeadlinePeek, dsVirtualDeadlineCommit, 0, dsVirtualDeadlineRelease}
  };
  DsAsyncCrowTimelineTest action = {&engine, &runtime, &deadline, &virtualCv.buses[3], 0, 0, 0, 0};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsAsyncCrowTimelineAction, &action, 0));
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, 0, 5000), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
  for (byte i = 0; i < 20 && high == DS_VCLOCK_BUS_PENDING; ++i) high = dsVirtualClockBusPoll(bus);
  CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK_EQ(sink.high, trial == 0);
  CHECK_EQ(dsAsyncEngineQuietClockForStop(task, 100, false), DS_TIMELINE_DISPATCH_ERROR);
  if (!trial) {
    CHECK_EQ(dsAsyncEngineQuietClockForStop(task, 100, true), DS_TIMELINE_PENDING);
    CHECK(!dsTimelineRuntimeStop(runtime, timeline, true));
    linn::drainMidi();
  }
  CHECK_EQ(dsAsyncEngineQuietClockForStop(task, 100, true), DS_TIMELINE_ACCEPTED);
  CHECK(!task.virtualClock); CHECK(!task.runtime.timelineDependent); CHECK(!sink.high);
  CHECK(dsVirtualDeadlineAbort(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  timeline.last = 100; // The ordered stop was committed at this timestamp.
  CHECK(dsTimelineRuntimeStopForSurface(runtime, timeline, true));
  CHECK(!engine.runtime.fault); CHECK(!engine.runtime.notes.panic); CHECK(!task.runtime.cancelled);
  CHECK(engine.runtime.clock.started); CHECK_EQ(engine.runtime.clock.lastMicros, 100u);
  CHECK(dsAsyncEngineService(task, 100, 1, 16, 32)); CHECK(!engine.runtime.fault); CHECK(dsClockCcClose(sink));
  CHECK(dsAsyncEngineRelease(task)); CHECK(dsEngineDetachVirtualCv(engine));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0};
  size_t count = trial ? 0 : sizeof(expected);
  std::vector<uint8_t> out = host::serialOutput(); CHECK_EQ(out.size(), count);
  for (size_t i = 0; i < out.size() && i < count; ++i) CHECK_EQ(out[i], expected[i]);
  }
}

TEST(ds_virtual_bank_clear_fences_attached_clock_and_heap) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsAsyncEngineTest eventTest = {}; DsAsyncEngine task; dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsAsyncEngineTestInit(eventTest, engine), 4));
  DsPulseTimeInterval pulses[1] = {}; DsTimedClock clock = {};
  CHECK(dsTimedClockAttach(clock, engine.runtime.clock, pulses, 1, 1));
  DsTimelineRuntime runtime = {}; CHECK(dsTimelineRuntimeAttach(runtime, task.runtime, clock, 0, 100));
  byte memory[16] = {}; DsVirtualClockRamStore store = {}; DsStoreDevice device = {};
  CHECK(dsVirtualClockRamStoreInit(store, memory, sizeof(memory), device));
  DsVirtualClockQueue queue = {}; CHECK(dsVirtualClockQueueInit(queue, device, 0));
  DsVirtualClockBus bus = {}; DsVirtualDeadlineSource deadline = {};
  CHECK(dsVirtualDeadlineInit(deadline, queue, 1, dsVirtualClockBusLow, &bus));
  CHECK(dsVirtualClockBusInit(bus, bank.buses[3], deadline));
  DsClockCcSink sink = {}; CHECK(dsClockCcInit(sink, 2, 77, 0, 127)); CHECK(dsVirtualClockBusBindCc(bus, sink));
  CHECK(dsAsyncEngineAttachVirtualClock(task, bus));
  DsVirtualCvCcRoute route = {}; route.enabled = true; route.channel = 2; route.control = 74;
  route.minimum = 0; route.maximum = 655360; CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 0));
  DsVirtualBankClearTask clear = {};
  sink.control = 128; CHECK(!dsVirtualBankClearBegin(clear, bank, &bus, 0, true)); sink.control = 77;
  CHECK(dsVirtualBankClearBegin(clear, bank, &bus, 0, true));
  CHECK_EQ(dsVirtualClockBusAdvance(bus, 0), DS_VCLOCK_BUS_INVALID);
  CHECK_EQ(dsVirtualClockBusBeginHigh(bus, 0, 100), DS_VCLOCK_BUS_INVALID);
  CHECK_EQ(dsClockCcEmit(sink, 0, true, false), DS_TIMELINE_DISPATCH_ERROR);
  CHECK_EQ(dsVirtualClockBusQuietCc(bus, 0), DS_TIMELINE_DISPATCH_ERROR);
  CHECK(!dsAsyncEngineDetachVirtualClock(task));
  bool available = false; uint32_t root = 0; uint64_t token = 0;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, root), DS_VCLOCK_ROOT_BUSY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_INVALID);
  bool expired = false; CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, root), DS_VCLOCK_QUEUE_INVALID);
  DsVirtualClockQueueAsync operation = {};
  CHECK_EQ(dsVirtualClockAsyncSchedule(operation, queue, 0, 100), DS_VCLOCK_ASYNC_INVALID);
  CHECK_EQ(dsVirtualClockAsyncService(operation, queue, 0, true), DS_VCLOCK_ASYNC_INVALID);
  operation.queue = &queue;
  CHECK_EQ(dsVirtualClockAsyncPoll(operation, expired, root), DS_VCLOCK_ASYNC_INVALID);
  CHECK(!dsVirtualClockAsyncAbort(operation)); operation.queue = NULL;
  CHECK_EQ(dsVirtualDeadlinePeek(&deadline, root, token), DS_TIMELINE_SOURCE_BUSY);
  CHECK(!dsVirtualDeadlineAbort(deadline)); CHECK(!dsVirtualClockBusClose(bus));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualBankClearPoll(clear), DS_TIMELINE_PENDING);
  linn::drainMidi();
  for (int i = 0; i < 4 && clear.active; ++i) { dsVirtualBankClearPoll(clear); linn::drainMidi(); }
  CHECK(!clear.active); CHECK(!clear.fault); CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK_EQ(dsVirtualClockBusAdvance(bus, 0), DS_VCLOCK_BUS_READY);
  DsVirtualBankClearTask changed = {}; CHECK(dsVirtualBankClearBegin(changed, bank, &bus, 0, true));
  bus.deadline = NULL;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(dsVirtualBankClearPoll(changed), DS_TIMELINE_DISPATCH_ERROR); CHECK(changed.fault);
  CHECK(dsVirtualBankClearAbandon(changed, true, true)); bus.deadline = &deadline;
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 0));
  CHECK(dsVirtualBankClearBegin(clear, bank, &bus, 0, true));
  CHECK(dsMidiQueueCc(1, 70, 1)); CHECK_EQ(dsVirtualBankClearPoll(clear), DS_TIMELINE_PENDING);
  sink.control = 78;
  CHECK_EQ(dsVirtualBankClearPoll(clear), DS_TIMELINE_DISPATCH_ERROR); CHECK(clear.fault);
  CHECK(!dsVirtualBankClearAbandon(clear, true, false));
  CHECK_EQ(dsVirtualBankClearAbortPoll(clear, true), DS_TIMELINE_PENDING); linn::drainMidi(); host::clearSerialOutput();
  for (int i = 0; i < 8 && clear.active; ++i) { dsVirtualBankClearAbortPoll(clear, true); linn::drainMidi(); }
  CHECK(!clear.active); CHECK_EQ(bank.buses[0].voltage, 0);
  const uint8_t expected[] = {0xb1, 77, 0, 0xb1, 74, 0};
  const std::vector<uint8_t>& output = host::serialOutput(); CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  sink.control = 77; CHECK(dsVirtualCvBankSet(bank, 0, 0, 0));
  route.enabled = false; CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsAsyncEngineDetachVirtualClock(task)); CHECK(dsVirtualClockBusClose(bus)); CHECK(dsClockCcClose(sink));
  CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsTimelineRuntimeDetach(runtime)); CHECK(dsAsyncEngineRelease(task)); CHECK(dsEngineDetachVirtualCv(engine));
}
