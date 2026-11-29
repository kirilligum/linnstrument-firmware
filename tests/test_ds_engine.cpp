/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsTestRandom { byte calls; byte upper[16]; };
static byte dsTestDrawOne(void* raw, byte maximum) {
  DsTestRandom& random = *(DsTestRandom*)raw;
  if (random.calls < sizeof(random.upper)) random.upper[random.calls] = maximum;
  ++random.calls;
  return 1;
}

static bool dsTestEngineInit(DsEngine& engine, DsTestRandom& random) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  return dsEngineInit(engine, 0, 120, divisions, swings, dsTestDrawOne, &random);
}

TEST(ds_engine_strum_preserves_order_silent_timing_and_interrupts) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(engine.runtime.clock.beatMicros, 500000u);
  engine.chord.steps[0][0] = engine.chord.steps[0][1] = engine.chord.steps[0][2] = 1;
  engine.chord.strumStyle = 3;
  engine.chord.ramp = -100;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.pendingCount, 3);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 55), engine.chord.duration);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 52), 0);
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  engine.chord.channel = 2;
  engine.serviceMicros = 166666;
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 52), engine.chord.duration);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 128 + 52), 0);
  CHECK_EQ(engine.chord.pendingCount, 3);
  engine.serviceMicros = 333333;
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 48), 0);
  CHECK_EQ(engine.chord.pendingCount, 0);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.pendingCount, 3);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.pendingCount, 3);
  CHECK_EQ(engine.chord.pendingNext, 1);
  CHECK(dsInternalClockSetTempo(engine.runtime.clock, engine.serviceMicros, 60, 65535));
  CHECK_EQ(engine.runtime.clock.beatMicros, 1000000u);
}

TEST(ds_engine_strum_retries_midi_backpressure_and_cancels_on_panic) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  engine.chord.strumStyle = 2;
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.pendingNext, 1);
  engine.serviceMicros = 166666;
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PENDING);
  CHECK_EQ(engine.chord.pendingNext, 1);
  linn::drainMidi();
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  CHECK_EQ(engine.chord.pendingNext, 2);
  CHECK(engine.chord.strum.active);
  dsRuntimeBeginPanic(engine.runtime);
  dsEngineFinishService(engine, engine.serviceMicros, false, true);
  CHECK(!engine.chord.strum.active);
  CHECK_EQ(engine.chord.pendingCount, 0);
}

TEST(ds_engine_pause_at_zero_applies_division_like_pinned_lua) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  CHECK(dsSprocketQueueDivision(engine.runtime.lattice.parts[DS_LATTICE_CHORD], 24));
  CHECK(dsEngineRequestPause(engine));
  CHECK(dsEngineService(engine, 10417, 1, 32));
  FILE* file = std::fopen("tests/fixtures/dreamsequence/lattice_pause_zero.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned transport, phase, division, chordPhase, downbeat, remaining;
  CHECK_EQ(std::sscanf(line, "%u,%u,%u,%u,%u,%u", &transport, &phase, &division,
                       &chordPhase, &downbeat, &remaining), 6);
  std::fclose(file);
  const DsSprocket& chord = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  CHECK_EQ(engine.runtime.lattice.transport, transport);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase, phase);
  CHECK_EQ(chord.division, division);
  CHECK_EQ(chord.phase, chordPhase);
  CHECK_EQ(chord.downbeat, downbeat != 0);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 2047), remaining);
}

TEST(ds_engine_pause_matches_pinned_lua_trace) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase = 1;
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  CHECK(dsEngineRequestPause(engine));
  FILE* file = std::fopen("tests/fixtures/dreamsequence/lattice_pause.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned pulse, transport, phase, enabled, remaining, cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    CHECK_EQ(std::sscanf(line, "%u,%u,%u,%u,%u", &pulse, &transport, &phase, &enabled, &remaining), 5);
    if (pulse == 19) CHECK(dsEngineResumePause(engine));
    CHECK(dsEngineService(engine, pulse * 10417, 1, 32));
    CHECK_EQ(engine.runtime.lattice.transport, transport);
    CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase, phase);
    CHECK_EQ(engine.runtime.lattice.enabled, enabled != 0);
    CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 2047), remaining);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 19u);
}

TEST(ds_engine_pause_waits_for_sixteenth_and_preserves_note_lifetimes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase = 1;
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  CHECK_EQ(dsMidiRequest(engine.runtime.notes, 127, 100, 16, 100, 0), DS_MIDI_ACCEPTED);
  CHECK(dsEngineRequestPause(engine));
  CHECK(!dsEngineRequestPause(engine));
  for (uint32_t pulse = 1; pulse <= 11; ++pulse) CHECK(dsEngineService(engine, pulse * 10417, 1, 32));
  CHECK(engine.transportPauseRequested);
  CHECK(!engine.transportPaused);
  CHECK_EQ(engine.runtime.lattice.transport, 11u);
  byte chordPosition = engine.chord.position;
  CHECK(dsEngineService(engine, 12 * 10417, 1, 32));
  CHECK(!engine.transportPauseRequested);
  CHECK(engine.transportPaused);
  CHECK(!engine.runtime.lattice.enabled);
  CHECK_EQ(engine.runtime.lattice.transport, 11u);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_SIXTEENTH].phase, 12);
  CHECK_EQ(engine.chord.position, chordPosition);
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) CHECK(!engine.runtime.lattice.parts[i].enabled);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 2047), 88);
  for (uint32_t pulse = 13; pulse <= 18; ++pulse) CHECK(dsEngineService(engine, pulse * 10417, 1, 32));
  CHECK_EQ(engine.runtime.lattice.transport, 11u);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 2047), 82);
  CHECK(dsEngineResumePause(engine));
  CHECK(engine.runtime.lattice.enabled);
  CHECK(!engine.transportPaused);
  CHECK(dsEngineService(engine, 19 * 10417, 1, 32));
  CHECK_EQ(engine.runtime.lattice.transport, 12u);
  CHECK(dsEngineRequestPause(engine));
  CHECK(dsEngineCancelPause(engine));
  CHECK(!engine.transportPauseRequested);
  CHECK(!dsEngineCancelPause(engine));
}

struct DsTestChordLookup { DsCustomChordStatus status; byte scale, pattern, degree, step; };
static DsCustomChordStatus dsTestLookup(void* raw, byte scale, byte pattern, byte degree,
                                        byte step, uint32_t& intervals) {
  DsTestChordLookup& lookup = *(DsTestChordLookup*)raw;
  lookup.scale = scale;
  lookup.pattern = pattern;
  lookup.degree = degree;
  lookup.step = step;
  intervals = 1u | (1u << 7) | (1u << 16);
  return lookup.status;
}

TEST(ds_engine_custom_chord_updates_output_and_harmony) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsTestChordLookup lookup = {DS_CUSTOM_PRESENT, 0, 0, 0, 0};
  engine.chordLookup = dsTestLookup;
  engine.chordLookupContext = &lookup;
  engine.chord.steps[0][0] = 1;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(lookup.scale, 1);
  CHECK_EQ(lookup.pattern, 0);
  CHECK_EQ(lookup.degree, 1);
  CHECK_EQ(lookup.step, 0);
  CHECK_EQ(engine.harmony.rawCount, 3);
  CHECK_EQ(engine.harmony.raw[1], 7);
  CHECK_EQ(engine.harmony.raw[2], 16);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 48, 88, 0x90, 55, 88, 0x90, 64, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_custom_lookup_busy_does_not_advance) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsTestChordLookup lookup = {DS_CUSTOM_BUSY, 0, 0, 0, 0};
  engine.chordLookup = dsTestLookup;
  engine.chordLookupContext = &lookup;
  engine.chord.lengths[0] = 1;
  engine.chord.position = 1;
  engine.chord.queuedPattern = 1;
  engine.chord.steps[1][0] = 5;
  CHECK(!dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.activePattern, 0);
  CHECK_EQ(engine.chord.queuedPattern, 1);
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.harmony.degree, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  lookup.status = DS_CUSTOM_DEFAULT;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.activePattern, 1);
  CHECK_EQ(engine.harmony.degree, 5);
}

TEST(ds_engine_chord_starts_sequence_before_its_step) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  engine.chord.duration = 1;
  engine.tracks[0].sequence.cursor.startMode = 3;
  engine.tracks[0].sequence.rows[0][0] = 1;
  engine.tracks[0].channel = 2;
  engine.tracks[0].duration = 1;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 1);
  CHECK(dsEngineService(engine, 20834, 1, 4));
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 48, 88, 0x90, 52, 88, 0x90, 55, 88, 0x91, 36, 88,
    0x80, 48, 0, 0x80, 52, 0, 0x80, 55, 0, 0x81, 36, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_chord_empty_queue_and_ramp) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.lengths[0] = 2;
  engine.chord.lengths[1] = 1;
  engine.chord.steps[0][0] = 1;
  engine.chord.steps[1][0] = 5;
  engine.chord.ramp = -100;
  engine.chord.queuedPattern = 1;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.harmony.degree, 1);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.harmony.degree, 1);
  CHECK_EQ(engine.chord.activePattern, 0);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.activePattern, 1);
  CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.harmony.degree, 5);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 48, 88, 0x90, 52, 44, 0x90, 55, 88, 0x90, 59, 44};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_chord_pending_snapshots_destination) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 15), DS_PARAM_READY);
  engine.chord.steps[0][0] = 1;
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.pendingCount, 3);
  CHECK_EQ(engine.chord.pendingNext, 1);
  engine.chord.channel = 2;
  engine.chord.duration = 1;
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  CHECK_EQ(dsMidiRemaining(engine.runtime.notes, 52), 192);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 52, 88, 0x90, 55, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_drives_three_tracks_and_rng) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte i = 0; i < 3; ++i) {
    engine.tracks[i].sequence.cursor.playing = true;
    engine.tracks[i].sequence.rows[0][0] = 1u << i;
    engine.tracks[i].channel = i + 1;
    engine.tracks[i].duration = 1;
  }
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(random.calls, 3);
  CHECK_EQ(random.upper[0], 100);
  CHECK(dsEngineService(engine, 20834, 1, 4));
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 36, 88, 0x91, 40, 88, 0x92, 43, 88,
                              0x80, 36, 0, 0x81, 40, 0, 0x82, 43, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_pool_draw_order_and_probability) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsSeqTrack& track = engine.tracks[0].sequence;
  track.cursor.playing = true;
  track.rows[0][0] = 7;
  track.poolMode = 4;
  track.polyphony = 3;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(random.calls, 3);
  CHECK_EQ(random.upper[0], 100);
  CHECK_EQ(random.upper[1], 3);
  CHECK_EQ(random.upper[2], 2);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 40, 88, 0x90, 43, 88, 0x90, 36, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_engine_backpressure_fault_cancels_future_notes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsSeqTrack& track = engine.tracks[0].sequence;
  track.cursor.playing = true;
  track.rows[0][0] = 7;
  track.poolMode = 2;
  track.polyphony = 3;
  for (int i = 0; i < 1022; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsEngineService(engine, 10417, 1, 32));
  CHECK(engine.runtime.outputBlocked);
  CHECK_EQ(engine.tracks[0].pending.count, 3);
  CHECK_EQ(engine.tracks[0].pending.next, 1);
  CHECK(!dsEngineService(engine, 260417, 24, 32));
  CHECK(engine.runtime.fault);
  CHECK(engine.runtime.notes.panic);
  CHECK_EQ(engine.tracks[0].pending.count, 0);
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(!dsEngineService(engine, 260417, 1, 32));
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  linn::drainMidi();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), 3);
  if (out.size() == 3) CHECK_EQ(out[0], 0x80);
}

TEST(ds_engine_silent_voice_advances_without_notes_or_virtual_resources) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  const uint16_t targets[] = {DS_TARGET_CHORD_VOICE, (DS_TARGET_SEQ_MUTE_1 + 1),
    (DS_TARGET_SEQ_MUTE_1 + 1) + DS_TARGET_SEQ_STRIDE, (DS_TARGET_SEQ_MUTE_1 + 1) + 2 * DS_TARGET_SEQ_STRIDE,
    DS_TARGET_MIDI_VOICE, DS_TARGET_CV_VOICE};
  for (byte i = 0; i < 6; ++i) {
    CHECK_EQ(dsEngineParamSet(&engine, targets[i], false, 1), DS_PARAM_READY);
    double selected = 0; CHECK_EQ(dsEngineParamGet(&engine, targets[i], false, selected), DS_PARAM_READY);
    CHECK_EQ(selected, 1.0);
  }
  engine.chord.steps[0][0] = 1;
  CHECK(dsEngineAdvanceChord(engine)); CHECK_EQ(engine.chord.position, 1);
  CHECK_EQ(engine.harmony.degree, 1); CHECK_EQ(engine.runtime.notes.activeCount, 0);
  engine.tracks[0].sequence.cursor.playing = true;
  engine.tracks[0].sequence.rows[0][0] = 1;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_SEQ_1, false, 0));
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 1); CHECK_EQ(engine.tracks[0].pending.count, 0);
  engine.chord.strumStyle = 2; engine.chord.steps[0][1] = 1;
  CHECK(dsEngineAdvanceChord(engine)); CHECK(engine.chord.strum.active);
  for (byte i = 1; i <= 10 && engine.chord.strum.active; ++i) {
    engine.serviceMicros = (uint32_t)i * 1000000u;
    CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  }
  CHECK(!engine.chord.strum.active); CHECK_EQ(engine.chord.pendingCount, 0);
  DsSeqPending pending = {}; pending.count = 2; pending.voice = DS_VOICE_SILENT;
  pending.notes[0] = 60; pending.notes[1] = 64;
  CHECK_EQ(dsEngineFlushSequence(engine, pending), DS_SEQ_PLAYED); CHECK_EQ(pending.count, 0);
  engine.midiHarmonizer.enabled = true;
  CHECK(dsEngineMidiInput(engine, 36, 100)); CHECK_EQ(engine.midiPendingCount, 1);
  CHECK_EQ(dsEngineFlushMidiInput(engine), DS_HARM_SILENT); CHECK_EQ(engine.midiPendingCount, 0);
  engine.cvHarmonizer.config.enabled = true;
  CHECK(dsEngineCvTrigger(engine, 0)); CHECK(engine.cvHarmonizer.hasPrevious);
  CHECK_EQ(engine.runtime.notes.activeCount, 0); CHECK(midiOutQueue.empty());
}

TEST(ds_engine_silent_voice_does_not_cancel_prior_strum) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1; engine.chord.strumStyle = 2;
  CHECK(dsEngineAdvanceChord(engine)); CHECK(engine.chord.strum.active);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY);
  for (byte i = 1; i <= 10 && engine.chord.strum.active; ++i) {
    engine.serviceMicros = (uint32_t)i * 1000000u;
    CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  }
  CHECK(!engine.chord.strum.active); linn::drainMidi();
  CHECK(!host::serialOutput().empty());
}
