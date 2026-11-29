/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static void dsTransferPrepare(DsMode& mode, DsWorkspaceTransfer& transfer) {
  dsModeInit(mode);
  CHECK(dsWorkspaceTransferInit(transfer));
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
}

static void dsTransferRestore(DsMode& mode, DsWorkspaceTransfer& transfer) {
  CHECK(dsWorkspaceCancelTakeover(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESTORING);
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 137));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESERVED);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
}

TEST(ds_workspace_transfer_checks_ownership_and_external_coordinators) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  CHECK(!dsWorkspaceOutsideArena(&dsWorkspaceArena, 1));
  CHECK(!dsWorkspaceOutsideArena((byte*)&dsWorkspaceArena - 1, 2));
  CHECK(dsWorkspaceOutsideArena((byte*)&dsWorkspaceArena + sizeof(dsWorkspaceArena), 1));
  CHECK(!dsWorkspaceOutsideArena(NULL, 1));
  dsModeInit(mode);
  CHECK(dsWorkspaceTransferInit(transfer));
  CHECK(!dsWorkspaceBeginTakeover(transfer, mode, true));
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(!dsWorkspaceBeginTakeover(transfer, mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(!dsWorkspaceBeginTakeover(transfer, mode, false));
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  CHECK(!dsWorkspaceTransferInit(transfer));
  CHECK(!dsWorkspaceBeginTakeover(transfer, mode, true));
  CHECK(!dsModeRequestExit(mode));
  dsTransferRestore(mode, transfer);
}

TEST(ds_workspace_transfer_initializes_incrementally_and_restores_mappings) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  CHECK(!dsWorkspaceServiceTakeover(transfer, 0));
  CHECK(!dsWorkspaceServiceTakeover(transfer, 513));
  CHECK(dsWorkspaceServiceTakeover(transfer, 5));
  CHECK_EQ(transfer.cursor, 5);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_INITIALIZING);
  CHECK(!dsOrdinaryMappingsAvailable());
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_INITIALIZING);
  const byte* bytes = (const byte*)&dsWorkspaceArena.dreamsequence;
  for (size_t i = 0; i < sizeof(DsWorkspace); ++i) CHECK_EQ(bytes[i], 0);
  CHECK(dsWorkspaceCancelTakeover(transfer, mode));
  CHECK(!dsWorkspaceServiceRestore(transfer, 0));
  CHECK(!dsWorkspaceServiceRestore(transfer, 513));
  CHECK(dsWorkspaceServiceRestore(transfer, 1));
  CHECK_EQ(transfer.cursor, 1);
  CHECK(!dsOrdinaryMappingsAvailable());
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  for (byte split = 0; split < NUMSPLITS; ++split) {
    NoteTouchMapping& mapping = noteTouchMapping[split];
    CHECK_EQ(mapping.split, split);
    CHECK_EQ(mapping.noteCount, 0);
    CHECK_EQ(mapping.firstNote, -1);
    CHECK_EQ(mapping.lastChannel, -1);
    for (int note = 0; note < 128; ++note) for (int channel = 0; channel < 16; ++channel) {
      NoteEntry& entry = mapping.mapping[note][channel];
      CHECK_EQ(entry.colRow, 0);
      CHECK_EQ(entry.nextNote, -1);
      CHECK_EQ(entry.previousNote, -1);
      CHECK_EQ(entry.nextPreviousChannel, 0);
    }
  }
  CHECK(dsModeRequestExit(mode));
}

TEST(ds_workspace_transfer_refuses_active_mode_or_different_coordinator) {
  linn::reset();
  DsMode mode, other;
  DsWorkspaceTransfer transfer;
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  dsModeInit(other);
  other.phase = DS_MODE_ENTERING;
  CHECK(!dsWorkspaceCancelTakeover(transfer, other));
  mode.phase = DS_MODE_ACTIVE;
  CHECK(!dsWorkspaceCancelTakeover(transfer, mode));
  mode.phase = DS_MODE_ENTERING;
  dsTransferRestore(mode, transfer);
}

static void dsTransferActivate(DsMode& mode, DsWorkspaceTransfer& transfer, DsTestRandom& random) {
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  CHECK(!dsWorkspaceActivate(transfer, mode));
  CHECK(dsTestEngineInit(dsWorkspaceArena.dreamsequence.engine, random));
  CHECK(dsWorkspaceActivate(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
}

// TEST-003
TEST(ds_workspace_transfer_owns_midi_expression_history) {
  for (bool cancel : {false, true}) {
    linn::reset();
    MidiExpressionHistory* history = midiExpressionHistory();
    CHECK(history != NULL);
    CHECK(!dsWorkspaceOutsideArena(history, sizeof(*history)));
    rememberMidiExpression(history->control, 0, 74, 19, 12);
    rememberMidiExpression(history->polyPressure, 3, 70, 26, 34);
    DsMode mode;
    DsWorkspaceTransfer transfer;
    DsTestRandom random = {};
    dsTransferPrepare(mode, transfer);
    CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
    while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
    if (!cancel) {
      CHECK(dsTestEngineInit(dsWorkspaceArena.dreamsequence.engine, random));
      CHECK(dsWorkspaceActivate(transfer, mode));
      CHECK(dsSurfaceBind(mode));
    }
    const byte* arena = (const byte*)&dsWorkspaceArena;
    std::vector<byte> before(arena, arena + sizeof(dsWorkspaceArena));
    // Changing the split MIDI mode reinitializes expression and emits the
    // usual reset messages through the existing settings handler.
    Split[LEFT].midiMode = channelPerRow;
    receivedNrpn(0, oneChannel, 1);
    CHECK_EQ(Split[LEFT].midiMode, oneChannel);
    linn::drainMidi();
    host::clearSerialOutput();
    host::advanceMicros(midiDecimateRate + 1);
    resetLastMidiCC(90, 16);
    resetLastMidiPolyPressure(110, 16);
    midiSendControlChange(74, 19, 1);
    midiSendControlChange14BitUserFirmware(10, 42, (4 << 7) | 5, 2);
    midiSendControlChange14BitMIDISpec(12, 44, (6 << 7) | 7, 3);
    midiSendPolyPressure(70, 26, 4);
    linn::drainMidi();
    CHECK(host::serialOutput() == std::vector<byte>({0xb0, 74, 19, 0xb1, 42, 5, 0xb1, 10, 4,
                                                     0xb2, 12, 6, 0xb2, 44, 7, 0xa3, 70, 26}));
    CHECK_EQ(memcmp(arena, before.data(), before.size()), 0);
    if (cancel) {
      dsTransferRestore(mode, transfer);
    }
    else {
      CHECK(dsModeRequestExit(mode));
      CHECK(dsModeServiceExit(mode, 2048));
      linn::drainMidi();
      CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
      CHECK(midiExpressionHistory() == NULL);
      while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
      CHECK(dsWorkspaceFinishExit(transfer, mode));
    }
    history = midiExpressionHistory();
    CHECK_EQ(history->control.value[0][74], 0xff);
    CHECK_EQ(history->polyPressure.moment[3][70], 0u);
    host::clearSerialOutput();
    host::advanceMicros(midiDecimateRate + 1);
    for (byte i = 0; i < 2; ++i) {
      midiSendControlChange(74, 19, 1);
      midiSendPolyPressure(70, 26, 4);
    }
    linn::drainMidi();
    CHECK(host::serialOutput() == std::vector<byte>({0xb0, 74, 19, 0xa3, 70, 26}));
  }
}

TEST(ds_workspace_transfer_active_exit_drains_notes_and_restores_ordinary) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsEngine& engine = dsWorkspaceArena.dreamsequence.engine;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 60, 100, 1, 24, 0), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  engine.tracks[2].pending.count = 1;
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(engine.tracks[2].pending.count, 0);
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  linn::drainMidi();
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_RESTORE_READY);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, false, true));
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, false));
  CHECK(!dsWorkspaceFinishExit(transfer, mode));
  linn::drainMidi();
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  CHECK(mode.engine == NULL);
  CHECK(!dsWorkspaceFinishExit(transfer, mode));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  linn::press(4, 4, 2000, 2000, 600);
  CHECK_EQ(noteTouchMapping[LEFT].noteCount, 1);
  linn::release(4, 4);
  CHECK_EQ(noteTouchMapping[LEFT].noteCount, 0);
}

TEST(ds_workspace_transfer_active_exit_waits_for_other_work) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  workspace.engine.randomOwner = &random;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.engine.randomOwner = NULL;
  workspace.generatorEvent.pending = true;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.generatorEvent.pending = false;
  workspace.eventAdapter.parameter.task.status = DS_PARAM_EVENT_RUNNING;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.eventAdapter.parameter.task.status = DS_PARAM_EVENT_CANCELLED;
  DsVirtualPulseSource pulse = {}; workspace.eventAdapter.pulseSource = &pulse;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.eventAdapter.pulseSource = NULL; workspace.eventAdapter.pulseResume = true;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.eventAdapter.pulseResume = false;
  workspace.rotation.status = DS_CHORD_ROTATION_STAGE;
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  workspace.rotation.status = DS_CHORD_ROTATION_IDLE;
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}

static DsEventRead dsTransferRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }
static byte dsTransferDraw(void*, byte) { return 1; }
static DsEventOperationResult dsTransferEventBegin(void*, DsEngine&, const DsEventRecord&) { return DS_EVENT_OP_ACCEPTED; }
static DsEventOperationProgress dsTransferEventPoll(void*, DsEngine&) { return DS_EVENT_OP_DONE; }
static void dsTransferEventCancel(void*) {}

TEST(ds_workspace_transfer_active_exit_waits_for_async_engine) {
  linn::reset();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsTestRandom random = {};
  dsTransferActivate(mode, transfer, random);
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  DsEventAsyncOps ops = {NULL, dsTransferRead, dsTransferDraw, dsTransferEventBegin,
                         dsTransferEventPoll, dsTransferEventCancel, NULL};
  CHECK(dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, ops, 1));
  CHECK(dsModeAttachAsyncEngine(mode, workspace.asyncEngine));
  workspace.asyncEngine.runtime.servicing = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK(!dsWorkspaceBeginRestore(transfer, mode, true, true));
  CHECK(workspace.engine.runtime.asyncOwned);
  workspace.asyncEngine.runtime.servicing = false;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(!workspace.engine.runtime.asyncOwned);
  CHECK(workspace.asyncEngine.engine == NULL);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
}
