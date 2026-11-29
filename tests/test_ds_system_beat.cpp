/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_system_beat_tracks_committed_and_pending_pulses_without_pause_drift) {
  linn::reset();
  DsInternalClock clock = {}; DsPulseTimeInterval slots[1] = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, owner, 0));
  DsSystemBeat second = {}; CHECK(!dsSystemBeatInit(second, owner, 0));
  CHECK(!dsTimedClockDetach(owner)); CHECK(!dsTimedClockAbort(owner)); CHECK(owner.active);
  double value = -1, next = -1;
  CHECK(dsSystemBeatAt(beat, 0, value)); CHECK(value == 0.0);
  CHECK(dsSystemBeatNextQuarter(beat, 0, next)); CHECK(next == 0.25);
  CHECK(!dsSystemBeatAt(beat, 1, value)); CHECK(value == 0.0);
  CHECK(!dsSystemBeatAt(beat, 0, beat.anchorBeat)); CHECK(beat.anchorBeat == 0.0);
  CHECK(!dsSystemBeatNextQuarter(beat, 0, clock.phaseFraction)); CHECK(clock.phaseFraction == 0.0);
  for (uint32_t target = 10417; target <= 62502; target += 10417) {
    bool reached = false;
    CHECK_EQ(dsTimedClockAdvanceBoundary(owner, target, reached), DS_TIMED_CLOCK_READY);
    if (owner.pending) {
      double before = -1, after = -1; uint32_t timestamp = 0; uint64_t token = 0; bool available = false;
      CHECK(dsSystemBeatAt(beat, clock.lastMicros, before));
      CHECK_EQ(dsTimedClockPeek(owner, available, timestamp, token), DS_TIMED_CLOCK_READY); CHECK(available);
      CHECK_EQ(dsTimedClockCommit(owner, token), DS_TIMED_CLOCK_READY);
      CHECK(dsSystemBeatAt(beat, clock.lastMicros, after)); CHECK(fabs(before - after) < 1e-12);
    }
  }
  CHECK(dsSystemBeatAt(beat, clock.lastMicros, value));
  CHECK(fabs(value - (double)clock.lastMicros / 500000.0) < 1e-12);
  CHECK(dsSystemBeatNextQuarter(beat, clock.lastMicros, next)); CHECK(next == 0.25);
  CHECK_EQ(dsTimedClockSetTempo(owner, clock.lastMicros, 240), DS_TIMED_CLOCK_READY);
  uint32_t beforeTime = clock.lastMicros; double beforeBeat = value; bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, beforeTime + 1000, reached), DS_TIMED_CLOCK_READY);
  CHECK(dsSystemBeatAt(beat, clock.lastMicros, value));
  CHECK(fabs(value - (beforeBeat + 0.004)) < 1e-12);
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimedClockAbort(owner));

  DsInternalClock wrapped = {}; CHECK(dsInternalClockStart(wrapped, 0xfffffff0u, 120));
  wrapped.phase = 30000000u;
  DsPulseTimeInterval wrapSlots[1] = {}; DsTimedClock wrapOwner = {};
  CHECK(dsTimedClockAttach(wrapOwner, wrapped, wrapSlots, 1, 1));
  DsSystemBeat anchored = {}; CHECK(dsSystemBeatInit(anchored, wrapOwner, 2));
  CHECK(dsSystemBeatAt(anchored, 0xfffffff0u, value)); CHECK(value == 2.0);
  bool wrapReached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(wrapOwner, 0x000003d8u, wrapReached), DS_TIMED_CLOCK_READY);
  CHECK(dsSystemBeatAt(anchored, wrapped.lastMicros, value)); CHECK(fabs(value - 2.002) < 1e-12);
  anchored.serial = wrapOwner.queue.serial + 1;
  CHECK(!dsSystemBeatAt(anchored, wrapped.lastMicros, value));
  CHECK(dsSystemBeatClose(anchored)); CHECK(dsTimedClockAbort(wrapOwner));
}

TEST(ds_system_beat_sync_matches_pinned_norns_scheduler) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/sync_quarter.csv", "r");
  CHECK(file != NULL); if (!file) return;
  char line[100]; CHECK(std::fgets(line, sizeof(line), file) != NULL); unsigned rows = 0;
  while (std::fgets(line, sizeof(line), file)) {
    double input = 0, expected = 0, actual = -1;
    CHECK_EQ(std::sscanf(line, "%lf,%lf", &input, &expected), 2);
    DsInternalClock clock = {}; DsPulseTimeInterval slots[1] = {}; DsTimedClock owner = {};
    CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
    DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, owner, input));
    CHECK(dsSystemBeatNextQuarter(beat, 0, actual)); CHECK(actual == expected);
    CHECK(dsSystemBeatClose(beat)); CHECK(dsTimedClockAbort(owner)); ++rows;
  }
  std::fclose(file); CHECK_EQ(rows, 13u);
}
