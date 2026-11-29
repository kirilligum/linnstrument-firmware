/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */
#include <climits>

TEST(format_matches_standard_for_firmware_formats_and_truncation) {
  linn::reset();
  const char* signedFormats[] = {"%d", "%2d", "%02d", "%3d", "%-d", "A%d", "%d%%"};
  const int signedValues[] = {INT_MIN, -129, -1, 0, 1, 9, 42, 999, INT_MAX};
  const size_t capacities[] = {0, 1, 2, 4, 8, 32};
  for (const char* format : signedFormats) for (int value : signedValues) for (size_t capacity : capacities) {
    char expected[32], actual[32];
    memset(expected, 0x5a, sizeof(expected));
    memset(actual, 0x5a, sizeof(actual));
    int want = std::snprintf(expected, capacity, format, value);
    int got = lsFormat(actual, capacity, format, value);
    CHECK_EQ(got, want);
    CHECK(!memcmp(actual, expected, sizeof(actual)));
  }
  const char* unsignedFormats[] = {"%u", "%03u", "%lu", "%03lu", "%06lu"};
  for (const char* format : unsignedFormats) for (unsigned value : {0u, 1u, 9u, 128u, 999999u, UINT_MAX}) {
    for (size_t capacity : capacities) {
      char expected[32], actual[32];
      memset(expected, 0x5a, sizeof(expected));
      memset(actual, 0x5a, sizeof(actual));
      bool wide = strchr(format, 'l');
      int want = wide ? std::snprintf(expected, capacity, format, (unsigned long)value) :
                        std::snprintf(expected, capacity, format, value);
      int got = wide ? lsFormat(actual, capacity, format, (unsigned long)value) :
                       lsFormat(actual, capacity, format, value);
      CHECK_EQ(got, want);
      CHECK(!memcmp(actual, expected, sizeof(actual)));
    }
  }
  for (long value : {LONG_MIN, -123456l, -1l, 0l, 123456l, LONG_MAX}) {
    char expected[32], actual[32];
    CHECK_EQ(lsFormat(actual, sizeof(actual), "%s%ld.%ld V", "X", value, 5l),
             std::snprintf(expected, sizeof(expected), "%s%ld.%ld V", "X", value, 5l));
    CHECK(!strcmp(actual, expected));
  }
  for (size_t capacity : capacities) {
    char expected[32], actual[32];
    memset(expected, 0x5a, sizeof(expected));
    memset(actual, 0x5a, sizeof(actual));
    CHECK_EQ(lsFormat(actual, capacity, "SEQ %u %s %s%%", 3u, "MASK", "8"),
             std::snprintf(expected, capacity, "SEQ %u %s %s%%", 3u, "MASK", "8"));
    CHECK(!memcmp(actual, expected, sizeof(actual)));
  }
  CHECK_EQ(lsFormat(NULL, 0, "%d", 123), 3);
  CHECK_EQ(lsFormat(NULL, 1, "%d", 123), -1);
  char invalid[8] = {};
  CHECK_EQ(lsFormat(invalid, sizeof(invalid), "%f", 1.0), -1);
}
