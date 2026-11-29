#include <cmath>
#include <limits>

TEST(ds_fractional_sequence_velocity_matches_source) {
  linn::reset();
  const double inf = std::numeric_limits<double>::infinity();
  FILE* fixture = std::fopen("tests/fixtures/dreamsequence/sequence-fractional-upstream.csv", "r");
  CHECK(fixture != NULL);
  if (!fixture) return;
  char line[160]; CHECK(std::fgets(line, sizeof(line), fixture) != NULL);
  int rows = 0;
  while (std::fgets(line, sizeof(line), fixture)) {
    double dynamics, accent; unsigned downbeat, expected;
    CHECK_EQ(std::sscanf(line, "%la,%la,%u,%u", &dynamics, &accent, &downbeat, &expected), 4);
    byte actual = 201;
    CHECK(dsVelocitySequenceFractional(dynamics, accent, downbeat != 0, actual));
    CHECK_EQ(actual, expected); ++rows;
  }
  std::fclose(fixture); CHECK_EQ(rows, 2242);
  uint64_t seed = UINT64_C(0x5c31f8b7609a2de4);
  for (int i = 0; i < 100000; ++i) {
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
    double dynamics = (seed % 100000001) / 1000000.0;
    double accent = ((int64_t)((seed >> 16) % 200000001) - 100000000) / 1000000.0;
    boolean downbeat = (seed >> 60) & 1; byte actual = 201;
    CHECK(dsVelocitySequenceFractional(dynamics, accent, downbeat, actual));
    double base = dynamics * .01;
    double value = base + base * (downbeat ? accent * .01 : 0.0);
    int expected = (int)std::floor(127 * value);
    if (expected < 0) expected = 0; if (expected > 127) expected = 127;
    CHECK_EQ(actual, expected);
  }
  const double accents[] = {-100, -99.75, -50.5, -.25, 0, .25, 50.5, 99.75, 100};
  for (double accent : accents) for (int boundary : {1, 2, 32, 64, 88, 126, 127}) {
    double gain = 1.0 + accent * .01;
    if (gain <= 0) continue;
    double center = boundary * 100.0 / (127.0 * gain);
    for (double dynamics : {std::nextafter(center, -inf), center, std::nextafter(center, inf)}) {
      if (!(dynamics >= 0 && dynamics <= 100)) continue;
      byte actual = 201; CHECK(dsVelocitySequenceFractional(dynamics, accent, true, actual));
      double base = dynamics * .01, value = base + base * (accent * .01);
      int expected = (int)std::floor(127 * value);
      if (expected < 0) expected = 0; if (expected > 127) expected = 127;
      CHECK_EQ(actual, expected);
    }
  }
  byte actual = 201;
  CHECK(!dsVelocitySequenceFractional(-1, 0, false, actual)); CHECK_EQ(actual, 201);
  CHECK(!dsVelocitySequenceFractional(50, inf, false, actual)); CHECK_EQ(actual, 201);
  CHECK(!dsVelocitySequenceFractional(50, std::numeric_limits<double>::quiet_NaN(), true, actual)); CHECK_EQ(actual, 201);
  CHECK(!dsVelocitySequenceFractional(50, 100.01, true, actual)); CHECK_EQ(actual, 201);
}

TEST(ds_fractional_sequence_integer_accent_matches_binary64_reference) {
  const double samples[] = {0, .25, .5, 1.5, 33.25, 70.5, 99.75, 100};
  for (double dynamics : samples) for (int accent = -100; accent <= 100; ++accent) {
    for (int downbeat = 0; downbeat < 2; ++downbeat) {
      double exactAccent = accent;
      byte expected = 201, actual = 202;
      CHECK(dsVelocitySequenceFractional(dynamics, exactAccent, downbeat, expected));
      CHECK(dsVelocitySequenceIntegerAccent(dynamics, accent, downbeat, actual));
      CHECK_EQ(actual, expected);
    }
  }
  byte actual = 201;
  CHECK(!dsVelocitySequenceIntegerAccent(50.5, -101, true, actual));
  CHECK(!dsVelocitySequenceIntegerAccent(50.5, 101, true, actual));
  CHECK_EQ(actual, 201);
}
