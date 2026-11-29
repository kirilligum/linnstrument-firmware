/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static bool dsRuntimeTestNoop(void*, DsLattice&, DsLatticePart, bool, uint64_t) { return true; }

struct DsRuntimeTestPlayer { DsRuntime* runtime; int chords; };
static bool dsRuntimeTestPlay(void* raw, DsLattice&, DsLatticePart part, bool pre, uint64_t) {
  DsRuntimeTestPlayer& player = *(DsRuntimeTestPlayer*)raw;
  if (part == DS_LATTICE_CHORD && !pre) {
    ++player.chords;
    return dsMidiRequest(player.runtime->notes, 60, 88, 1, 1, 0) == DS_MIDI_ACCEPTED;
  }
  return true;
}

static bool dsRuntimeTestInit(DsRuntime& runtime) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  return dsRuntimeInit(runtime, 0, 120, divisions, swings);
}

struct DsRuntimeSequenceTest {
  DsRuntime* runtime;
  DsSeqTrack track;
  DsSeqPending pending;
  DsNoteMapContext harmony;
};

static bool dsRuntimeSequenceCallback(void* raw, DsLattice& lattice, DsLatticePart part,
                                      bool pre, uint64_t) {
  DsRuntimeSequenceTest& player = *(DsRuntimeSequenceTest*)raw;
  if (part != DS_LATTICE_SEQ_1 || pre) return true;
  return dsSeqPlayStep(player.track, player.harmony, player.pending, player.runtime->notes,
                       false, 1, NULL, 0, 1, 70, 50, lattice.parts[part].downbeat,
                       1, 0) == DS_SEQ_PLAYED;
}

TEST(ds_runtime_sequence_midi_uses_sprocket_accent_phase) {
  linn::reset();
  DsRuntime runtime;
  CHECK(dsRuntimeTestInit(runtime));
  DsRuntimeSequenceTest player = {};
  player.runtime = &runtime;
  dsSeqInitTrack(player.track);
  player.track.cursor.playing = true;
  player.track.lengths[0] = 2;
  player.track.rows[0][0] = 1;
  player.track.rows[0][1] = 1;
  CHECK(dsSetChord(player.harmony, 1, 1, false, 0));
  CHECK(dsRuntimeService(runtime, 10417, 1, 24, dsRuntimeSequenceCallback, &player));
  CHECK(dsRuntimeService(runtime, 260417, 24, 24, dsRuntimeSequenceCallback, &player));
  CHECK(dsRuntimeService(runtime, 270834, 1, 24, dsRuntimeSequenceCallback, &player));
  CHECK_EQ(player.track.cursor.position, 2);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 36, 88, 0x80, 36, 0,
                              0x90, 36, 127, 0x80, 36, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_runtime_sequence_pending_preserves_unsent_notes) {
  linn::reset();
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  DsSeqTrack track;
  dsSeqInitTrack(track);
  track.cursor.playing = true;
  track.poolMode = 2;
  track.polyphony = 3;
  track.rows[0][0] = 7;
  DsSeqPending pending = {};
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(dsSeqPlayStep(track, harmony, pending, notes, false, 1, NULL, 0,
                         1, 70, 0, false, 48, 0), DS_SEQ_PENDING);
  CHECK_EQ(pending.next, 1);
  CHECK_EQ(pending.count, 3);
  CHECK_EQ(track.cursor.position, 1);
  CHECK_EQ(dsSeqPlayStep(track, harmony, pending, notes, false, 1, NULL, 0,
                         1, 70, 0, false, 48, 0), DS_SEQ_PENDING);
  CHECK_EQ(track.cursor.position, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsSeqFlushPending(pending, notes), DS_SEQ_PLAYED);
  CHECK_EQ(pending.count, 0);
  CHECK_EQ(notes.activeCount, 3);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 40, 88, 0x90, 43, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

struct DsRuntimeThreeTracks {
  DsRuntime* runtime;
  DsSeqTrack tracks[3];
  DsSeqPending pending[3];
  DsNoteMapContext harmony;
};

static bool dsRuntimeThreeTracksCallback(void* raw, DsLattice& lattice, DsLatticePart part,
                                         bool pre, uint64_t) {
  if (pre || part < DS_LATTICE_SEQ_1 || part > DS_LATTICE_SEQ_3) return true;
  DsRuntimeThreeTracks& player = *(DsRuntimeThreeTracks*)raw;
  byte index = part - DS_LATTICE_SEQ_1;
  return dsSeqPlayStep(player.tracks[index], player.harmony, player.pending[index],
                       player.runtime->notes, false, 1, NULL, 0, index + 1, 70, 0,
                       lattice.parts[part].downbeat, 1, 0) == DS_SEQ_PLAYED;
}

TEST(ds_runtime_sequence_three_tracks_use_independent_channels) {
  linn::reset();
  DsRuntime runtime;
  CHECK(dsRuntimeTestInit(runtime));
  DsRuntimeThreeTracks player = {};
  player.runtime = &runtime;
  CHECK(dsSetChord(player.harmony, 1, 1, false, 0));
  for (byte i = 0; i < 3; ++i) {
    dsSeqInitTrack(player.tracks[i]);
    player.tracks[i].cursor.playing = true;
    player.tracks[i].rows[0][0] = 1u << i;
  }
  CHECK(dsRuntimeService(runtime, 10417, 1, 4, dsRuntimeThreeTracksCallback, &player));
  CHECK(dsRuntimeService(runtime, 20834, 1, 4, dsRuntimeThreeTracksCallback, &player));
  CHECK_EQ(runtime.notes.activeCount, 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 36, 88, 0x91, 40, 88, 0x92, 43, 88,
                              0x80, 36, 0, 0x81, 40, 0, 0x82, 43, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_runtime_schedules_player_and_note_expiry) {
  linn::reset();
  DsRuntime runtime;
  CHECK(dsRuntimeTestInit(runtime));
  DsRuntimeTestPlayer player = {&runtime, 0};
  CHECK(dsRuntimeService(runtime, 10417, 4, 4, dsRuntimeTestPlay, &player));
  CHECK_EQ(player.chords, 1);
  CHECK_EQ(runtime.notes.activeCount, 1);
  CHECK(dsRuntimeService(runtime, 20834, 4, 4, dsRuntimeTestPlay, &player));
  CHECK_EQ(runtime.notes.activeCount, 0);
  CHECK_EQ(runtime.lattice.transport, 2);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 60, 88, 0x80, 60, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_runtime_ages_notes_while_paused) {
  linn::reset();
  DsRuntime runtime;
  CHECK(dsRuntimeTestInit(runtime));
  CHECK_EQ(dsMidiRequest(runtime.notes, 64, 100, 1, 2, 0), DS_MIDI_ACCEPTED);
  runtime.lattice.enabled = false;
  CHECK(dsRuntimeService(runtime, 10417, 4, 4, dsRuntimeTestNoop, NULL));
  CHECK_EQ(runtime.notes.activeCount, 1);
  CHECK(dsRuntimeService(runtime, 20834, 4, 4, dsRuntimeTestNoop, NULL));
  CHECK_EQ(runtime.notes.activeCount, 0);
  CHECK_EQ(runtime.lattice.transport, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 6);
  if (out.size() == 6) CHECK_EQ(out[3], 0x80);
}

TEST(ds_runtime_fault_panics_and_retries_blocked_cleanup) {
  linn::reset();
  DsRuntime runtime;
  CHECK(dsRuntimeTestInit(runtime));
  CHECK_EQ(dsMidiRequest(runtime.notes, 60, 100, 1, 48, 0), DS_MIDI_ACCEPTED);
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(!dsRuntimeService(runtime, 104167, 2, 3, dsRuntimeTestNoop, NULL));
  CHECK(runtime.fault);
  CHECK(runtime.notes.panic);
  CHECK_EQ(runtime.notes.activeCount, 1);
  CHECK(!dsRuntimeService(runtime, 104167, 2, 3, dsRuntimeTestNoop, NULL));
  CHECK(runtime.outputBlocked);
  CHECK_EQ(runtime.notes.activeCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(!dsRuntimeService(runtime, 104167, 2, 3, dsRuntimeTestNoop, NULL));
  CHECK(!runtime.outputBlocked);
  CHECK_EQ(runtime.notes.activeCount, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) CHECK_EQ(out[0], 0x80);
}
