/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_pulse_time_reconstructs_constant_tempo_intervals_and_wrap) {
  linn::reset();
  DsPulseTimeInterval interval = {};
  CHECK(dsPulseTimeBegin(interval, 0xfffffff0u, 0x000f4230u, 0, 0, 120, 100));
  bool available = false;
  uint32_t timestamp = 0;
  for (uint32_t i = 1; i <= 96; ++i) {
    CHECK(dsPulseTimeNext(interval, available, timestamp));
    CHECK(available);
    uint32_t offset = (uint32_t)(((uint64_t)i * 60000000u + 5759u) / 5760u);
    CHECK_EQ(timestamp, (uint32_t)(0xfffffff0u + offset));
  }
  CHECK(dsPulseTimeNext(interval, available, timestamp));
  CHECK(!available);
  CHECK(!dsPulseTimeNext(interval, available, timestamp));
}

TEST(ds_pulse_time_rejects_invalid_and_excess_backlog) {
  linn::reset();
  DsPulseTimeInterval interval = {};
  CHECK(!dsPulseTimeBegin(interval, 0, 1000000, 0, 0, 120, 95));
  CHECK(!dsPulseTimeBegin(interval, 0, 0x80000000u, 0, 0, 120, 100));
  CHECK(!dsPulseTimeBegin(interval, 0, 10, 60000000u, 0, 120, 100));
  CHECK(!dsPulseTimeBegin(interval, 0, 10, 0, 1, 120, 100));
  CHECK(dsPulseTimeBegin(interval, 100, 110, 59999999u, .5, 120, 100));
  CHECK(!dsPulseTimeBegin(interval, 100, 110, 0, 0, 120, 100));
  bool available = false;
  uint32_t timestamp = 0;
  CHECK(!dsPulseTimeNext(interval, available, interval.start));
  CHECK(dsPulseTimeNext(interval, available, timestamp));
  CHECK(available); CHECK_EQ(timestamp, 101u);
  CHECK(dsPulseTimeNext(interval, available, timestamp)); CHECK(!available);
  CHECK(dsPulseTimeBegin(interval, 100, 101, 59999999u, .999999999, 120, 100));
  CHECK(dsPulseTimeNext(interval, available, timestamp));
  CHECK(available); CHECK_EQ(timestamp, 101u);
  CHECK(dsPulseTimeNext(interval, available, timestamp)); CHECK(!available);
}

TEST(ds_pulse_time_matches_internal_clock_counts_across_tempos) {
  linn::reset();
  uint32_t seed = 12345;
  for (unsigned i = 0; i < 3000; ++i) {
    seed = seed * 1664525u + 1013904223u;
    uint32_t phase = seed % 60000000u;
    double fraction = (seed % 1000u) / 1000.0;
    double tempo = 1.0 + ((seed >> 10) % 299000u) / 1000.0;
    uint32_t elapsed = (seed >> 5) % 50000u;
    uint32_t start = 0xffff0000u + seed;
    DsInternalClock clock = {};
    CHECK(dsInternalClockStart(clock, start, tempo));
    clock.phase = phase; clock.phaseFraction = fraction;
    CHECK(dsInternalClockAccumulate(clock, start + elapsed, 100));
    DsPulseTimeInterval interval = {};
    CHECK(dsPulseTimeBegin(interval, start, start + elapsed, phase, fraction, tempo, 100));
    CHECK_EQ(interval.count, (uint32_t)(clock.phase / 60000000u));
    uint32_t count = 0, previous = 0, stamp = 0;
    bool available = false;
    do {
      CHECK(dsPulseTimeNext(interval, available, stamp));
      if (available) {
        uint32_t offset = stamp - start;
        CHECK(offset <= elapsed);
        CHECK(!count || offset >= previous);
        uint64_t threshold = (uint64_t)(count + 1u) * 60000000u;
        uint64_t at = phase + (uint64_t)((double)offset * tempo * 48.0 + fraction);
        CHECK(at >= threshold);
        if (offset) {
          uint64_t before = phase + (uint64_t)((double)(offset - 1u) * tempo * 48.0 + fraction);
          CHECK(before < threshold);
        }
        previous = offset; ++count;
      }
    } while (available);
    CHECK_EQ(count, (uint32_t)(clock.phase / 60000000u));
  }
}

TEST(ds_pulse_time_preserves_distinct_drained_tempo_histories) {
  linn::reset();
  uint32_t first[2] = {}, totals[2] = {};
  uint64_t finalPhase[2] = {};
  for (unsigned history = 0; history < 2; ++history) {
    DsInternalClock clock = {};
    double tempo = history ? 240.0 : 120.0;
    CHECK(dsInternalClockStart(clock, 0, tempo));
    for (unsigned segment = 0; segment < 2; ++segment) {
      uint32_t start = segment * 100000u, end = start + 100000u;
      DsPulseTimeInterval interval = {};
      CHECK(dsPulseTimeBegin(interval, start, end, (uint32_t)clock.phase,
                             clock.phaseFraction, tempo, 100));
      bool available = false;
      uint32_t timestamp = 0;
      do {
        CHECK(dsPulseTimeNext(interval, available, timestamp));
        if (available) {
          if (!totals[history]) first[history] = timestamp;
          ++totals[history];
        }
      } while (available);
      CHECK(dsInternalClockAccumulate(clock, end, 100));
      clock.phase %= 60000000u;
      if (!segment) {
        tempo = history ? 120.0 : 240.0;
        CHECK(dsInternalClockSetTempo(clock, end, tempo, 100));
      }
    }
    CHECK(dsInternalClockSetTempo(clock, 200000u, 240.0, 100));
    finalPhase[history] = clock.phase;
  }
  CHECK_EQ(finalPhase[0], finalPhase[1]);
  CHECK_EQ(totals[0], 28u); CHECK_EQ(totals[1], 28u);
  CHECK_EQ(first[0], 10417u); CHECK_EQ(first[1], 5209u);
}

TEST(ds_pulse_time_respects_exact_clock_boundaries) {
  linn::reset();
  const double tempos[] = {1.0, 123.456, 299.999};
  for (unsigned k = 0; k < 3; ++k) {
    for (uint32_t elapsed = 1; elapsed <= 2500; ++elapsed) {
      double fraction = (elapsed % 1000u) / 1000.0;
      uint32_t addition = (uint32_t)((double)elapsed * tempos[k] * 48.0 + fraction);
      uint32_t phase = 60000000u - addition;
      DsPulseTimeInterval interval = {};
      CHECK(dsPulseTimeBegin(interval, 0, elapsed, phase, fraction, tempos[k], 1));
      bool available = false; uint32_t stamp = 0;
      CHECK(dsPulseTimeNext(interval, available, stamp));
      CHECK(available); CHECK_EQ(stamp, elapsed);
      CHECK(dsPulseTimeNext(interval, available, stamp)); CHECK(!available);
    }
  }
}

TEST(ds_pulse_time_corrects_division_rounding_at_boundary) {
  linn::reset();
  DsPulseTimeInterval interval = {};
  CHECK(dsPulseTimeBegin(interval, 0, 2000, 51647334u, 0.7429188322275877,
                         100.99469502177848, 1));
  bool available = false;
  uint32_t timestamp = 0;
  CHECK(dsPulseTimeNext(interval, available, timestamp));
  CHECK(available); CHECK_EQ(timestamp, 1723u);
  CHECK(dsPulseTimeNext(interval, available, timestamp)); CHECK(!available);
}
