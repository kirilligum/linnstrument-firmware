/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
TEST(ds_ordered_stop_cleans_audition_notes_while_stopped) {
  linn::reset();
  DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 1, touches, 2, 1, 1));
  CHECK(dsSurfaceRequestStop()); CHECK(!owner.queue.stopPending);
  DsEngine& engine = *mode.engine;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 1536, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  host::advanceMicros(1000); CHECK(dsSurfaceRequestStop());
  bool queued = owner.queue.stopPending; CHECK(queued);
  if (queued) {
    for (int tick = 0; tick < 200 && (owner.queue.stopPending || dsSurfacePlayback != DS_SURFACE_STOPPED ||
         engine.runtime.notes.activeCount) && !owner.fault; ++tick) {
      host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
      uint32_t horizon = owner.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
      for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
        result = dsSurfaceOrderedOwnerService(owner, horizon, true); if (!midiQueueIsEmpty()) linn::drainMidi();
      }
    }
    CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!owner.queue.stopPending);
    CHECK_EQ(engine.runtime.notes.activeCount, 0);
    linn::drainMidi(); const byte expected[] = {0x90,60,100,0x80,60,0};
    const std::vector<byte>& output = host::serialOutput(); CHECK_EQ(output.size(), sizeof(expected));
    for (size_t i=0; i<output.size() && i<sizeof(expected); ++i) CHECK_EQ(output[i],expected[i]);
  }
  if (!dsSurfaceOrderedOwnerClose(owner) && owner.active) {
    if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i=0; i<200 && (result==DS_TIMELINE_MORE || result==DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}

TEST(ds_stopped_output_detection_includes_virtual_bus_and_cc) {
  linn::reset(); DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsMode mode = {}; mode.engine = &engine; CHECK(!dsSurfaceStoppedOutputsPending(mode));
  bank.buses[0].voltage = 65536; CHECK(dsSurfaceStoppedOutputsPending(mode)); bank.buses[0].voltage = 0;
  bank.ccRoutes[0].enabled = true; bank.ccRoutes[0].sent = true; bank.ccRoutes[0].lastValue = 127;
  CHECK(dsSurfaceStoppedOutputsPending(mode)); bank.ccRoutes[0].lastValue = 0;
  CHECK(!dsSurfaceStoppedOutputsPending(mode));
  bank.ccRoutes[0].enabled = false; CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_ordered_exit_cleans_audition_notes_while_stopped) {
  linn::reset(); DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
  DsAsyncEngineTest events = {}; DsAsyncEngine async; dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, *mode.engine, dsAsyncEngineTestInit(events, *mode.engine), 4));
  CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
  DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
  CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 1, touches, 2, 1, 1));
  DsEngine& engine = *mode.engine;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 1536, 0), DS_MIDI_ACCEPTED);
  DsModeOwner modeOwner = {}; modeOwner.installed = true; modeOwner.status = DS_OWNER_ACTIVE; modeOwner.mode = &mode;
  DsOrderedExit task = {}; host::advanceMicros(1000);
  CHECK(dsOrderedExitBegin(task, modeOwner, owner)); CHECK(owner.queue.stopPending);
  for (int tick=0; tick<200 && !task.detached && task.status==DS_ORDERED_EXIT_WAIT; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    dsOrderedExitService(task, owner.capture.scannerWatermark, 64, true, true);
    if (!midiQueueIsEmpty()) linn::drainMidi();
  }
  CHECK(task.detached); CHECK(!owner.active); CHECK_EQ(engine.runtime.notes.activeCount, 0);
  linn::drainMidi(); const byte expected[] = {0x90,60,100,0x80,60,0};
  const std::vector<byte>& output=host::serialOutput(); CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i=0; i<output.size() && i<sizeof(expected); ++i) CHECK_EQ(output[i],expected[i]);
  if (owner.active) {
    if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
    DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i=0; i<200 && (result==DS_TIMELINE_MORE || result==DS_TIMELINE_WAIT); ++i) {
      result=dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
    }
    CHECK_EQ(result, DS_TIMELINE_READY);
  }
  dsSurfaceTestFinish(mode, transfer);
}
