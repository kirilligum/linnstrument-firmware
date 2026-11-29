/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
TEST(ds_ordered_stop_while_stopped_quiets_virtual_bus_and_cc) {
  for (byte usePulse = 0; usePulse < 2; ++usePulse) {
    linn::reset(); DsMode mode; DsWorkspaceTransfer transfer; DsTestRandom random = {};
    dsTransferActivate(mode, transfer, random); mode.engine->runtime.lattice.enabled = false;
    DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0)); CHECK(dsEngineAttachVirtualCv(*mode.engine, bank));
    DsVirtualCvCcRoute route = bank.ccRoutes[0]; route.enabled = true; route.channel = 2; route.control = 74;
    CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
    DsAsyncEngineTest events = {}; DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, *mode.engine, dsAsyncEngineTestRead, &events));
    DsAsyncEngine async; dsAsyncEngineInitState(async);
    CHECK(dsAsyncEngineInit(async, *mode.engine, dsEngineEventOperations(adapter), 4));
    CHECK(dsModeAttachAsyncEngine(mode, async)); CHECK(dsSurfaceBind(mode));
    DsSurfaceOrderedOwner owner = {}; DsPulseTimeInterval clocks[1] = {}; DsTouchEvent touches[2] = {};
    CHECK(dsSurfaceOrderedOwnerAttach(owner, mode, clocks, 1, touches, 2, 1, 1));
    DsVirtualPulseSource pulse = {};
    if (usePulse) {
      CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(owner, pulse, adapter, true));
      CHECK_EQ(dsVirtualPulseTrigger(pulse, 0, owner.timeline.last, false), DS_TIMELINE_ACCEPTED);
      bank.buses[0].pulseDuration = 1000000000u; // Keep it high until the stop owns cleanup.
    } else {
      dsVirtualCvBusSet(bank.buses[0], 655360); bank.ccRoutes[0].sent = true; bank.ccRoutes[0].lastValue = 127;
    }
    CHECK_EQ(bank.buses[0].voltage, 655360); linn::drainMidi(); host::clearSerialOutput();
    host::advanceMicros(1000); CHECK(dsSurfaceRequestStop()); CHECK(owner.queue.stopPending);
    bool pulseClearObserved = false;
    for (int tick=0; tick<200 && (owner.queue.stopPending || owner.endStage || dsSurfacePlayback != DS_SURFACE_STOPPED) && !owner.fault; ++tick) {
      host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
      uint32_t horizon=owner.capture.scannerWatermark; DsTimelineResult result=DS_TIMELINE_MORE;
      for (int i=0; i<100 && (result==DS_TIMELINE_MORE || result==DS_TIMELINE_WAIT); ++i) {
        result=dsSurfaceOrderedOwnerService(owner, horizon, true);
        if (owner.endClear.active) pulseClearObserved = true;
        if (!midiQueueIsEmpty()) linn::drainMidi();
      }
    }
    CHECK(!owner.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!owner.queue.stopPending);
    if (usePulse) CHECK(pulseClearObserved);
    CHECK_EQ(bank.buses[0].voltage, 0); CHECK(!bank.buses[0].pulseActive);
    CHECK(bank.ccRoutes[0].sent); CHECK_EQ(bank.ccRoutes[0].lastValue, 0);
    linn::drainMidi(); const std::vector<byte>& output=host::serialOutput();
    bool low=false; for (size_t i=0; i+2<output.size(); ++i) if (output[i]==0xb1 && output[i+1]==74 && output[i+2]==0) low=true;
    CHECK(low);
    bool closed=!owner.fault && dsSurfaceOrderedOwnerClose(owner); CHECK(closed);
    if (!closed && owner.active) {
      if (!owner.fault) dsSurfaceOrderedOwnerFault(owner);
      DsTimelineResult result=DS_TIMELINE_MORE;
      for (int i=0; i<200 && (result==DS_TIMELINE_MORE || result==DS_TIMELINE_WAIT); ++i) {
        result=dsSurfaceOrderedOwnerAbort(owner, true); if (!midiQueueIsEmpty()) linn::drainMidi();
      }
      CHECK_EQ(result, DS_TIMELINE_READY);
    }
    dsSurfaceTestFinish(mode, transfer);
  }
}
