/*
Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/
// MIDI output framing and NRPN handling.

TEST(midi_nfc_counter_initialization_clears_all_notes_only) {
  linn::reset();
  memset(lastValueMidiNotesOn, 0xa5, sizeof(lastValueMidiNotesOn));
  MidiExpressionHistory& expression = *midiExpressionHistory();
  expression.control.value[0][0] = 42;
  dsInitializeNfcNoteCounters();
  for (byte split = 0; split < NUMSPLITS; ++split)
    for (byte note = 0; note < 128; ++note)
      for (byte channel = 0; channel < 16; ++channel)
        CHECK_EQ(lastValueMidiNotesOn[split][note][channel], 0);
  CHECK_EQ(expression.control.value[0][0], 42);
}

TEST(midi_input_running_status_and_interleaved_realtime) {
  linn::reset();
  Device.midiThrough = true;
  linn::midiIn({0x92, 60, 0xf8, 100, 61, 0xfe, 90, 0xc3, 4, 5});
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0xf8, 0x92, 60, 100, 0xfe, 0x92, 61, 90, 0xc3, 4, 0xc3, 5};
  CHECK(host::serialOutput() == expected);
}

TEST(midi_input_system_common_cancels_running_status) {
  linn::reset();
  Device.midiThrough = true;
  linn::midiIn({0x90, 60, 100, 0xf2, 1, 2, 61, 90});
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0x90, 60, 100, 0xf2, 1, 2};
  CHECK(host::serialOutput() == expected);
}

TEST(midi_input_realtime_preserves_sysex_and_song_position) {
  linn::reset();
  Device.midiThrough = true;
  linn::midiIn({0xf2, 1, 0, 0xf8});
  CHECK(receivedSongPositionPointer);
  linn::midiIn({0xf0, 0x7d, 0xf8, 1, 0xf7});
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0xf0, 0x7d, 1, 0xf7, 0xf2, 1, 0, 0xf8, 0xf8};
  CHECK(host::serialOutput() == expected);
}

TEST(midi_note_on_leaves_as_three_bytes) {
  linn::reset();
  queueMidiMessage(MIDINoteOn, 60, 100, 2);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) {
    CHECK_EQ(out[0], 0x92);
    CHECK_EQ(out[1], 60);
    CHECK_EQ(out[2], 100);
  }
}

TEST(midi_channel_pressure_leaves_as_two_bytes) {
  linn::reset();
  queueMidiMessage(MIDIChannelPressure, 50, 0, 3);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 2);
  if (out.size() == 2) {
    CHECK_EQ(out[0], 0xD3);
    CHECK_EQ(out[1], 50);
  }
}

TEST(midi_messages_keep_their_order) {
  linn::reset();
  queueMidiMessage(MIDINoteOn, 60, 100, 0);
  queueMidiMessage(MIDINoteOff, 60, 0, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 6);
  if (out.size() == 6) {
    CHECK_EQ(out[0], 0x90);
    CHECK_EQ(out[3], 0x80);
  }
}

// the queue holds 4095 bytes, 1023 messages of four; what does not fit is dropped whole and
// counted, and what fits leaves intact and in order
TEST(midi_queue_drops_whole_messages_when_full_instead_of_lapping_itself) {
  linn::reset();
  midiMessagesDropped = 0;
  for (int i = 0; i < 1100; ++i) {
    queueMidiMessage(MIDINoteOn, (byte)(i % 128), 100, 0);
  }
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1023 * 3);
  int outOfOrder = 0;
  for (size_t i = 0; i + 2 < out.size(); i += 3) {
    if (out[i] != 0x90 || out[i + 1] != (i / 3) % 128 || out[i + 2] != 100) ++outOfOrder;
  }
  CHECK_EQ(outOfOrder, 0);
  CHECK_EQ(midiMessagesDropped, 77);
}

// with MIDI Through on a SysEx is forwarded whole and nothing stale follows it
TEST(midi_through_forwards_a_sysex_and_nothing_after_it) {
  linn::reset();
  Device.midiThrough = true;
  linn::midiIn({0xF0, 0x7D, 0x01, 0x02, 0xF7});
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 5);
  CHECK(out == std::vector<uint8_t>({0xF0, 0x7D, 0x01, 0x02, 0xF7}));
  linn::midiIn({0x90, 60, 100});
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 8);
  if (out.size() == 8) CHECK_EQ(out[5], 0x90);
}

TEST(nrpn_sets_left_handed_operation) {
  linn::reset();
  receivedNrpn(246, 1, 0);
  CHECK(Device.otherHanded);
  receivedNrpn(246, 0, 0);
  CHECK(!Device.otherHanded);
}

TEST(nrpn_ignores_out_of_range_values) {
  linn::reset();
  receivedNrpn(246, 5, 0);
  CHECK(!Device.otherHanded);
}

// The reply is the NRPN number, its value, and a null RPN to close the parameter: six CCs.
TEST(nrpn_query_answers_with_the_value_and_a_null_rpn) {
  linn::reset();
  Device.otherHanded = true;
  receivedNrpn(299, 246, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 18);
  if (out.size() == 18) {
    CHECK_EQ(out[0], 0xB0);
    CHECK_EQ(out[1], 99);
    CHECK_EQ(out[2] * 128 + out[5], 246);
    CHECK_EQ(out[7], 6);
    CHECK_EQ(out[8] * 128 + out[11], 1);
    CHECK_EQ(out[13], 101);
    CHECK_EQ(out[16], 100);
  }
}
TEST(midi_note_on_rejected_by_full_queue_does_not_change_count) {
  linn::reset();
  midiMessagesDropped = 0;
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  midiSendNoteOn(LEFT, 60, 100, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  CHECK_EQ(midiMessagesDropped, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  midiSendNoteOff(LEFT, 60, 1);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

TEST(midi_note_off_rejected_by_full_queue_retains_count_for_retry) {
  linn::reset();
  midiMessagesDropped = 0;
  midiSendNoteOn(LEFT, 60, 100, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  midiSendNoteOff(LEFT, 60, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  CHECK_EQ(midiMessagesDropped, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  midiSendNoteOff(LEFT, 60, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 60, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(midi_velocity_note_off_rejected_by_full_queue_retains_count_for_retry) {
  linn::reset();
  midiMessagesDropped = 0;
  midiSendNoteOn(RIGHT, 127, 100, 16);
  linn::drainMidi();
  host::clearSerialOutput();
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  midiSendNoteOffWithVelocity(RIGHT, 127, 27, 16);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 1);
  CHECK_EQ(midiMessagesDropped, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  midiSendNoteOffWithVelocity(RIGHT, 127, 27, 16);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][127][15], 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x8f, 127, 27};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(midi_note_on_saturation_never_wraps_active_count) {
  linn::reset();
  midiMessagesDropped = 0;
  lastValueMidiNotesOn[LEFT][60][0] = 255;
  midiSendNoteOn(LEFT, 60, 100, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 255);
  CHECK_EQ(midiMessagesDropped, 1);
  CHECK(midiQueueIsEmpty());
  midiSendNoteOff(LEFT, 60, 1);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 254);
}
TEST(midi_expression_reset_preserves_active_notes_on_both_splits) {
  linn::reset();
  midiSendNoteOn(LEFT, 60, 100, 1);
  midiSendNoteOn(RIGHT, 72, 100, 16);
  linn::drainMidi();
  host::clearSerialOutput();
  preResetMidiExpression(LEFT);
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  CHECK_EQ(lastValueMidiNotesOn[RIGHT][72][15], 1);
  linn::drainMidi();
  host::clearSerialOutput();
  midiSendNoteOff(LEFT, 60, 1);
  midiSendNoteOff(RIGHT, 72, 16);
  linn::drainMidi();
  const uint8_t expected[] = {0x80, 60, 64, 0x8f, 72, 64};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(midi_firmware_update_early_boot_does_not_touch_note_counters) {
  linn::reset();
  setupDone = false;
  host::setPin(38, HIGH);
  host::setSensor(0, 0, 0, 0, 1200);
  memset(lastValueMidiNotesOn, 0xa5, sizeof(lastValueMidiNotesOn));
  setup();
  CHECK_EQ(operatingMode, modeFirmware);
  CHECK(!setupDone);
  for (unsigned i = 0; i < 8; ++i) loop();
  const byte* counters = reinterpret_cast<const byte*>(&lastValueMidiNotesOn);
  for (unsigned i = 0; i < sizeof(lastValueMidiNotesOn); ++i)
    CHECK_EQ(counters[i], 0xa5);
}
