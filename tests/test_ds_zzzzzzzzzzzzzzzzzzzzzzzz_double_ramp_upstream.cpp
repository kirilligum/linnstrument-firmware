TEST(ds_fractional_double_ramp_matches_upstream_player) {
  linn::reset();
  FILE* fixture = std::fopen("tests/fixtures/dreamsequence/fractional-double-ramp-upstream.csv", "r");
  CHECK(fixture != NULL);
  if (!fixture) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), fixture) != NULL);
  int rows = 0;
  while (std::fgets(line, sizeof(line), fixture)) {
    double value, ramp; unsigned ordinal, span, expected;
    CHECK_EQ(std::sscanf(line, "%la,%la,%u,%u,%u", &value, &ramp, &ordinal, &span, &expected), 5);
    byte actual = 201;
    CHECK(dsVelocityRampedFractional(value, ramp, ordinal, span, actual));
    CHECK_EQ(actual, expected);
    ++rows;
  }
  std::fclose(fixture);
  CHECK_EQ(rows, 10736);
}
