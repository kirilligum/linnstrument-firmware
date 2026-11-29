/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_ordinary_cleanup_retries_full_queue_without_losing_note_offs) {
  linn::reset();
  midiSendNoteOn(LEFT, 0, 100, 1);
  midiSendNoteOn(LEFT, 0, 100, 1);
  midiSendNoteOn(RIGHT, 127, 100, 16);
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(!dsOrdinaryCleanupBegin(cleanup, false));
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(!dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(!dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(cleanup.cursor, 0);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 2);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 1);
  CHECK_EQ(cleanup.cursor, 0);
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 0);
  for (int i = 0; i < 64 && cleanup.phase == DS_ORDINARY_CLEANUP_RUNNING; ++i)
    CHECK(dsOrdinaryCleanupService(cleanup, 128));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 0, 64, 0x80, 0, 64, 0x8f, 127, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_ordinary_cleanup_scan_is_bounded_and_covers_both_splits) {
  linn::reset();
  lastValueMidiNotesOn[RIGHT][127][15] = 1;
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(!dsOrdinaryCleanupService(cleanup, 0));
  CHECK(!dsOrdinaryCleanupService(cleanup, 4097));
  CHECK(dsOrdinaryCleanupService(cleanup, 4095));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_RUNNING);
  CHECK_EQ(cleanup.cursor, 4095);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 1);
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(cleanup.cursor, 4095);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 0);
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK(!dsOrdinaryCleanupService(cleanup, 1));
  linn::drainMidi();
  const uint8_t expected[] = {0x8f, 127, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_ordinary_cleanup_waits_for_midi_mode) {
  linn::reset();
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  Device.serialMode = true;
  CHECK(!dsOrdinaryCleanupBegin(cleanup, true));
  Device.serialMode = false;
  lastValueMidiNotesOn[LEFT][0][0] = 1;
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  Device.serialMode = true;
  CHECK(!dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(cleanup.cursor, 0);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 1);
  Device.serialMode = false;
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(lastValueMidiNotesOn[LEFT][0][0], 0);
}

TEST(ds_ordinary_cleanup_recovers_rejected_ordinary_note_off) {
  linn::reset();
  midiSendNoteOn(LEFT, 60, 100, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  midiSendNoteOff(LEFT, 60, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(!dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.cursor, 60 * 16);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 60, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_ordinary_cleanup_resets_mapping_and_arpeggiator_state) {
  linn::reset();
  noteTouchMapping[LEFT].initialize(LEFT);
  noteTouchMapping[RIGHT].initialize(RIGHT);
  noteTouchMapping[LEFT].noteOn(60, 1, 5, 3);
  noteTouchMapping[RIGHT].noteOn(127, 16, 8, 2);
  playingArpNote[LEFT] = 60;
  playingArpChannel[LEFT] = 1;
  stepArpNote[RIGHT] = 127;
  stepArpChannel[RIGHT] = 16;
  CHECK(noteTouchMapping[LEFT].hasTouch(60, 1));
  CHECK(noteTouchMapping[RIGHT].hasTouch(127, 16));
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  for (byte split = 0; split < 2; ++split) {
    CHECK_EQ(noteTouchMapping[split].noteCount, 0);
    CHECK_EQ(noteTouchMapping[split].firstNote, -1);
    CHECK_EQ(noteTouchMapping[split].firstChannel, -1);
    CHECK_EQ(noteTouchMapping[split].lastNote, -1);
    CHECK_EQ(noteTouchMapping[split].lastChannel, -1);
    CHECK_EQ(playingArpNote[split], -1);
    CHECK_EQ(playingArpChannel[split], -1);
    CHECK_EQ(stepArpNote[split], -1);
    CHECK_EQ(stepArpChannel[split], -1);
    for (byte channel = 0; channel < 16; ++channel) CHECK_EQ(noteTouchMapping[split].musicalTouchCount[channel], 0);
    for (byte note = 0; note < 128; ++note) for (byte channel = 0; channel < 16; ++channel) {
      const NoteEntry& entry = noteTouchMapping[split].mapping[note][channel];
      CHECK_EQ(entry.colRow, 0);
      CHECK_EQ(entry.nextNote, -1);
      CHECK_EQ(entry.previousNote, -1);
      CHECK_EQ(entry.nextPreviousChannel, 0);
    }
  }
  CHECK(!noteTouchMapping[LEFT].hasTouch(60, 1));
  CHECK(!noteTouchMapping[RIGHT].hasTouch(127, 16));
  NoteEntry& last = noteTouchMapping[RIGHT].mapping[127][15];
  CHECK_EQ(last.colRow, 0);
  CHECK_EQ(last.nextNote, -1);
  CHECK_EQ(last.previousNote, -1);
  CHECK_EQ(last.nextPreviousChannel, 0);
  noteTouchMapping[RIGHT].noteOn(127, 16, 8, 2);
  CHECK(noteTouchMapping[RIGHT].hasTouch(127, 16));
  CHECK_EQ(noteTouchMapping[RIGHT].noteCount, 1);
}

TEST(ds_ordinary_cleanup_releases_virtual_strum_ownership_once) {
  linn::reset();
  virtualTouchInfo[3].split = LEFT;
  virtualTouchInfo[3].note = 60;
  virtualTouchInfo[3].channel = 1;
  midiSendNoteOn(LEFT, 60, 100, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  for (int i = 0; i < 5 && cleanup.phase == DS_ORDINARY_CLEANUP_RUNNING; ++i)
    CHECK(dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK(!virtualTouchInfo[3].hasNote());
  CHECK_EQ(virtualTouchInfo[3].note, -1);
  CHECK_EQ(virtualTouchInfo[3].channel, -1);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 60, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
  host::clearSerialOutput();
  virtualTouchInfo[3].releaseNote();
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

TEST(ds_ordinary_cleanup_retains_invalid_virtual_touch_until_repaired) {
  linn::reset();
  virtualTouchInfo[0].split = 4;
  virtualTouchInfo[0].note = 40;
  virtualTouchInfo[0].channel = 1;
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(!dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_RUNNING);
  CHECK_EQ(cleanup.cursor, 4096);
  CHECK_EQ(virtualTouchInfo[0].note, 40);
  virtualTouchInfo[0].split = LEFT;
  CHECK(dsOrdinaryCleanupService(cleanup, 1));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK(!virtualTouchInfo[0].hasNote());
}

TEST(ds_ordinary_cleanup_releases_virtual_strum_channel) {
  linn::reset();
  Split[LEFT].midiMode = channelPerNote;
  splitChannels[LEFT].clear();
  splitChannels[LEFT].add(1);
  splitChannels[LEFT].add(2);
  splitChannels[LEFT].add(3);
  CHECK_EQ(splitChannels[LEFT].take(), 1);
  CHECK_EQ(splitChannels[LEFT].take(), 2);
  CHECK_EQ(splitChannels[LEFT].take(), 3);
  virtualTouchInfo[0].split = LEFT;
  virtualTouchInfo[0].note = 40;
  virtualTouchInfo[0].channel = 2;
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(dsOrdinaryCleanupBegin(cleanup, true));
  CHECK(dsOrdinaryCleanupService(cleanup, 4096));
  CHECK_EQ(cleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  CHECK_EQ(splitChannels[LEFT].take(), 2);
}
