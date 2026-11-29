/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsChordRotationTestStore {
  uint32_t live[9][4][14][16];
  uint32_t staged[9][14][16];
  byte pattern;
  byte calls;
  byte failAt;
  bool busy;
  bool active;
};

static uint32_t dsRotationTestValue(byte scale, byte pattern, byte degree, byte step) {
  if ((scale + degree + step + 3) % 7 == 0) return 0;
  return 1 + scale * 10000 + pattern * 2000 + degree * 100 + step;
}

static DsChordEditResult dsRotationTestBegin(void* raw, byte pattern) {
  DsChordRotationTestStore& store = *(DsChordRotationTestStore*)raw;
  if (store.busy) return DS_CHORD_EDIT_BUSY;
  store.pattern = pattern;
  store.active = true;
  for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
    memcpy(store.staged[s][d], store.live[s][pattern][d], sizeof(store.staged[s][d]));
  return DS_CHORD_EDIT_READY;
}

static DsChordEditResult dsRotationTestStage(void* raw, byte destination, byte source) {
  DsChordRotationTestStore& store = *(DsChordRotationTestStore*)raw;
  if (store.busy) return DS_CHORD_EDIT_BUSY;
  if (store.failAt == destination + 1) return DS_CHORD_EDIT_ERROR;
  ++store.calls;
  for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
    store.staged[s][d][destination] = store.live[s][store.pattern][d][source];
  return DS_CHORD_EDIT_READY;
}

static DsChordEditResult dsRotationTestCommit(void* raw) {
  DsChordRotationTestStore& store = *(DsChordRotationTestStore*)raw;
  if (store.busy) return DS_CHORD_EDIT_BUSY;
  for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
    memcpy(store.live[s][store.pattern][d], store.staged[s][d], sizeof(store.staged[s][d]));
  store.active = false;
  return DS_CHORD_EDIT_READY;
}

static void dsRotationTestAbort(void* raw) {
  ((DsChordRotationTestStore*)raw)->active = false;
}

static void dsRotationTestInit(DsChordRotationTestStore& store, DsEngineChord& chord) {
  memset(&store, 0, sizeof(store));
  memset(&chord, 0, sizeof(chord));
  for (byte p = 0; p < 4; ++p) {
    chord.lengths[p] = 5;
    for (byte y = 0; y < 16; ++y) chord.steps[p][y] = y + 1;
    for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
      for (byte y = 0; y < 16; ++y) store.live[s][p][d][y] = dsRotationTestValue(s, p, d, y);
  }
}

static DsChordEditStore dsRotationTestInterface(DsChordRotationTestStore& store) {
  DsChordEditStore result = {&store, dsRotationTestBegin, dsRotationTestStage,
    dsRotationTestCommit, dsRotationTestAbort};
  return result;
}

TEST(ds_chord_rotation_matches_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_rotation.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[256];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  static DsChordRotationTestStore store;
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int length, offset, loop, expected[16];
    int count = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
      &length, &offset, &loop, &expected[0], &expected[1], &expected[2], &expected[3],
      &expected[4], &expected[5], &expected[6], &expected[7], &expected[8], &expected[9],
      &expected[10], &expected[11], &expected[12], &expected[13], &expected[14], &expected[15]);
    CHECK_EQ(count, 19);
    if (count != 19) continue;
    DsEngineChord chord;
    dsRotationTestInit(store, chord);
    chord.lengths[2] = length;
    DsChordRotation task;
    dsChordRotationInit(task);
    CHECK(dsChordRotationBegin(task, chord, 2, offset, loop, dsRotationTestInterface(store)));
    for (byte i = 0; i < 18 && task.status != DS_CHORD_ROTATION_DONE; ++i)
      dsChordRotationService(task, chord);
    CHECK_EQ(task.status, DS_CHORD_ROTATION_DONE);
    for (byte y = 0; y < 16; ++y) {
      CHECK_EQ(chord.steps[2][y], expected[y]);
      for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
        CHECK_EQ(store.live[s][2][d][y], dsRotationTestValue(s, 2, d, expected[y] - 1));
    }
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 40);
}

TEST(ds_chord_rotation_moves_all_custom_chords_atomically) {
  linn::reset();
  static DsChordRotationTestStore store;
  DsEngineChord chord;
  dsRotationTestInit(store, chord);
  DsChordRotation task = {};
  CHECK(dsChordRotationBegin(task, chord, 2, -2, true, dsRotationTestInterface(store)));
  store.busy = true;
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_BEGIN);
  store.busy = false;
  for (byte i = 0; i < 6; ++i) {
    CHECK(dsChordRotationService(task, chord) != DS_CHORD_ROTATION_DONE);
    CHECK_EQ(chord.steps[2][0], 1);
    CHECK_EQ(store.live[8][2][13][0], 1 + 8 * 10000 + 2 * 2000 + 13 * 100);
  }
  store.busy = true;
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_COMMIT);
  CHECK_EQ(chord.steps[2][0], 1);
  store.busy = false;
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_DONE);
  CHECK_EQ(store.calls, 5);
  for (byte p = 0; p < 4; ++p) for (byte y = 0; y < 16; ++y) {
    byte source = p == 2 && y < 5 ? (y + 2) % 5 : y;
    CHECK_EQ(chord.steps[p][y], source + 1);
    for (byte s = 0; s < 9; ++s) for (byte d = 0; d < 14; ++d)
      CHECK_EQ(store.live[s][p][d][y], dsRotationTestValue(s, p, d, source));
  }
}

TEST(ds_chord_rotation_failure_cancel_and_conflict_preserve_live_data) {
  linn::reset();
  static DsChordRotationTestStore store;
  DsEngineChord chord;
  dsRotationTestInit(store, chord);
  DsChordRotation task = {};
  store.failAt = 2;
  CHECK(dsChordRotationBegin(task, chord, 1, 1, false, dsRotationTestInterface(store)));
  CHECK(!dsChordRotationBegin(task, chord, 1, 1, false, dsRotationTestInterface(store)));
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_STAGE);
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_STAGE);
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_FAILED);
  CHECK(!store.active);
  CHECK_EQ(chord.steps[1][0], 1);
  CHECK_EQ(store.live[0][1][0][0], 2001);
  store.failAt = 0;
  CHECK(dsChordRotationBegin(task, chord, 1, 1, false, dsRotationTestInterface(store)));
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_STAGE);
  chord.steps[1][15] = 42;
  CHECK_EQ(dsChordRotationService(task, chord), DS_CHORD_ROTATION_FAILED);
  CHECK(!store.active);
  CHECK_EQ(store.live[0][1][0][0], 2001);
  CHECK(dsChordRotationBegin(task, chord, 1, 1, false, dsRotationTestInterface(store)));
  dsChordRotationCancel(task);
  CHECK_EQ(task.status, DS_CHORD_ROTATION_FAILED);
  CHECK_EQ(chord.steps[1][15], 42);
  CHECK(!dsChordRotationBegin(task, chord, 4, 1, false, dsRotationTestInterface(store)));
  chord.lengths[1] = 0;
  CHECK(!dsChordRotationBegin(task, chord, 1, 1, false, dsRotationTestInterface(store)));
  chord.lengths[1] = 5;
  CHECK(dsChordRotationBegin(task, chord, 1, INT32_MIN, false, dsRotationTestInterface(store)));
  CHECK_EQ(task.status, DS_CHORD_ROTATION_DONE);
  CHECK_EQ(chord.steps[1][15], 42);
}
TEST(ds_stock_chord_propagation_preflights_all_four_patterns) {
  linn::reset();
  byte packed[65 * DS_STOCK_CHORD_BYTES] = {};
  DsStockSongRecords song = {NULL, packed, {}, {0, 64}};
  CHECK_EQ(dsStockSongEditChord(song, 8, 3, 14, 15, 1, 0x91), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 3, 14, 15, 1, 0x11), DS_STOCK_EDIT_CHANGED);
  byte original[sizeof(packed)];
  memcpy(original, packed, sizeof(original));
  CHECK_EQ(dsStockSongPropagateChord(song, 9, 14, 1, 0), DS_STOCK_EDIT_FULL);
  CHECK_EQ(song.counts.chords, 2);
  CHECK_EQ(memcmp(original, packed, sizeof(original)), 0);

  song.capacity.chords = 65;
  CHECK_EQ(dsStockSongPropagateChord(song, 9, 14, 1, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.chords, 65);
  byte tag = 0;
  uint32_t mask = 0;
  for (byte pattern = 0; pattern < 4; ++pattern) {
    for (byte step = 0; step < 16; ++step) {
      CHECK_EQ(dsStockSongReadChord(song, 9, pattern, 14, step, tag, mask), DS_CUSTOM_PRESENT);
      CHECK_EQ(tag, 1);
      CHECK_EQ(mask, 0u);
    }
    CHECK_EQ(dsStockSongReadChord(song, 9, pattern, 13, 15, tag, mask), DS_CUSTOM_DEFAULT);
  }
  CHECK_EQ(dsStockSongPropagateChord(song, 9, 14, 0, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.chords, 1);
  CHECK_EQ(dsStockSongReadChord(song, 9, 3, 14, 15, tag, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsStockSongReadChord(song, 8, 3, 14, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0x91u);
}

TEST(ds_stock_chord_pattern_copy_accounts_for_all_scales_before_splicing) {
  linn::reset();
  byte packed[4 * DS_STOCK_CHORD_BYTES + 2] = {};
  const byte endOfPool = 2 * DS_STOCK_CHORD_BYTES + 1;
  packed[0] = packed[endOfPool] = 0x5a;
  DsStockSongRecords song = {NULL, packed + 1, {}, {0, 2}};
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 14, 15, 1, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 2, 1, 1, 0, 1, 0x91), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongCopyChordPattern(song, 0, 1), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.chords, 2);
  CHECK_EQ(packed[0], 0x5a);
  CHECK_EQ(packed[endOfPool], 0x5a);
  byte tag;
  uint32_t mask;
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 14, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(dsStockSongReadChord(song, 1, 1, 14, 15, tag, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(tag, 1);
  CHECK_EQ(mask, 0u);
  CHECK_EQ(dsStockSongReadChord(song, 2, 1, 1, 0, tag, mask), DS_CUSTOM_DEFAULT);

  CHECK_EQ(dsStockSongEditChord(song, 1, 1, 14, 15, 0, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 0, 1, 0, 1, 0x91), DS_STOCK_EDIT_CHANGED);
  byte before[sizeof(packed)];
  memcpy(before, packed, sizeof(before));
  CHECK_EQ(dsStockSongCopyChordPattern(song, 0, 1), DS_STOCK_EDIT_FULL);
  CHECK_EQ(song.counts.chords, 2);
  CHECK_EQ(memcmp(packed, before, sizeof(packed)), 0);
}
