/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

struct DsStockProduct {
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsStockLibrary library;
  DsStockFileSurface files;
  DsStockSongRecords records;
  double internalTempo;
  uint32_t midiSeek;
};
static DsStockProduct dsStockProduct = {};

static bool dsStockModeAvailable(void* context) {
  const DsStockProduct& product = *(DsStockProduct*)context;
  if (operatingMode != modePerformance || Device.serialMode || userFirmwareActive || controlModeActive) return false;
  if (product.mode.phase == DS_MODE_ACTIVE) return dsSurfaceMode == &product.mode;
  return product.mode.phase == DS_MODE_INACTIVE && dsOrdinaryMappingsAvailable();
}

static bool dsStockModeRequest(void* context) {
  DsStockProduct& product = *(DsStockProduct*)context;
  return product.mode.phase == DS_MODE_ACTIVE ? dsStockFileRequestExit(product.files, false) :
    dsModeRequestEnter(product.mode, LINNMODEL, true);
}

bool dsStockProductBoot() {
  if (LINNMODEL != 200 || operatingMode != modePerformance || dsModeSelector.context || !dsOrdinaryMappingsAvailable())
    return false;
  DsStockProduct& product = dsStockProduct;
  memset(&product, 0, sizeof(product));
  dsModeInit(product.mode);
  return dsWorkspaceTransferInit(product.transfer) &&
    dsStockLibraryOpen(product.library, DS_STOCK_PRODUCT_CAPACITY) == DS_STOCK_LIBRARY_READY &&
    dsModeSelectorInstall(&product, dsStockModeAvailable, dsStockModeRequest);
}

bool dsStockProductTransitioning() {
  return dsModeSelector.context == &dsStockProduct &&
    dsStockProduct.mode.phase != DS_MODE_INACTIVE && dsStockProduct.mode.phase != DS_MODE_ACTIVE;
}

static DsCustomChordStatus dsStockProductChord(void* context, byte scale, byte pattern, byte degree,
                                                byte step, uint32_t& intervals) {
  byte name;
  return dsStockSongReadChord(*(DsStockSongRecords*)context, scale, pattern, degree, step, name, intervals);
}

static bool dsStockProductPrepare(DsStockProduct& product) {
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  product.records = {workspace.stockEvents, workspace.stockChords, {}, DS_STOCK_PRODUCT_CAPACITY};
  if (!dsWorkspaceSeedCandidate(dsStockSongReadEvent, &product.records, micros(), 120,
                                DS_DEFAULT_DIVISIONS, DS_DEFAULT_SWINGS, 1, 4096, 32)) return false;
  DsEngine& engine = workspace.engine;
  engine.chordLookup = dsStockProductChord;
  engine.chordLookupContext = &product.records;
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  if (!dsStockLibraryGlobals(product.library, preferences, masks) ||
      (masks.bytes && !dsMaskBankDecode(engine, masks.bytes, masks.length))) return false;
  product.files.file = {};
  DsStockFileSurface& files = product.files;
  byte slot = preferences.startup == DS_STOCK_STARTUP_TEMPLATE ? DS_STOCK_TEMPLATE_SLOT :
    preferences.startup == DS_STOCK_STARTUP_LAST ? preferences.lastSlot : DS_STOCK_NO_EXTENT;
  if (files.newSong) {
    slot = DS_STOCK_NO_EXTENT;
    files.newSong = false;
  }
  DsSongSettingsImage& image = dsStockFileBeginImage(files);
  if (slot < DS_STOCK_LIBRARY_SLOTS) {
    if (!dsStockLibraryLoadBegin(product.library, files.file, slot, engine, image)) return false;
    if (product.library.busy) return true;
  }
  return dsStockLibraryCaptureBegin(product.library, files.file, DS_STOCK_NO_EXTENT,
    engine, product.records, image, files.scratch);
}

static void dsStockProductEnter(DsStockProduct& product) {
  DsMode& mode = product.mode;
  DsWorkspaceTransfer& transfer = product.transfer;
  if (mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_IDLE) {
    if (!dsModeBeginOrdinaryCleanup(mode, true)) dsModeCancelEntry(mode);
    return;
  }
  if (mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE || mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE) {
    dsModeServiceOrdinaryCleanup(mode, 64);
    return;
  }
  if (transfer.phase == DS_TRANSFER_IDLE) {
    if (dsMidiOutputDrained()) dsWorkspaceBeginTakeover(transfer, mode, true);
    return;
  }
  if (transfer.phase == DS_TRANSFER_INITIALIZING) {
    dsWorkspaceServiceTakeover(transfer, 512);
    return;
  }
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (!workspace.engine.randomDraw && !dsStockProductPrepare(product)) {
    dsWorkspaceCancelTakeover(transfer, mode);
    return;
  }
  DsStockFileSurface& files = product.files;
  if (product.library.busy) {
    dsStockFileService(files.file, workspace.engine, product.records, files.image, files.scratch);
    return;
  }
  if (files.file.status != DS_STOCK_FILE_IDLE && files.file.status != DS_STOCK_FILE_EMPTY &&
      files.file.status != DS_STOCK_FILE_DONE) {
    dsWorkspaceCancelTakeover(transfer, mode);
    return;
  }
  if (!dsWorkspaceActivateEngine(transfer, mode, dsEngineEventOperations(workspace.eventAdapter), 4)) {
    if (mode.phase == DS_MODE_ENTERING) dsWorkspaceCancelTakeover(transfer, mode);
    return;
  }
  dsMidiOrderAttach(workspace.stockNoteOrder, workspace.engine.runtime.notes, workspace.virtualNotes, workspace.virtualCv);
  files.savedCrc = files.file.reader.bytes ? files.file.reader.cursor.crc : files.file.writer.cursor.crc;
  if (!dsStockFileSurfaceAttach(files, mode, product.library, product.records)) {
    dsModeRequestExit(mode);
    return;
  }
  workspace.deferredPanel.pending.values = files.deferredValues;
  dsModeBindDeferredPanel(mode, workspace.deferredPanel);
  dsMidiTransportQueueInit(mode.midiInputQueue);
  mode.midiInputSelected = true;
  midiClockStatus = midiClockOff;
  lastMidiClockTime = 0;
  receivedSongPositionPointer = false;
}

static void dsStockMidiStop(DsMode& mode) {
  mode.engine->transportSeeking = false;
  dsMidiClockInputStop(mode.midiInputClock);
  if (dsSurfacePlayback != DS_SURFACE_STOPPING) {
    mode.midiStopPending = mode.midiTransportActive;
    dsSurfaceBeginStop(mode);
  }
}

static bool dsStockMidiClockLost(DsMode& mode, uint32_t now) {
  if (dsAsyncEngineResolveMidiClockLoss(*mode.asyncEngine, now) != DS_ASYNC_MIDI_CLOCK_LOST) return false;
  dsDiagnosticsSyncLost();
  mode.engine->transportSeeking = false;
  mode.asyncEngine->runtime.midiRestartRequired = true;
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  dsSurfaceDirty = true;
  return true;
}

static DsMidiTransportDispatch dsStockMidiCommand(DsStockProduct& product, const DsMidiTransportEvent& event) {
  DsMode& mode = product.mode;
  DsEngine& engine = *mode.engine;
  DsAsyncEngine& async = *mode.asyncEngine;
  if (event.kind == DS_MIDI_INPUT_CLOCK) {
    if (!async.runtime.midiClock || dsMidiClockInputEdge(mode.midiInputClock, event.timestamp))
      return DS_MIDI_TRANSPORT_ACCEPTED;
    return DS_MIDI_TRANSPORT_ERROR;
  }
  if (event.kind == DS_MIDI_INPUT_STOP) {
    dsStockMidiStop(mode);
    return DS_MIDI_TRANSPORT_ACCEPTED;
  }
  if (event.kind == DS_MIDI_INPUT_NOTE) {
    if (dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED || dsSurfacePlayback == DS_SURFACE_STOPPING ||
        (!async.runtime.midiClock && (int32_t)(event.timestamp - engine.runtime.clock.lastMicros) < 0))
      return DS_MIDI_TRANSPORT_ACCEPTED;
    byte nextTone;
    if (engine.cvPending.active || (engine.chord.pendingCount &&
        (!engine.chord.strum.active || dsStrumNext(engine.chord.strum, event.timestamp, nextTone))))
      return DS_MIDI_TRANSPORT_BUSY;
    for (const DsEngineTrack& track : engine.tracks)
      if (track.pending.count) return DS_MIDI_TRANSPORT_BUSY;
    return dsEngineMidiInput(engine, event.data >> 7, event.data & 127) ?
      DS_MIDI_TRANSPORT_ACCEPTED : DS_MIDI_TRANSPORT_ERROR;
  }
  if (dsSurfacePlayback == DS_SURFACE_STOPPED && !async.runtime.midiClock && !dsSurfaceEndPreview(mode, micros()))
    return DS_MIDI_TRANSPORT_BUSY;
  if (dsSurfacePlayback != DS_SURFACE_STOPPED || async.runtime.midiClock ||
      !dsSongStateQuiescent(engine, false, true) || !dsAsyncEngineClockQuiescent(async)) {
    dsStockMidiStop(mode);
    return DS_MIDI_TRANSPORT_BUSY;
  }
  if (!dsMidiOutputDrained()) return DS_MIDI_TRANSPORT_BUSY;
  const bool locate = event.kind == DS_MIDI_INPUT_SPP;
  if (locate) {
    if (!dsMidiTransportSppTicks(event.data, product.midiSeek)) return DS_MIDI_TRANSPORT_ERROR;
    if (product.midiSeek && product.midiSeek == engine.runtime.lattice.transport) return DS_MIDI_TRANSPORT_ACCEPTED;
  }
  if (event.kind != DS_MIDI_INPUT_CONTINUE) {
    DsParamCall reset = dsSurfaceResetTransport(mode);
    if (reset != DS_PARAM_READY) return reset == DS_PARAM_BUSY ? DS_MIDI_TRANSPORT_BUSY : DS_MIDI_TRANSPORT_ERROR;
  }
  product.internalTempo = engine.runtime.clock.tempo;
  dsSurfaceRebaseStoppedClock(engine, event.timestamp);
  if (!dsMidiClockInputStart(mode.midiInputClock, event.timestamp, 32) ||
      !dsAsyncEngineAttachMidiClock(async, mode.midiInputClock) ||
      !dsSurfaceStartNow(mode, event.timestamp)) return DS_MIDI_TRANSPORT_ERROR;
  async.runtime.midiRestartRequired = false;
  if (locate) {
    engine.transportSeeking = true;
    dsSurfacePlayback = DS_SURFACE_STOPPED;
  }
  return DS_MIDI_TRANSPORT_ACCEPTED;
}

static bool dsStockMidiSeekService(DsStockProduct& product, uint32_t now,
                                  const DsMidiTransportEvent& event, uint64_t token) {
  DsMode& mode = product.mode;
  DsEngine& engine = *mode.engine;
  DsAsyncEngine& async = *mode.asyncEngine;
  DsMidiClockInput& clock = mode.midiInputClock;
  const bool resuming = async.runtime.continuation.active;
  if (!resuming) {
    if (mode.panel->songExit || dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED || engine.arrangementEnded ||
        (token && (event.kind == DS_MIDI_INPUT_START || event.kind == DS_MIDI_INPUT_SPP))) {
      dsStockMidiStop(mode);
      return true;
    }
    const bool running = dsSurfacePlayback == DS_SURFACE_PLAYING;
    if (running) {
      const uint32_t horizon = token ? event.timestamp : now;
      const bool ready = token && event.kind == DS_MIDI_INPUT_CLOCK ?
        dsMidiClockInputEdge(clock, horizon) : dsMidiClockInputService(clock, horizon);
      if (!ready) return clock.status == DS_MIDI_CLOCK_INPUT_LOST && dsStockMidiClockLost(mode, now);
    }
    product.midiSeek += dsMidiClockInputTake(clock, 32);
    if (token) {
      if (event.kind == DS_MIDI_INPUT_STOP || (event.kind == DS_MIDI_INPUT_CONTINUE && !running)) {
        dsMidiClockInputStart(clock, event.timestamp, 32);
        dsSurfacePlayback = event.kind == DS_MIDI_INPUT_STOP ? DS_SURFACE_STOPPED : DS_SURFACE_PLAYING;
      }
      if (!dsMidiTransportQueueCommit(mode.midiInputQueue, token)) return false;
    }
  }
  const uint32_t remaining = product.midiSeek - (uint32_t)engine.runtime.lattice.transport;
  if (!remaining) {
    if (dsSurfacePlayback == DS_SURFACE_STOPPED) dsStockMidiStop(mode);
    else engine.transportSeeking = false;
    dsSurfaceDirty = true;
    return true;
  }
  // Silent replay shares the musical dispatch while the MIDI source keeps real edge timing.
  const byte maxPulses = resuming ? 1 : 4;
  const byte budget = remaining < maxPulses ? remaining : maxPulses;
  return dsAsyncEngineServiceMidiClock(async, engine.serviceMicros, budget, 24, budget) == DS_ASYNC_MIDI_CLOCK_READY;
}

bool dsStockCaptureTouch(const DsTouchEvent& touch) {
  DsMode& mode = dsStockProduct.mode;
  if (dsSurfaceMode != &mode || dsSurfacePlayback == DS_SURFACE_FAULT) return false;
  if (touch.column > 16 && touch.row > 3 && !dsPanelDashboardPad(touch.column, touch.row)) return true;
  DsMidiTransportQueue& queue = mode.midiInputQueue;
  byte kind = DS_INPUT_TOUCH_DOWN + touch.kind - DS_TOUCH_DOWN;
  byte cell = (touch.column << 3) | touch.row;
  if (!dsMidiTransportQueuePush(queue, kind, touch.x, touch.micros, cell, touch.millis))
    dsModeMidiInputFault(mode);
  return true;
}

static void dsStockConsumeInput(DsMode& mode, const DsMidiTransportEvent& event, uint64_t token) {
  if (!dsMidiTransportQueueCommit(mode.midiInputQueue, token)) {
    dsModeMidiInputFault(mode);
    return;
  }
  if (event.kind < DS_INPUT_TOUCH_DOWN) return;
  const DsTouchEvent touch = {event.timestamp, event.touchMillis, event.data,
    (byte)(event.cell >> 3), (byte)(event.cell & 7), (byte)(event.kind - DS_INPUT_TOUCH_DOWN + DS_TOUCH_DOWN)};
  dsSurfaceDispatchTouch(touch);
}

static void dsStockMidiClockService(DsStockProduct& product) {
  DsMode& mode = product.mode;
  if (!dsSurfaceActive() || !mode.midiInputSelected || Device.serialMode || dsSurfacePlayback == DS_SURFACE_FAULT) return;
  DsAsyncEngine& async = *mode.asyncEngine;
  DsAsyncRuntime& runtime = async.runtime;
  DsEngine& engine = *mode.engine;
  if (!mode.midiInputQueue.count && !engine.midiPendingCount && !runtime.midiClock && !runtime.midiSyncLost) return;
  uint32_t now = micros();
  if (runtime.midiSyncLost) {
    if (!dsAsyncEngineClearMidiClockLoss(async, now)) return;
    dsMidiClockInputStop(mode.midiInputClock);
    dsInternalClockStart(mode.engine->runtime.clock, now, product.internalTempo);
  }
  if (runtime.midiClock && runtime.midiClock->status == DS_MIDI_CLOCK_INPUT_STOPPED) {
    if (dsSurfacePlayback == DS_SURFACE_STOPPED && dsMidiOutputDrained() && dsAsyncEngineDetachMidiClock(async, now))
      dsInternalClockStart(mode.engine->runtime.clock, now, product.internalTempo);
    return;
  }
  if (engine.midiPendingCount && dsSurfacePlayback != DS_SURFACE_STOP_REQUESTED) {
    const DsHarmonizerResult result = dsEngineFlushMidiInput(engine);
    if (result == DS_HARM_INVALID) dsModeMidiInputFault(mode);
    return;
  }

  DsMidiTransportEvent event;
  uint64_t token;
  bool queued = dsMidiTransportQueuePeek(mode.midiInputQueue, event, token);
  if (queued && (int32_t)(now - event.timestamp) < 0) queued = false;
  const bool touch = queued && event.kind >= DS_INPUT_TOUCH_DOWN;
  if (dsStockFileSongLocked(mode) || (queued && (touch ? engine.transportSeeking : mode.panel->songExit))) {
    if (queued) dsStockConsumeInput(mode, event, token);
    return;
  }
  if (engine.transportSeeking) {
    if (!dsStockMidiSeekService(product, now, event, queued ? token : 0)) dsModeMidiInputFault(mode);
    return;
  }
  if (runtime.midiClock) {
    if (!runtime.continuation.active && (dsSurfacePlayback == DS_SURFACE_STOP_REQUESTED ||
        dsSurfacePlayback == DS_SURFACE_STOPPING || mode.engine->arrangementEnded)) {
      dsStockMidiStop(mode);
      return;
    }
    if (!queued && !runtime.continuation.active && !runtime.midiClock->pending &&
        (uint32_t)(now - mode.engine->serviceMicros) < 1000) return;
    uint32_t horizon = queued ? event.timestamp : now;
    DsAsyncMidiClockResult result = dsAsyncEngineServiceMidiClock(async, horizon, 1, 16);
    if (result == DS_ASYNC_MIDI_CLOCK_LOST) {
      if (!dsStockMidiClockLost(mode, now)) dsModeMidiInputFault(mode);
      return;
    }
    if (result != DS_ASYNC_MIDI_CLOCK_READY) {
      dsModeMidiInputFault(mode);
      return;
    }
    if (runtime.continuation.active || runtime.midiClock->pending) return;
  }
  else if (queued && (runtime.continuation.active || event.kind >= DS_MIDI_INPUT_NOTE) &&
           dsSurfacePlayback != DS_SURFACE_STOP_REQUESTED && dsSurfacePlayback != DS_SURFACE_STOPPING) {
    const uint32_t horizon = (int32_t)(event.timestamp - engine.runtime.clock.lastMicros) < 0 ?
      engine.runtime.clock.lastMicros : event.timestamp;
    if (!dsSurfaceServiceEngine(mode, horizon)) {
      dsModeMidiInputFault(mode);
      return;
    }
    if (runtime.continuation.active || engine.runtime.clock.phase >= DS_CLOCK_QUANTUM) return;
  }
  if (!queued || runtime.continuation.active) return;
  if (touch) { dsStockConsumeInput(mode, event, token); return; }
  DsMidiTransportDispatch command = dsStockMidiCommand(product, event);
  if (command == DS_MIDI_TRANSPORT_ERROR || (command == DS_MIDI_TRANSPORT_ACCEPTED &&
      !dsMidiTransportQueueCommit(mode.midiInputQueue, token))) dsModeMidiInputFault(mode);
}

void dsStockProductService() {
  DsStockProduct& product = dsStockProduct;
  if (dsModeSelector.context != &product) return;
  DsMode& mode = product.mode;
  if (mode.phase == DS_MODE_ACTIVE) {
    dsStockMidiClockService(product);
    DsPanelState& panel = *mode.panel;
    const uint32_t now = millis();
    if (panel.metroPlaying) panel.metroElapsed += now - panel.metroStamp;
    panel.metroStamp = now;
    panel.metroPlaying = !mode.engine->transportSeeking &&
      (dsSurfacePlayback == DS_SURFACE_PLAYING || dsSurfacePlayback == DS_SURFACE_PAUSE_REQUESTED);
    return;
  }
  if (mode.phase == DS_MODE_INACTIVE) return;
  DsWorkspaceTransfer& transfer = product.transfer;
  if (transfer.phase == DS_TRANSFER_RESTORING) {
    if (dsWorkspaceServiceRestore(transfer, 64) && transfer.phase == DS_TRANSFER_RESTORED) {
      const bool restored = mode.phase == DS_MODE_RESTORE_READY ? dsWorkspaceFinishExit(transfer, mode) : dsModeCancelEntry(mode);
      if (restored) {
        dsWorkspaceTransferInit(transfer);
        if (product.files.newSong) dsModeRequestEnter(mode, LINNMODEL, true);
        updateDisplay();
      }
    }
  }
  else if (mode.phase == DS_MODE_ENTERING) dsStockProductEnter(product);
  else if (mode.phase == DS_MODE_LEAVING) dsModeServiceExit(mode, 64);
  else if (mode.phase == DS_MODE_RESTORE_READY && dsMidiOutputDrained())
    dsWorkspaceBeginRestore(transfer, mode, true, true);
}
