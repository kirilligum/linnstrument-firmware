/* Dreamsequence-derived tests, GPL-3.0. See licenses/README.md. */

struct DsLatticeFixtureContext {
  FILE* file;
  unsigned tick;
  unsigned callbacks;
};

static bool dsLatticeFixtureCallback(void* raw, DsLattice& lattice, DsLatticePart part,
                                     bool pre, uint64_t transport) {
  DsLatticeFixtureContext& context = *(DsLatticeFixtureContext*)raw;
  const char* names[] = {"notes", "sixteenth", "measure", "metro", "chord",
                         "crow_clock", "seq1", "seq2", "seq3", "cv_harm"};
  char line[128], expectedPart[32];
  unsigned expectedTick, expectedTransport, expectedPre;
  if (!std::fgets(line, sizeof(line), context.file)) {
    CHECK(false);
    return false;
  }
  int fields = std::sscanf(line, "%u,%u,%31[^,],%u", &expectedTick, &expectedTransport,
                           expectedPart, &expectedPre);
  CHECK_EQ(fields, 4);
  if (fields != 4) return false;
  CHECK_EQ(expectedTick, context.tick);
  CHECK_EQ(expectedTransport, transport);
  CHECK_EQ(expectedPre, pre);
  CHECK(std::strcmp(expectedPart, names[part]) == 0);
  if (part == DS_LATTICE_CHORD && pre && transport == 0) {
    CHECK(dsSprocketQueueDivision(lattice.parts[DS_LATTICE_SEQ_2], 12));
  }
  ++context.callbacks;
  return true;
}

TEST(ds_lattice_full_dispatch_matches_upstream) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/lattice_full.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeFixtureContext context = {file, 0, 0};
  for (unsigned tick = 0; tick <= 75; ++tick) {
    context.tick = tick;
    if (tick == 25) CHECK(dsSprocketQueueDivision(lattice.parts[DS_LATTICE_CHORD], 24));
    if (tick == 30) lattice.enabled = false;
    if (tick == 33) lattice.enabled = true;
    CHECK(dsLatticePulse(lattice, dsLatticeFixtureCallback, &context));
  }
  CHECK(std::fgets(line, sizeof(line), file) == NULL);
  CHECK_EQ(lattice.transport, 73);
  CHECK(context.callbacks > 100);
  std::fclose(file);
}

static bool dsLatticeFailCallback(void*, DsLattice&, DsLatticePart, bool, uint64_t) {
  return false;
}

TEST(ds_lattice_callback_failure_latches_fault) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  CHECK(!dsLatticePulse(lattice, dsLatticeFailCallback, NULL));
  CHECK(lattice.fault);
  CHECK_EQ(lattice.transport, 0);
  CHECK(!dsLatticePulse(lattice, dsLatticeFailCallback, NULL));
}

struct DsLatticeReentrantContext { bool attempted; bool nestedResult; };
static bool dsLatticeReentrantCallback(void* raw, DsLattice& lattice, DsLatticePart,
                                       bool, uint64_t) {
  DsLatticeReentrantContext& context = *(DsLatticeReentrantContext*)raw;
  if (!context.attempted) {
    context.attempted = true;
    context.nestedResult = dsLatticePulse(lattice, dsLatticeReentrantCallback, raw);
  }
  return true;
}

TEST(ds_lattice_reentrant_pulse_is_rejected) {
  linn::reset();
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  DsLattice lattice;
  CHECK(dsLatticeInit(lattice, divisions, swings));
  DsLatticeReentrantContext context = {false, true};
  CHECK(dsLatticePulse(lattice, dsLatticeReentrantCallback, &context));
  CHECK(context.attempted);
  CHECK(!context.nestedResult);
  CHECK_EQ(lattice.transport, 1);
}

TEST(ds_clock_fixed_point_does_not_drift) {
  linn::reset();
  const uint16_t tempos[] = {1, 120, 137, 300};
  for (unsigned t = 0; t < 4; ++t) {
    DsInternalClock clock;
    CHECK(dsInternalClockStart(clock, 0, tempos[t]));
    uint32_t emitted = 0;
    for (uint32_t i = 1; i <= 10000; ++i) {
      uint16_t pulses = 0;
      CHECK(dsInternalClockPoll(clock, i * 3333, 8, 8, pulses));
      emitted += pulses;
    }
    CHECK_EQ(emitted, (uint32_t)(((uint64_t)33330000 * tempos[t] * 48) / 60000000));
    CHECK_EQ(clock.phase, ((uint64_t)33330000 * tempos[t] * 48) % 60000000);
  }
}

TEST(ds_clock_tempo_change_preserves_phase) {
  linn::reset();
  DsInternalClock clock;
  uint16_t pulses = 99;
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(dsInternalClockSetTempo(clock, 5208, 60, 8));
  CHECK(dsInternalClockPoll(clock, 15625, 8, 8, pulses));
  CHECK_EQ(pulses, 0);
  CHECK(dsInternalClockPoll(clock, 15626, 8, 8, pulses));
  CHECK_EQ(pulses, 1);
  CHECK_EQ(clock.phase, 1920);
  CHECK(!dsInternalClockSetTempo(clock, 15626, 301, 8));
  CHECK_EQ(clock.tempo, 60);
}

TEST(ds_clock_fractional_tempo_retains_phase_and_rejects_invalid_values) {
  linn::reset();
  DsInternalClock clock;
  CHECK(dsInternalClockStart(clock, 0, 120.125));
  uint32_t emitted = 0;
  for (uint32_t i = 1; i <= 10000; ++i) {
    uint16_t pulses = 0;
    CHECK(dsInternalClockPoll(clock, i * 3333, 8, 8, pulses));
    emitted += pulses;
  }
  const uint64_t numerator = (uint64_t)33330000 * 961 * 48;
  CHECK_EQ(emitted, numerator / (8u * 60000000u));
  CHECK_EQ(clock.phase, (numerator % (8u * 60000000u)) / 8u);
  CHECK_EQ(clock.phaseFraction, (numerator % 8u) / 8.0);
  double oldFraction = clock.phaseFraction;
  uint64_t oldPhase = clock.phase;
  CHECK(dsInternalClockSetTempo(clock, 33330000, 137.25, 8));
  CHECK_EQ(clock.phase, oldPhase);
  CHECK_EQ(clock.phaseFraction, oldFraction);
  uint64_t nanBits = 0x7ff8000000000000ull;
  double nan;
  memcpy(&nan, &nanBits, sizeof(nan));
  CHECK(!dsInternalClockSetTempo(clock, 33330000, nan, 8));
  CHECK_EQ(clock.tempo, 137.25);
  CHECK(dsInternalClockStart(clock, 0, 120.1));
  emitted = 0;
  for (uint32_t i = 1; i <= 10000; ++i) {
    uint16_t pulses = 0;
    CHECK(dsInternalClockPoll(clock, i * 3333, 8, 8, pulses));
    emitted += pulses;
  }
  uint64_t scaledPhase = (uint64_t)33330000 * 1201 * 48;
  CHECK_EQ(emitted, scaledPhase / (10u * 60000000u));
  double expectedPhase = (scaledPhase % (10u * 60000000u)) / 10.0;
  CHECK(fabs((double)clock.phase + clock.phaseFraction - expectedPhase) < 0.01);
}

TEST(ds_clock_rollover_and_service_horizon) {
  linn::reset();
  DsInternalClock clock;
  uint16_t pulses = 99;
  CHECK(dsInternalClockStart(clock, 0xfffff000u, 120));
  CHECK(dsInternalClockPoll(clock, (uint32_t)(0xfffff000u + 10417u), 8, 8, pulses));
  CHECK_EQ(pulses, 1);
  CHECK(dsInternalClockStart(clock, 0, 1));
  CHECK(!dsInternalClockPoll(clock, 0x80000000u, 1, 65535, pulses));
  CHECK(clock.fault);
  CHECK(!dsInternalClockPoll(clock, clock.lastMicros, 8, 8, pulses));
}

TEST(ds_clock_runs_for_24_hours_across_repeated_rollovers) {
  linn::reset();
  DsInternalClock clock;
  uint32_t now = 0xfffff000u;
  uint64_t emitted = 0;
  CHECK(dsInternalClockStart(clock, now, 120.125));
  for (uint32_t second = 0; second < 24u * 60u * 60u; ++second) {
    now += 1000000u;
    uint16_t pulses = 0;
    if (!dsInternalClockPoll(clock, now, 128, 128, pulses)) {
      CHECK(false);
      return;
    }
    emitted += pulses;
  }
  // 120.125 beats/minute * 48 pulses/beat * 1,440 minutes.
  CHECK_EQ(emitted, 8303040u);
  CHECK_EQ(clock.phase, 0u);
  CHECK_EQ(clock.phaseFraction, 0.0);
  CHECK(!clock.fault);
}

TEST(ds_clock_bounded_backlog_fault_and_drain) {
  linn::reset();
  DsInternalClock clock;
  uint16_t pulses = 99;
  CHECK(!dsInternalClockStart(clock, 0, 0));
  CHECK(dsInternalClockStart(clock, 0, 120));
  CHECK(!dsInternalClockPoll(clock, 0, 9, 8, pulses));
  CHECK_EQ(pulses, 99);
  CHECK(dsInternalClockPoll(clock, 104167, 2, 10, pulses));
  CHECK_EQ(pulses, 2);
  for (int i = 0; i < 4; ++i) {
    CHECK(dsInternalClockPoll(clock, 104167, 2, 10, pulses));
    CHECK_EQ(pulses, 2);
  }
  CHECK(dsInternalClockPoll(clock, 104167, 2, 10, pulses));
  CHECK_EQ(pulses, 0);
  CHECK(!dsInternalClockPoll(clock, 145834, 2, 3, pulses));
  CHECK(clock.fault);
  CHECK_EQ(pulses, 0);
}

TEST(ds_lattice_divisions_and_measure_bounds) {
  linn::reset();
  const uint16_t expected[] = {
    2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 144, 192, 240,
    256, 288, 320, 336, 384, 432, 448, 480, 512, 528, 576, 624, 640,
    672, 704, 720, 768, 816, 832, 864, 896, 912, 960, 1008, 1024,
    1056, 1088, 1104, 1152, 1200, 1216, 1248, 1280, 1296, 1344,
    1392, 1408, 1440, 1472, 1488, 1536
  };
  uint16_t ticks = 999;
  CHECK(!dsDivisionLookup(0, ticks));
  CHECK_EQ(ticks, 999);
  for (byte index = 1; index <= 57; ++index) {
    CHECK(dsDivisionLookup(index, ticks));
    CHECK_EQ(ticks, expected[index - 1]);
  }
  CHECK(!dsDivisionLookup(58, ticks));
  CHECK_EQ(ticks, 1536);
  DsSprocket s;
  CHECK(dsSprocketInit(s, 19008, 50));
  boolean pre = false, action = false;
  CHECK(dsSprocketBegin(s, 0, pre));
  CHECK(dsSprocketEnd(s, action));
  CHECK(action);
}

static void dsCheckLatticeEvent(FILE* file, const char* scenario, unsigned pulse,
                                unsigned order, const char* callback) {
  char line[160], actualScenario[40], actualCallback[40];
  unsigned actualPulse = 999, actualOrder = 999;
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int fields = std::sscanf(line, "%39[^,],%u,%u,%39s", actualScenario, &actualPulse,
                           &actualOrder, actualCallback);
  CHECK_EQ(fields, 4);
  if (fields != 4) return;
  CHECK(std::strcmp(actualScenario, scenario) == 0);
  CHECK_EQ(actualPulse, pulse);
  CHECK_EQ(actualOrder, order);
  CHECK(std::strcmp(actualCallback, callback) == 0);
}

TEST(ds_lattice_matches_upstream_reference) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/lattice.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  const char* scenarios[] = {"straight", "swing", "division_change"};
  for (unsigned scenario = 0; scenario < 3; ++scenario) {
    DsSprocket sprockets[3];
    CHECK(dsSprocketInit(sprockets[0], 12, 50));
    CHECK(dsSprocketInit(sprockets[1], 48, scenario == 1 ? 60 : 50));
    CHECK(dsSprocketInit(sprockets[2], 24, 50));
    for (unsigned pulse = 0; pulse <= 144; ++pulse) {
      if (scenario == 2 && pulse == 25) CHECK(dsSprocketQueueDivision(sprockets[1], 24));
      unsigned order = 0;
      for (unsigned i = 0; i < 3; ++i) {
        boolean pre = false, action = false;
        CHECK(dsSprocketBegin(sprockets[i], pulse, pre));
        if (i == 1 && pre) dsCheckLatticeEvent(file, scenarios[scenario], pulse, ++order, "chord_pre");
        CHECK(dsSprocketEnd(sprockets[i], action));
        if (action) {
          const char* name = i == 0 ? "sixteenth" : (i == 1 ? "chord" : "sequence");
          dsCheckLatticeEvent(file, scenarios[scenario], pulse, ++order, name);
        }
      }
    }
  }
  CHECK(std::fgets(line, sizeof(line), file) == NULL);
  std::fclose(file);
}

TEST(ds_lattice_pre_action_can_change_division) {
  linn::reset();
  DsSprocket s;
  boolean pre = false, action = false;
  CHECK(dsSprocketInit(s, 48, 50));
  CHECK(dsSprocketBegin(s, 0, pre));
  CHECK(pre);
  CHECK(dsSprocketQueueDivision(s, 24));
  CHECK(dsSprocketEnd(s, action));
  CHECK(action);
  CHECK_EQ(s.division, 24);
  CHECK_EQ(s.phase, 1);
  CHECK_EQ(s.queuedDivision, 0);
}

TEST(ds_lattice_rejects_invalid_state) {
  linn::reset();
  DsSprocket s;
  boolean pre = false, action = false;
  CHECK(!dsSprocketInit(s, 0, 50));
  CHECK(!dsSprocketInit(s, 19009, 50));
  CHECK(!dsSprocketInit(s, 12, 101));
  CHECK(dsSprocketInit(s, 19008, 50)); // 99 whole-note beats per measure.
  CHECK(dsSprocketInit(s, 12, 50));
  CHECK(!dsSprocketQueueDivision(s, 0));
  CHECK(!dsSprocketEnd(s, action));
  s.enabled = false;
  CHECK(dsSprocketBegin(s, 0, pre));
  CHECK(pre);
  CHECK(!dsSprocketBegin(s, 0, pre));
  CHECK(dsSprocketEnd(s, action));
  CHECK(!action);
  CHECK_EQ(s.phase, 12);
}
