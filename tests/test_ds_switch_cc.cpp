/* LinnStrument Dreamsequence integration tests, GPL-3.0. */

TEST(ds_switch_cc_retries_each_channel_without_losing_release) {
  linn::reset();
  Split[LEFT].midiMode = channelPerNote; Split[LEFT].midiChanMainEnabled = false;
  for (byte i = 0; i < 16; ++i) Split[LEFT].midiChanSet[i] = false;
  Split[LEFT].midiChanSet[0] = Split[LEFT].midiChanSet[4] = Split[LEFT].midiChanSet[15] = true;
  DsSwitchCcTask task = {};
  CHECK(dsSwitchCcBegin(task, LEFT, 64, 0));
  CHECK_EQ(task.count, 3); CHECK(!dsSwitchCcBegin(task, LEFT, 64, 127));
  MidiExpressionTable& control = midiExpressionHistory()->control;
  control.value[0][64] = control.value[4][64] = control.value[15][64] = 127;
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  unsigned dropped = midiMessagesDropped;
  CHECK_EQ(dsSwitchCcService(task, 16), DS_MIDI_BUSY);
  CHECK_EQ(task.cursor, 0); CHECK_EQ(control.value[0][64], 127);
  CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsSwitchCcService(task, 1), DS_MIDI_BUSY);
  CHECK_EQ(task.cursor, 1); CHECK_EQ(control.value[0][64], 0);
  CHECK_EQ(control.value[4][64], 127);
  CHECK_EQ(dsSwitchCcService(task, 16), DS_MIDI_ACCEPTED);
  CHECK(!task.active); CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi();
  const byte expected[] = {0xb0, 64, 0, 0xb4, 64, 0, 0xbf, 64, 0};
  const auto& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_switch_cc_snapshots_per_row_wrap_order_and_pins_route) {
  linn::reset();
  Split[LEFT].midiMode = channelPerRow; Split[LEFT].midiChanMainEnabled = false;
  Split[LEFT].midiChanPerRow = 14;
  DsSwitchCcTask task = {}; CHECK(dsSwitchCcBegin(task, LEFT, 65, 127));
  CHECK_EQ(task.count, 8); CHECK_EQ(dsSwitchCcService(task, 2), DS_MIDI_BUSY);
  Split[LEFT].midiMode = oneChannel; Split[LEFT].midiChanMain = 8;
  Device.serialMode = true; CHECK_EQ(dsSwitchCcService(task, 8), DS_MIDI_BUSY);
  CHECK_EQ(task.cursor, 2); Device.serialMode = false;
  CHECK_EQ(dsSwitchCcService(task, 8), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  const auto& out = host::serialOutput(); CHECK_EQ(out.size(), 24u);
  for (byte i = 0; i < 8 && out.size() == 24; ++i) {
    CHECK_EQ(out[3*i], (byte)(0xb0 | ((13 + i) % 16)));
    CHECK_EQ(out[3*i + 1], 65); CHECK_EQ(out[3*i + 2], 127);
  }
}

TEST(ds_switch_cc_validates_empty_route_and_main_channel) {
  linn::reset();
  DsSwitchCcTask task = {};
  CHECK(!dsSwitchCcBegin(task, NUMSPLITS, 64, 0));
  CHECK(!dsSwitchCcBegin(task, LEFT, 128, 0));
  CHECK(!dsSwitchCcBegin(task, LEFT, 64, 128));
  Split[LEFT].midiMode = channelPerNote; Split[LEFT].midiChanMainEnabled = false;
  for (byte i = 0; i < 16; ++i) Split[LEFT].midiChanSet[i] = false;
  CHECK(dsSwitchCcBegin(task, LEFT, 64, 0)); CHECK_EQ(task.count, 0);
  CHECK_EQ(dsSwitchCcService(task, 0), DS_MIDI_INVALID);
  CHECK_EQ(dsSwitchCcService(task, 1), DS_MIDI_ACCEPTED);
  Split[LEFT].midiChanMainEnabled = true; Split[LEFT].midiChanMain = 6;
  CHECK(dsSwitchCcBegin(task, LEFT, 64, 127));
  CHECK_EQ(task.count, 1); CHECK_EQ(task.channels[0], 6);
  CHECK_EQ(dsSwitchCcService(task, 1), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  const auto& out = host::serialOutput();
  CHECK_EQ(out.size(), 3u);
  if (out.size() == 3) { CHECK_EQ(out[0], 0xb5); CHECK_EQ(out[1], 64); CHECK_EQ(out[2], 127); }
  Split[LEFT].midiChanMain = 0; CHECK(!dsSwitchCcBegin(task, LEFT, 64, 127));
}

TEST(ds_switch_cc_matches_existing_channel_routing) {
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
    preSendControlChange(LEFT, 64, 0, true);
    linn::drainMidi();
    std::vector<byte> expected = host::serialOutput(); host::clearSerialOutput();
    DsSwitchCcTask task = {}; CHECK(dsSwitchCcBegin(task, LEFT, 64, 0));
    CHECK_EQ(dsSwitchCcService(task, 16), DS_MIDI_ACCEPTED);
    linn::drainMidi();
    CHECK(expected == host::serialOutput());
  }
}

TEST(ds_switch_cc_resumes_after_partial_fanout_without_repeating_a_channel) {
  linn::reset();
  Split[LEFT].midiMode = channelPerNote; Split[LEFT].midiChanMainEnabled = false;
  for (byte i = 0; i < 16; ++i) Split[LEFT].midiChanSet[i] = true;
  DsSwitchCcTask task = {}; CHECK(dsSwitchCcBegin(task, LEFT, 64, 0));
  while (midiQueueHasRoom(8)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(midiQueueHasRoom(4)); CHECK(!midiQueueHasRoom(8));
  unsigned dropped = midiMessagesDropped;
  CHECK_EQ(dsSwitchCcService(task, 16), DS_MIDI_BUSY);
  CHECK_EQ(task.cursor, 1); CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi();
  const auto& first = host::serialOutput();
  CHECK(first.size() >= 3);
  if (first.size() >= 3) {
    CHECK_EQ(first[first.size()-3], 0xb0); CHECK_EQ(first[first.size()-2], 64); CHECK_EQ(first[first.size()-1], 0);
  }
  host::clearSerialOutput();
  CHECK_EQ(dsSwitchCcService(task, 16), DS_MIDI_ACCEPTED);
  CHECK_EQ(midiMessagesDropped, dropped); CHECK(!task.active);
  linn::drainMidi();
  const auto& rest = host::serialOutput(); CHECK_EQ(rest.size(), 45u);
  for (byte i = 0; i < 15 && rest.size() == 45; ++i) {
    CHECK_EQ(rest[3*i], (byte)(0xb1 + i));
    CHECK_EQ(rest[3*i+1], 64); CHECK_EQ(rest[3*i+2], 0);
  }
}
