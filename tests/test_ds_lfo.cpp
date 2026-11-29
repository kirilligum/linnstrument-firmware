/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_lfo_triangle_elapsed_phase_and_rollover) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0xffff0000u, 1000, DS_LFO_TRIANGLE, 1));
  CHECK_EQ(dsLfoSample(lfo), -32767);
  CHECK(dsLfoAdvance(lfo, (uint32_t)(0xffff0000u + 250000u)));
  CHECK_EQ(dsLfoSample(lfo), 1);
  CHECK(dsLfoAdvance(lfo, (uint32_t)(0xffff0000u + 500000u)));
  CHECK_EQ(dsLfoSample(lfo), 32767);
  CHECK(dsLfoAdvance(lfo, (uint32_t)(0xffff0000u + 750000u)));
  CHECK_EQ(dsLfoSample(lfo), -1);
  CHECK(dsLfoAdvance(lfo, (uint32_t)(0xffff0000u + 1000000u)));
  CHECK_EQ(dsLfoSample(lfo), -32767);
}

TEST(ds_lfo_sine_accuracy) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_SINE, 1));
  for (uint32_t i = 0; i < 4096; ++i) {
    lfo.phase = i << 20;
    double expected = -32767.0 * std::cos(6.283185307179586 * i / 4096.0);
    CHECK_NEAR(dsLfoSample(lfo), expected, 32.0);
  }
}

TEST(ds_lfo_random_cycles_and_independent_state) {
  linn::reset();
  DsLfo a, b;
  CHECK(dsLfoInit(a, 0, 20000, DS_LFO_RANDOM_STEP, 7));
  CHECK(dsLfoInit(b, 0, 20000, DS_LFO_RANDOM_STEP, 7));
  int16_t first = dsLfoSample(a);
  CHECK(dsLfoAdvance(a, 49999));
  CHECK_EQ(dsLfoSample(a), first);
  CHECK(dsLfoAdvance(a, 5000000));
  for (int i = 1; i <= 100; ++i) CHECK(dsLfoAdvance(b, i * 50000));
  CHECK_EQ(a.randomState, b.randomState);
  CHECK_EQ(a.phase, b.phase);
  CHECK_EQ(dsLfoSample(a), dsLfoSample(b));
  CHECK_EQ(a.randomState, dsLfoRandomAdvance(7, 100));
}

TEST(ds_lfo_rate_change_keeps_phase) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_RISE, 99));
  CHECK(dsLfoSetRate(lfo, 250000, 2000));
  CHECK_EQ(lfo.phase, 0x40000000u);
  CHECK(dsLfoAdvance(lfo, 375000));
  CHECK_EQ(lfo.phase, 0x80000000u);
  CHECK(!dsLfoSetRate(lfo, 375000, 20001));
  CHECK_EQ(lfo.rateMilliHz, 2000);
}

TEST(ds_lfo_saw_square_and_random_glide) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_RISE, 7));
  CHECK_EQ(dsLfoSample(lfo), -32767);
  lfo.phase = 0xffff0000u;
  CHECK_EQ(dsLfoSample(lfo), 32767);
  lfo.wave = DS_LFO_FALL;
  CHECK_EQ(dsLfoSample(lfo), -32767);
  lfo.phase = 0;
  CHECK_EQ(dsLfoSample(lfo), 32767);
  lfo.wave = DS_LFO_SQUARE;
  CHECK_EQ(dsLfoSample(lfo), -32767);
  lfo.phase = 0x80000000u;
  CHECK_EQ(dsLfoSample(lfo), 32767);
  lfo.wave = DS_LFO_RANDOM_GLIDE;
  lfo.phase = 0;
  int first = dsLfoSample(lfo);
  lfo.phase = 0x80000000u;
  int middle = dsLfoSample(lfo);
  lfo.phase = 0;
  lfo.randomState = dsLfoRandomAdvance(lfo.randomState, 1);
  int next = dsLfoSample(lfo);
  CHECK_NEAR(middle, (first + next) / 2.0, 1.0);
}

TEST(ds_lfo_sync_pauses_and_changes_division_without_phase_jump) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_TRIANGLE, 7));
  CHECK(dsLfoSetSync(lfo, 250000, 48));
  CHECK_EQ(lfo.phase, 0x40000000u);
  CHECK(dsLfoAdvanceSync(lfo, 12, true));
  CHECK_EQ(lfo.phase, 0x80000000u);
  CHECK(dsLfoAdvanceSync(lfo, 13, false));
  CHECK_EQ(lfo.phase, 0x80000000u);
  CHECK(dsLfoSetSync(lfo, 500000, 24));
  CHECK(dsLfoAdvanceSync(lfo, 6, true));
  CHECK_EQ(lfo.phase, 0xc0000000u);
  CHECK(dsLfoSetFree(lfo, 500000));
  CHECK(dsLfoAdvance(lfo, 750000));
  CHECK_EQ(lfo.phase, 0u);
}

TEST(ds_lfo_sync_many_cycles_matches_individual_pulses) {
  linn::reset();
  DsLfo a, b;
  CHECK(dsLfoInit(a, 0, 1000, DS_LFO_RANDOM_STEP, 7));
  CHECK(dsLfoInit(b, 0, 1000, DS_LFO_RANDOM_STEP, 7));
  CHECK(dsLfoSetSync(a, 0, 3));
  CHECK(dsLfoSetSync(b, 0, 3));
  CHECK(dsLfoAdvanceSync(a, 1001, true));
  for (int i = 0; i < 1001; ++i) CHECK(dsLfoAdvanceSync(b, 1, true));
  CHECK_EQ(a.phase, b.phase);
  CHECK_EQ(a.syncRemainder, b.syncRemainder);
  CHECK_EQ(a.randomState, b.randomState);
}

TEST(ds_lfo_reset_policy_and_offset) {
  linn::reset();
  DsLfo lfo;
  CHECK(dsLfoInit(lfo, 0, 1000, DS_LFO_TRIANGLE, 5));
  CHECK(dsLfoSetOffset(lfo, 90));
  CHECK_EQ(dsLfoSample(lfo), 1);
  CHECK(!dsLfoSetOffset(lfo, 360));
  lfo.resetPolicy = DS_LFO_RESET_START;
  CHECK(dsLfoApplySignal(lfo, 250000, DS_LFO_SIGNAL_MEASURE));
  CHECK_EQ(lfo.phase, 0x40000000u);
  CHECK(dsLfoApplySignal(lfo, 300000, DS_LFO_SIGNAL_START));
  CHECK_EQ(lfo.phase, 0u);
  CHECK(dsLfoSetSync(lfo, 300000, 48));
  CHECK(dsLfoAdvanceSync(lfo, 12, true));
  lfo.resetPolicy = DS_LFO_RESET_MEASURE;
  CHECK(dsLfoApplySignal(lfo, 500000, DS_LFO_SIGNAL_START));
  CHECK_EQ(lfo.phase, 0x40000000u);
  CHECK(dsLfoApplySignal(lfo, 500000, DS_LFO_SIGNAL_MEASURE));
  CHECK_EQ(lfo.phase, 0u);
}

TEST(ds_engine_lfo_transport_signal_is_atomic) {
  linn::reset();
  for (byte invalid = 0; invalid < 4; ++invalid) {
    for (byte reason = 0; reason < 6; ++reason) {
      DsEngine engine = {};
      for (byte i = 0; i < 4; ++i) {
        CHECK(dsLfoInit(engine.lfos[i], 100, 1000, DS_LFO_TRIANGLE, i + 1));
        engine.lfos[i].resetPolicy = DS_LFO_RESET_START;
      }
      if (reason == 0) engine.lfos[invalid].resetPolicy = DS_LFO_RESET_MEASURE + 1;
      else if (reason == 1) engine.lfos[invalid].lastMicros = 1001;
      else if (reason == 2) engine.lfos[invalid].syncDivision = 1537;
      else if (reason == 3) { engine.lfos[invalid].syncDivision = 48; engine.lfos[invalid].syncRemainder = 48; }
      else if (reason == 4) { engine.lfos[invalid].syncDivision = 48; engine.lfos[invalid].rateMilliHz = 0; }
      else { engine.lfos[invalid].syncDivision = 48; engine.lfos[invalid].wave = DS_LFO_RANDOM_GLIDE + 1; }
      DsLfo before[4];
      memcpy(before, engine.lfos, sizeof(before));
      CHECK(!dsEngineLfoSignal(engine, 1000, DS_LFO_SIGNAL_START));
      CHECK(memcmp(before, engine.lfos, sizeof(before)) == 0);
    }
  }
  DsEngine engine = {};
  DsLfo expected[4] = {};
  for (byte i = 0; i < 4; ++i) {
    CHECK(dsLfoInit(engine.lfos[i], 100, 1000, DS_LFO_RANDOM_STEP, i + 1));
    engine.lfos[i].resetPolicy = i % 2 ? DS_LFO_RESET_START : DS_LFO_RESET_FREE;
    expected[i] = engine.lfos[i];
    CHECK(dsLfoApplySignal(expected[i], 1000100, DS_LFO_SIGNAL_START));
  }
  CHECK(dsEngineLfoSignal(engine, 1000100, DS_LFO_SIGNAL_START));
  CHECK(memcmp(expected, engine.lfos, sizeof(expected)) == 0);
}
