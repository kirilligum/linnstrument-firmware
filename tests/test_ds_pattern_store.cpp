/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_pattern_bank_round_trip_preserves_all_grids_and_histories) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte pattern = 0; pattern < 4; ++pattern) {
    engine.chord.lengths[pattern] = pattern + 1;
    for (byte step = 0; step < 16; ++step) engine.chord.steps[pattern][step] = (pattern * 16 + step) % 15;
    for (byte track = 0; track < 3; ++track) {
      engine.tracks[track].sequence.lengths[pattern] = 16 - pattern;
      engine.tracks[track].transforms.patternRotation[pattern] = pattern * 3;
      engine.tracks[track].transforms.loopRotation[pattern] = -9999 + pattern * 1000 + track;
      engine.tracks[track].transforms.shift[pattern] = pattern + track;
      for (byte step = 0; step < 16; ++step)
        engine.tracks[track].sequence.rows[pattern][step] = (track * 997 + pattern * 251 + step * 31) & 0x0fff;
    }
  }
  for (byte i = 0; i < 64; ++i) engine.arranger.raw[i] = i % 5;
  engine.arranger.loop = true;
  DsPatternBank captured = {}, decoded = {};
  CHECK(dsPatternBankCapture(engine, captured));
  byte encoded[DS_PATTERN_BANK_BYTES] = {}, repeated[DS_PATTERN_BANK_BYTES] = {};
  CHECK(dsPatternBankEncode(captured, encoded, sizeof(encoded)));
  CHECK(dsPatternBankDecode(decoded, encoded, sizeof(encoded)));
  CHECK_EQ(decoded.chord[3][15], engine.chord.steps[3][15]);
  CHECK_EQ(decoded.sequence[2][3][15], engine.tracks[2].sequence.rows[3][15]);
  CHECK_EQ(decoded.transforms[2].loopRotation[3], -6997);
  CHECK_EQ(decoded.arranger[63], 3);
  CHECK(decoded.arrangerLoop);
  CHECK(dsPatternBankEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  engine.chord.position = 9;
  engine.tracks[2].sequence.cursor.position = 8;
  engine.arranger.position = 7;
  CHECK(dsPatternBankCapture(engine, decoded));
  CHECK(dsPatternBankEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  CHECK(!dsPatternBankEncode(decoded, (byte*)&decoded, sizeof(encoded)));
  CHECK(!dsPatternBankDecode(decoded, (const byte*)&decoded, sizeof(encoded)));
  const struct { uint16_t offset; byte value; } invalid[] = {
    {0, 0}, {4, 15}, {67, 15}, {68, 0}, {71, 17}, {73, 0x10},
    {511, 0x10}, {200, 0}, {515, 17}, {204, 16}, {207, 0x80},
    {208, 12}, {540, 5}, {603, 5}, {604, 2}
  };
  for (const auto& fault : invalid) {
    memcpy(repeated, encoded, sizeof(repeated));
    repeated[fault.offset] = fault.value;
    CHECK(!dsPatternBankDecode(decoded, repeated, sizeof(repeated)));
    CHECK(dsPatternBankEncode(decoded, repeated, sizeof(repeated)));
    CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  }
}
