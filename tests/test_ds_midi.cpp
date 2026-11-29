/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
#include <cstdio>

TEST(ds_midi_din_output_fence_requires_empty_queues_and_transmitter) {
  linn::reset();
  Device.serialMode = false;
  Global.midiIO = 0;
  host::advanceMicros(1000);
  CHECK(dsMidiDinOutputDrained());
  queueMidiMessage(MIDINoteOff, 60, 64, 0);
  CHECK(!dsMidiDinOutputDrained());
  linn::drainMidi();
  host::advanceMicros(1000);
  CHECK(dsMidiDinOutputDrained());
  sysexOutQueue.push(0xf0);
  CHECK(!dsMidiDinOutputDrained());
  sysexOutQueue.pop();
  Serial.write((byte)0xf8);
  CHECK(!dsMidiDinOutputDrained());
  host::advanceMicros(1000);
  host::setSerialTransmitterBusy(true);
  CHECK(!dsMidiDinOutputDrained());
  host::setSerialTransmitterBusy(false);
  CHECK(dsMidiDinOutputDrained());
  Global.midiIO = 1;
  CHECK(!dsMidiDinOutputDrained());
  Global.midiIO = 0;
  Device.serialMode = true;
  CHECK(!dsMidiDinOutputDrained());
}

TEST(ds_midi_clock_encodes_transport_and_twenty_four_clocks_per_quarter) {
  linn::reset();
  DsMidiClockOutput clock;
  dsMidiClockOutputInit(clock);
  CHECK_EQ(dsMidiClockRealtime(MIDIStart), DS_MIDI_ACCEPTED);
  for (byte pulse = 0; pulse < 48; ++pulse) CHECK_EQ(dsMidiClockPulse(clock), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiClockRealtime(MIDIStop), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiClockSongContinue(12 * 257 + 11), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiClockRealtime(MIDINoteOn), DS_MIDI_INVALID);
  CHECK_EQ(dsMidiClockSongContinue((uint64_t)12 * 16384), DS_MIDI_INVALID);
  linn::drainMidi();
  const std::vector<uint8_t>& out = host::serialOutput();
  CHECK_EQ(out.size(), 30u);
  if (out.size() == 30) {
    CHECK_EQ(out[0], 0xfa);
    for (byte i = 1; i <= 24; ++i) CHECK_EQ(out[i], 0xf8);
    CHECK_EQ(out[25], 0xfc);
    CHECK_EQ(out[26], 0xf2);
    CHECK_EQ(out[27], 1);
    CHECK_EQ(out[28], 2);
    CHECK_EQ(out[29], 0xfb);
  }
}

TEST(ds_midi_clock_retries_without_dropping_or_replaying) {
  linn::reset();
  DsMidiClockOutput clock;
  dsMidiClockOutputInit(clock);
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  unsigned dropped = midiMessagesDropped;
  CHECK_EQ(dsMidiClockSongContinue(48), DS_MIDI_BUSY);
  CHECK_EQ(midiMessagesDropped, dropped);
  CHECK_EQ(dsMidiClockPulse(clock), DS_MIDI_ACCEPTED);
  CHECK(clock.secondHalf);
  CHECK_EQ(dsMidiClockPulse(clock), DS_MIDI_ACCEPTED);
  CHECK(!clock.secondHalf);
  CHECK_EQ(dsMidiClockPulse(clock), DS_MIDI_BUSY);
  CHECK(!clock.secondHalf);
  CHECK_EQ(midiMessagesDropped, dropped);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsMidiClockPulse(clock), DS_MIDI_ACCEPTED);
  CHECK(clock.secondHalf);
  Device.serialMode = true;
  CHECK_EQ(dsMidiClockRealtime(MIDIStop), DS_MIDI_BUSY);
  CHECK_EQ(dsMidiClockSongContinue(48), DS_MIDI_BUSY);
  Device.serialMode = false;
  CHECK_EQ(dsMidiClockSongContinue(48), DS_MIDI_ACCEPTED);
  linn::drainMidi();
  const uint8_t expected[] = {0xf8, 0xf2, 4, 0, 0xfb};
  const std::vector<uint8_t>& out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_midi_packed_lifetimes_cover_every_note_identity) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK(sizeof(notes) <= 4616 + sizeof(notes.order));
  for (uint16_t i = 0; i < 2048; ++i)
    dsMidiSetLifetime(notes, i, i % 1537, i % 49);
  for (uint16_t i = 0; i < 2048; ++i) {
    CHECK_EQ(dsMidiRemaining(notes, i), i % 1537);
    CHECK_EQ(dsMidiElapsed(notes, i), i % 49);
  }
  dsMidiSetLifetime(notes, 0, 1536, 48);
  CHECK_EQ(dsMidiRemaining(notes, 0), 1536);
  CHECK_EQ(dsMidiElapsed(notes, 0), 48);
  CHECK_EQ(dsMidiElapsed(notes, 1), 1);
}

TEST(ds_midi_packed_elapsed_preserves_maximum_dedupe_threshold) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsMidiRequest(notes, 0, 100, 1, 1536, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(notes, 127, 100, 16, 1536, 0), DS_MIDI_ACCEPTED);
  for (byte i = 0; i < 31; ++i) dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiElapsed(notes, 0), 31);
  dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiElapsed(notes, 0), 32);
  for (byte i = 0; i < 15; ++i) dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiElapsed(notes, 0), 47);
  CHECK_EQ(dsMidiRequest(notes, 0, 100, 1, 1, 48), DS_MIDI_DEDUPED);
  dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiElapsed(notes, 2047), 48);
  CHECK_EQ(dsMidiRequest(notes, 127, 100, 16, 1, 48), DS_MIDI_ACCEPTED);
  for (int i = 0; i < 300; ++i) dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiElapsed(notes, 2047), 48);
  CHECK_EQ(dsMidiRemaining(notes, 2047), 1188);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 0, 100, 0x9f, 127, 100,
                              0x8f, 127, 0, 0x9f, 127, 100};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_midi_packed_aging_updates_all_groups_independently) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  for (uint16_t i = 0; i < 2048; ++i) {
    dsMidiSetLifetime(notes, i, i % 1537, i % 49);
    notes.active[i >> 3] |= 1u << (i & 7);
  }
  notes.activeCount = 2048;
  dsMidiAgeNotes(notes);
  for (uint16_t i = 0; i < 2048; ++i) {
    CHECK_EQ(dsMidiRemaining(notes, i), (i % 1537) ? (i % 1537) - 1 : 0);
    CHECK_EQ(dsMidiElapsed(notes, i), (i % 49) < 48 ? (i % 49) + 1 : 48);
  }
}

TEST(ds_midi_note_lifetimes_and_deduplication) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsMidiRequest(notes, 60, 88, 1, 48, 2), DS_MIDI_ACCEPTED);
  dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiRequest(notes, 60, 90, 1, 12, 2), DS_MIDI_DEDUPED);
  CHECK_EQ(dsMidiRemaining(notes, 60), 47);
  dsMidiAgeNotes(notes);
  dsMidiAgeNotes(notes);
  CHECK_EQ(dsMidiRequest(notes, 60, 91, 1, 12, 2), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRemaining(notes, 60), 45);
  CHECK_EQ(dsMidiRequest(notes, 60, 92, 2, 1, 2), DS_MIDI_ACCEPTED);
  CHECK_EQ(notes.activeCount, 2);
  dsMidiAgeNotes(notes);
  CHECK(dsMidiServiceNotes(notes, 2048));
  CHECK_EQ(notes.activeCount, 1);
  for (int i = 0; i < 44; ++i) dsMidiAgeNotes(notes);
  CHECK(dsMidiServiceNotes(notes, 2048));
  CHECK_EQ(notes.activeCount, 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 60, 88, 0x80, 60, 0, 0x90, 60, 91,
                              0x91, 60, 92, 0x81, 60, 0, 0x80, 60, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_midi_expired_notes_survive_backpressure) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsMidiRequest(notes, 0, 100, 16, 1, 0), DS_MIDI_ACCEPTED);
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  dsMidiAgeNotes(notes);
  CHECK(!dsMidiServiceNotes(notes, 2048));
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(dsMidiRemaining(notes, 1920), 0);
  CHECK_EQ(dsMidiRequest(notes, 0, 100, 16, 2, 0), DS_MIDI_BUSY);
  CHECK_EQ(notes.activeCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsMidiServiceNotes(notes, 2048));
  CHECK_EQ(notes.activeCount, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) {
    CHECK_EQ(out[0], 0x8f);
    CHECK_EQ(out[1], 0);
    CHECK_EQ(out[2], 0);
  }
}

TEST(ds_midi_panic_drains_bounded_and_rejects_new_notes) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsMidiRequest(notes, 0, 1, 1, 1536, 48), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(notes, 127, 127, 16, 1536, 48), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(notes, -1, 1, 1, 1, 0), DS_MIDI_INVALID);
  CHECK_EQ(dsMidiRequest(notes, 128, 1, 1, 1, 0), DS_MIDI_INVALID);
  dsMidiBeginPanic(notes);
  CHECK_EQ(dsMidiRequest(notes, 60, 100, 1, 1, 0), DS_MIDI_BUSY);
  CHECK(!dsMidiEndPanic(notes));
  CHECK(dsMidiServiceNotes(notes, 1));
  CHECK_EQ(notes.activeCount, 1);
  CHECK(dsMidiServiceNotes(notes, 2047));
  CHECK_EQ(notes.activeCount, 0);
  CHECK(dsMidiEndPanic(notes));
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 0, 1, 0x9f, 127, 127, 0x80, 0, 0, 0x8f, 127, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_midi_retrigger_is_atomic_with_one_slot_remaining) {
  linn::reset();
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(!dsMidiQueueRetrigger(60, 100, 1));
  CHECK(dsMidiQueueNote(false, 60, 64, 1));
  CHECK(!dsMidiQueueNote(true, 60, 100, 1));
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 1023 * 3);
  if (out.size() == 1023 * 3) {
    CHECK_EQ(out[out.size() - 3], 0x80);
    CHECK_EQ(out[out.size() - 2], 60);
    CHECK_EQ(out[out.size() - 1], 64);
  }
}

TEST(ds_midi_retrigger_wire_order_and_validation) {
  linn::reset();
  CHECK(!dsMidiQueueNote(true, 60, 0, 1));
  CHECK(!dsMidiQueueNote(true, 128, 100, 1));
  CHECK(!dsMidiQueueNote(true, 60, 100, 0));
  CHECK(!dsMidiQueueRetrigger(60, 100, 17));
  Device.serialMode = true;
  CHECK(!dsMidiQueueRetrigger(60, 100, 1));
  Device.serialMode = false;
  CHECK(dsMidiQueueRetrigger(127, 88, 16));
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  const uint8_t expected[] = {0x8f, 127, 0, 0x9f, 127, 88};
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_midi_release_velocity_matches_upstream_player) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsMidiRequest(notes, 60, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(notes, 60, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  dsMidiAgeNotes(notes);
  dsMidiAgeNotes(notes);
  CHECK(dsMidiServiceNotes(notes, 2048));
  linn::drainMidi();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/midi_release.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[100], kind[8];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  std::vector<byte> expected;
  unsigned tick, note, velocity, channel, events = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%u,%7[^,],%u,%u,%u", &tick, kind, &note, &velocity, &channel);
    CHECK_EQ(fields, 5);
    if (fields != 5) break;
    CHECK(channel >= 1 && channel <= 16);
    CHECK(std::strcmp(kind, "on") == 0 || std::strcmp(kind, "off") == 0);
    expected.push_back((std::strcmp(kind, "on") == 0 ? 0x90 : 0x80) + channel - 1);
    expected.push_back(note); expected.push_back(velocity);
    ++events;
  }
  std::fclose(file);
  CHECK_EQ(events, 4u);
  const std::vector<byte>& actual = host::serialOutput();
  CHECK_EQ(actual.size(), expected.size());
  for (size_t i = 0; i < actual.size() && i < expected.size(); ++i) CHECK_EQ(actual[i], expected[i]);
}

TEST(ds_midi_aging_reports_pending_expiry_without_skipping_notes_audit) {
  linn::reset(); DsMidiNotes notes; dsMidiNotesInit(notes);
  CHECK(!dsMidiAgeNotes(notes));
  CHECK_EQ(dsMidiRequest(notes, 60, 88, 1, 2, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRequest(notes, 100, 88, 16, 3, 0), DS_MIDI_ACCEPTED);
  CHECK(!dsMidiAgeNotes(notes));
  CHECK_EQ(dsMidiRemaining(notes, 60), 1); CHECK_EQ(dsMidiRemaining(notes, 2020), 2);
  CHECK(dsMidiAgeNotes(notes));
  CHECK_EQ(dsMidiRemaining(notes, 60), 0); CHECK_EQ(dsMidiRemaining(notes, 2020), 1);
  CHECK(dsMidiAgeNotes(notes)); CHECK_EQ(dsMidiRemaining(notes, 2020), 0);
}
