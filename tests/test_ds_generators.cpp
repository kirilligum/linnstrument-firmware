/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsGenScript { byte draws[12]; byte widths[12]; byte count; byte index; };
static byte dsGenScriptDraw(void* context, byte maximum) {
  DsGenScript& script = *(DsGenScript*)context;
  if (script.index >= script.count || script.widths[script.index] != maximum) return 0;
  return script.draws[script.index++];
}

struct DsGenReferenceDraw { int seed; byte count; byte widths[32]; };
static byte dsGenReferenceDraw(void* context, byte maximum) {
  DsGenReferenceDraw& random = *(DsGenReferenceDraw*)context;
  if (random.count >= sizeof(random.widths)) return 0;
  byte index = random.count++;
  random.widths[index] = maximum;
  return (random.seed + index * 37) % maximum + 1;
}

TEST(ds_generator_all_sequence_algorithms_match_upstream) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/generators.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[512];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int algo, tempo, track, seed, chosen, length, division, duration, map, start, reset, octave;
    int expected[16];
    char widths[128];
    int fields = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%127[^,],%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
      &algo, &tempo, &track, &seed, &chosen, &length, &division, &duration, &map, &start, &reset, &octave,
      widths, &expected[0], &expected[1], &expected[2], &expected[3], &expected[4], &expected[5],
      &expected[6], &expected[7], &expected[8], &expected[9], &expected[10], &expected[11],
      &expected[12], &expected[13], &expected[14], &expected[15]);
    CHECK_EQ(fields, 29);
    if (fields != 29) continue;
    DsGenReferenceDraw random = {};
    random.seed = seed;
    DsSequenceGeneration generated = {};
    CHECK(dsGenerateSequence(generated, dsGenReferenceDraw, &random, tempo, track - 1, 15, algo, -1));
    CHECK_EQ(generated.algorithm, chosen);
    CHECK_EQ(generated.length, length);
    CHECK_EQ(generated.division, division);
    CHECK_EQ(generated.duration, duration);
    CHECK_EQ(generated.noteMap, map);
    CHECK_EQ(generated.poolMode, 1);
    CHECK_EQ(generated.startMode, start);
    CHECK_EQ(generated.resetMode, reset);
    CHECK_EQ(generated.octave, octave);
    for (byte i = 0; i < 16; ++i) CHECK_EQ(generated.rows[i], expected[i]);
    byte widthCount = 0;
    for (char* token = std::strtok(widths, ";"); token; token = std::strtok(NULL, ";")) {
      if (widthCount < random.count) CHECK_EQ(random.widths[widthCount], std::atoi(token));
      ++widthCount;
    }
    CHECK_EQ(random.count, widthCount);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 960);
}

TEST(ds_generator_sequence_preparation_draw_order_and_track_one_duration) {
  linn::reset();
  DsGenScript script = {{1, 51, 2, 2, 3, 4, 1, 3, 5}, {7, 100, 2, 6, 6, 8, 7, 5, 5}, 9, 0};
  DsSequencePreparation prepared = {};
  CHECK(dsGeneratorPrepareSequence(prepared, dsGenScriptDraw, &script, 120, 1, 15, 3, -1));
  CHECK_EQ(script.index, 9);
  CHECK_EQ(prepared.song.length, 6);
  CHECK_EQ(prepared.song.division, 5);
  CHECK_EQ(prepared.song.duration, 19);
  CHECK_EQ(prepared.song.noteMap, 2);
  CHECK_EQ(prepared.song.startMode, 1);
  CHECK_EQ(prepared.song.resetMode, 4);
  CHECK_EQ(prepared.song.octave, -1);
  CHECK_EQ(prepared.song.algorithm, 3);
  CHECK_EQ(prepared.minimum, 2);
  CHECK_EQ(prepared.maximum, 9);
  CHECK_EQ(prepared.root, 5);
  CHECK_EQ(prepared.offset, 6);
  CHECK_EQ(prepared.rhythm, 21);
}

TEST(ds_generator_sequence_preparation_is_atomic_on_failed_draw) {
  linn::reset();
  DsGenScript script = {{1, 51, 2}, {7, 100, 3}, 3, 0};
  DsSequencePreparation prepared = {};
  prepared.song.length = 16;
  prepared.rhythm = 0x1234;
  CHECK(!dsGeneratorPrepareSequence(prepared, dsGenScriptDraw, &script, 120, 0, 12, 1, 0));
  CHECK_EQ(prepared.song.length, 16);
  CHECK_EQ(prepared.rhythm, 0x1234);
}

TEST(ds_generator_sequence_algorithm_failure_keeps_output) {
  linn::reset();
  DsGenScript script = {{1, 51, 2, 2, 3, 4, 1, 3, 5, 0},
                        {7, 100, 2, 6, 6, 8, 7, 5, 5, 2}, 10, 0};
  DsSequenceGeneration generated = {};
  generated.rows[0] = 0x555;
  generated.length = 16;
  CHECK(!dsGenerateSequence(generated, dsGenScriptDraw, &script, 120, 1, 15, 2, -1));
  CHECK_EQ(generated.rows[0], 0x555);
  CHECK_EQ(generated.length, 16);
}

TEST(ds_generator_euclidean_matches_norns_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/euclidean.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int pulses, steps, shift, expected;
    CHECK_EQ(std::sscanf(line, "%d,%d,%d,%d", &pulses, &steps, &shift, &expected), 4);
    uint16_t result = 0;
    CHECK(dsGeneratorEuclidean(pulses, steps, shift, result));
    CHECK_EQ(result, expected);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 760);
}

TEST(ds_generator_random_seed_sequence_and_ranges) {
  linn::reset();
  DsGeneratorRandom random = {};
  CHECK(!dsGeneratorRandomInit(random, 0));
  CHECK(dsGeneratorRandomInit(random, 1));
  const byte expected[] = {69, 89, 61, 95, 33, 4};
  for (byte i = 0; i < sizeof(expected); ++i) CHECK_EQ(dsGeneratorRandomDraw(&random, 100), expected[i]);
  DsGeneratorRandom repeat;
  CHECK(dsGeneratorRandomInit(repeat, 1));
  for (byte i = 0; i < sizeof(expected); ++i) CHECK_EQ(dsGeneratorRandomDraw(&repeat, 100), expected[i]);
  CHECK_EQ(dsGeneratorRandomDraw(&random, 0), 0);
  CHECK_EQ(dsGeneratorRandomDraw(NULL, 10), 0);
  byte value = 0;
  for (int i = 0; i < 128; ++i) {
    CHECK(dsGeneratorDrawRange(dsGeneratorRandomDraw, &random, 3, 9, value));
    CHECK(value >= 3 && value <= 9);
  }
}

TEST(ds_generator_rejects_invalid_rhythm_without_output_change) {
  linn::reset();
  uint16_t mask = 0x1234;
  CHECK(!dsGeneratorEuclidean(1, 0, 0, mask));
  CHECK(!dsGeneratorEuclidean(1, 17, 0, mask));
  CHECK(!dsGeneratorEuclidean(5, 4, 0, mask));
  CHECK_EQ(mask, 0x1234);
  byte value = 22;
  CHECK(!dsGeneratorDrawRange(NULL, NULL, 0, 1, value));
  CHECK(!dsGeneratorDrawRange(dsGeneratorRandomDraw, NULL, 2, 1, value));
  CHECK_EQ(value, 22);
}
