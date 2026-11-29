/* LinnStrument Dreamsequence integration tests, GPL-3.0. */

TEST(ds_switch_program_matches_existing_channel_routing) {
  for (byte route = 0; route < 6; ++route) {
    linn::reset();
    for (byte i = 0; i < 16; ++i) Split[LEFT].midiChanSet[i] = false;
    Split[LEFT].midiChanMainEnabled = false;
    Split[LEFT].midiChanMain = 9; Split[LEFT].midiChanPerRow = 14;
    if (route == 0) Split[LEFT].midiMode = oneChannel;
    if (route == 1 || route == 2 || route == 3) Split[LEFT].midiMode = channelPerNote;
    if (route == 1) Split[LEFT].midiChanMainEnabled = true;
    if (route == 2) Split[LEFT].midiChanSet[1] = Split[LEFT].midiChanSet[12] = true;
    if (route == 4 || route == 5) Split[LEFT].midiMode = channelPerRow;
    if (route == 4) Split[LEFT].midiChanMainEnabled = true;
    preSendPreset(LEFT, 47); linn::drainMidi();
    std::vector<byte> expected = host::serialOutput(); host::clearSerialOutput();
    DsSwitchProgramTask task = {}; CHECK(dsSwitchProgramBegin(task, LEFT, 47));
    CHECK_EQ(dsSwitchProgramService(task, 16), DS_MIDI_ACCEPTED);
    linn::drainMidi(); CHECK(expected == host::serialOutput());
  }
}

TEST(ds_switch_program_retries_partial_fanout_without_duplicates) {
  linn::reset();
  Split[LEFT].midiMode = channelPerNote; Split[LEFT].midiChanMainEnabled = false;
  for (byte i = 0; i < 16; ++i) Split[LEFT].midiChanSet[i] = true;
  DsSwitchProgramTask task = {}; CHECK(dsSwitchProgramBegin(task, LEFT, 47));
  CHECK(!dsSwitchProgramBegin(task, LEFT, 48));
  while (midiQueueHasRoom(8)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  unsigned dropped = midiMessagesDropped;
  CHECK_EQ(dsSwitchProgramService(task, 16), DS_MIDI_BUSY);
  CHECK_EQ(task.cursor, 1); CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi(); const auto& first = host::serialOutput(); CHECK(first.size() >= 2);
  if (first.size() >= 2) { CHECK_EQ(first[first.size()-2], 0xc0); CHECK_EQ(first[first.size()-1], 47); }
  host::clearSerialOutput(); Device.serialMode = true;
  CHECK_EQ(dsSwitchProgramService(task, 16), DS_MIDI_BUSY); CHECK_EQ(task.cursor, 1);
  Device.serialMode = false;
  CHECK_EQ(dsSwitchProgramService(task, 16), DS_MIDI_ACCEPTED); CHECK(!task.active);
  CHECK_EQ(midiMessagesDropped, dropped); linn::drainMidi();
  const auto& rest = host::serialOutput(); CHECK_EQ(rest.size(), 30u);
  for (byte i = 0; i < 15 && rest.size() == 30; ++i) {
    CHECK_EQ(rest[2*i], (byte)(0xc1 + i)); CHECK_EQ(rest[2*i+1], 47);
  }
}
