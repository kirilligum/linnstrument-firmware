/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_arranger_padding_preserves_raw_and_last_pattern) {
  linn::reset();
  DsArranger arranger;
  dsArrangerInit(arranger);
  std::memset(arranger.raw, 0, sizeof(arranger.raw));
  CHECK(dsArrangerRebuild(arranger, 3));
  CHECK_EQ(arranger.length, 1);
  CHECK_EQ(arranger.padded[0], 3);
  arranger.raw[2] = 2;
  arranger.raw[6] = 4;
  arranger.raw[63] = 1;
  CHECK(dsArrangerRebuild(arranger, 3));
  CHECK_EQ(arranger.length, 64);
  CHECK_EQ(arranger.padded[0], 1);
  CHECK_EQ(arranger.padded[1], 1);
  CHECK_EQ(arranger.padded[2], 2);
  CHECK_EQ(arranger.padded[5], 2);
  CHECK_EQ(arranger.padded[6], 4);
  CHECK_EQ(arranger.padded[62], 4);
  CHECK_EQ(arranger.padded[63], 1);
  CHECK_EQ(arranger.raw[5], 0);
  arranger.raw[63] = 0;
  CHECK(dsArrangerRebuild(arranger, 3));
  CHECK_EQ(arranger.length, 7);
  CHECK_EQ(arranger.padded[0], 4);
  CHECK_EQ(arranger.padded[7], 0);
}

TEST(ds_arranger_cues_loop_and_one_shot) {
  linn::reset();
  DsArranger arranger;
  dsArrangerInit(arranger);
  arranger.raw[1] = 2;
  arranger.raw[2] = 3;
  CHECK(dsArrangerRebuild(arranger, 1));
  byte pattern = 0;
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(pattern, 1);
  CHECK(!dsArrangerCue(arranger, 4));
  CHECK(dsArrangerCue(arranger, 3));
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(pattern, 3);
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_END);
  CHECK_EQ(arranger.position, 0);
  arranger.loop = true;
  CHECK(dsArrangerCue(arranger, 3));
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(pattern, 3);
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(pattern, 1);
  CHECK_EQ(arranger.position, 1);
}

TEST(ds_arranger_shortened_while_playing_resolves_position_and_stale_cue) {
  linn::reset();
  DsArranger arranger;
  dsArrangerInit(arranger);
  arranger.raw[2] = 3;
  CHECK(dsArrangerRebuild(arranger, 1));
  arranger.position = 3;
  CHECK(dsArrangerCue(arranger, 2));
  arranger.raw[2] = 0;
  CHECK(dsArrangerRebuild(arranger, 1));
  CHECK_EQ(arranger.length, 1);
  arranger.loop = true;
  byte pattern = 0;
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(pattern, 1);
  CHECK_EQ(arranger.position, 1);
  CHECK_EQ(arranger.queued, 0);
  arranger.position = 3;
  arranger.queued = 2;
  arranger.loop = false;
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_END);
  CHECK_EQ(arranger.position, 0);
  CHECK_EQ(arranger.queued, 0);
  arranger.position = 3;
  arranger.queued = 1;
  CHECK_EQ(dsArrangerAdvance(arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(arranger.position, 1);
}
