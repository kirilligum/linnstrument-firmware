/* Dreamsequence-derived tests, GPL-3.0. See licenses/README.md. */

TEST(ds_sequence_pool_order_and_draws) {
  linn::reset();
  byte output[12] = {};
  byte count = 99;
  uint16_t row = (1u << 0) | (1u << 3) | (1u << 7);
  CHECK(dsSelectSeqNotes(row, 1, 12, NULL, 0, output, 12, count));
  CHECK_EQ(count, 1);
  CHECK_EQ(output[0], 1);
  CHECK(dsSelectSeqNotes(row, 2, 2, NULL, 0, output, 12, count));
  CHECK_EQ(count, 2);
  CHECK_EQ(output[0], 1);
  CHECK_EQ(output[1], 4);
  CHECK(dsSelectSeqNotes(row, 3, 2, NULL, 0, output, 12, count));
  CHECK_EQ(output[0], 8);
  CHECK_EQ(output[1], 4);
  const byte draws[] = {1, 2};
  CHECK(dsSelectSeqNotes(row, 4, 3, draws, 2, output, 12, count));
  CHECK_EQ(count, 3);
  CHECK_EQ(output[0], 8);
  CHECK_EQ(output[1], 4);
  CHECK_EQ(output[2], 1);
  CHECK(dsSelectSeqNotes(0, 4, 12, NULL, 0, NULL, 0, count));
  CHECK_EQ(count, 0);
}

TEST(ds_sequence_pool_rejects_invalid_inputs) {
  linn::reset(128);
  byte output[12];
  std::memset(output, 77, sizeof(output));
  byte count = 91;
  const byte invalid[] = {3, 3};
  CHECK(!dsSelectSeqNotes(7, 4, 2, invalid, 2, output, 12, count));
  CHECK(!dsSelectSeqNotes(7, 4, 2, invalid, 1, output, 12, count));
  CHECK(!dsSelectSeqNotes(7, 2, 2, NULL, 0, output, 1, count));
  CHECK(!dsSelectSeqNotes(0x1000, 1, 1, NULL, 0, output, 12, count));
  CHECK(!dsSelectSeqNotes(1, 0, 1, NULL, 0, output, 12, count));
  CHECK(!dsSelectSeqNotes(1, 1, 0, NULL, 0, output, 12, count));
  CHECK(!dsSelectSeqNotes(1, 1, 1, NULL, 0, NULL, 12, count));
  CHECK_EQ(count, 91);
  CHECK_EQ(output[0], 77);
}

static byte dsParseReferenceList(char* text, byte* values) {
  if (*text == '-') return 0;
  byte count = 0;
  char* cursor = text;
  while (*cursor && *cursor != '\n' && count < 12) {
    char* end = NULL;
    long value = std::strtol(cursor, &end, 10);
    if (end == cursor || value < 1 || value > 12) return 255;
    values[count++] = value;
    cursor = end;
    if (*cursor == ';') ++cursor;
    else break;
  }
  return count;
}

TEST(ds_sequence_pool_matches_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/sequence.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[320];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned mask, mode, polyphony;
  char drawText[128], outputText[128];
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%u,%u,%u,%127[^,],%127s", &mask, &mode, &polyphony, drawText, outputText);
    CHECK_EQ(fields, 5);
    if (fields != 5) break;
    byte draws[12] = {}, expected[12] = {}, actual[12] = {};
    byte drawCount = dsParseReferenceList(drawText, draws);
    byte expectedCount = dsParseReferenceList(outputText, expected);
    CHECK(drawCount != 255 && expectedCount != 255);
    if (drawCount == 255 || expectedCount == 255) break;
    byte count = 255;
    CHECK(dsSelectSeqNotes(mask, mode, polyphony, draws, drawCount, actual, 12, count));
    CHECK_EQ(count, expectedCount);
    for (byte i = 0; i < count; ++i) CHECK_EQ(actual[i], expected[i]);
    ++cases;
  }
  CHECK_EQ(cases, 112);
  std::fclose(file);
}

TEST(ds_sequence_cursor_queues_and_uses_new_length) {
  linn::reset();
  const byte lengths[4] = {16, 1, 4, 8};
  DsSeqCursor cursor = {0, 255, 16, 1, 4, 2, true};
  CHECK(dsSeqRequestPattern(cursor, lengths, 1));
  CHECK_EQ(cursor.activePattern, 0);
  CHECK_EQ(cursor.queuedPattern, 1);
  boolean ready = false;
  CHECK(dsSeqAdvanceCursor(cursor, lengths, false, ready));
  CHECK(ready);
  CHECK_EQ(cursor.activePattern, 1);
  CHECK_EQ(cursor.position, 1);
  CHECK_EQ(cursor.queuedPattern, 255);
  CHECK(cursor.playing);
  CHECK(dsSeqSetChangeMode(cursor, lengths, 3));
  CHECK(dsSeqRequestPattern(cursor, lengths, 2));
  CHECK(dsSeqApplySignal(cursor, lengths, DS_SEQ_TRIGGER_RESET));
  CHECK_EQ(cursor.activePattern, 2);
  CHECK_EQ(cursor.position, 0);
  CHECK(dsSeqRequestPattern(cursor, lengths, 3));
  CHECK(dsSeqSetChangeMode(cursor, lengths, 1));
  CHECK_EQ(cursor.activePattern, 3);
  CHECK_EQ(cursor.queuedPattern, 255);
  CHECK(!dsSeqRequestPattern(cursor, lengths, 4));
  CHECK_EQ(cursor.activePattern, 3);
  cursor.playing = false;
  ready = true;
  CHECK(dsSeqAdvanceCursor(cursor, lengths, false, ready));
  CHECK(!ready);
}

TEST(ds_sequence_cursor_signals_match_rules) {
  linn::reset(128);
  const byte lengths[4] = {16, 16, 16, 16};
  const unsigned starts[6] = {(1u << 2) | (1u << 3), (1u << 2) | (1u << 4),
    1u << 5, 0x7eu, 0, 1u << 1};
  const unsigned resets[6] = {(1u << 1) | (1u << 2), (1u << 1) | (1u << 3),
    1u << 4, 0, 0x3eu, 0};
  for (byte start = 1; start <= 6; ++start) {
    for (byte reset = 1; reset <= 5; ++reset) {
      for (byte signal = 1; signal <= 6; ++signal) {
        DsSeqCursor cursor = {0, 1, 7, start, reset, 3, false};
        CHECK(dsSeqApplySignal(cursor, lengths, static_cast<DsSeqSignal>(signal)));
        boolean expectStart = starts[signal - 1] & (1u << start);
        boolean expectReset = resets[signal - 1] & (1u << reset);
        CHECK_EQ(cursor.playing, expectStart);
        CHECK_EQ(cursor.position, expectReset ? 0 : 7);
        CHECK_EQ(cursor.activePattern, expectReset ? 1 : 0);
        CHECK_EQ(cursor.queuedPattern, expectReset ? 255 : 1);
      }
    }
  }
}

static void dsTestInitTrack(DsSeqTrack& track) {
  dsSeqInitTrack(track);
  for (byte i = 0; i < 4; ++i) track.lengths[i] = 4;
  track.cursor.playing = true;
  track.poolMode = 2;
  track.polyphony = 3;
}

TEST(ds_sequence_track_initialization) {
  linn::reset();
  DsSeqTrack track;
  std::memset(&track, 0xff, sizeof(track));
  dsSeqInitTrack(track);
  for (byte p = 0; p < 4; ++p) {
    CHECK_EQ(track.lengths[p], 8);
    for (byte s = 0; s < 16; ++s) CHECK_EQ(track.rows[p][s], 0);
  }
  CHECK_EQ(track.cursor.activePattern, 0);
  CHECK_EQ(track.cursor.queuedPattern, 255);
  CHECK_EQ(track.cursor.position, 0);
  CHECK_EQ(track.cursor.startMode, 1);
  CHECK_EQ(track.cursor.resetMode, 4);
  CHECK_EQ(track.cursor.changeMode, 1);
  CHECK(!track.cursor.playing);
  CHECK_EQ(track.noteMap, 1);
  CHECK_EQ(track.poolMode, 1);
  CHECK_EQ(track.polyphony, 1);
  CHECK_EQ(track.probability, 100);
  CHECK_EQ(track.octave, 0);
  CHECK(!track.muted);
}

TEST(ds_sequence_step_maps_probability_and_bounds) {
  linn::reset();
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  DsSeqTrack track;
  dsTestInitTrack(track);
  track.rows[0][0] = 7;
  track.rows[0][1] = 7;
  DsSeqStep result = {};
  CHECK(dsSeqRenderStep(track, harmony, false, 100, NULL, 0, result));
  CHECK(result.ready);
  CHECK(result.probabilityDrawUsed);
  CHECK_EQ(result.count, 3);
  CHECK_EQ(result.notes[0], 36);
  CHECK_EQ(result.notes[1], 40);
  CHECK_EQ(result.notes[2], 43);
  CHECK_EQ(track.cursor.position, 1);
  track.probability = 0;
  CHECK(dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK(result.ready);
  CHECK(result.probabilityDrawUsed);
  CHECK_EQ(result.count, 0);
  CHECK_EQ(track.cursor.position, 2);
  track.noteMap = 10;
  track.probability = 100;
  track.rows[0][2] = 7;
  CHECK(dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.count, 3);
  CHECK_EQ(result.rejected, 0);
  CHECK_EQ(result.notes[0], 36);
  CHECK_EQ(result.notes[1], 38);
  CHECK_EQ(result.notes[2], 40);
}

TEST(ds_sequence_step_muting_and_tracks_are_independent) {
  linn::reset(128);
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  DsSeqTrack tracks[3];
  for (byte i = 0; i < 3; ++i) dsTestInitTrack(tracks[i]);
  tracks[0].rows[0][0] = 1;
  tracks[1].rows[0][0] = 1u << 3;
  tracks[2].rows[0][0] = 1u << 1;
  tracks[1].muted = true;
  DsSeqStep result = {};
  CHECK(dsSeqRenderStep(tracks[0], harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.notes[0], 36);
  CHECK_EQ(tracks[1].cursor.position, 0);
  CHECK(dsSeqRenderStep(tracks[1], harmony, false, 0, NULL, 0, result));
  CHECK(result.ready);
  CHECK(!result.probabilityDrawUsed);
  CHECK_EQ(result.count, 0);
  CHECK_EQ(tracks[1].cursor.position, 1);
  CHECK_EQ(tracks[2].cursor.position, 0);
  CHECK(dsSeqRenderStep(tracks[2], harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.notes[0], 40);
}

TEST(ds_sequence_step_invalid_input_is_atomic) {
  linn::reset();
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  DsSeqTrack track;
  dsTestInitTrack(track);
  track.rows[0][0] = 7;
  track.poolMode = 4;
  DsSeqStep result = {};
  result.count = 55;
  CHECK(!dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK_EQ(track.cursor.position, 0);
  CHECK_EQ(result.count, 55);
  const byte draws[] = {1, 2};
  CHECK(!dsSeqRenderStep(track, harmony, false, 0, draws, 2, result));
  CHECK_EQ(track.cursor.position, 0);
  CHECK_EQ(result.count, 55);
  CHECK(dsSeqRenderStep(track, harmony, false, 1, draws, 2, result));
  CHECK_EQ(track.cursor.position, 1);
  CHECK_EQ(result.count, 3);
}

TEST(ds_sequence_step_midi_range) {
  linn::reset();
  DsNoteMapContext harmony = {};
  CHECK(dsSetChord(harmony, 1, 1, false, 0));
  DsSeqTrack track;
  dsTestInitTrack(track);
  track.noteMap = 9;
  track.octave = -3;
  track.rows[0][0] = 1;
  track.rows[0][1] = 1;
  track.rows[0][2] = 1u << 11;
  DsSeqStep result = {};
  CHECK(dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.count, 1);
  CHECK_EQ(result.notes[0], 0);
  track.octave = -4;
  CHECK(dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.count, 0);
  CHECK_EQ(result.rejected, 1);
  CHECK(dsSetChord(harmony, 1, 14, false, 0));
  harmony.tonic = 12;
  track.noteMap = 1;
  track.octave = 4;
  CHECK(dsSeqRenderStep(track, harmony, false, 1, NULL, 0, result));
  CHECK_EQ(result.count, 0);
  CHECK_EQ(result.rejected, 1);
}
