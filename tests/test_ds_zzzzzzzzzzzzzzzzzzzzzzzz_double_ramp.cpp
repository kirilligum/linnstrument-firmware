#include <cmath>
#include <limits>

TEST(ds_fractional_double_ramp_matches_binary64_reference) {
  linn::reset();
  const double inf = std::numeric_limits<double>::infinity();
  const double values[] = {0, .25, std::nextafter(.25, inf), .5, 1, 50.5, 70.5, 99.75, 100};
  const double ramps[] = {-100, -99.75, -50.5, -1.25, -0x1p-55, -0.0, 0, 0x1p-55, 0.25, 50.5, 99.75, 100};
  for (double value : values) for (double ramp : ramps) for (byte span : {byte(1), byte(3), byte(7), byte(63)}) for (byte ordinal = 0; ordinal <= span; ++ordinal) {
    byte actual = 201;
    CHECK(dsVelocityRampedFractional(value, ramp, ordinal, span, actual));
    double base = value * 0.01;
    double result = base + base * ramp * 0.01 * ((double)ordinal / span);
    if (result < 0) result = 0;
    if (result > 1) result = 1;
    CHECK_EQ(actual, (byte)std::floor(127 * result));
  }
  uint64_t seed = UINT64_C(0xd6f13a9b32e45670);
  for (int i = 0; i < 100000; ++i) {
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
    double value = (seed % 100000001) / 1000000.0;
    double ramp = ((int64_t)((seed >> 16) % 200000001) - 100000000) / 1000000.0;
    byte span = (seed >> 32) % 63 + 1, ordinal = (seed >> 48) % (span + 1), actual = 201;
    CHECK(dsVelocityRampedFractional(value, ramp, ordinal, span, actual));
    double base = value * 0.01;
    double result = base + base * ramp * 0.01 * ((double)ordinal / span);
    if (result < 0) result = 0;
    if (result > 1) result = 1;
    CHECK_EQ(actual, (byte)std::floor(127 * result));
  }
  byte output = 201;
  CHECK(!dsVelocityRampedFractional(70.5, inf, 0, 1, output)); CHECK_EQ(output, 201);
  CHECK(!dsVelocityRampedFractional(70.5, std::numeric_limits<double>::quiet_NaN(), 0, 1, output)); CHECK_EQ(output, 201);
  CHECK(!dsVelocityRampedFractional(70.5, -100.01, 0, 1, output)); CHECK_EQ(output, 201);
  CHECK(!dsVelocityRampedFractional(70.5, 0, 0, 0, output)); CHECK_EQ(output, 201);
}
