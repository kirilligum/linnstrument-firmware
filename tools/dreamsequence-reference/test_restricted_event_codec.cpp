#include "restricted_event_codec.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>

static uint8_t image[64 * 16 * 15][9];

static void equal(const DsRestrictedEvent& a, const DsRestrictedEvent& b) {
  assert(a.increment == b.increment && a.minimum == b.minimum &&
         a.maximum == b.maximum && a.probability == b.probability);
}

int main() {
  const DsRestrictedEvent limits[] = {
    {std::numeric_limits<int32_t>::min(), -9999, 1, 0},
    {std::numeric_limits<int32_t>::max(), -1, 9999, 100},
    {0, -5000, 5000, 50}, {-1, -1, 1, 1}
  };
  uint8_t encoded[9];
  DsRestrictedEvent decoded = {};
  for (const auto& event : limits) {
    assert(dsRestrictedEncode(event, encoded));
    assert(dsRestrictedDecode(encoded, decoded));
    equal(event, decoded);
  }
  for (int n = 1; n <= 9999; ++n) {
    DsRestrictedEvent event = {0, static_cast<int16_t>(-n),
      static_cast<int16_t>(n), static_cast<uint8_t>(n % 101)};
    assert(dsRestrictedEncode(event, encoded));
    assert(dsRestrictedDecode(encoded, decoded));
    equal(event, decoded);
  }
  for (unsigned i = 0; i < 64 * 16 * 15; ++i) {
    DsRestrictedEvent event = {static_cast<int32_t>(i * 7919u) - 60000000,
      static_cast<int16_t>(-1 - static_cast<int>(i % 9999)),
      static_cast<int16_t>(1 + (i * 37u) % 9999), static_cast<uint8_t>(i % 101)};
    assert(dsRestrictedEncode(event, image[i]));
  }
  for (unsigned i = 0; i < 64 * 16 * 15; ++i) {
    DsRestrictedEvent event = {static_cast<int32_t>(i * 7919u) - 60000000,
      static_cast<int16_t>(-1 - static_cast<int>(i % 9999)),
      static_cast<int16_t>(1 + (i * 37u) % 9999), static_cast<uint8_t>(i % 101)};
    assert(dsRestrictedDecode(image[i], decoded));
    equal(event, decoded);
  }
  assert(std::memcmp(image[0], image[64 * 16 * 15 - 1], 9) != 0);
  DsRestrictedEvent bad = {1, 0, 1, 0};
  std::memset(encoded, 0xa5, sizeof(encoded));
  assert(!dsRestrictedEncode(bad, encoded));
  for (auto b : encoded) assert(b == 0xa5);
  assert(dsRestrictedEncode(limits[0], encoded));
  encoded[8] |= 0x80;
  decoded = limits[1];
  assert(!dsRestrictedDecode(encoded, decoded));
  equal(decoded, limits[1]);
  assert(dsRestrictedEncode(limits[0], encoded));
  encoded[4] = 0xff; encoded[5] |= 0x3f;
  assert(!dsRestrictedDecode(encoded, decoded));
  assert(dsRestrictedEncode(limits[0], encoded));
  encoded[5] |= 0xc0; encoded[6] = 0xff; encoded[7] |= 0x0f;
  assert(!dsRestrictedDecode(encoded, decoded));
  assert(dsRestrictedEncode(limits[0], encoded));
  encoded[7] = static_cast<uint8_t>((encoded[7] & 0x0f) | 0xf0);
  encoded[8] = 7;
  assert(!dsRestrictedDecode(encoded, decoded));
  std::puts("restricted codec: boundaries, 15360 slots and malformed inputs passed");
}
