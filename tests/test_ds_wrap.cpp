/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
#include <cmath>

TEST(ds_engine_wrap_remainder_matches_binary64_fmod) {
  linn::reset();
  uint64_t state = UINT64_C(0x6a09e667f3bcc909);
  for (uint32_t i = 0; i < 100000; ++i) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    double input;
    memcpy(&input, &state, sizeof(input));
    if (((state >> 52) & 0x7ff) == 0x7ff) continue;
    const byte ranges[] = {12, 16};
    for (byte range : ranges) {
      double result = 123;
      CHECK(dsEngineWrapRemainder(input, range, result));
      CHECK(result == std::fmod(input, (double)range));
    }
  }
  double unchanged = 123;
  uint64_t infinityBits = UINT64_C(0x7ff0000000000000);
  double infinity;
  memcpy(&infinity, &infinityBits, sizeof(infinity));
  CHECK(!dsEngineWrapRemainder(infinity, 12, unchanged));
  CHECK(unchanged == 123);
  CHECK(!dsEngineWrapRemainder(1, 0, unchanged));
  CHECK(!dsEngineWrapRemainder(1, 17, unchanged));
}
