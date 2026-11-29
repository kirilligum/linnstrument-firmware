/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_mask_bank_validate_rejects_corrupt_records_without_live_changes) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  byte data[DS_MASK_BANK_BYTES];
  CHECK(dsMaskBankEncode(engine, data, sizeof(data)));
  CHECK(dsMaskBankValidate(data, sizeof(data)));
  uint16_t previous = engine.scaleMasks[0][0];
  data[6] = 0; // custom mask has no preset checksum to catch the high bit
  CHECK(dsMaskBankValidate(data, sizeof(data)));
  data[5] |= 0x80;
  CHECK(!dsMaskBankValidate(data, sizeof(data)));
  CHECK_EQ(engine.scaleMasks[0][0], previous);
  CHECK(!dsMaskBankValidate(data, sizeof(data) - 1));
}
