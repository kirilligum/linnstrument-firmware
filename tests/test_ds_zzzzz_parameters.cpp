/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_engine_preview_delta_is_side_effect_free_and_matches_live_edits) {
  linn::reset();
  const uint16_t targets[] = {DS_TARGET_TONIC, DS_TARGET_TEMPO, DS_TARGET_SCALE,
    DS_TARGET_CHORD_MUTE, DS_TARGET_SEQ_ROTATE_1, DS_TARGET_SEQ_SHIFT_1};
  const double amounts[] = {-100, -1, 0, 1, 100};
  for (byte t = 0; t < sizeof(targets) / sizeof(targets[0]); ++t) {
    for (byte a = 0; a < sizeof(amounts) / sizeof(amounts[0]); ++a) {
      DsEngine engine;
      DsTestRandom random = {};
      CHECK(dsTestEngineInit(engine, random));
      double initial = 0;
      CHECK_EQ(dsEngineParamGet(&engine, targets[t], false, initial), DS_PARAM_READY);
      byte before[sizeof(engine)];
      memcpy(before, &engine, sizeof(engine));
      double preview = -999;
      CHECK_EQ(dsEnginePreviewDelta(engine, targets[t], initial, amounts[a], preview), DS_PARAM_READY);
      CHECK(!memcmp(before, &engine, sizeof(engine)));
      if (targets[t] == DS_TARGET_SEQ_ROTATE_1 && amounts[a] == -1) CHECK_EQ(preview, 15);
      if (targets[t] == DS_TARGET_SEQ_SHIFT_1 && amounts[a] == -1) CHECK_EQ(preview, 11);
      CHECK_EQ(dsEngineParamDelta(&engine, targets[t], amounts[a]), DS_PARAM_READY);
      double applied = 0;
      CHECK_EQ(dsEngineParamGet(&engine, targets[t], false, applied), DS_PARAM_READY);
      CHECK(preview == applied);
    }
  }
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  double preview = 1234;
  CHECK_EQ(dsEnginePreviewDelta(engine, DS_TARGET_TONIC, 0, 0.5, preview), DS_PARAM_ERROR);
  CHECK_EQ(preview, 1234);
  CHECK_EQ(dsEnginePreviewDelta(engine, 65535, 1, 1, preview), DS_PARAM_ERROR);
  CHECK_EQ(preview, 1234);
  CHECK_EQ(dsEnginePreviewDelta(engine, DS_TARGET_SCALE, 1, 0.5, preview), DS_PARAM_READY);
  CHECK_EQ(preview, 2);
  CHECK_EQ(engine.harmony.scale, 1);
  CHECK_EQ(dsEnginePreviewDelta(engine, DS_TARGET_TEMPO, 120, 0.25, preview), DS_PARAM_READY);
  CHECK(preview == 120.25);
  CHECK(engine.runtime.clock.tempo == 120);
}

TEST(ds_engine_midi_harmonizer_parameters_and_readout) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_MIDI_DURATION, false, value), DS_PARAM_READY);
  CHECK_EQ(value, 10);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DURATION, false, 57), DS_PARAM_READY);
  CHECK_EQ(engine.midiHarmonizer.duration, 1536);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_MAP, false, 9), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_OCTAVE, false, -3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_CHANNEL, false, 16), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 40), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_PORT, false, 3), DS_PARAM_READY);
  CHECK_EQ(engine.midiInputPort, 1);
  CHECK_EQ(engine.midiHarmonizer.map, 9);
  CHECK_EQ(engine.midiHarmonizer.octave, -3);
  CHECK_EQ(engine.midiHarmonizer.channel, 16);
  CHECK_EQ(engine.midiHarmonizer.dynamics, 40);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_VOICE, false, 2), DS_PARAM_ERROR);
  char text[40];
  CHECK(dsPanelOptionText(DS_TARGET_MIDI_MAP, 9, text, sizeof(text)));
  CHECK(std::strcmp(text, "KIT") == 0);
  CHECK(dsPanelOptionText(DS_TARGET_MIDI_VOICE, 1, text, sizeof(text)));
  CHECK(std::strcmp(text, "MIDI") == 0);
  boolean duration = false;
  CHECK(dsPanelIsDivision(DS_TARGET_MIDI_DURATION, duration));
  CHECK(duration);
  CHECK(dsPanelIsPercent(DS_TARGET_MIDI_DYNAMICS));
}

TEST(ds_engine_param_targets_match_pinned_upstream_lookup) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_targets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned count = 0, matches = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned index;
    char id[100], type[24];
    int fields = std::sscanf(line, "%u,%99[^,],%23s", &index, id, type);
    CHECK_EQ(fields, 3);
    if (fields != 3) continue;
    if (std::strcmp(id, "tonic") == 0) { CHECK_EQ(index, DS_TARGET_TONIC); ++matches; }
    if (std::strcmp(id, "scale") == 0) { CHECK_EQ(index, DS_TARGET_SCALE); ++matches; }
    if (std::strcmp(id, "clock_tempo") == 0) { CHECK_EQ(index, DS_TARGET_TEMPO); ++matches; }
    if (std::strcmp(id, "next_arranger_pos") == 0) { CHECK_EQ(index, DS_TARGET_NEXT_ARRANGER); ++matches; }
    if (std::strcmp(id, "chord_mute") == 0) { CHECK_EQ(index, DS_TARGET_CHORD_MUTE); ++matches; }
    const char* chordNumbers[] = {"chord_pattern_length", "chord_channel", "chord_octave", "chord_range",
      "chord_notes", "chord_inversion", "chord_dynamics", "chord_dynamics_ramp"};
    const uint16_t chordNumberTargets[] = {DS_TARGET_CHORD_LENGTH, DS_TARGET_CHORD_CHANNEL, DS_TARGET_CHORD_OCTAVE,
      DS_TARGET_CHORD_RANGE, DS_TARGET_CHORD_NOTES, DS_TARGET_CHORD_INVERSION, DS_TARGET_CHORD_DYNAMICS, DS_TARGET_CHORD_RAMP};
    for (byte i = 0; i < 8; ++i) if (std::strcmp(id, chordNumbers[i]) == 0) {
      CHECK_EQ(index, chordNumberTargets[i]);
      ++matches;
    }
    const char* globalSwings[] = {"crow_clock_swing", "chord_swing", "cv_harm_swing"};
    const uint16_t globalSwingTargets[] = {DS_TARGET_CROW_CLOCK_SWING, DS_TARGET_CHORD_SWING, DS_TARGET_CV_SWING};
    for (byte i = 0; i < 3; ++i) if (std::strcmp(id, globalSwings[i]) == 0) {
      CHECK_EQ(index, globalSwingTargets[i]);
      ++matches;
    }
    const char* chordTiming[] = {"chord_div_index", "chord_duration_index"};
    const uint16_t chordTimingTargets[] = {DS_TARGET_CHORD_DIVISION, DS_TARGET_CHORD_DURATION};
    for (byte i = 0; i < 2; ++i) if (std::strcmp(id, chordTiming[i]) == 0) {
      CHECK_EQ(index, chordTimingTargets[i]);
      ++matches;
    }
    const char* generators[] = {"event_chord_gen", "event_seq_gen", "event_gen"};
    const uint16_t generatorTargets[] = {DS_TARGET_CHORD_GENERATE, DS_TARGET_SEQ_GENERATE, DS_TARGET_GENERATE};
    for (byte i = 0; i < 3; ++i) if (std::strcmp(id, generators[i]) == 0) {
      CHECK_EQ(index, generatorTargets[i]);
      CHECK(std::strcmp(type, "function") == 0);
      ++matches;
    }
    const char* prefixes[] = {"seq_mute_", "seq_grid_", "seq_start_on_", "seq_reset_on_", "seq_note_map_",
                              "seq_start_", "seq_reset_", "seq_pattern_change_", "seq_pattern_"};
    const uint16_t bases[] = {DS_TARGET_SEQ_MUTE_1, DS_TARGET_SEQ_GRID_1, DS_TARGET_SEQ_START_ON_1,
                              DS_TARGET_SEQ_RESET_ON_1, DS_TARGET_SEQ_NOTE_MAP_1,
                              DS_TARGET_SEQ_START_1, DS_TARGET_SEQ_RESET_1, DS_TARGET_SEQ_CHANGE_1,
                              DS_TARGET_SEQ_PATTERN_1};
    for (byte track = 1; track <= 3; ++track) for (byte kind = 0; kind < 9; ++kind) {
      char expected[50];
      std::snprintf(expected, sizeof(expected), "%s%u", prefixes[kind], track);
      if (std::strcmp(id, expected) == 0) {
        CHECK_EQ(index, bases[kind] + (track - 1) * DS_TARGET_SEQ_STRIDE);
        CHECK(std::strcmp(type, "param") == 0);
        ++matches;
      }
    }
    const char* numberPrefixes[] = {"seq_channel_", "seq_polyphony_", "seq_pattern_length_", "seq_octave_",
      "seq_accent_", "seq_dynamics_", "seq_probability_", "seq_swing_", "seq_div_index_", "seq_duration_index_",
      "seq_pattern_rotate_", "seq_loop_rotate_", "seq_shift_"};
    const uint16_t numberBases[] = {DS_TARGET_SEQ_CHANNEL_1, DS_TARGET_SEQ_POLYPHONY_1, DS_TARGET_SEQ_LENGTH_1,
      DS_TARGET_SEQ_OCTAVE_1, DS_TARGET_SEQ_ACCENT_1, DS_TARGET_SEQ_DYNAMICS_1, DS_TARGET_SEQ_PROBABILITY_1,
      DS_TARGET_SEQ_SWING_1, DS_TARGET_SEQ_DIVISION_1, DS_TARGET_SEQ_DURATION_1,
      DS_TARGET_SEQ_ROTATE_1, DS_TARGET_SEQ_LOOP_ROTATE_1, DS_TARGET_SEQ_SHIFT_1};
    for (byte track = 1; track <= 3; ++track) for (byte kind = 0; kind < 13; ++kind) {
      char expected[50];
      std::snprintf(expected, sizeof(expected), "%s%u", numberPrefixes[kind], track);
      if (std::strcmp(id, expected) == 0) {
        CHECK_EQ(index, numberBases[kind] + (track - 1) * DS_TARGET_SEQ_STRIDE);
        ++matches;
      }
    }
    for (byte track = 1; track <= 3; ++track) for (byte kind = 0; kind < 2; ++kind) {
      char expected[50];
      std::snprintf(expected, sizeof(expected), "shuffle_seq_%s%u", kind ? "loop" : "pattern", track);
      if (std::strcmp(id, expected) == 0) {
        CHECK_EQ(index, (kind ? DS_TARGET_SEQ_SHUFFLE_LOOP_1 : DS_TARGET_SEQ_SHUFFLE_1) +
                        (track - 1) * DS_TARGET_SEQ_STRIDE);
        CHECK(std::strcmp(type, "function") == 0);
        ++matches;
      }
    }
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 150u);
  CHECK_EQ(matches, 93u);
}

TEST(ds_engine_param_options_match_norns_set_and_delta) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_options.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int count, initial, operation, expected;
    double input;
    int fields = std::sscanf(line, "%d,%d,%d,%lf,%d", &count, &initial, &operation, &input, &expected);
    CHECK_EQ(fields, 5);
    if (fields != 5) continue;
    uint16_t target = count == 2 ? DS_TARGET_CHORD_MUTE : count == 4 ? DS_TARGET_SEQ_GRID_1 + DS_TARGET_SEQ_STRIDE :
      count == 5 ? DS_TARGET_SEQ_RESET_ON_1 + 2 * DS_TARGET_SEQ_STRIDE : count == 6 ? DS_TARGET_SEQ_START_ON_1 :
      DS_TARGET_SEQ_NOTE_MAP_1 + DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, target, false, initial), DS_PARAM_READY);
    DsParamCall result = operation ? dsEngineParamDelta(&engine, target, input) :
                                    dsEngineParamSet(&engine, target, false, input);
    CHECK_EQ(result, DS_PARAM_READY);
    double value = -1;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, value), DS_PARAM_READY);
    CHECK_EQ(value, expected);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 270);
}

TEST(ds_engine_param_targets_keep_tracks_and_controls_independent) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte track = 0; track < 3; ++track) {
    uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + offset, false, 2), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1 + offset, false, track + 2), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_START_ON_1 + offset, false, track + 2), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_RESET_ON_1 + offset, false, track + 1), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1 + offset, false, track + 10), DS_PARAM_READY);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_MUTE, false, 2), DS_PARAM_READY);
  CHECK(engine.chord.muted);
  for (byte track = 0; track < 3; ++track) {
    CHECK(engine.tracks[track].sequence.muted);
    CHECK_EQ(engine.tracks[track].sequence.poolMode, track + 2);
    CHECK_EQ(engine.tracks[track].sequence.cursor.startMode, track + 2);
    CHECK_EQ(engine.tracks[track].sequence.cursor.resetMode, track + 1);
    CHECK_EQ(engine.tracks[track].sequence.noteMap, track + 10);
  }
}

TEST(ds_engine_meter_changes_only_when_stopped_and_queues_divisions) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(engine.meterNumerator, 1);
  CHECK_EQ(engine.meterDenominator, 3);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 1.5), DS_PARAM_ERROR);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 99), DS_PARAM_BUSY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_DENOMINATOR, false, 1), DS_PARAM_BUSY);
  CHECK_EQ(engine.meterNumerator, 1);
  CHECK_EQ(engine.meterDenominator, 3);
  engine.runtime.lattice.enabled = false;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 99), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_MEASURE].queuedDivision, 4752);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_METRO].queuedDivision, 0);
  const uint16_t measure[] = {19008, 9504, 4752, 2376, 1188};
  const uint16_t metro[] = {96, 48, 24, 12, 6};
  for (byte denominator = 1; denominator <= 5; ++denominator) {
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_DENOMINATOR, false, denominator), DS_PARAM_READY);
    CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_MEASURE].queuedDivision, measure[denominator - 1]);
    CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_METRO].queuedDivision, metro[denominator - 1]);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 1), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_MEASURE].queuedDivision, 12);
  DsSprocket& measurePart = engine.runtime.lattice.parts[DS_LATTICE_MEASURE];
  bool pre = false, action = false;
  CHECK(dsSprocketBegin(measurePart, 0, pre));
  CHECK(pre);
  CHECK(dsSprocketEnd(measurePart, action));
  CHECK(action);
  CHECK_EQ(measurePart.division, 12);
  CHECK_EQ(measurePart.queuedDivision, 0);
  engine.transportPaused = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 2), DS_PARAM_BUSY);
  CHECK_EQ(engine.meterNumerator, 1);
  engine.transportPaused = false;
  engine.runtime.lattice.parts[DS_LATTICE_MEASURE].pulsePending = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_METER_NUMERATOR, false, 2), DS_PARAM_BUSY);
  CHECK_EQ(engine.meterNumerator, 1);
}

TEST(ds_engine_param_rejects_unknown_and_raw_without_changes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  double value = 123;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_SEQ_GRID_1, true, value), DS_PARAM_ERROR);
  CHECK_EQ(value, 123);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1, true, 4), DS_PARAM_ERROR);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 1);
  CHECK_EQ(dsEngineParamSet(&engine, 123, false, 2), DS_PARAM_ERROR);
  CHECK_EQ(dsEngineParamDelta(&engine, 65535, 1), DS_PARAM_ERROR);
  for (uint16_t target = 1; target <= 150; ++target) {
    boolean supported = target == DS_TARGET_TONIC || target == DS_TARGET_SCALE || target == DS_TARGET_TEMPO ||
      (target >= DS_TARGET_CROW_OUTPUT_1 && target < DS_TARGET_CROW_OUTPUT_1 + 4) ||
      target == DS_TARGET_NEXT_ARRANGER || target == DS_TARGET_CHORD_MUTE || target == DS_TARGET_CHORD_VOICE || target == DS_TARGET_CHORD_LENGTH ||
      (target >= DS_TARGET_CHORD_CHANNEL && target <= DS_TARGET_CHORD_INVERSION) ||
      target == DS_TARGET_CHORD_DYNAMICS || target == DS_TARGET_CHORD_RAMP ||
      (target >= DS_TARGET_CHORD_STRUM && target <= DS_TARGET_CHORD_STRUM_CURVE) ||
      target == DS_TARGET_CHORD_SWING || target == DS_TARGET_CROW_CLOCK_DIVISION || target == DS_TARGET_CROW_CLOCK_SWING || target == DS_TARGET_CV_SWING ||
      target == DS_TARGET_CHORD_DIVISION || target == DS_TARGET_CHORD_DURATION ||
      (target >= DS_TARGET_MIDI_VOICE && target <= DS_TARGET_CV_DYNAMICS);
    for (byte track = 0; track < 3; ++track) {
      uint16_t offset = track * DS_TARGET_SEQ_STRIDE;
      if (target == DS_TARGET_SEQ_MUTE_1 + offset || target == DS_TARGET_SEQ_MUTE_1 + 1 + offset || target == DS_TARGET_SEQ_GRID_1 + offset ||
          target == DS_TARGET_SEQ_START_ON_1 + offset || target == DS_TARGET_SEQ_RESET_ON_1 + offset ||
          target == DS_TARGET_SEQ_NOTE_MAP_1 + offset || target == DS_TARGET_SEQ_CHANGE_1 + offset ||
          target == DS_TARGET_SEQ_PATTERN_1 + offset || target == DS_TARGET_SEQ_CHANNEL_1 + offset ||
          target == DS_TARGET_SEQ_POLYPHONY_1 + offset || target == DS_TARGET_SEQ_LENGTH_1 + offset ||
          target == DS_TARGET_SEQ_OCTAVE_1 + offset || target == DS_TARGET_SEQ_ACCENT_1 + offset ||
          target == DS_TARGET_SEQ_DYNAMICS_1 + offset || target == DS_TARGET_SEQ_PROBABILITY_1 + offset ||
          target == DS_TARGET_SEQ_SWING_1 + offset || target == DS_TARGET_SEQ_DIVISION_1 + offset ||
          target == DS_TARGET_SEQ_DURATION_1 + offset || target == DS_TARGET_SEQ_ROTATE_1 + offset ||
          target == DS_TARGET_SEQ_LOOP_ROTATE_1 + offset || target == DS_TARGET_SEQ_SHIFT_1 + offset) supported = true;
    }
    CHECK_EQ(dsEngineParamGet(&engine, target, false, value), supported ? DS_PARAM_READY : DS_PARAM_ERROR);
  }
  uint64_t nanBits = 0x7ff8000000000000ull;
  double notANumber;
  memcpy(&notANumber, &nanBits, sizeof(nanBits));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1, false, notANumber), DS_PARAM_ERROR);
  CHECK_EQ(dsEngineParamDelta(&engine, DS_TARGET_SEQ_GRID_1, notANumber), DS_PARAM_ERROR);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 1);
  byte draw = 0;
  CHECK_EQ(dsEngineParamDraw(&engine, 2, draw), DS_PARAM_READY);
  CHECK_EQ(draw, 1);
  CHECK_EQ(random.calls, 1);
  CHECK_EQ(random.upper[0], 2);
}

struct DsRegistryEventTest {
  DsEventRecord records[3];
  byte count;
};

static DsEventRead dsRegistryEventRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& record) {
  DsRegistryEventTest& test = *(DsRegistryEventTest*)raw;
  if (segment != 1 || step != 1) return DS_EVENT_CORRUPT;
  if (lane > test.count) return DS_EVENT_ABSENT;
  record = test.records[lane - 1];
  return DS_EVENT_READY;
}
struct DsScaleLookupTest { bool busy; byte scale, pattern, degree, step; };
static DsCustomChordStatus dsScaleTestLookup(void* raw, byte scale, byte pattern, byte degree, byte step, uint32_t& intervals) {
  DsScaleLookupTest& state = *(DsScaleLookupTest*)raw;
  state.scale = scale; state.pattern = pattern; state.degree = degree; state.step = step;
  if (state.busy) return DS_CUSTOM_BUSY;
  intervals = 1u | (1u << 3);
  return DS_CUSTOM_PRESENT;
}
TEST(ds_mask_presets_match_pinned_lookup_and_preserve_interval_order) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/mask_presets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned index = 0;
    char name[96] = {}, intervals[32] = {};
    CHECK_EQ(std::sscanf(line, "%u,%95[^,],%31s", &index, name, intervals), 3);
    const DsMaskPreset* preset = dsMaskPreset(index);
    CHECK(preset != NULL);
    if (!preset) continue;
    std::string display = name;
    std::string flat = "♭";
    size_t at = display.find(flat);
    if (at != std::string::npos) display.replace(at, flat.size(), "b");
    for (size_t i = 0; i < display.size(); ++i)
      if (display[i] >= 'a' && display[i] <= 'z') display[i] -= 'a' - 'A';
    CHECK(display == preset->name);
    CHECK(!strcmp(intervals, preset->intervals));
    uint16_t bits = 0;
    for (const char* p = intervals; *p; ++p) bits |= 1u << dsMaskPresetInterval(*p);
    CHECK_EQ(dsMaskPresetBits(index), bits);
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 46u);
  CHECK_EQ(dsMaskPresetCount(), 46);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsEngineSetMaskPreset(engine, 1, 2, 20)); // In Sen Pou is deliberately not sorted upstream.
  int32_t note = -1;
  CHECK(dsMapNote(engine.harmony, 12, 3, 0, note));
  CHECK_EQ(note, 5);
  CHECK(dsMapNote(engine.harmony, 12, 4, 0, note));
  CHECK_EQ(note, 2);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 1), DS_PARAM_READY);
  CHECK_EQ(engine.harmony.maskPresets[1], 20);
  CHECK(dsMapNote(engine.harmony, 12, 4, 0, note));
  CHECK_EQ(note, 2);
  CHECK(dsEngineSetScaleMask(engine, 1, 2, engine.harmony.masks[1] ^ 1u));
  CHECK_EQ(engine.harmony.maskPresets[1], 0);
}
TEST(ds_scale_control_updates_chord_masks_and_waits_for_storage) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(engine.harmony.masks[0], dsDefaultScaleMask(1, 1));
  int32_t note = -1;
  CHECK(dsMapNote(engine.harmony, 12, 4, 0, note));
  CHECK_EQ(note, 5); // An empty custom mask falls back to the base scale.
  CHECK(dsEngineSetScaleMask(engine, 1, 2, 0x081));
  CHECK(dsEngineSetScaleMask(engine, 2, 2, 0x009));
  CHECK(!dsEngineSetScaleMask(engine, 2, 2, 0x1000));
  engine.chord.hasCurrentChord = true;
  engine.chord.lastPattern = 2;
  engine.chord.lastStep = 5;
  DsScaleLookupTest lookup = {true, 0, 0, 0, 0};
  engine.chordLookup = dsScaleTestLookup;
  engine.chordLookupContext = &lookup;
  DsNoteMapContext original;
  memcpy(&original, &engine.harmony, sizeof(original));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 2), DS_PARAM_BUSY);
  CHECK(!memcmp(&engine.harmony, &original, sizeof(original)));
  CHECK_EQ(engine.harmony.scale, 1);
  CHECK_EQ(engine.harmony.masks[1], 0x081);
  CHECK_EQ(lookup.scale, 2);
  CHECK_EQ(lookup.pattern, 2);
  CHECK_EQ(lookup.step, 5);
  lookup.busy = false;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SCALE, false, 2), DS_PARAM_READY);
  CHECK_EQ(engine.harmony.scale, 2);
  CHECK_EQ(engine.harmony.masks[1], 0x009);
  CHECK_EQ(engine.harmony.rawCount, 2);
  CHECK_EQ(engine.harmony.raw[1] - engine.harmony.raw[0], 3);
  CHECK(dsMapNote(engine.harmony, 12, 2, 0, note));
  CHECK_EQ(note, 3);
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_SONG;
  panel.selection[DS_PAGE_SONG] = 1;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(!strcmp(readout.value, "NATURAL MIN"));
  CHECK_EQ(dsPanelEditDelta(panel, engine, -1), DS_PANEL_APPLIED);
  CHECK_EQ(engine.harmony.scale, 1);
  CHECK_EQ(engine.harmony.masks[1], 0x081);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_SCALE;
  event.order = 2;
  event.probability = 100;
  event.operation = DS_PARAM_SET;
  event.value = 3;
  lookup.busy = true;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  for (int i = 0; i < 10; ++i) CHECK_EQ(dsEngineEventPoll(&adapter, engine), DS_EVENT_OP_PENDING);
  CHECK_EQ(engine.harmony.scale, 1);
  lookup.busy = false;
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.harmony.scale, 3);
}
TEST(ds_tonic_control_and_event_transpose_note_mapping) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  int32_t before = 0, after = 0;
  CHECK(dsMapNote(engine.harmony, 5, 1, 0, before));
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_SONG;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK_EQ(engine.harmony.tonic, 2);
  CHECK(dsMapNote(engine.harmony, 5, 1, 0, after));
  CHECK_EQ(after, before + 2);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(readout.supported);
  CHECK_EQ(readout.integer, 2);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_TONIC;
  event.order = 2;
  event.probability = 100;
  event.operation = DS_PARAM_SET;
  event.value = -5;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.harmony.tonic, -5);
  CHECK(dsMapNote(engine.harmony, 5, 1, 0, after));
  CHECK_EQ(after, before - 5);
  CHECK_EQ(dsEngineParamDelta(&engine, DS_TARGET_TONIC, 100), DS_PARAM_READY);
  CHECK_EQ(engine.harmony.tonic, 12);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, -100), DS_PARAM_READY);
  CHECK_EQ(engine.harmony.tonic, -12);
}
TEST(ds_tempo_control_and_event_preserve_fraction_and_clock_phase) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.serviceMicros = 5208;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 123.125), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.clock.tempo, 123.125);
  CHECK_EQ(engine.runtime.clock.phase, (uint64_t)5208 * 120 * 48);
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_TEMPO, false, value), DS_PARAM_READY);
  CHECK_EQ(value, 123.125);
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_SONG;
  panel.selection[DS_PAGE_SONG] = 2;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(readout.supported);
  CHECK(!readout.compact);
  CHECK(!strcmp(readout.value, "123.125"));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_TEMPO;
  event.order = 2;
  event.probability = 100;
  event.operation = DS_PARAM_SET;
  event.value = 100.5;
  CHECK(dsEventDraftValidate(engine, event, false));
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.runtime.clock.tempo, 100.5);
  CHECK_EQ(dsEngineParamDelta(&engine, DS_TARGET_TEMPO, 0.25), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.clock.tempo, 100.75);
}
TEST(ds_next_arranger_event_retriggers_and_respects_arrangement_length) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.arranger.raw[2] = 2;
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_NEXT_ARRANGER, false, 3), DS_PARAM_READY);
  CHECK_EQ(engine.arranger.queued, 0);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_NEXT_ARRANGER;
  event.order = 2;
  event.probability = 100;
  event.operation = DS_PARAM_SET;
  event.value = 3;
  for (int repeat = 0; repeat < 2; ++repeat) {
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    CHECK_EQ(engine.arranger.queued, 3);
    byte pattern = 0;
    CHECK_EQ(dsArrangerAdvance(engine.arranger, pattern), DS_ARRANGER_STEP);
    CHECK_EQ(engine.arranger.position, 3);
  }
  CHECK(dsArrangerCue(engine.arranger, 2));
  event.value = 4;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.nextArrangerPosition, 4);
  CHECK_EQ(engine.arranger.queued, 2);
  event.value = 1.5;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_ERROR);
  CHECK_EQ(engine.arranger.queued, 2);
}
TEST(ds_next_arranger_event_matches_upstream_cue_fixture) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/arranger_cue.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[100];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int length = 0, previous = 0, requested = 0, expected = 0;
    CHECK_EQ(std::sscanf(line, "%d,%d,%d,%d", &length, &previous, &requested, &expected), 4);
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    engine.arranger.raw[length - 1] = 1;
    CHECK(dsArrangerRebuild(engine.arranger, 1));
    engine.arranger.queued = previous;
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventRecord event = {};
    event.target = DS_TARGET_NEXT_ARRANGER;
    event.order = 2;
    event.probability = 100;
    event.operation = DS_PARAM_SET;
    event.value = requested;
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    CHECK_EQ(engine.arranger.queued, expected);
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 72u);
}
TEST(ds_engine_param_events_change_real_sequence_playback) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  engine.tracks[0].sequence.cursor.startMode = 3;
  engine.tracks[0].sequence.polyphony = 2;
  engine.tracks[0].sequence.rows[0][0] = 3;
  engine.tracks[0].channel = 2;
  DsRegistryEventTest source = {};
  source.count = 3;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  source.records[0].target = DS_TARGET_SEQ_MUTE_1;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  source.records[0].operation = DS_PARAM_SET;
  source.records[0].value = 2;
  source.records[1] = source.records[0];
  source.records[1].target = DS_TARGET_SEQ_GRID_1;
  source.records[1].order = 2;
  source.records[1].value = 4;
  source.records[2] = source.records[0];
  source.records[2].order = 2;
  source.records[2].value = 1;
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  for (int i = 0; i < 100 && !(task.awaitingEvents && task.afterChordEvents); ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK(task.awaitingEvents);
  CHECK(task.afterChordEvents);
  CHECK(engine.tracks[0].sequence.muted);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK(!engine.tracks[0].sequence.muted);
  CHECK_EQ(engine.tracks[0].sequence.poolMode, 4);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 48, 88, 0x90, 52, 88, 0x90, 55, 88,
                              0x91, 40, 88, 0x91, 36, 88};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_engine_event_adapter_rejects_mismatched_engine) {
  linn::reset();
  DsEngine first, second;
  DsTestRandom random1 = {}, random2 = {};
  CHECK(dsTestEngineInit(first, random1));
  CHECK(dsTestEngineInit(second, random2));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, first, dsRegistryEventRead, &source));
  CHECK(!dsEngineEventAdapterInit(adapter, second, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_MUTE_1;
  record.operation = DS_PARAM_SET;
  record.value = 2;
  CHECK_EQ(ops.begin(ops.context, second, record), DS_EVENT_OP_FAILED);
  CHECK(!first.tracks[0].sequence.muted);
  CHECK(!second.tracks[0].sequence.muted);
  CHECK_EQ(ops.poll(ops.context, second), DS_EVENT_OP_ERROR);
}

TEST(ds_engine_trigger_events_match_upstream_repeated_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_triggers.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int track, queued, repeats, position, active, playing, actions;
    char kind[16];
    int fields = std::sscanf(line, "%d,%15[^,],%d,%d,%d,%d,%d,%d", &track, kind,
                             &queued, &repeats, &position, &active, &playing, &actions);
    CHECK_EQ(fields, 8);
    if (fields != 8) continue;
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    DsSeqCursor& cursor = engine.tracks[track - 1].sequence.cursor;
    cursor.position = 5;
    cursor.queuedPattern = queued ? queued - 1 : 255;
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsEventRecord record = {};
    record.target = (std::strcmp(kind, "start") == 0 ? DS_TARGET_SEQ_START_1 : DS_TARGET_SEQ_RESET_1) +
                    (track - 1) * DS_TARGET_SEQ_STRIDE;
    record.operation = DS_PARAM_TRIGGER;
    int completed = 0;
    for (int i = 0; i < repeats; ++i) {
      CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
      if (ops.poll(ops.context, engine) == DS_EVENT_OP_DONE) ++completed;
    }
    CHECK_EQ(completed, actions);
    CHECK_EQ(cursor.position, position);
    CHECK_EQ(cursor.activePattern + 1, active);
    CHECK_EQ(cursor.playing, playing != 0);
    for (byte other = 0; other < 3; ++other) if (other != track - 1) {
      CHECK_EQ(engine.tracks[other].sequence.cursor.position, 0);
      CHECK(!engine.tracks[other].sequence.cursor.playing);
    }
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 24);
}

TEST(ds_engine_trigger_repeated_reset_runs_each_time) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_RESET_1;
  record.operation = DS_PARAM_TRIGGER;
  for (byte i = 0; i < 2; ++i) {
    engine.tracks[0].sequence.cursor.position = i + 3;
    CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
    CHECK_EQ(engine.tracks[0].sequence.cursor.position, 0);
  }
}

TEST(ds_engine_trigger_cancel_and_invalid_target_are_safe) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_CHORD_MUTE;
  record.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.target = DS_TARGET_SEQ_START_1;
  record.flags = 0x80;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
  record.flags = 0;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_BUSY);
  ops.cancel(ops.context);
  CHECK(!engine.tracks[0].sequence.cursor.playing);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK(engine.tracks[0].sequence.cursor.playing);
}

TEST(ds_engine_trigger_events_start_and_reset_real_sequence) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  DsSeqTrack& seq = engine.tracks[0].sequence;
  seq.cursor.startMode = 6;
  seq.cursor.resetMode = 5;
  seq.cursor.changeMode = 3;
  seq.cursor.position = 2;
  seq.cursor.queuedPattern = 1;
  seq.rows[1][0] = 1;
  engine.tracks[0].channel = 2;
  DsRegistryEventTest source = {};
  source.count = 2;
  source.records[0].target = DS_TARGET_SEQ_START_1;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  source.records[0].operation = DS_PARAM_TRIGGER;
  source.records[1] = source.records[0];
  source.records[1].target = DS_TARGET_SEQ_RESET_1;
  source.records[1].order = 2;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, ops, 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK(seq.cursor.playing);
  CHECK_EQ(seq.cursor.activePattern, 1);
  CHECK_EQ(seq.cursor.queuedPattern, 255);
  CHECK_EQ(seq.cursor.position, 1);
  linn::drainMidi();
  const uint8_t expected[] = {0x90, 48, 88, 0x90, 52, 88, 0x90, 55, 88, 0x91, 36, 88};
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  for (size_t i = 0; i < output.size() && i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_engine_number_targets_match_norns_integer_cases) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  const uint16_t targets[] = {DS_TARGET_CHORD_LENGTH, DS_TARGET_CHORD_CHANNEL, DS_TARGET_CHORD_OCTAVE,
    DS_TARGET_CHORD_RANGE, DS_TARGET_CHORD_NOTES, DS_TARGET_CHORD_INVERSION, DS_TARGET_CHORD_DYNAMICS, DS_TARGET_CHORD_RAMP,
    DS_TARGET_CROW_CLOCK_SWING, DS_TARGET_CHORD_SWING, DS_TARGET_CV_SWING, DS_TARGET_CHORD_DIVISION, DS_TARGET_CHORD_DURATION,
    DS_TARGET_SEQ_CHANNEL_1, DS_TARGET_SEQ_POLYPHONY_1, DS_TARGET_SEQ_LENGTH_1, DS_TARGET_SEQ_OCTAVE_1,
    DS_TARGET_SEQ_ACCENT_1, DS_TARGET_SEQ_DYNAMICS_1, DS_TARGET_SEQ_PROBABILITY_1, DS_TARGET_SEQ_SWING_1,
    DS_TARGET_SEQ_DIVISION_1, DS_TARGET_SEQ_DURATION_1};
  const int minima[] = {1, 1, -4, 0, 1, 0, 0, -100, 50, 50, 50, 5, 0, 1, 1, 1, -4, -100, 0, 0, 50, 1, 0};
  const int maxima[] = {16, 16, 4, 64, 25, 16, 100, 100, 99, 99, 99, 57, 57, 16, 12, 16, 4, 100, 100, 100, 99, 57, 57};
  for (unsigned i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
    byte repeats = i < 13 ? 1 : 3;
    for (byte track = 0; track < repeats; ++track) {
      DsEngineNumberRef ref;
      CHECK(dsEngineNumberTarget(engine, targets[i] + track * DS_TARGET_SEQ_STRIDE, ref));
      CHECK_EQ(ref.minimum, minima[i]);
      CHECK_EQ(ref.maximum, maxima[i]);
    }
  }
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_number_targets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[180];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0, fractions = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int low, high, initial, operation;
    double input, expected;
    CHECK_EQ(std::sscanf(line, "%d,%d,%d,%d,%lf,%lf", &low, &high, &initial, &operation, &input, &expected), 6);
    for (unsigned i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
      byte repeats = i < 13 ? 1 : 3;
      for (byte track = 0; track < repeats; ++track) {
        uint16_t target = targets[i] + track * DS_TARGET_SEQ_STRIDE;
        DsEngineNumberRef ref;
        CHECK(dsEngineNumberTarget(engine, target, ref));
        if (ref.minimum != low || ref.maximum != high) continue;
        CHECK_EQ(dsEngineParamSet(&engine, target, false, initial), DS_PARAM_READY);
        DsParamCall status = operation ? dsEngineParamDelta(&engine, target, input) :
                                         dsEngineParamSet(&engine, target, false, input);
        if (expected != (int)expected && target != DS_TARGET_CHORD_DYNAMICS && target != DS_TARGET_CHORD_RAMP && !((target >= DS_TARGET_SEQ_DYNAMICS_1 && target <= DS_TARGET_SEQ_DYNAMICS_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_DYNAMICS_1) % DS_TARGET_SEQ_STRIDE == 0) || (target >= DS_TARGET_SEQ_ACCENT_1 && target <= DS_TARGET_SEQ_ACCENT_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_ACCENT_1) % DS_TARGET_SEQ_STRIDE == 0) || (target >= DS_TARGET_SEQ_PROBABILITY_1 && target <= DS_TARGET_SEQ_PROBABILITY_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_PROBABILITY_1) % DS_TARGET_SEQ_STRIDE == 0))) {
          CHECK_EQ(status, DS_PARAM_ERROR);
          ++fractions;
        }
        else CHECK_EQ(status, DS_PARAM_READY);
        double actual = 0;
        CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY);
        CHECK_EQ(actual, expected != (int)expected && target != DS_TARGET_CHORD_DYNAMICS && target != DS_TARGET_CHORD_RAMP && !((target >= DS_TARGET_SEQ_DYNAMICS_1 && target <= DS_TARGET_SEQ_DYNAMICS_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_DYNAMICS_1) % DS_TARGET_SEQ_STRIDE == 0) || (target >= DS_TARGET_SEQ_ACCENT_1 && target <= DS_TARGET_SEQ_ACCENT_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_ACCENT_1) % DS_TARGET_SEQ_STRIDE == 0) || (target >= DS_TARGET_SEQ_PROBABILITY_1 && target <= DS_TARGET_SEQ_PROBABILITY_1 + 2 * DS_TARGET_SEQ_STRIDE && (target - DS_TARGET_SEQ_PROBABILITY_1) % DS_TARGET_SEQ_STRIDE == 0)) ? initial : expected);
        ++cases;
      }
    }
  }
  std::fclose(file);
  CHECK(cases > 1000);
  CHECK(fractions > 0);
}

TEST(ds_engine_number_pattern_lengths_follow_active_pattern) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.activePattern = 2;
  engine.tracks[1].sequence.cursor.activePattern = 3;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_LENGTH, false, 13), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1 + DS_TARGET_SEQ_STRIDE, false, 6), DS_PARAM_READY);
  CHECK_EQ(engine.chord.lengths[2], 13);
  CHECK_EQ(engine.chord.lengths[0], 4);
  CHECK_EQ(engine.tracks[1].sequence.lengths[3], 6);
  CHECK_EQ(engine.tracks[1].sequence.lengths[0], 8);
  CHECK_EQ(engine.tracks[0].sequence.lengths[3], 8);
  engine.chord.activePattern = 4;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_LENGTH, false, 3), DS_PARAM_ERROR);
  engine.tracks[1].sequence.cursor.activePattern = 4;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LENGTH_1 + DS_TARGET_SEQ_STRIDE, false, 3), DS_PARAM_ERROR);
}

TEST(ds_engine_number_events_change_midi_playback) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  engine.chord.muted = true;
  engine.tracks[0].sequence.cursor.startMode = 3;
  engine.tracks[0].sequence.poolMode = 2;
  engine.tracks[0].sequence.rows[0][0] = 3;
  DsRegistryEventTest source = {};
  source.count = 3;
  source.records[0].target = DS_TARGET_SEQ_CHANNEL_1;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  source.records[0].operation = DS_PARAM_SET;
  source.records[0].value = 3;
  source.records[1] = source.records[0];
  source.records[1].target = DS_TARGET_SEQ_POLYPHONY_1;
  source.records[1].value = 2;
  source.records[2] = source.records[0];
  source.records[2].target = DS_TARGET_SEQ_DYNAMICS_1;
  source.records[2].value = 50;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsAsyncEngine task;
  dsAsyncEngineInitState(task);
  CHECK(dsAsyncEngineInit(task, engine, dsEngineEventOperations(adapter), 2));
  CHECK(dsAsyncEngineSetArranger(task, true));
  for (int i = 0; i < 100 && engine.runtime.lattice.transport == 0; ++i)
    CHECK(dsAsyncEngineService(task, 10417, 1, 100, 16));
  CHECK_EQ(engine.runtime.lattice.transport, 1);
  CHECK_EQ(engine.tracks[0].sequence.polyphony, 2);
  CHECK_EQ(engine.tracks[0].dynamics, 50);
  linn::drainMidi();
  std::vector<uint8_t> output = host::serialOutput();
  CHECK_EQ(output.size(), 6u);
  if (output.size() == 6) {
    CHECK_EQ(output[0], 0x92);
    CHECK_EQ(output[3], 0x92);
    CHECK_EQ(output[2], 63);
    CHECK_EQ(output[5], 63);
  }
}

TEST(ds_engine_swing_events_match_upstream_lattice_pulses) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_swing.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  const char* scenarios[] = {"external", "pre", "restore"};
  for (byte scenario = 0; scenario < 3; ++scenario) {
    DsEngine engine;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsSprocket& sprocket = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
    bool changed = false;
    for (unsigned tick = 0; tick <= 144; ++tick) {
      CHECK(std::fgets(line, sizeof(line), file) != NULL);
      char name[30];
      unsigned referenceTick, referencePre, referenceAction, referenceSwing;
      CHECK_EQ(std::sscanf(line, "%29[^,],%u,%u,%u,%u", name, &referenceTick, &referencePre,
                           &referenceAction, &referenceSwing), 5);
      CHECK(std::strcmp(name, scenarios[scenario]) == 0);
      CHECK_EQ(referenceTick, tick);
      if (tick == 25 && scenario == 0) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_SWING, false, 75), DS_PARAM_READY);
      if (tick == 25 && scenario == 2) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_SWING, false, 99), DS_PARAM_READY);
      if (tick == 85 && scenario == 2) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_SWING, false, 50), DS_PARAM_READY);
      boolean pre = false, action = false;
      CHECK(dsSprocketBegin(sprocket, tick, pre));
      if (pre && scenario == 1 && !changed) {
        DsEventRecord event = {};
        event.target = DS_TARGET_CHORD_SWING;
        event.operation = DS_PARAM_SET;
        event.value = 75;
        CHECK_EQ(ops.begin(ops.context, engine, event), DS_EVENT_OP_ACCEPTED);
        DsEventOperationProgress result = DS_EVENT_OP_PENDING;
        for (byte i = 0; i < 8 && result == DS_EVENT_OP_PENDING; ++i) result = ops.poll(ops.context, engine);
        CHECK_EQ(result, DS_EVENT_OP_DONE);
        changed = true;
      }
      CHECK(dsSprocketEnd(sprocket, action));
      CHECK_EQ(pre, referencePre);
      CHECK_EQ(action, referenceAction);
      CHECK_EQ(sprocket.swing, referenceSwing);
    }
  }
  CHECK(std::fgets(line, sizeof(line), file) == NULL);
  std::fclose(file);
}

TEST(ds_engine_swing_targets_update_only_their_clock) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  const uint16_t targets[] = {DS_TARGET_CROW_CLOCK_SWING, DS_TARGET_CHORD_SWING,
    DS_TARGET_SEQ_SWING_1, DS_TARGET_SEQ_SWING_1 + DS_TARGET_SEQ_STRIDE,
    DS_TARGET_SEQ_SWING_1 + 2 * DS_TARGET_SEQ_STRIDE, DS_TARGET_CV_SWING};
  const byte parts[] = {DS_LATTICE_CROW_CLOCK, DS_LATTICE_CHORD, DS_LATTICE_SEQ_1,
    DS_LATTICE_SEQ_2, DS_LATTICE_SEQ_3, DS_LATTICE_CV_HARM};
  for (byte i = 0; i < 6; ++i) {
    CHECK_EQ(dsEngineParamSet(&engine, targets[i], false, 60 + i), DS_PARAM_READY);
    for (byte j = 0; j < 6; ++j)
      CHECK_EQ(engine.runtime.lattice.parts[parts[j]].swing, j <= i ? 60 + j : 50);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_SWING, false, 200), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].swing, 99);
  CHECK_EQ(dsEngineParamDelta(&engine, DS_TARGET_CHORD_SWING, -100), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].swing, 50);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_SWING, false, 50.5), DS_PARAM_ERROR);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].swing, 50);
}

TEST(ds_engine_timing_events_match_upstream_division_duration_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_timing.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  const char* kinds[] = {"chord", "seq1", "seq2", "seq3"};
  const byte initialDurations[] = {0, 8, 15};
  for (byte kind = 0; kind < 4; ++kind) for (byte initial = 0; initial < 3; ++initial) {
    DsEngine engine;
    DsTestRandom random = {};
    const uint16_t divisions[] = {1, 12, 48, 24, 192, 12, 24, 24, 24, 2};
    const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
    CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsTestDrawOne, &random));
    byte track = kind ? kind - 1 : 0;
    uint16_t divTarget = kind ? DS_TARGET_SEQ_DIVISION_1 + track * DS_TARGET_SEQ_STRIDE : DS_TARGET_CHORD_DIVISION;
    uint16_t durationTarget = kind ? DS_TARGET_SEQ_DURATION_1 + track * DS_TARGET_SEQ_STRIDE : DS_TARGET_CHORD_DURATION;
    CHECK_EQ(dsEngineParamSet(&engine, durationTarget, false, initialDurations[initial]), DS_PARAM_READY);
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    for (byte step = 1; step <= 8; ++step) {
      CHECK(std::fgets(line, sizeof(line), file) != NULL);
      char name[12], operation[12];
      unsigned initialDuration, referenceStep, value, refDivision, refDurationIndex, refQueued, refTicks;
      CHECK_EQ(std::sscanf(line, "%11[^,],%u,%u,%11[^,],%u,%u,%u,%u,%u", name, &initialDuration,
        &referenceStep, operation, &value, &refDivision, &refDurationIndex, &refQueued, &refTicks), 9);
      CHECK(std::strcmp(name, kinds[kind]) == 0);
      CHECK_EQ(initialDuration, initialDurations[initial]);
      CHECK_EQ(referenceStep, step);
      DsEventRecord event = {};
      event.target = std::strcmp(operation, "division") == 0 ? divTarget : durationTarget;
      event.operation = DS_PARAM_SET;
      event.value = value;
      CHECK_EQ(ops.begin(ops.context, engine, event), DS_EVENT_OP_ACCEPTED);
      DsEventOperationProgress status = DS_EVENT_OP_PENDING;
      for (byte i = 0; i < 8 && status == DS_EVENT_OP_PENDING; ++i) status = ops.poll(ops.context, engine);
      CHECK_EQ(status, DS_EVENT_OP_DONE);
      double current = -1;
      CHECK_EQ(dsEngineParamGet(&engine, divTarget, false, current), DS_PARAM_READY);
      CHECK_EQ(current, refDivision);
      CHECK_EQ(dsEngineParamGet(&engine, durationTarget, false, current), DS_PARAM_READY);
      CHECK_EQ(current, refDurationIndex);
      DsSprocket& clock = engine.runtime.lattice.parts[kind ? DS_LATTICE_SEQ_1 + track : DS_LATTICE_CHORD];
      CHECK_EQ(clock.queuedDivision, refQueued);
      CHECK_EQ(kind ? engine.tracks[track].duration : engine.chord.duration, refTicks);
    }
  }
  CHECK(std::fgets(line, sizeof(line), file) == NULL);
  std::fclose(file);
}

TEST(ds_engine_timing_division_applies_queued_change_after_pre_action) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DURATION, false, 0), DS_PARAM_READY);
  DsSprocket& clock = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  boolean pre = false, action = false;
  CHECK(dsSprocketBegin(clock, 0, pre));
  CHECK(pre);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DIVISION, false, 8), DS_PARAM_READY);
  CHECK_EQ(clock.division, 48);
  CHECK_EQ(clock.queuedDivision, 24);
  CHECK_EQ(engine.chord.duration, 24);
  CHECK(dsSprocketEnd(clock, action));
  CHECK(action);
  CHECK_EQ(clock.division, 24);
  CHECK_EQ(clock.queuedDivision, 0);
}

TEST(ds_engine_timing_generator_detects_equal_ticks_with_different_duration_mode) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSession session;
  DsGeneratorEngineGuard guard;
  CHECK(dsGeneratorSessionBegin(session, song, DS_GEN_FULL, 4096));
  CHECK(dsGeneratorEngineGuardInit(engine, session, guard));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 0), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].duration, 24);
  CHECK_EQ(dsGenEngineRun(session, random), DS_GEN_DONE);
  CHECK_EQ(dsGeneratorEngineApply(engine, song, session, guard, 0, 16), DS_GEN_CONFLICT);
}

TEST(ds_engine_timing_unchanged_value_does_not_repeat_action) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsSprocket& clock = engine.runtime.lattice.parts[DS_LATTICE_SEQ_1];
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 0), DS_PARAM_READY);
  // Simulate a caller changing raw sprocket state outside the parameter API.
  CHECK(dsSprocketQueueDivision(clock, 48));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 0), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].duration, 24);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1, false, 10), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].duration, 24);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1, false, 11), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].duration, 64);
}

TEST(ds_engine_timing_defaults_follow_recognized_step_divisions) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 96, 12, 24, 32, 4, 2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsTestDrawOne, &random));
  CHECK_EQ(engine.chord.durationIndex, 0);
  CHECK_EQ(engine.chord.duration, 96);
  for (byte i = 0; i < 3; ++i) {
    CHECK_EQ(engine.tracks[i].durationIndex, 0);
    CHECK_EQ(engine.tracks[i].duration, divisions[DS_LATTICE_SEQ_1 + i]);
  }
  uint16_t unusual[] = {1, 12, 48, 24, 19008, 12, 5, 24, 24, 2};
  CHECK(dsEngineInit(engine, 0, 120, unusual, swings, dsTestDrawOne, &random));
  CHECK_EQ(engine.chord.durationIndex, 15);
  CHECK_EQ(engine.chord.duration, 192);
  CHECK_EQ(engine.tracks[0].durationIndex, 8);
  CHECK_EQ(engine.tracks[0].duration, 24);
}

TEST(ds_engine_transform_events_match_norns_and_upstream_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_transform_targets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int values[22];
    byte fields = 0;
    char* token = std::strtok(line, ",\n");
    while (token && fields < 22) { values[fields++] = std::atoi(token); token = std::strtok(NULL, ",\n"); }
    CHECK_EQ(fields, 22);
    if (fields != 22) continue;
    int kind = values[0], length = values[1], initial = values[2], op = values[3], input = values[4];
    for (byte trackIndex = 0; trackIndex < 3; ++trackIndex) {
      DsEngine engine;
      DsTestRandom random = {};
      CHECK(dsTestEngineInit(engine, random));
      DsEngineTrack& track = engine.tracks[trackIndex];
      track.sequence.cursor.activePattern = 2;
      track.sequence.lengths[2] = length;
      for (byte i = 0; i < 16; ++i) {
        track.sequence.rows[2][i] = 1u << (i % 12);
        track.sequence.rows[1][i] = 0x555;
      }
      uint16_t base = kind == 1 ? DS_TARGET_SEQ_ROTATE_1 : kind == 2 ? DS_TARGET_SEQ_LOOP_ROTATE_1 : DS_TARGET_SEQ_SHIFT_1;
      uint16_t target = base + trackIndex * DS_TARGET_SEQ_STRIDE;
      CHECK_EQ(dsEngineParamSet(&engine, target, false, initial), DS_PARAM_READY);
      CHECK_EQ(op ? dsEngineParamDelta(&engine, target, input) : dsEngineParamSet(&engine, target, false, input), DS_PARAM_READY);
      double actual = -1;
      CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY);
      CHECK_EQ(actual, values[5]);
      for (byte i = 0; i < 16; ++i) {
        CHECK_EQ(track.sequence.rows[2][i], values[6 + i]);
        CHECK_EQ(track.sequence.rows[1][i], 0x555);
      }
      ++cases;
    }
  }
  std::fclose(file);
  CHECK_EQ(cases, 864u);
}

TEST(ds_engine_transform_events_preserve_patterns_and_reject_corruption) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineTrack& track = engine.tracks[0];
  track.sequence.rows[0][0] = 1;
  track.sequence.rows[1][0] = 2;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_ROTATE_1, false, 1), DS_PARAM_READY);
  CHECK_EQ(track.sequence.rows[0][1], 1);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_PATTERN_1, false, 2), DS_PARAM_READY);
  CHECK_EQ(track.sequence.rows[1][1], 2);
  CHECK_EQ(track.transforms.patternRotation[1], 1);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_SHIFT_1, false, -1), DS_PARAM_READY);
  CHECK_EQ(track.sequence.rows[1][1], 1);
  CHECK_EQ(track.transforms.shift[1], 11);
  track.sequence.rows[1][15] = 0x1000;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_ROTATE_1, false, 2), DS_PARAM_ERROR);
  CHECK_EQ(track.transforms.patternRotation[1], 1);
  CHECK_EQ(track.sequence.rows[1][1], 1);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_SHIFT_1, false, 0.25), DS_PARAM_ERROR);
  CHECK_EQ(track.transforms.shift[1], 11);
  double infinity = 0;
  uint64_t bits = 0x7ff0000000000000ull;
  memcpy(&infinity, &bits, sizeof(infinity));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_SHIFT_1, false, infinity), DS_PARAM_ERROR);
  CHECK_EQ(track.transforms.shift[1], 11);
}

TEST(ds_engine_transform_event_adapter_applies_wrapped_delta) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.tracks[1].sequence.rows[0][0] = 1;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord event = {};
  event.target = DS_TARGET_SEQ_SHIFT_1 + DS_TARGET_SEQ_STRIDE;
  event.operation = DS_PARAM_INCREMENT;
  event.value = -1;
  CHECK_EQ(ops.begin(ops.context, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress result = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 8 && result == DS_EVENT_OP_PENDING; ++i) result = ops.poll(ops.context, engine);
  CHECK_EQ(result, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.tracks[1].transforms.shift[0], 11);
  CHECK_EQ(engine.tracks[1].sequence.rows[0][0], 0x800);
  CHECK_EQ(dsEngineParamSet(&engine, event.target, false, -0.5), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[1].transforms.shift[0], 11);
  CHECK_EQ(dsEngineParamSet(&engine, event.target, false, 0.5), DS_PARAM_ERROR);
  CHECK_EQ(engine.tracks[1].transforms.shift[0], 11);
}

TEST(ds_engine_crow_clock_division_covers_all_upstream_indices) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsSprocket& clock = engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK];
  FILE* file = std::fopen("tests/fixtures/dreamsequence/crow_clock.csv", "r");
  CHECK(file != NULL); if (!file) return;
  char line[160]; CHECK(std::fgets(line, sizeof(line), file) != NULL);
  uint16_t upstream[58] = {}; byte count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    double tempo = 0, micros = 0; int division = 0, swing = 0, downbeat = 0;
    CHECK_EQ(std::sscanf(line, "%lf,%d,%d,%d,%lf", &tempo, &division, &swing, &downbeat, &micros), 5);
    if (tempo == 1 && swing == 50 && downbeat == 0 && count < 58) upstream[count++] = division;
  }
  std::fclose(file); CHECK_EQ(count, 58);
  for (byte index = 1; index <= 58; ++index) {
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, index), DS_PARAM_READY);
    CHECK_EQ(clock.queuedDivision ? clock.queuedDivision : clock.division, upstream[index - 1]);
    double observed = 0;
    CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, observed), DS_PARAM_READY);
    CHECK_EQ(observed, (double)index);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 1.5), DS_PARAM_ERROR);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 0), DS_PARAM_READY);
  double observed = 0; CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, observed), DS_PARAM_READY);
  CHECK_EQ(observed, 1.0);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 99), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, observed), DS_PARAM_READY);
  CHECK_EQ(observed, 58.0);
}

TEST(ds_engine_crow_clock_division_automation_updates_queued_clock) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {}; DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_CROW_CLOCK_DIVISION; event.order = 2; event.probability = 100;
  event.operation = DS_PARAM_SET; event.value = 1;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CROW_CLOCK].queuedDivision, 1);
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, value), DS_PARAM_READY);
  CHECK_EQ(value, 1.0);
}

TEST(ds_engine_crow_output_mode_automation_changes_setting) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {}; DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_CROW_OUTPUT_1 + 3; event.order = 2; event.probability = 100;
  event.operation = DS_PARAM_SET; event.value = 1;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE); CHECK_EQ(engine.crowOutputMode[3], 1);
}

TEST(ds_engine_crow_mode_reconciles_future_voices_and_preserves_pending_identity) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  // Default modes make CV 1 and CV 1 / Env 2 available.
  engine.chord.voice = 3; engine.tracks[0].voice = 2; engine.tracks[1].voice = 1;
  engine.tracks[2].voice = DS_VOICE_SILENT; engine.cvVoice = 3; engine.midiVoice = 3;
  engine.chord.pendingVoice = 3; engine.chord.pendingCount = 1;
  engine.tracks[0].pending.voice = 3; engine.tracks[0].pending.count = 1;
  engine.cvPending.active = true; engine.cvPending.voice = 3;
  engine.midiPendingCount = 1; engine.midiPending[0].voice = 3;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 1, false, 1), DS_PARAM_READY);
  CHECK_EQ(engine.crowOutputMode[1], 1); CHECK_EQ(engine.chord.voice, DS_VOICE_SILENT);
  CHECK_EQ(engine.tracks[0].voice, 2); CHECK_EQ(engine.tracks[1].voice, 1);
  CHECK_EQ(engine.tracks[2].voice, DS_VOICE_SILENT); CHECK_EQ(engine.cvVoice, DS_VOICE_SILENT);
  CHECK_EQ(engine.midiVoice, DS_VOICE_SILENT);
  CHECK_EQ(engine.chord.pendingVoice, 3); CHECK_EQ(engine.tracks[0].pending.voice, 3);
  CHECK_EQ(engine.cvPending.voice, 3); CHECK_EQ(engine.midiPending[0].voice, 3);
  engine.tracks[1].voice = 19;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1, false, 1), DS_PARAM_ERROR);
  CHECK_EQ(engine.crowOutputMode[0], 2); CHECK_EQ(engine.tracks[0].voice, 2);
}
