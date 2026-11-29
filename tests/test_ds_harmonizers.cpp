/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_harmonizer_fractional_dynamics_matches_reference_arithmetic) {
  uint32_t state = 0x75a92d31u;
  for (int i = 0; i < 20000; ++i) {
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    double input = (double)(state % 10000001u) / 100000.0;
    int16_t delta = (int16_t)((state >> 24) % 201) - 100;
    double expected = input + delta;
    if (expected < 0) expected = 0;
    if (expected > 100) expected = 100;
    double actual = -1;
    CHECK(dsVelocityAddModulation(input, delta, actual));
    CHECK_EQ(actual, expected);
    byte velocity = 255;
    CHECK(dsVelocityUnramped(actual, velocity));
    CHECK_EQ(velocity, (byte)((expected * 0.01) * 127.0));
  }
  double output = 42;
  CHECK(!dsVelocityAddModulation(-1, 0, output)); CHECK_EQ(output, 42);
  CHECK(!dsVelocityAddModulation(101, 0, output)); CHECK_EQ(output, 42);
}

static DsHarmonizerConfig dsTestHarmonizerConfig() {
  DsHarmonizerConfig config = {70, 24, 9, 2, 0, 0, true};
  return config;
}

static byte dsHarmEngineDraw(void*, byte) { return 1; }
static bool dsHarmEngineInit(DsEngine& engine) {
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  return dsEngineInit(engine, 0, 120, divisions, swings, dsHarmEngineDraw, NULL);
}

TEST(ds_harmonizer_fractional_midi_dynamics_survive_queue_and_song_settings) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 70.5), DS_PARAM_READY);
  DsMidiHarmonizerSettings settings, decoded = {};
  byte encoded[DS_MIDI_HARMONIZER_CONFIG_BYTES];
  CHECK(dsMidiHarmonizerSettingsCapture(engine, settings));
  CHECK(dsMidiHarmonizerSettingsEncode(settings, encoded, sizeof(encoded)));
  CHECK(dsMidiHarmonizerSettingsDecode(decoded, encoded, sizeof(encoded)));
  CHECK(decoded.config.dynamics == 70.5);
  CHECK(dsEngineMidiInput(engine, 36, 100));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineFlushMidiInput(engine), DS_HARM_PLAYED);
  linn::drainMidi();
  const std::vector<byte>& output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[2], 89);
}

TEST(ds_harmonizer_fractional_cv_dynamics_reach_midi_and_core_settings) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  engine.cvHarmonizer.config.enabled = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 70.5), DS_PARAM_READY);
  DsCoreSettings settings, decoded = {};
  byte encoded[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsCapture(engine, settings));
  CHECK(dsCoreSettingsEncode(engine, settings, encoded, sizeof(encoded)));
  CHECK(dsCoreSettingsDecode(engine, decoded, encoded, sizeof(encoded)));
  bool found = false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) if (dsCoreSettingsTargets[i] == DS_TARGET_CV_DYNAMICS) {
    CHECK(decoded.values[i] == 70.5);
    found = true;
  }
  CHECK(found);
  CHECK(dsEngineCvTrigger(engine, 0));
  linn::drainMidi();
  const std::vector<byte>& output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[2], 89);
}

static DsEventRead dsHarmonizerFractionalRead(void*, byte, byte, byte, DsEventRecord&) {
  return DS_EVENT_ABSENT;
}

TEST(ds_harmonizer_fractional_event_operations_update_both_targets) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsHarmonizerFractionalRead, NULL));
  const uint16_t targets[] = {DS_TARGET_MIDI_DYNAMICS, DS_TARGET_CV_DYNAMICS};
  for (byte i = 0; i < 2; ++i) {
    DsEventRecord event = {};
    event.target = targets[i]; event.operation = DS_PARAM_SET; event.value = 50.25;
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress status = DS_EVENT_OP_PENDING;
    for (byte j = 0; j < 16 && status == DS_EVENT_OP_PENDING; ++j) status = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(status, DS_EVENT_OP_DONE);
    event.operation = DS_PARAM_INCREMENT; event.value = 0.5;
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    status = DS_EVENT_OP_PENDING;
    for (byte j = 0; j < 16 && status == DS_EVENT_OP_PENDING; ++j) status = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(status, DS_EVENT_OP_DONE);
    double result = 0;
    CHECK_EQ(dsEngineParamGet(&engine, targets[i], false, result), DS_PARAM_READY);
    CHECK(result == 50.75);
    CHECK(engine.midiHarmonizer.dynamics == 50.75);
    CHECK(engine.cvHarmonizer.config.dynamics == (i == 0 ? 70 : 50.75));
  }
}

TEST(ds_harmonizer_fractional_cv_pending_keeps_captured_velocity) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  engine.cvHarmonizer.config.enabled = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 70.5), DS_PARAM_READY);
  for (int i = 0; i < 1024 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(!midiQueueHasRoom(4));
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK(engine.cvPending.active);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 10), DS_PARAM_READY);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsEngineFlushCv(engine), DS_HARM_PLAYED);
  linn::drainMidi();
  const std::vector<byte>& output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[2], 89);
}

TEST(ds_harmonizer_engine_clock_samples_lfo_and_retriggers_on_empty_chord) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  engine.cvHarmonizer.config = dsTestHarmonizerConfig();
  engine.cvHarmonizer.autoRest = true;
  CHECK(dsEngineSetCvSource(engine, 1, 12000000, 12000000));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 1), DS_PARAM_READY);
  engine.lfos[0].wave = DS_LFO_SQUARE;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(engine.runtime.notes.activeCount, 1);
  CHECK_EQ(engine.cvHarmonizer.previousNote, 36);
  CHECK(!engine.cvHarmonizer.chordRetrigger);
  CHECK(dsEngineAdvanceChord(engine));
  CHECK(engine.cvHarmonizer.chordRetrigger);
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK(!engine.cvHarmonizer.chordRetrigger);
  linn::drainMidi();
  const uint8_t expected[] = {0x91, 36, 88, 0x81, 36, 0, 0x91, 36, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_harmonizer_engine_pending_keeps_original_note_and_route) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  engine.cvHarmonizer.config = dsTestHarmonizerConfig();
  engine.cvHarmonizer.autoRest = true;
  CHECK(dsEngineSetCvSource(engine, 1, 0, 0));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 1), DS_PARAM_READY);
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK(engine.cvPending.active);
  CHECK_EQ(engine.cvPending.note, 36);
  CHECK(engine.runtime.outputBlocked);
  CHECK(!dsEngineCvTrigger(engine, 12000000));
  engine.cvHarmonizer.config.channel = 5;
  CHECK(dsEngineSetCvSource(engine, 1, 12000000, 0));
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK(!engine.cvPending.active);
  linn::drainMidi();
  const uint8_t expected[] = {0x91, 36, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_harmonizer_engine_source_validation_and_exit_cancel) {
  linn::reset();
  DsEngine engine;
  CHECK(dsHarmEngineInit(engine));
  CHECK(!dsEngineSetCvSource(engine, 5, 0, 0));
  CHECK(!dsEngineSetCvSource(engine, 1, INT32_MAX, 1));
  CHECK(!dsEngineSetCvSource(engine, 1, 0, -1));
  CHECK(dsEngineSetCvSource(engine, 4, -12000000, 12000000));
  CHECK_EQ(engine.cvSource, 4);
  DsMode mode;
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  engine.cvPending.active = true;
  CHECK(dsModeRequestExit(mode));
  CHECK(!engine.cvPending.active);
  CHECK(dsModeServiceExit(mode, 2048));
}

TEST(ds_harmonizer_midi_uses_configured_dynamics_and_timed_output) {
  linn::reset();
  DsHarmonizerConfig config = dsTestHarmonizerConfig();
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  harmony.tonic = 5;
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK_EQ(dsHarmonizerMidi(config, harmony, notes, 0x96, 60, 1), DS_HARM_PLAYED);
  CHECK_EQ(dsHarmonizerMidi(config, harmony, notes, 0x86, 60, 100), DS_HARM_SILENT);
  CHECK_EQ(dsHarmonizerMidi(config, harmony, notes, 0x96, 61, 0), DS_HARM_SILENT);
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(dsMidiRemaining(notes, 128 + 60), 24);
  for (byte i = 0; i < 24; ++i) dsMidiAgeNotes(notes);
  CHECK(dsMidiServiceNotes(notes, 2048));
  linn::drainMidi();
  const uint8_t expected[] = {0x91, 60, 88, 0x81, 60, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_harmonizer_midi_all_maps_and_input_notes) {
  linn::reset();
  DsHarmonizerConfig config = dsTestHarmonizerConfig();
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 3, false, 0));
  harmony.tonic = -2;
  for (byte i = 0; i < 8; ++i) harmony.masks[i] = 0x0fff;
  DsMidiNotes notes;
  for (byte map = 1; map <= 25; ++map) {
    config.map = map;
    for (int note = 0; note < 128; ++note) {
      if ((note & 63) == 0) linn::drainMidi();
      dsMidiNotesInit(notes);
      int32_t expected;
      CHECK(dsMapNote(harmony, map, note - 35, 0, expected));
      expected += 36;
      DsHarmonizerResult result = dsHarmonizerMidi(config, harmony, notes, 0x90, note, 99);
      if (expected >= 0 && expected <= 127) {
        CHECK_EQ(result, DS_HARM_PLAYED);
        uint16_t index = 128 + expected;
        CHECK(notes.active[index >> 3] & (1u << (index & 7)));
      }
      else {
        CHECK_EQ(result, DS_HARM_SILENT);
        CHECK_EQ(notes.activeCount, 0);
      }
    }
  }
}

TEST(ds_harmonizer_voltage_rounds_negative_ties_like_upstream) {
  linn::reset();
  CHECK_EQ(dsHarmonizerVoltageIndex(0), 1);
  CHECK_EQ(dsHarmonizerVoltageIndex(12000000), 13);
  CHECK_EQ(dsHarmonizerVoltageIndex(500000), 2);
  CHECK_EQ(dsHarmonizerVoltageIndex(-500000), 1);
  CHECK_EQ(dsHarmonizerVoltageIndex(-500001), 0);
  CHECK_EQ(dsHarmonizerVoltageIndex(-1500000), 0);
  CHECK_EQ(dsHarmonizerVoltageIndex(-1500001), -1);
}

TEST(ds_harmonizer_cv_retrigger_and_lfo_source) {
  linn::reset();
  DsCvHarmonizer cv = {};
  cv.config = dsTestHarmonizerConfig();
  cv.autoRest = true;
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  harmony.tonic = 5;
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_SQUARE, 1));
  int32_t volts = 0;
  CHECK(dsHarmonizerLfoVoltage(lfo, 12000000, 12000000, volts));
  CHECK_EQ(volts, 0);
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, volts), DS_HARM_PLAYED);
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, volts), DS_HARM_SILENT);
  cv.chordRetrigger = true;
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, volts), DS_HARM_PLAYED);
  CHECK(!cv.chordRetrigger);
  CHECK(dsLfoAdvance(lfo, 500000));
  CHECK(dsHarmonizerLfoVoltage(lfo, 12000000, 12000000, volts));
  CHECK_EQ(volts, 24000000);
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, volts), DS_HARM_PLAYED);
  linn::drainMidi();
  const uint8_t expected[] = {0x91, 36, 88, 0x81, 36, 0, 0x91, 36, 88, 0x91, 60, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_harmonizer_cv_busy_does_not_consume_retrigger) {
  linn::reset();
  DsCvHarmonizer cv = {};
  cv.config = dsTestHarmonizerConfig();
  cv.autoRest = true;
  cv.chordRetrigger = true;
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  for (int i = 0; i < 1023; ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, 0), DS_HARM_BUSY);
  CHECK(cv.chordRetrigger);
  CHECK(!cv.hasPrevious);
  linn::drainMidi();
  CHECK_EQ(dsHarmonizerCvSample(cv, harmony, notes, 0), DS_HARM_PLAYED);
  CHECK(!cv.chordRetrigger);
  CHECK(cv.hasPrevious);
}
