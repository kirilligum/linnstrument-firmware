/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static void dsSeqCleanupTestEvent(StepEventState& state, byte split, byte note, byte channel) {
  state.split = split;
  state.note = note;
  state.channel = channel;
  state.remainingDuration = 12;
}

TEST(ds_sequencer_cleanup_retries_notes_and_restores_flags_on_cancel) {
  linn::reset();
  Split[LEFT].sequencer = true;
  Split[RIGHT].sequencer = true;
  seqState[LEFT].running = true;
  seqState[RIGHT].running = false;
  Project.tempo = 137;
  dsSeqCleanupTestEvent(seqState[LEFT].previewEvent, LEFT, 60, 1);
  dsSeqCleanupTestEvent(seqState[LEFT].steps[0].events[0], LEFT, 60, 1);
  dsSeqCleanupTestEvent(seqState[RIGHT].steps[31].events[3], RIGHT, 127, 16);
  midiSendNoteOn(LEFT, 60, 100, 1);
  midiSendNoteOn(LEFT, 60, 100, 1);
  midiSendNoteOn(LEFT, 60, 100, 1); // another ordinary producer shares this identity
  midiSendNoteOn(RIGHT, 127, 100, 16);
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  dsOrdinarySequencerServicing = true;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(Split[LEFT].sequencer && seqState[LEFT].running);
  dsOrdinarySequencerServicing = false;
  seqState[RIGHT].isBeingTurnedOff = true;
  CHECK(!dsModeBeginOrdinaryCleanup(mode, true));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(Split[LEFT].sequencer && seqState[LEFT].running);
  seqState[RIGHT].isBeingTurnedOff = false;
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(!Split[LEFT].sequencer && !Split[RIGHT].sequencer);
  CHECK(!seqState[LEFT].running);
  CHECK_EQ(mode.sequencerCleanup.phase, DS_SEQ_CLEANUP_RUNNING);
  CHECK(!dsModeServiceOrdinaryCleanup(mode, 1));
  CHECK_EQ(mode.sequencerCleanup.cursor, 0);
  CHECK_EQ(seqState[LEFT].previewEvent.note, 60);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 3);
  checkAdvanceSequencer();
  CHECK_EQ(seqState[LEFT].previewEvent.remainingDuration, 12);
  CHECK(dsModeRequestExit(mode));
  CHECK_EQ(mode.phase, DS_MODE_CANCEL_ENTER);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsModeServiceOrdinaryCleanup(mode, 1));
  CHECK_EQ(seqState[LEFT].previewEvent.note, -1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 2);
  for (int i = 0; i < 70 && mode.phase != DS_MODE_INACTIVE; ++i)
    CHECK(dsModeServiceOrdinaryCleanup(mode, 128));
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK(Split[LEFT].sequencer && Split[RIGHT].sequencer);
  CHECK(seqState[LEFT].running);
  CHECK(!seqState[RIGHT].running);
  CHECK_EQ(Project.tempo, 137);
  CHECK_EQ(seqState[LEFT].steps[0].events[0].note, -1);
  CHECK_EQ(seqState[RIGHT].steps[31].events[3].note, -1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x80,60,64,0x80,60,64,0x8f,127,64,0x80,60,64};
  std::vector<uint8_t> actual = host::serialOutput();
  CHECK_EQ(actual.size(), sizeof(expected));
  for (size_t i = 0; i < actual.size() && i < sizeof(expected); ++i) CHECK_EQ(actual[i], expected[i]);
}

TEST(ds_sequencer_cleanup_rejects_invalid_event_without_dropping_it) {
  linn::reset();
  dsSeqCleanupTestEvent(seqState[LEFT].previewEvent, LEFT, 60, 0);
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(!dsModeServiceOrdinaryCleanup(mode, 1));
  CHECK_EQ(mode.sequencerCleanup.cursor, 0);
  CHECK_EQ(seqState[LEFT].previewEvent.note, 60);
  seqState[LEFT].previewEvent.channel = 1;
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.sequencerCleanup.phase, DS_SEQ_CLEANUP_DONE);
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeRequestExit(mode));
}

TEST(ds_sequencer_cleanup_blocks_new_note_producers_while_reserved) {
  linn::reset();
  DsMode mode;
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  StepEvent event = {};
  event.setNewEvent(60, 100, 12, 64, 1);
  seqState[LEFT].previewEvent.sendNoteOn(event, LEFT);
  CHECK_EQ(seqState[LEFT].previewEvent.note, -1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeRequestExit(mode));
}

TEST(ds_sequencer_cleanup_survives_full_workspace_round_trip) {
  linn::reset();
  Split[LEFT].sequencer = true;
  seqState[LEFT].running = true;
  Project.tempo = 143;
  Project.sequencer[0].patterns[2].length = 13;
  dsSeqCleanupTestEvent(seqState[LEFT].steps[1].events[0], LEFT, 64, 2);
  midiSendNoteOn(LEFT, 64, 100, 2);
  linn::drainMidi();
  DsMode mode;
  DsWorkspaceTransfer transfer;
  dsModeInit(mode);
  CHECK(dsWorkspaceTransferInit(transfer));
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  for (int i = 0; i < 70 && mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE; ++i)
    CHECK(dsModeServiceOrdinaryCleanup(mode, 128));
  CHECK_EQ(mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK_EQ(mode.sequencerCleanup.phase, DS_SEQ_CLEANUP_DONE);
  CHECK(!Split[LEFT].sequencer);
  CHECK(!seqState[LEFT].running);
  linn::drainMidi();
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(dsWorkspaceArena.dreamsequence.engine, random));
  CHECK(dsWorkspaceActivate(transfer, mode));
  CHECK(dsSurfaceBind(mode));
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK(Split[LEFT].sequencer);
  CHECK(seqState[LEFT].running);
  CHECK_EQ(Project.tempo, 143);
  CHECK_EQ(Project.sequencer[0].patterns[2].length, 13);
  CHECK_EQ(seqState[LEFT].steps[1].events[0].note, -1);
}
