volatile byte dsProbeGate;
DsEngine dsProbeEngine;
DsGridState dsProbeGrid;
DsPanelState dsProbePanel;
DsMode dsProbeMode;
DsWorkspaceTransfer dsProbeTransfer;
DsGeneratorSession dsProbeSession;
DsGeneratorSong dsProbeSong;
DsGeneratorEngineGuard dsProbeGuard;
DsGeneratorEvent dsProbeGeneratorEvent;
DsGeneratorRandom dsProbeRandom;
DsEventRunner dsProbeEvents;
DsChordRotation dsProbeRotation;
DsChordEditStore dsProbeChordStore;
DsEngineEventAdapter dsProbeEventAdapter;
DsAsyncEngine dsProbeAsyncEngine;
DsVirtualCvBank dsProbeVirtualCv;
DsMidiNotes dsProbeVirtualNotes;
static const uint16_t dsProbeDivs[] = {1,12,48,24,48,12,24,24,24,2};
static const byte dsProbeSwings[] = {50,50,50,50,50,50,50,50,50,50};

static DsLatticeAsyncResult dsProbeAsyncCallback(void*, DsLattice&, DsLatticePart,
                                                 bool, uint64_t, bool) {
  return dsProbeGate ? DS_LATTICE_ASYNC_READY : DS_LATTICE_ASYNC_PENDING;
}

static void dsProbeAsyncCancel(void*) { dsEventAsyncCancel(dsProbeAsyncEngine.events); }
static DsEventRead dsProbeEventRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

void dsFootprintProbe() {
  DsPanelEvent event;
  switch (dsProbeGate) {
    case 1:
      dsGeneratorRandomInit(dsProbeRandom, micros());
      dsEngineInit(dsProbeEngine, micros(), 120, dsProbeDivs, dsProbeSwings, dsGeneratorRandomDraw, &dsProbeRandom);
      dsModeInit(dsProbeMode);
      break;
    case 2:
      dsEngineService(dsProbeEngine, micros(), 1, 32);
      break;
    case 3:
      dsGridTouch(dsProbeGrid, dsProbeEngine, LINNMODEL, sensorCol, sensorRow, true);
      dsGridPaint(dsProbeGrid, dsProbeEngine, LINNMODEL);
      dsPanelTouch(dsProbePanel, LINNMODEL, sensorCol, sensorRow, true, event);
      break;
    case 4:
      dsGeneratorSessionBegin(dsProbeSession, dsProbeSong, DS_GEN_FULL, 4096);
      dsGeneratorEngineGuardInit(dsProbeEngine, dsProbeSession, dsProbeGuard);
      break;
    case 5:
      dsGeneratorSessionService(dsProbeSession, dsGeneratorRandomDraw, &dsProbeRandom, 2);
      dsGeneratorEngineApply(dsProbeEngine, dsProbeSong, dsProbeSession, dsProbeGuard, micros(), 32);
      break;
    case 6:
      dsEventRunStep(&dsProbeEvents, dsProbeEngine, 1, 1, 1);
      break;
    case 7:
      dsHarmonizerMidi(dsProbeEngine.cvHarmonizer.config, dsProbeEngine.harmony, dsProbeEngine.runtime.notes, 0x90, sensorCol, sensorRow);
      break;
    case 8:
      dsSeqSyncTransforms(dsProbeEngine.tracks[0].sequence, dsProbeEngine.tracks[0].transforms, 0, sensorCol, sensorRow, 0);
      break;
    case 9:
      dsModeRequestEnter(dsProbeMode, LINNMODEL, true);
      dsModeBeginOrdinaryCleanup(dsProbeMode, true);
      dsModeServiceOrdinaryCleanup(dsProbeMode, 32);
      dsModeActivate(dsProbeMode, true, dsProbeEngine, dsProbeGrid, dsProbePanel);
      dsModeAttachAsyncEngine(dsProbeMode, dsProbeAsyncEngine);
      break;
    case 10:
      dsModeRequestExit(dsProbeMode);
      dsModeServiceExit(dsProbeMode, 64);
      break;
    case 11:
      dsChordRotationInit(dsProbeRotation);
      dsChordRotationBegin(dsProbeRotation, dsProbeEngine.chord, 0, sensorCol, true, dsProbeChordStore);
      break;
    case 12:
      dsChordRotationService(dsProbeRotation, dsProbeEngine.chord);
      dsChordRotationCancel(dsProbeRotation);
      break;
    case 13:
      dsParamEventInit(dsProbeEventAdapter.parameter.task);
      dsParamEventBegin(dsProbeEventAdapter.parameter.task, dsProbeEventAdapter.parameter.ops, 0, DS_PARAM_INCREMENT,
                        DS_PARAM_LIMIT_WRAP, false, sensorCol, 0, 100);
      break;
    case 14:
      dsParamEventService(dsProbeEventAdapter.parameter.task, 1);
      dsParamEventCancel(dsProbeEventAdapter.parameter.task);
      break;
    case 15:
      dsEventAsyncInit(dsProbeAsyncEngine.events);
      dsEventAsyncBegin(dsProbeAsyncEngine.events, dsProbeAsyncEngine.eventOps, 1, 1, 1);
      break;
    case 16:
      dsEventAsyncService(dsProbeAsyncEngine.events, dsProbeEngine, 1);
      dsEventAsyncCancel(dsProbeAsyncEngine.events);
      break;
    case 17: {
      DsEventRecord event = {};
      event.value = sensorCol;
      dsEventParamBegin(dsProbeEventAdapter.parameter, event);
      dsEventParamPoll(dsProbeEventAdapter.parameter);
      dsEventParamCancel(dsProbeEventAdapter.parameter);
      break;
    }
    case 18:
      dsAsyncRuntimeInit(dsProbeAsyncEngine.runtime, dsProbeEngine.runtime, dsProbeAsyncCallback,
                         dsProbeAsyncCancel, NULL);
      break;
    case 19:
      dsAsyncRuntimeService(dsProbeAsyncEngine.runtime, micros(), 1, 8, 32);
      break;
    case 20:
      dsAsyncRuntimeAbort(dsProbeAsyncEngine.runtime);
      break;
    case 21:
      dsAsyncEngineInitState(dsProbeAsyncEngine);
      dsAsyncEngineInit(dsProbeAsyncEngine, dsProbeEngine, dsProbeAsyncEngine.eventOps, 8);
      dsAsyncEngineSetArranger(dsProbeAsyncEngine, true);
      break;
    case 22:
      dsAsyncEngineService(dsProbeAsyncEngine, micros(), 1, 8, 32);
      break;
    case 23:
      dsAsyncEngineRelease(dsProbeAsyncEngine);
      break;
    case 24: {
      dsProbeEventAdapter.parameter.ops = dsEngineParamOperations(dsProbeEngine);
      double value = 0;
      byte draw = 0;
      dsProbeEventAdapter.parameter.ops.get(dsProbeEventAdapter.parameter.ops.context, DS_TARGET_SEQ_GRID_1, false, value);
      dsProbeEventAdapter.parameter.ops.set(dsProbeEventAdapter.parameter.ops.context, DS_TARGET_SEQ_GRID_1, false, sensorCol);
      dsProbeEventAdapter.parameter.ops.delta(dsProbeEventAdapter.parameter.ops.context, DS_TARGET_SEQ_GRID_1, 1);
      dsProbeEventAdapter.parameter.ops.draw(dsProbeEventAdapter.parameter.ops.context, 2, draw);
      break;
    }
    case 25:
      dsEngineEventAdapterInitState(dsProbeEventAdapter);
      dsEngineEventAdapterInit(dsProbeEventAdapter, dsProbeEngine, dsProbeEventRead, NULL);
      dsGeneratorEventInitState(dsProbeGeneratorEvent);
      dsEngineEventBindGenerator(dsProbeEventAdapter, dsProbeGeneratorEvent, dsProbeSong, dsProbeSession, 4096, 32);
      dsProbeAsyncEngine.eventOps = dsEngineEventOperations(dsProbeEventAdapter);
      break;
    case 26:
      dsWorkspaceTransferInit(dsProbeTransfer);
      dsWorkspaceBeginTakeover(dsProbeTransfer, dsProbeMode, true);
      dsWorkspaceServiceTakeover(dsProbeTransfer, 64);
      dsWorkspaceActivate(dsProbeTransfer, dsProbeMode);
      break;
    case 27:
      dsWorkspaceCancelTakeover(dsProbeTransfer, dsProbeMode);
      dsWorkspaceBeginRestore(dsProbeTransfer, dsProbeMode, true, true);
      dsWorkspaceServiceRestore(dsProbeTransfer, 64);
      dsWorkspaceFinishExit(dsProbeTransfer, dsProbeMode);
      break;
    case 28:
      dsPanelInit(dsProbePanel);
      dsPanelSelectPage(dsProbePanel, dsProbeGrid, sensorCol % DS_PAGE_COUNT);
      event.key = DS_PANEL_NEXT; event.column = 23; event.down = true; event.valid = true;
      dsPanelHandleEvent(dsProbePanel, dsProbeGrid, dsProbeEngine, LINNMODEL, event);
      dsPanelEditDelta(dsProbePanel, dsProbeEngine, sensorRow);
      dsPanelEditStrip(dsProbePanel, dsProbeEngine, 1, sensorCol, 32);
      dsPanelPaintControls(dsProbePanel, dsProbeGrid, dsProbeEngine, LINNMODEL);
      break;
    case 29: {
      DsPanelReadout readout;
      dsPanelDescribe(dsProbePanel, dsProbeEngine, readout);
      dsPanelPaintReadout(dsProbePanel, dsProbeEngine, LINNMODEL);
      dsPanelPaintGridTimed(dsProbePanel, dsProbeGrid, dsProbeEngine, LINNMODEL, millis());
      dsPanelGridTouch(dsProbePanel, dsProbeGrid, dsProbeEngine, LINNMODEL, sensorCol, sensorRow, true);
      break;
    }
    case 30:
      dsSurfaceBind(dsProbeMode);
      dsSurfaceService(millis());
      dsSurfaceUnbind(dsProbeMode);
      break;
    case 31:
      dsVirtualCvBankInit(dsProbeVirtualCv, micros());
      dsVirtualCvPlayerOn(dsProbeVirtualCv, 1, sensorCol, sensorRow, micros());
      dsVirtualCvBankService(dsProbeVirtualCv, micros());
      dsVirtualCvPlayerOff(dsProbeVirtualCv, 1, micros());
      dsVirtualCvBankTrigger(dsProbeVirtualCv, 1, micros());
      dsVirtualCvBankSet(dsProbeVirtualCv, 1, 0, micros());
      dsVirtualCvBusStepped(dsProbeVirtualCv.buses[0], 1);
      dsVirtualCvBusGate(dsProbeVirtualCv.buses[0], true);
      dsVirtualCvBankSetCcRoute(dsProbeVirtualCv, 0, dsProbeVirtualCv.ccRoutes[0]);
      dsVirtualCvBankServiceCc(dsProbeVirtualCv, micros());
      dsMidiNotesInit(dsProbeVirtualNotes);
      dsVirtualCvNoteRequest(dsProbeVirtualNotes, dsProbeVirtualCv, 1, sensorCol, 100, 10, 0, micros());
      dsMidiAgeNotes(dsProbeVirtualNotes);
      dsVirtualCvNotesService(dsProbeVirtualNotes, dsProbeVirtualCv, 32, micros());
      break;
    case 32: {
      double value;
      dsVirtualCvEventGet(dsProbeVirtualCv, 124, value);
      dsVirtualCvEventSet(dsProbeVirtualCv, 124, value, micros());
      dsVirtualCvEventTrigger(dsProbeVirtualCv, 123, micros());
      break;
    }
    case 33:
      dsProbeEngine.runtime.lattice.enabled = false;
      dsEngineAttachVirtualCv(dsProbeEngine, dsProbeVirtualCv);
      dsMidiNotesInit(dsProbeVirtualNotes);
      dsEngineAttachVirtualNotes(dsProbeEngine, dsProbeVirtualNotes);
      dsEngineParamSet(&dsProbeEngine, 124, false, 1);
      dsEngineParamTrigger(dsProbeEngine, 123);
      dsEngineService(dsProbeEngine, micros(), 1, 32);
      dsEngineDetachVirtualCv(dsProbeEngine);
      break;
  }
}
