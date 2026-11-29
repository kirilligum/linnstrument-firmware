/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_transform_matches_upstream_rotations_shifts_and_shuffles) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/transforms.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int scenarios = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int op, length, a, b, expected[16];
    int count = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
      &op, &length, &a, &b, &expected[0], &expected[1], &expected[2], &expected[3],
      &expected[4], &expected[5], &expected[6], &expected[7], &expected[8], &expected[9],
      &expected[10], &expected[11], &expected[12], &expected[13], &expected[14], &expected[15]);
    CHECK_EQ(count, 20);
    if (count != 20) continue;
    DsSeqTrack track;
    dsSeqInitTrack(track);
    track.lengths[2] = length;
    for (byte i = 0; i < 16; ++i) {
      track.rows[2][i] = 1u << (i % 12);
      track.rows[1][i] = 0x555;
    }
    DsSeqTransforms state;
    dsSeqTransformsInit(state);
    if (op == 0 || op == 1) {
      CHECK(dsSeqRotateAbsolute(track, state, 2, a, op == 1));
      CHECK(dsSeqRotateAbsolute(track, state, 2, b, op == 1));
    }
    else if (op == 2) {
      CHECK(dsSeqShiftAbsolute(track, state, 2, a));
      CHECK(dsSeqShiftAbsolute(track, state, 2, b));
    }
    else {
      byte draws[15];
      byte n = op == 3 ? 16 : length;
      for (byte i = n; i > 1; --i) draws[n - i] = i % 2 == 0 ? 1 : i;
      CHECK(dsSeqShuffle(track, 2, op == 4, draws, n - 1));
    }
    for (byte i = 0; i < 16; ++i) {
      CHECK_EQ(track.rows[2][i], expected[i]);
      CHECK_EQ(track.rows[1][i], 0x555);
    }
    ++scenarios;
  }
  std::fclose(file);
  CHECK_EQ(scenarios, 68);
}

TEST(ds_transform_invalid_input_is_atomic) {
  linn::reset();
  DsSeqTrack track;
  dsSeqInitTrack(track);
  track.rows[0][0] = 1;
  DsSeqTransforms state;
  dsSeqTransformsInit(state);
  byte draws[15];
  for (byte i = 0; i < 15; ++i) draws[i] = 1;
  draws[14] = 3;
  CHECK(!dsSeqShuffle(track, 0, false, draws, 15));
  CHECK_EQ(track.rows[0][0], 1);
  CHECK(!dsSeqRotateAbsolute(track, state, 0, 16, false));
  CHECK(!dsSeqRotateAbsolute(track, state, 0, 10000, true));
  CHECK(!dsSeqShiftAbsolute(track, state, 0, -1));
  CHECK_EQ(state.patternRotation[0], 0);
  CHECK_EQ(state.loopRotation[0], 0);
  CHECK_EQ(state.shift[0], 0);
  track.rows[0][15] = 0x1000;
  CHECK(!dsSeqRotate(track, 0, 1, true));
  CHECK_EQ(track.rows[0][0], 1);
}

TEST(ds_transform_inverse_and_independent_pattern_history) {
  linn::reset();
  DsSeqTrack track;
  dsSeqInitTrack(track);
  track.rows[0][0] = 0x801;
  track.rows[1][0] = 0x101;
  DsSeqTransforms state;
  dsSeqTransformsInit(state);
  CHECK(dsSeqRotateAbsolute(track, state, 0, 2, false));
  CHECK(dsSeqRotateAbsolute(track, state, 1, 1, false));
  CHECK(dsSeqRotateAbsolute(track, state, 0, 0, false));
  CHECK_EQ(track.rows[0][0], 0x801);
  CHECK_EQ(track.rows[1][1], 0x101);
  CHECK(dsSeqShift(track, 0, -1001));
  CHECK(dsSeqShift(track, 0, 1001));
  CHECK_EQ(track.rows[0][0], 0x801);
}

TEST(ds_transform_pattern_sync_is_ordered_and_atomic) {
  linn::reset();
  DsSeqTrack track;
  dsSeqInitTrack(track);
  track.lengths[1] = 3;
  track.rows[1][0] = 1;
  track.rows[1][1] = 2;
  track.rows[1][2] = 4;
  track.rows[1][3] = 8;
  DsSeqTransforms state;
  dsSeqTransformsInit(state);
  CHECK(dsSeqSyncTransforms(track, state, 1, 1, 1, 1));
  CHECK_EQ(track.rows[1][0], 4);
  CHECK_EQ(track.rows[1][1], 0);
  CHECK_EQ(track.rows[1][2], 2);
  CHECK_EQ(track.rows[1][3], 8);
  CHECK_EQ(state.patternRotation[1], 1);
  CHECK_EQ(state.loopRotation[1], 1);
  CHECK_EQ(state.shift[1], 1);
  CHECK(!dsSeqSyncTransforms(track, state, 1, 2, 2, 12));
  CHECK_EQ(track.rows[1][0], 4);
  CHECK_EQ(track.rows[1][1], 0);
  CHECK_EQ(state.patternRotation[1], 1);
  CHECK_EQ(state.loopRotation[1], 1);
  CHECK_EQ(state.shift[1], 1);
}
