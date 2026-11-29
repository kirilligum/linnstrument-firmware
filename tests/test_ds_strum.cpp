/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
#include <cmath>

TEST(ds_strum_curve_matches_source_formula) {
  linn::reset();
  uint32_t result = 99;
  CHECK(!dsStrumOffset(0, 0, 0, result));
  CHECK(!dsStrumOffset(65, 0, 0, result));
  CHECK(!dsStrumOffset(2, 2, 0, result));
  CHECK(!dsStrumOffset(2, 1, 101, result));
  CHECK_EQ(result, 99u);
  const uint32_t quotients[] = {0, 1, 2, 0x7fffffffu, UINT32_MAX - 1};
  for (uint32_t quotient : quotients) {
    const uint64_t boundary = (uint64_t)quotient * UINT32_MAX;
    CHECK_EQ(dsStrumDivide(boundary), quotient);
    CHECK_EQ(dsStrumDivide(boundary + 1), quotient);
    if (quotient) CHECK_EQ(dsStrumDivide(boundary - 1), quotient - 1);
  }
  CHECK_EQ(dsStrumDivide((uint64_t)UINT32_MAX * UINT32_MAX), UINT32_MAX);
  double maximumError = 0, maximumIntervalErrorSum = 0;
  bool monotonic = true, calculated = true;
  for (int count = 1; count <= 64; ++count) {
    for (int curve = -100; curve <= 100; ++curve) {
      uint32_t previous = 0;
      double previousError = 0, intervalErrorSum = 0;
      for (int ordinal = 0; ordinal < count; ++ordinal) {
        calculated &= dsStrumOffset(count, ordinal, curve, result);
        if (ordinal && result < previous) monotonic = false;
        previous = result;
        double expected = count == 1 ? 0 : curve == 0 ? (double)ordinal / count :
          ((double)(count - 1) / count) * std::expm1(curve * ordinal / 100.0) /
          std::expm1(curve * (count - 1) / 100.0);
        double error = (double)result / UINT32_MAX - expected;
        if (std::fabs(error) > maximumError) maximumError = std::fabs(error);
        intervalErrorSum += std::fabs(error - previousError);
        previousError = error;
      }
      if (intervalErrorSum > maximumIntervalErrorSum) maximumIntervalErrorSum = intervalErrorSum;
    }
  }
  CHECK(calculated);
  CHECK(monotonic);
  CHECK(maximumError < 0.0000001);
  // At 1 BPM, the maximum 1536/48-beat strum lasts 1920 seconds.
  CHECK(maximumIntervalErrorSum * 1920 < 0.001);
  CHECK(dsStrumOffset(3, 1, 0, result));
  CHECK_EQ(result, UINT32_MAX / 3);
  CHECK(dsStrumOffset(3, 2, 0, result));
  CHECK_EQ(result, ((uint64_t)UINT32_MAX * 2) / 3);
}

TEST(ds_strum_scheduler_orders_times_interrupts_and_wraps) {
  linn::reset();
  DsStrumScheduler strum = {};
  byte note = 99;
  CHECK(!dsStrumStart(strum, 0, 1, 15, 0, 48, 0));
  CHECK(dsStrumStart(strum, 3, 2, 15, 0, 48, 100));
  CHECK(dsStrumNext(strum, 100, note));
  CHECK_EQ(note, 2);
  CHECK(!dsStrumAcknowledge(strum, 100, 199999));
  CHECK(dsStrumAcknowledge(strum, 100, 500000));
  CHECK(!dsStrumNext(strum, 166765, note));
  CHECK(dsStrumNext(strum, 166766, note));
  CHECK_EQ(note, 1);
  CHECK(dsStrumAcknowledge(strum, 166766, 1000000));
  CHECK(!dsStrumNext(strum, 500098, note));
  CHECK(dsStrumNext(strum, 500100, note));
  CHECK_EQ(note, 0);
  CHECK(dsStrumAcknowledge(strum, 500100, 1000000));
  CHECK(!dsStrumNext(strum, 500100, note));
  CHECK(dsStrumStart(strum, 3, 1, 15, 0, 48, UINT32_MAX - 50000));
  CHECK(dsStrumAcknowledge(strum, UINT32_MAX - 50000, 500000));
  CHECK(!dsStrumNext(strum, 100000, note));
  CHECK(dsStrumNext(strum, 116666, note));
  CHECK_EQ(note, 1);
  CHECK(dsStrumStart(strum, 3, 1, 15, 0, 48, 0));
  CHECK(dsStrumAcknowledge(strum, 0, 500000));
  CHECK(dsStrumAcknowledge(strum, 200000, 500000));
  CHECK_EQ(strum.deadline, 333333u);
  CHECK(dsStrumStart(strum, 2, 0, 15, 0, 48, 116666));
  CHECK(dsStrumNext(strum, 116666, note));
  CHECK_EQ(note, 0);
  CHECK(dsStrumAcknowledge(strum, 116666, 500000));
  CHECK(dsStrumNext(strum, 116666, note));
  CHECK_EQ(note, 1);
  dsStrumCancel(strum);
  CHECK(!dsStrumNext(strum, 116666, note));
  const byte numerators[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 3, 1};
  const byte denominators[] = {96, 64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 3, 4, 1};
  for (byte length = 1; length <= 15; ++length) {
    CHECK(dsStrumStart(strum, 2, 1, length, 0, 48, 0));
    CHECK(dsStrumAcknowledge(strum, 0, 500000));
    uint32_t expected = 500000u * numerators[length - 1] / (2u * denominators[length - 1]);
    CHECK(strum.deadline >= expected - 1 && strum.deadline <= expected + 1);
  }
}
