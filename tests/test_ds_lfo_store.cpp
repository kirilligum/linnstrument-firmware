/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_lfo_config_round_trip_validates_before_changing_output) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte i = 0; i < 4; ++i) {
    engine.lfos[i].wave = i + 1;
    engine.lfos[i].resetPolicy = i % 3;
    engine.lfos[i].rateMilliHz = 10 + i * 3000;
    engine.lfos[i].syncDivision = i ? i * 24 : 0;
    engine.lfos[i].phaseOffset = 0x10203040u + i;
    engine.lfos[i].phase = i * 54321u;
    engine.lfos[i].randomState = i + 123;
  }
  DsModRoute route = { -32767, -100, 100, DS_MOD_SEQ1_DYNAMICS, true };
  CHECK(dsEngineSetRoute(engine, 0, route));
  DsCcRoute cc = { -12345, -127, 99, 16, 127, 120, true };
  CHECK(dsEngineSetCcRoute(engine, 1, cc));
  CHECK(dsEngineSetCcRoute(engine, 2, cc));
  DsLfoConfigBank captured, decoded;
  CHECK(dsLfoConfigCapture(engine, captured));
  byte encoded[DS_LFO_CONFIG_BYTES], repeated[DS_LFO_CONFIG_BYTES];
  CHECK(dsLfoConfigEncode(captured, encoded, sizeof(encoded)));
  CHECK(dsLfoConfigDecode(decoded, encoded, sizeof(encoded)));
  CHECK_EQ(decoded.records[0].phaseOffset, 0x10203040u);
  CHECK_EQ(decoded.records[0].route.offset, -32767);
  CHECK_EQ(decoded.records[1].cc.amount, -127);
  CHECK(dsLfoConfigEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  for (byte i = 0; i < 4; ++i) { engine.lfos[i].phase ^= 0xffffffffu; engine.lfos[i].randomState += 99; }
  CHECK(dsLfoConfigCapture(engine, decoded));
  CHECK(dsLfoConfigEncode(decoded, repeated, sizeof(repeated)));
  CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  CHECK(!dsLfoConfigEncode(decoded, (byte*)&decoded, sizeof(encoded)));
  CHECK(!dsLfoConfigDecode(decoded, (const byte*)&decoded, sizeof(encoded)));
  const struct { uint16_t offset; byte value; } invalid[] = {
    {0, 0}, {4, 7}, {5, 3}, {10, 0}, {13, 7},
    {14, 5}, {15, 101}, {16, 0x80}, {17, 0}, {19, 2},
    {21, 0x80}, {23, 0x80}, {24, 0}, {25, 128}, {26, 128}, {27, 1}, {27, 2},
    {4 + 2 * 24 + 22, 119}
  };
  for (const auto& fault : invalid) {
    memcpy(repeated, encoded, sizeof(repeated));
    repeated[fault.offset] = fault.value;
    CHECK(!dsLfoConfigDecode(decoded, repeated, sizeof(repeated)));
    CHECK(dsLfoConfigEncode(decoded, repeated, sizeof(repeated)));
    CHECK(!memcmp(encoded, repeated, sizeof(encoded)));
  }
}
