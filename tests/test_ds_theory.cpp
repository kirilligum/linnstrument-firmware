/*
Reference vectors are generated from Dreamsequence, licensed under GPL-3.0.
See licenses/dreamsequence-GPL-3.0.txt and tools/dreamsequence-reference.
*/
#include <cstdio>

TEST(ds_diatonic_chord_names_match_pinned_spelling_and_quality) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_names.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[100];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned count = 0, scale, tonic, degree;
  char letter[12], expected[20], actual[20];
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%u,%u,%u,%11[^,],%19s", &scale, &tonic, &degree, letter, expected);
    CHECK_EQ(fields, 5);
    if (fields != 5) break;
    for (byte octave = 0; octave < 2; ++octave) {
      CHECK(dsDiatonicChordName(scale, (int)tonic - 12, degree + 7 * octave, actual, sizeof(actual)));
      CHECK(std::strcmp(actual, expected) == 0);
      CHECK(dsDiatonicChordName(scale, (int)tonic + 12, degree + 7 * octave, actual, sizeof(actual)));
      CHECK(std::strcmp(actual, expected) == 0);
    }
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 756u);
  char small[3] = "OK";
  CHECK(!dsDiatonicChordName(1, 0, 7, small, sizeof(small)));
  CHECK(std::strcmp(small, "OK") == 0);
  CHECK(!dsDiatonicChordName(0, 0, 1, small, sizeof(small)));
  CHECK(!dsDiatonicChordName(1, 0, 15, small, sizeof(small)));
  CHECK(!dsDiatonicChordName(1, 0, 1, NULL, 2));
}

TEST(ds_custom_chord_labels_match_pinned_names_and_storage_tags) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_custom_names.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[100];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned tag, count = 0;
  char suffix[64], expected[80], actual[80];
  const int tonics[] = {0, 1, 6};
  const char* roots[] = {"C", "Db", "F#"};
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%u,%63[^\n]", &tag, suffix);
    CHECK_EQ(fields, 2);
    if (fields != 2) break;
    CHECK_EQ(tag, count + 2);
    for (byte key = 0; key < 3; ++key) {
      std::snprintf(expected, sizeof(expected), "%s%s", roots[key], suffix);
      CHECK(dsCustomChordLabel(1, tonics[key], 1, tag, actual, sizeof(actual)));
      CHECK(std::strcmp(actual, expected) == 0);
    }
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 33u);
  CHECK(dsCustomChordLabel(1, 0, 7, 0, actual, sizeof(actual)));
  CHECK(std::strcmp(actual, "Bdim") == 0);
  CHECK(dsCustomChordLabel(1, 1, 8, 1, actual, sizeof(actual)));
  CHECK(std::strcmp(actual, "Db*") == 0);
  char small[3] = "OK";
  CHECK(!dsCustomChordLabel(1, 0, 1, 34, small, sizeof(small)));
  CHECK(std::strcmp(small, "OK") == 0);
  CHECK(!dsCustomChordLabel(1, 0, 1, 35, small, sizeof(small)));
  CHECK(!dsCustomChordLabel(1, 0, 1, 1, NULL, 2));
}

TEST(ds_custom_chord_recognition_matches_pinned_patterns) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_recognition.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[64];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned tag, mask, count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    CHECK_EQ(std::sscanf(line, "%u,%u", &tag, &mask), 2);
    CHECK_EQ(tag, count + 2);
    CHECK_EQ(dsRecognizeCustomChord(mask), tag);
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 33u);
  CHECK_EQ(dsRecognizeCustomChord(0), 1);
  CHECK_EQ(dsRecognizeCustomChord(1u << 23), 1);
  CHECK_EQ(dsRecognizeCustomChord(0x01000000u), 0);
}

TEST(ds_custom_chord_presets_match_every_pinned_scale_degree_menu) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_presets.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[100];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned scale, degree, position, tag, mask, count = 0, groups = 0;
  unsigned previousScale = 0, previousDegree = 0, previousPosition = 0, previousCount = 0;
  while (std::fgets(line, sizeof(line), file)) {
    CHECK_EQ(std::sscanf(line, "%u,%u,%u,%u,%u", &scale, &degree, &position, &tag, &mask), 5);
    byte menu[33];
    byte size = dsChordPresetMenu(scale, degree, menu, sizeof(menu));
    if (scale != previousScale || degree != previousDegree) {
      if (groups) CHECK_EQ(previousPosition, previousCount);
      previousScale = scale; previousDegree = degree; previousPosition = 0; previousCount = size;
      ++groups;
    }
    CHECK_EQ(position, previousPosition + 1);
    CHECK(position <= size);
    if (position <= size) CHECK_EQ(menu[position - 1], tag);
    uint32_t actual = 0;
    CHECK(dsCustomChordPattern(tag, actual));
    CHECK_EQ(actual, mask);
    previousPosition = position;
    ++count;
  }
  CHECK_EQ(previousPosition, previousCount);
  std::fclose(file);
  CHECK_EQ(groups, 126u);
  CHECK_EQ(count, 1082u);
  byte menu[33] = {};
  CHECK_EQ(dsChordPresetMenu(0, 1, menu, sizeof(menu)), 0);
  CHECK_EQ(dsChordPresetMenu(1, 15, menu, sizeof(menu)), 0);
  CHECK_EQ(dsChordPresetMenu(1, 1, menu, 32), 0);
  CHECK_EQ(dsChordPresetMenu(1, 1, NULL, 33), 0);
  uint32_t unchanged = 42;
  CHECK(!dsCustomChordPattern(1, unchanged));
  CHECK_EQ(unchanged, 42u);
}

TEST(ds_triad_matches_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/theory-triads.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned scale = 0, count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    char name[64];
    unsigned degree, a, b, c, mask;
    int fields = std::sscanf(line, "%63[^,],%u,%u,%u,%u,%u", name, &degree, &a, &b, &c, &mask);
    CHECK_EQ(fields, 6);
    if (fields != 6) break;
    CHECK_EQ(degree, (count % 14) + 1);
    if (degree == 1) ++scale;
    CHECK_EQ(dsTriadInterval(scale, degree, 0), a);
    CHECK_EQ(dsTriadInterval(scale, degree, 1), b);
    CHECK_EQ(dsTriadInterval(scale, degree, 2), c);
    ++count;
  }
  CHECK_EQ(scale, 9);
  CHECK_EQ(count, 126);
  std::fclose(file);
}

TEST(ds_default_masks_match_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/theory-triads.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned scale = 0;
  while (std::fgets(line, sizeof(line), file)) {
    char name[64];
    unsigned degree, a, b, c, mask;
    int fields = std::sscanf(line, "%63[^,],%u,%u,%u,%u,%u", name, &degree, &a, &b, &c, &mask);
    CHECK_EQ(fields, 6);
    if (fields != 6) break;
    if (degree == 1) {
      ++scale;
      CHECK_EQ(dsDefaultScaleMask(scale, 1), mask);
      for (byte m = 2; m <= 8; ++m) CHECK_EQ(dsDefaultScaleMask(scale, m), 0);
    }
  }
  CHECK_EQ(scale, 9);
  CHECK_EQ(dsDefaultScaleMask(0, 1), -1);
  CHECK_EQ(dsDefaultScaleMask(10, 1), -1);
  CHECK_EQ(dsDefaultScaleMask(1, 0), -1);
  CHECK_EQ(dsDefaultScaleMask(1, 9), -1);
  std::fclose(file);
}

TEST(ds_triad_rejects_invalid_indexes) {
  linn::reset(128);
  CHECK_EQ(dsTriadInterval(0, 1, 0), -1);
  CHECK_EQ(dsTriadInterval(10, 1, 0), -1);
  CHECK_EQ(dsTriadInterval(1, 0, 0), -1);
  CHECK_EQ(dsTriadInterval(1, 15, 0), -1);
  CHECK_EQ(dsTriadInterval(1, 1, 3), -1);
}

TEST(ds_note_maps_match_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/maps.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int scale, degree, tonic, custom, map, note, octave, expected;
  int count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d", &scale, &degree, &tonic,
                             &custom, &map, &note, &octave, &expected);
    CHECK_EQ(fields, 8);
    if (fields != 8) break;
    DsNoteMapContext context = {};
    CHECK(dsSetChord(context, scale, degree, custom, custom ? (1ul | (1ul << 7) | (1ul << 16)) : 0));
    context.tonic = tonic;
    for (byte i = 0; i < 8; ++i) context.masks[i] = 1u | (1u << (i + 1));
    int32_t actual = 999999;
    CHECK(dsMapNote(context, map, note, octave, actual));
    CHECK_EQ(actual, expected);
    ++count;
  }
  CHECK_EQ(count, 4050);
  std::fclose(file);
}

TEST(ds_note_maps_empty_and_bounds) {
  linn::reset(128);
  DsNoteMapContext context = {};
  CHECK(dsSetChord(context, 1, 1, true, 0));
  int32_t note = 12345;
  CHECK(!dsMapNote(context, 2, 1, 0, note));
  CHECK_EQ(note, 12345);
  CHECK(dsMapNote(context, 10, 1, 0, note));
  CHECK_EQ(note, 0);
  CHECK(dsMapNote(context, 1, 1, 0, note));
  CHECK_EQ(note, 0);
  CHECK(dsMapNote(context, 9, 1, 0, note));
  CHECK_EQ(note, 0);
  CHECK(!dsMapNote(context, 0, 1, 0, note));
  CHECK(!dsMapNote(context, 26, 1, 0, note));
  CHECK(!dsMapNote(context, 1, -32768, 0, note));
  CHECK(!dsMapNote(context, 1, 32768, 0, note));
  CHECK(!dsMapNote(context, 1, 1, 5, note));
  context.rawCount = 25;
  CHECK(!dsMapNote(context, 2, 1, 0, note));
}

TEST(ds_chord_prepares_dense_and_extended) {
  linn::reset();
  DsNoteMapContext context = {};
  CHECK(dsSetChord(context, 1, 1, true, 1ul | (1ul << 7) | (1ul << 16)));
  CHECK_EQ(context.rawCount, 3);
  CHECK_EQ(context.extendedCount, 4);
  CHECK_EQ(context.extended[3], 19);
  CHECK_EQ(context.denseCount, 3);
  CHECK_EQ(context.dense[0], 0);
  CHECK_EQ(context.dense[1], 4);
  CHECK_EQ(context.dense[2], 7);
  CHECK(dsSetChord(context, 1, 1, true, 0xffffffu));
  CHECK_EQ(context.rawCount, 24);
  CHECK_EQ(context.denseCount, 12);
  CHECK_EQ(context.extendedCount, 24);
  CHECK(!dsSetChord(context, 1, 1, true, 0x1000000u));
  CHECK_EQ(context.rawCount, 24);
  CHECK(!dsSetChord(context, 0, 1, false, 0));
  CHECK_EQ(context.scale, 1);
}

TEST(ds_chord_voicing_matches_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/voicing.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int scale, degree, custom, range, maximum, inversion, expectedCount, offset;
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int fields = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%n", &scale, &degree, &custom,
                             &range, &maximum, &inversion, &expectedCount, &offset);
    CHECK_EQ(fields, 7);
    if (fields != 7) break;
    DsNoteMapContext context = {};
    CHECK(dsSetChord(context, scale, degree, custom, custom ? (1ul | (1ul << 7) | (1ul << 16)) : 0));
    int16_t output[64] = {};
    byte count = 255;
    CHECK(dsTransformChord(context, range, maximum, inversion, output, 64, count));
    CHECK_EQ(count, expectedCount);
    char* cursor = line + offset;
    for (int i = 0; i < expectedCount; ++i) {
      char* end = NULL;
      long expected = std::strtol(cursor, &end, 10);
      CHECK(end != cursor);
      CHECK_EQ(output[i], expected);
      cursor = end;
      if (i + 1 < expectedCount) {
        CHECK_EQ(*cursor, ';');
        ++cursor;
      }
    }
    ++cases;
  }
  CHECK_EQ(cases, 1440);
  std::fclose(file);
}

TEST(ds_chord_voicing_validates_capacity_and_empty) {
  linn::reset(128);
  DsNoteMapContext context = {};
  CHECK(dsSetChord(context, 1, 1, false, 0));
  int16_t output[64] = {};
  byte count = 99;
  CHECK(!dsTransformChord(context, 64, 25, 0, output, 63, count));
  CHECK_EQ(count, 99);
  CHECK(dsTransformChord(context, 64, 25, 0, output, 64, count));
  CHECK_EQ(count, 64);
  CHECK(!dsTransformChord(context, 65, 25, 0, output, 64, count));
  CHECK(!dsTransformChord(context, 1, 0, 0, output, 64, count));
  CHECK(!dsTransformChord(context, 1, 1, 17, output, 64, count));
  int16_t guarded[66];
  for (byte length = 1; length <= 64; ++length) {
    for (byte maximum = 1; maximum <= 25; ++maximum) {
      guarded[0] = -30000;
      guarded[65] = 30000;
      byte expected = maximum == 25 || length <= maximum ? length : maximum;
      CHECK(dsTransformChord(context, length, maximum, 16, guarded + 1, expected, count));
      CHECK_EQ(count, expected);
      CHECK_EQ(guarded[0], -30000);
      CHECK_EQ(guarded[65], 30000);
    }
  }
  CHECK(dsSetChord(context, 1, 1, true, 0));
  CHECK(dsTransformChord(context, 0, 1, 0, output, 64, count));
  CHECK_EQ(count, 0);
  CHECK(!dsTransformChord(context, 1, 1, 0, output, 64, count));
}
