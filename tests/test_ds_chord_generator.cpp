/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsChordReferenceRandom { DsGeneratorRandom random; uint16_t count; byte widths[1024]; };
static byte dsChordReferenceDraw(void* context, byte maximum) {
  DsChordReferenceRandom& state = *(DsChordReferenceRandom*)context;
  if (state.count >= sizeof(state.widths)) return 0;
  state.widths[state.count++] = maximum;
  return dsGeneratorRandomDraw(&state.random, maximum);
}

TEST(ds_chord_generator_matches_upstream_algorithms_and_draws) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_generators.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[4096];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int scale, algo, seed, previous, chosen, length, division, third, expected[16];
    char widths[3072];
    int fields = std::sscanf(line, "%d,%d,%d,%d,%d,%d,%d,%d,%3071[^,],%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
      &scale, &algo, &seed, &previous, &chosen, &length, &division, &third, widths,
      &expected[0], &expected[1], &expected[2], &expected[3], &expected[4], &expected[5], &expected[6], &expected[7],
      &expected[8], &expected[9], &expected[10], &expected[11], &expected[12], &expected[13], &expected[14], &expected[15]);
    CHECK_EQ(fields, 25);
    if (fields != 25) continue;
    DsChordReferenceRandom random = {};
    CHECK(dsGeneratorRandomInit(random.random, seed));
    DsChordGenerationTask task;
    CHECK(dsChordGeneratorBegin(task, scale, algo, 15, previous, 4096));
    DsChordGenerationResult status = DS_CHORD_GEN_BUSY;
    while (status == DS_CHORD_GEN_BUSY) status = dsChordGeneratorService(task, dsChordReferenceDraw, &random, 3);
    CHECK_EQ(status, DS_CHORD_GEN_DONE);
    CHECK_EQ(task.result.algorithm, chosen);
    CHECK_EQ(task.result.length, length);
    CHECK_EQ(task.result.division, division);
    CHECK_EQ(task.result.previousThird, third);
    for (byte i = 0; i < 16; ++i) CHECK_EQ(task.result.rows[i], expected[i]);
    uint16_t count = 0;
    for (char* token = std::strtok(widths, ";"); token; token = std::strtok(NULL, ";")) {
      if (count < random.count) CHECK_EQ(random.widths[count], std::atoi(token));
      ++count;
    }
    CHECK_EQ(random.count, count);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 864);
}

static byte dsChordAlwaysFirst(void*, byte) { return 1; }
TEST(ds_chord_generator_watchdog_yields_and_never_commits_invalid_output) {
  linn::reset();
  DsChordGenerationTask task;
  CHECK(dsChordGeneratorBegin(task, 1, 3, 15, 0, 10));
  for (byte i = 0; i < 10; ++i)
    CHECK_EQ(dsChordGeneratorService(task, dsChordAlwaysFirst, NULL, 1), DS_CHORD_GEN_BUSY);
  CHECK_EQ(dsChordGeneratorService(task, dsChordAlwaysFirst, NULL, 1), DS_CHORD_GEN_WATCHDOG);
  CHECK(!task.running);
  CHECK_EQ(dsChordGeneratorService(task, dsChordAlwaysFirst, NULL, 1), DS_CHORD_GEN_INVALID);
}

TEST(ds_chord_generator_cancel_stops_future_draws) {
  linn::reset();
  DsChordGenerationTask task;
  DsChordReferenceRandom random = {};
  CHECK(dsGeneratorRandomInit(random.random, 42));
  CHECK(dsChordGeneratorBegin(task, 3, 2, 15, 0, 100));
  CHECK_EQ(dsChordGeneratorService(task, dsChordReferenceDraw, &random, 2), DS_CHORD_GEN_BUSY);
  CHECK(dsChordGeneratorCancel(task));
  uint16_t draws = random.count;
  CHECK_EQ(dsChordGeneratorService(task, dsChordReferenceDraw, &random, 5), DS_CHORD_GEN_INVALID);
  CHECK_EQ(random.count, draws);
  CHECK(!dsChordGeneratorCancel(task));
}
