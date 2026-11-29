/* Virtual Crow-compatible curve tests, GPL-3.0. See licenses/README.md. */

static byte dsVirtualCvTestDraw(void*, byte) { return 1; }
static DsEventRead dsVirtualCvTestRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

TEST(ds_virtual_cv_shapes_match_pinned_crow_curves) {
  for (uint32_t phase = 0; phase <= 65535; ++phase) {
    double x = (double)phase / 65535.0;
    const double reference[] = {x, (1.0 - cos(3.141592653589793 * x)) / 2.0,
      1.0 - pow(2.0, -10.0 * x), pow(2.0, 10.0 * (x - 1.0)), 1.0};
    for (byte shape = DS_CV_LINEAR; shape <= DS_CV_NOW; ++shape) {
      uint16_t value = 0;
      CHECK(dsVirtualCvShapeSample(shape, phase, value));
      CHECK(fabs((double)value - reference[shape] * 65535.0) <= 93.0);
    }
  }
  uint16_t unchanged = 123;
  CHECK(!dsVirtualCvShapeSample(DS_CV_NOW + 1, 0, unchanged));
  CHECK_EQ(unchanged, 123);
}

TEST(ds_virtual_cv_pitch_matches_norns_reference_and_clamps) {
  int32_t value = 123;
  const uint32_t tunings[] = {20000, 110000, 261626, 440000, 880000, 4000000};
  for (uint32_t tuning : tunings) for (int note = 0; note < 128; ++note) {
    CHECK(dsVirtualCvPitch(note, tuning, value));
    double frequency = 13.75 * pow(2.0, (note - 9.0) / 12.0);
    double expected = log(frequency / (tuning / 1000.0)) / log(2.0);
    if (expected < -5.0) expected = -5.0;
    if (expected > 10.0) expected = 10.0;
    CHECK(fabs(value - expected * 65536.0) <= 0.501);
  }
  const byte sampledNotes[] = {0, 11, 64, 69, 127};
  for (uint32_t tuning = 20000; tuning <= 4000000; tuning += 1979) for (byte note : sampledNotes) {
    CHECK(dsVirtualCvPitch(note, tuning, value));
    double expected = ((double)note - 69.0) / 12.0 - log((double)tuning / 440000.0) / log(2.0);
    if (expected < -5.0) expected = -5.0;
    if (expected > 10.0) expected = 10.0;
    CHECK(fabs(value - expected * 65536.0) <= 0.501);
  }
  CHECK(dsVirtualCvPitch(69, 3519998, value));
  CHECK(fabs(value - (-log(3519998.0 / 440000.0) / log(2.0)) * 65536.0) <= 0.501);
  CHECK(dsVirtualCvPitch(69, 440000, value));
  CHECK_EQ(value, 0);
  CHECK(dsVirtualCvPitch(81, 440000, value));
  CHECK_EQ(value, 65536);
  CHECK(dsVirtualCvPitch(69, 880000, value));
  CHECK_EQ(value, -65536);
  CHECK(dsVirtualCvPitch(0, 4000000, value));
  CHECK_EQ(value, -5 * 65536);
  CHECK(dsVirtualCvPitch(127, 20000, value));
  CHECK(value > 9 * 65536 && value < 10 * 65536);
  int32_t unchanged = value;
  CHECK(!dsVirtualCvPitch(128, 440000, value));
  CHECK_EQ(value, unchanged);
  CHECK(!dsVirtualCvPitch(69, 19999, value));
  CHECK_EQ(value, unchanged);
}

TEST(ds_virtual_cv_bus_events_replace_pending_pulses_and_wrap) {
  DsVirtualCvBus bus;
  dsVirtualCvBusInit(bus);
  CHECK_EQ(bus.voltage, 0);
  dsVirtualCvBusSet(bus, -400000);
  CHECK_EQ(bus.voltage, -327680);
  dsVirtualCvBusSet(bus, 700000);
  CHECK_EQ(bus.voltage, 655360);
  for (byte index = 1; index <= 8; ++index) {
    CHECK(dsVirtualCvBusStepped(bus, index));
    CHECK_EQ(bus.voltage, (2 * index - 1) * 20480);
  }
  CHECK(!dsVirtualCvBusStepped(bus, 0));
  CHECK_EQ(bus.voltage, 307200);
  dsVirtualCvBusTrigger(bus, 0xffffff00u);
  CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualCvBusService(bus, 0xffffff00u + 9999u));
  CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualCvBusService(bus, 0xffffff00u + 10000u));
  CHECK_EQ(bus.voltage, 0);
  dsVirtualCvBusTrigger(bus, 10000);
  dsVirtualCvBusTrigger(bus, 15000);
  CHECK(dsVirtualCvBusService(bus, 20000));
  CHECK_EQ(bus.voltage, 655360);
  dsVirtualCvBusGate(bus, false);
  CHECK(dsVirtualCvBusService(bus, 30000));
  CHECK_EQ(bus.voltage, 0);
  dsVirtualCvBusTrigger(bus, 40000);
  dsVirtualCvBusSet(bus, 12345);
  CHECK(dsVirtualCvBusService(bus, 60000));
  CHECK_EQ(bus.voltage, 12345);
  dsVirtualCvBusGate(bus, true);
  CHECK_EQ(bus.voltage, 655360);
}

TEST(ds_virtual_cv_clock_duration_matches_upstream) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/crow_clock.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned count = 0;
  while (std::fgets(line, sizeof(line), file)) {
    double tempo = 0, expected = 0;
    unsigned division = 0, swing = 0, downbeat = 0;
    int fields = std::sscanf(line, "%lf,%u,%u,%u,%lf", &tempo, &division, &swing, &downbeat, &expected);
    CHECK_EQ(fields, 5);
    if (fields != 5) break;
    uint32_t actual = 0;
    CHECK(dsVirtualCvClockPulseDuration(tempo, division, swing, downbeat != 0, actual));
    CHECK(std::fabs((double)actual - expected) <= 1.0);
    ++count;
  }
  std::fclose(file);
  CHECK_EQ(count, 2784u);
  uint32_t untouched = 42;
  CHECK(!dsVirtualCvClockPulseDuration(NAN, 48, 50, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(0, 48, 50, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(301, 48, 50, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(120, 0, 50, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(120, 1537, 50, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(120, 48, 49, false, untouched));
  CHECK(!dsVirtualCvClockPulseDuration(120, 48, 100, false, untouched));
  CHECK_EQ(untouched, 42u);
}

TEST(ds_virtual_cv_timed_pulse_preserves_duration_and_rejects_invalid_state) {
  linn::reset();
  DsVirtualCvBus bus = {};
  dsVirtualCvBusInit(bus);
  CHECK(dsVirtualCvBusTimedTrigger(bus, 0xfffffff0u, 100000));
  DsVirtualCvBus before = bus;
  CHECK(!dsVirtualCvBusTimedTrigger(bus, 123, 0));
  CHECK(!dsVirtualCvBusTimedTrigger(bus, 123, 0x80000000u));
  CHECK_EQ(bus.voltage, before.voltage);
  CHECK_EQ(bus.pulseStart, before.pulseStart);
  CHECK_EQ(bus.pulseDuration, before.pulseDuration);
  CHECK(bus.pulseActive);
  CHECK(dsVirtualCvBusService(bus, (uint32_t)(0xfffffff0u + 99999u)));
  CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualCvBusService(bus, (uint32_t)(0xfffffff0u + 100000u)));
  CHECK_EQ(bus.voltage, 0);
  CHECK(!bus.pulseActive);
  CHECK_EQ(bus.pulseDuration, 0u);
  CHECK(dsVirtualCvBusTimedTrigger(bus, 200000, 5));
  CHECK(dsVirtualCvBusTimedTrigger(bus, 200004, 20));
  CHECK(dsVirtualCvBusService(bus, 200023));
  CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualCvBusService(bus, 200024));
  CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualCvBusTimedTrigger(bus, 0xfffffff0u, 0x7fffffffu));
  CHECK(dsVirtualCvBusService(bus, (uint32_t)(0xfffffff0u + 0x7ffffffeu)));
  CHECK_EQ(bus.voltage, 655360);
  CHECK(dsVirtualCvBusService(bus, (uint32_t)(0xfffffff0u + 0x7fffffffu)));
  CHECK_EQ(bus.voltage, 0);
  CHECK(dsVirtualCvBusTimedTrigger(bus, 300000, 50));
  bus.pulseDuration = 0;
  CHECK(!dsVirtualCvBusService(bus, 300001));
  CHECK_EQ(bus.voltage, 0);
  CHECK(!bus.pulseActive);
  CHECK(dsVirtualCvBusService(bus, 300002));
  CHECK(dsVirtualCvBusTimedTrigger(bus, 300100, 50));
  CHECK(!dsVirtualCvBusService(bus, 300099));
  CHECK_EQ(bus.voltage, 0);
  CHECK(!bus.pulseActive);
}

TEST(ds_virtual_cv_shutdown_cancels_long_pulse_and_sends_final_low) {
  linn::reset();
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 1900800000u));
  CHECK(dsVirtualCvBankServiceCc(bank, 0));
  linn::drainMidi();
  CHECK(!dsVirtualCvBankShutdown(bank, 100, 1, true));
  CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK(!bank.buses[0].pulseActive);
  CHECK(bank.ccRoutes[0].enabled);
  CHECK(dsVirtualCvBankShutdown(bank, 40000, 1, true));
  CHECK(!bank.ccRoutes[0].enabled);
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0xb0, 74, 127, 0xb0, 74, 0};
  CHECK(host::serialOutput() == expected);
}

TEST(ds_virtual_cv_corrupt_pulse_shutdown_sends_final_low) {
  linn::reset();
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBusTimedTrigger(bank.buses[0], 0, 100000));
  CHECK(dsVirtualCvBankServiceCc(bank, 0));
  linn::drainMidi();
  bank.buses[0].pulseDuration = 0;
  CHECK(!dsVirtualCvBankServiceCc(bank, 1));
  CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK(!bank.buses[0].pulseActive);
  CHECK(!dsVirtualCvBankShutdown(bank, 1, 1, true));
  CHECK(bank.ccRoutes[0].enabled);
  CHECK(dsVirtualCvBankShutdown(bank, 40000, 1, true));
  CHECK(!bank.ccRoutes[0].enabled);
  linn::drainMidi();
  const std::vector<uint8_t> expected = {0xb0, 74, 127, 0xb0, 74, 0};
  CHECK(host::serialOutput() == expected);
}

TEST(ds_virtual_cv_crow_events_cover_all_outputs_and_distinct_parameters) {
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  for (byte bus = 0; bus < 4; ++bus) {
    uint16_t base = 123 + 7 * bus;
    double value = -1;
    CHECK(!dsVirtualCvEventGet(bank, base, value));
    CHECK(dsVirtualCvEventGet(bank, base + 6, value));
    CHECK(value == 1.0);
    CHECK(dsVirtualCvEventSet(bank, base + 1, 0.5, 0));
    CHECK_EQ(bank.buses[bus].voltage, 327680);
    CHECK(dsVirtualCvEventSet(bank, base + 2, -100, 0));
    CHECK_EQ(bank.buses[bus].voltage, -327680);
    CHECK(dsVirtualCvEventGet(bank, base + 2, value));
    CHECK(value == -50.0);
    CHECK(dsVirtualCvEventSet(bank, base + 3, 1, 0));
    CHECK_EQ(bank.buses[bus].voltage, 5461);
    CHECK(dsVirtualCvEventGet(bank, base + 2, value));
    CHECK(value == -50.0);
    CHECK(dsVirtualCvEventSet(bank, base + 4, 100, 0));
    CHECK_EQ(bank.buses[bus].voltage, 65536);
    CHECK(dsVirtualCvEventSet(bank, base + 5, -1000, 0));
    CHECK_EQ(bank.buses[bus].voltage, -65536);
    CHECK(dsVirtualCvEventSet(bank, base + 6, 8, 0));
    CHECK_EQ(bank.buses[bus].voltage, 307200);
  }
  CHECK(dsVirtualCvBankSet(bank, 1, 1111, 0));
  CHECK(dsVirtualCvEventSet(bank, 143, 1, 0));
  CHECK_EQ(bank.buses[1].voltage, 1111);
  CHECK_EQ(bank.buses[2].voltage, 20480);
  CHECK(dsVirtualCvBankSet(bank, 2, 2222, 0));
  CHECK(dsVirtualCvEventSet(bank, 143, 1, 0));
  CHECK_EQ(bank.buses[2].voltage, 2222);
  for (byte bus = 0; bus < 4; ++bus) {
    CHECK(dsVirtualCvEventTrigger(bank, 123 + 7 * bus, 0));
    CHECK_EQ(bank.buses[bus].voltage, 655360);
  }
  CHECK(dsVirtualCvBankService(bank, 9999));
  for (byte bus = 0; bus < 4; ++bus) CHECK_EQ(bank.buses[bus].voltage, 655360);
  CHECK(dsVirtualCvBankService(bank, 10000));
  for (byte bus = 0; bus < 4; ++bus) CHECK_EQ(bank.buses[bus].voltage, 0);
  CHECK(!dsVirtualCvEventTrigger(bank, 124, 10000));
  CHECK(!dsVirtualCvEventSet(bank, 123, 0, 10000));
  CHECK(!dsVirtualCvEventSet(bank, 124, NAN, 10000));
}

TEST(ds_virtual_envelope_timing_overlap_legato_and_wrap) {
  DsVirtualEnvelopeConfig config = {1000, 2000, 4000, 32768,
    DS_CV_LINEAR, DS_CV_LINEAR, DS_CV_LINEAR, true};
  DsVirtualEnvelope envelope;
  CHECK(dsVirtualEnvelopeInit(envelope, config, 0));
  CHECK(!dsVirtualEnvelopeOff(envelope, 0));
  CHECK(dsVirtualEnvelopeOn(envelope, 127, 0));
  CHECK(dsVirtualEnvelopeService(envelope, 500));
  CHECK(envelope.current >= 327670 && envelope.current <= 327680);
  CHECK(dsVirtualEnvelopeService(envelope, 1000));
  CHECK_EQ(envelope.stage, DS_CV_ENV_DECAY);
  CHECK_EQ(envelope.current, 655360);
  CHECK(dsVirtualEnvelopeOn(envelope, 127, 1500));
  CHECK_EQ(envelope.activeNotes, 2);
  CHECK_EQ(envelope.stage, DS_CV_ENV_DECAY);
  CHECK(dsVirtualEnvelopeOff(envelope, 2000));
  CHECK_EQ(envelope.activeNotes, 1);
  CHECK_EQ(envelope.stage, DS_CV_ENV_DECAY);
  CHECK(dsVirtualEnvelopeService(envelope, 3500));
  CHECK_EQ(envelope.stage, DS_CV_ENV_SUSTAIN);
  CHECK(envelope.current >= 327680 && envelope.current <= 327685);
  CHECK(dsVirtualEnvelopeOff(envelope, 3500));
  CHECK_EQ(envelope.stage, DS_CV_ENV_RELEASE);
  CHECK(dsVirtualEnvelopeService(envelope, 5500));
  CHECK(envelope.current >= 163840 && envelope.current <= 163850);
  CHECK(dsVirtualEnvelopeService(envelope, 7500));
  CHECK_EQ(envelope.stage, DS_CV_ENV_IDLE);
  CHECK_EQ(envelope.current, 0);
  CHECK(!dsVirtualEnvelopeOff(envelope, 7500));

  config.legato = false;
  config.attackShape = DS_CV_NOW;
  CHECK(dsVirtualEnvelopeInit(envelope, config, 0xffffff00u));
  CHECK(dsVirtualEnvelopeOn(envelope, 127, 0xffffff00u));
  CHECK(dsVirtualEnvelopeService(envelope, 0xffffff00u));
  CHECK_EQ(envelope.current, 655360);
  CHECK(dsVirtualEnvelopeOn(envelope, 64, 0xffffff80u));
  CHECK_EQ(envelope.stage, DS_CV_ENV_ATTACK);
  CHECK_EQ(envelope.activeNotes, 2);
  CHECK(dsVirtualEnvelopeService(envelope, 4000));
  CHECK_EQ(envelope.stage, DS_CV_ENV_SUSTAIN);
  CHECK(envelope.current >= 165000 && envelope.current <= 165200);
  config.attackMicros = 99;
  CHECK(!dsVirtualEnvelopeInit(envelope, config, 0));
  CHECK_EQ(envelope.stage, DS_CV_ENV_SUSTAIN);
  CHECK(dsVirtualEnvelopeInit(envelope, envelope.config, 5000));
  CHECK_EQ(envelope.config.attackMicros, 1000u);
  CHECK_EQ(envelope.stage, DS_CV_ENV_IDLE);
}

TEST(ds_virtual_cv_players_share_buses_with_per_player_counts) {
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  bool pairs[4][5] = {};
  for (byte i = 0; i < 16; ++i) {
    DsVirtualCvPlayer& player = bank.players[i];
    CHECK(player.pitchBus < 4 && player.envelopeBus <= 4);
    CHECK(player.envelopeBus != player.pitchBus + 1);
    CHECK(!pairs[player.pitchBus][player.envelopeBus]);
    pairs[player.pitchBus][player.envelopeBus] = true;
  }
  DsVirtualEnvelopeConfig config = {1000, 1000, 1000, 32768,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, true};
  bank.envelopes[1].config = config;
  CHECK_EQ(bank.players[1].pitchBus, 0);
  CHECK_EQ(bank.players[1].envelopeBus, 2);
  CHECK_EQ(bank.players[10].pitchBus, 2);
  CHECK_EQ(bank.players[10].envelopeBus, 2);
  CHECK(dsVirtualCvPlayerOn(bank, 1, 69, 127, 0));
  CHECK(dsVirtualCvBankService(bank, 0));
  CHECK_EQ(bank.buses[1].voltage, 655360);
  CHECK(dsVirtualCvPlayerOn(bank, 10, 81, 127, 100));
  CHECK(dsVirtualCvBankService(bank, 100));
  CHECK_EQ(bank.buses[1].voltage, 655360);
  CHECK(dsVirtualCvPlayerOff(bank, 1, 200));
  CHECK_EQ(bank.players[10].activeNotes, 1);
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_RELEASE);
  CHECK(dsVirtualCvBankService(bank, 700));
  CHECK(bank.buses[1].voltage >= 327680 && bank.buses[1].voltage <= 327690);
  CHECK(dsVirtualCvPlayerOff(bank, 10, 700));
  CHECK(dsVirtualCvBankService(bank, 1700));
  CHECK_EQ(bank.buses[1].voltage, 0);
  CHECK(!dsVirtualCvPlayerOff(bank, 10, 1700));

  CHECK(dsVirtualCvPlayerOn(bank, 1, 69, 127, 2000));
  CHECK(dsVirtualCvPlayerOn(bank, 1, 70, 127, 2100));
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_DECAY);
  bank.envelopes[1].config.releaseMicros = 99;
  int32_t beforeRejectedOff = bank.envelopes[1].current;
  CHECK(!dsVirtualCvPlayerOff(bank, 1, 2200));
  CHECK_EQ(bank.players[1].activeNotes, 2);
  CHECK_EQ(bank.envelopes[1].current, beforeRejectedOff);
  bank.envelopes[1].config.releaseMicros = 1000;
  CHECK(dsVirtualCvPlayerOff(bank, 1, 2200));
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_DECAY);
  CHECK(dsVirtualCvPlayerOff(bank, 1, 2300));
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_RELEASE);
  CHECK(dsVirtualCvBankTrigger(bank, 1, 2400));
  CHECK(dsVirtualCvBankSet(bank, 1, 12345, 2500));
  CHECK(dsVirtualCvBankService(bank, 13000));
  CHECK_EQ(bank.buses[1].voltage, 12345);
}

TEST(ds_virtual_cv_player_portamento_and_override) {
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  bank.portamentoMicros[0] = 1000000;
  CHECK(dsVirtualCvPlayerOn(bank, 0, 69, 100, 0));
  CHECK_EQ(bank.buses[0].voltage, 0);
  CHECK(dsVirtualCvPlayerOn(bank, 0, 81, 100, 1000));
  CHECK(dsVirtualCvBankService(bank, 501000));
  CHECK(bank.buses[0].voltage >= 32765 && bank.buses[0].voltage <= 32769);
  CHECK(dsVirtualCvBankSet(bank, 0, -65536, 501000));
  CHECK(dsVirtualCvBankService(bank, 1001000));
  CHECK_EQ(bank.buses[0].voltage, -65536);
  CHECK(dsVirtualCvPlayerOff(bank, 0, 1001000));
  CHECK(dsVirtualCvPlayerOff(bank, 0, 1001000));
  CHECK_EQ(bank.buses[0].voltage, -65536);
  CHECK(!dsVirtualCvPlayerOn(bank, 16, 69, 100, 1001000));
}

TEST(ds_virtual_cv_cc_adapter_coalesces_and_prioritizes_notes) {
  linn::reset();
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true;
  route.channel = 2;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(!dsVirtualCvBankSetCcRoute(bank, 1, route));
  CHECK(!bank.ccRoutes[1].enabled);
  CHECK(dsVirtualCvBankServiceCc(bank, 0));
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 327680, 1000));
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, bank.ccRoutes[0]));
  route = bank.ccRoutes[0];
  route.maximum = 9 * 65536;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsVirtualCvBankServiceCc(bank, 39999));
  CHECK(midiQueueIsEmpty());
  CHECK(dsVirtualCvBankServiceCc(bank, 40000));
  linn::drainMidi();
  CHECK(dsVirtualCvBankSet(bank, 0, 655360, 41000));
  CHECK(dsMidiQueueNote(true, 60, 100, 1));
  CHECK(!dsVirtualCvBankServiceCc(bank, 80000));
  linn::drainMidi();
  CHECK(dsVirtualCvBankServiceCc(bank, 80000));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 0, 0xb1, 74, 71, 0x90, 60, 100, 0xb1, 74, 127};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_cv_engine_attachment_checks_cc_conflicts_and_lifecycle) {
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(!dsEngineAttachVirtualCv(engine, bank));
  engine.runtime.lattice.enabled = false;
  DsCcRoute lfo = engine.ccRoutes[0];
  lfo.enabled = true;
  lfo.control = 74;
  CHECK(dsEngineSetCcRoute(engine, 0, lfo));
  DsVirtualCvCcRoute cv = bank.ccRoutes[0];
  cv.enabled = true;
  cv.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, cv));
  CHECK(!dsEngineAttachVirtualCv(engine, bank));
  CHECK(bank.owner == NULL && engine.virtualCv == NULL);
  cv.control = 75;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, cv));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(bank.owner == &engine && engine.virtualCv == &bank);
  lfo.control = 75;
  CHECK(!dsEngineSetCcRoute(engine, 0, lfo));
  CHECK_EQ(engine.ccRoutes[0].control, 74);
  cv.control = 74;
  CHECK(!dsVirtualCvBankSetCcRoute(bank, 0, cv));
  CHECK_EQ(bank.ccRoutes[0].control, 75);
  CHECK(!dsEngineDetachVirtualCv(engine));
  cv.enabled = false;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, cv));
  CHECK(dsVirtualCvPlayerOn(bank, 0, 69, 100, 0));
  CHECK(!dsEngineDetachVirtualCv(engine));
  CHECK(dsVirtualCvPlayerOff(bank, 0, 0));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK(bank.owner == NULL && engine.virtualCv == NULL);
}

TEST(ds_virtual_cv_engine_parameter_and_trigger_events) {
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK_EQ(dsEngineParamSet(&engine, 143, false, 8), DS_PARAM_READY);
  CHECK_EQ(bank.buses[2].voltage, 307200);
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, 143, false, value), DS_PARAM_READY);
  CHECK(value == 8.0);
  CHECK(dsVirtualCvBankSet(bank, 2, 12345, 0));
  CHECK_EQ(dsEngineParamSet(&engine, 143, false, 8), DS_PARAM_READY);
  CHECK_EQ(bank.buses[2].voltage, 12345);
  CHECK_EQ(dsEngineParamDelta(&engine, 143, -7), DS_PARAM_READY);
  CHECK_EQ(bank.buses[2].voltage, 20480);
  CHECK_EQ(dsEventDraftTarget(engine, 137, false).kind, DS_EVENT_DRAFT_TRIGGER);
  CHECK_EQ(dsEventDraftTarget(engine, 143, false).kind, DS_EVENT_DRAFT_NUMBER);
  char label[32];
  CHECK(dsPanelTargetLabel(143, label, sizeof(label)));
  CHECK(strcmp(label, "VIRTUAL 3 5 V STEPS") == 0);
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = 137;
  record.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(bank.buses[2].voltage, 655360);
  CHECK(dsVirtualCvBankService(bank, 10000));
  CHECK_EQ(bank.buses[2].voltage, 0);
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_event_adapter_retries_ordered_trigger_high) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[2];
  route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 2, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  CHECK(dsEngineEventBindPulseSource(adapter, source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {}; record.target = 137; record.operation = DS_PARAM_TRIGGER;
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  CHECK(source.highPending); CHECK(!dsEngineEventUnbindPulseSource(adapter));
  CHECK_EQ(bank.buses[2].voltage, 655360);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK(!source.highPending); CHECK_EQ(bank.buses[2].pulseStart, 0u);
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsEngineEventUnbindPulseSource(adapter));
  CHECK(dsVirtualPulseAbort(source, true, true));
}

TEST(ds_virtual_cv_event_adapter_rejects_changed_trigger_time) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false; CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  CHECK(dsEngineEventBindPulseSource(adapter, source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {}; record.target = 137; record.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  engine.serviceMicros = 1;
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_ERROR);
  CHECK(!bank.buses[2].pulseActive); CHECK(dsEngineEventUnbindPulseSource(adapter));
  CHECK(dsVirtualPulseClose(source));
}

TEST(ds_virtual_cv_event_adapter_cancel_preserves_pending_high_for_abort) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false; CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource source = {}; CHECK(dsVirtualPulseInit(source, bank, 0, 0));
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  CHECK(dsEngineEventBindPulseSource(adapter, source));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {}; record.target = 123; record.operation = DS_PARAM_TRIGGER;
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  ops.cancel(ops.context);
  CHECK(source.highPending); CHECK(!dsEngineEventUnbindPulseSource(adapter));
  CHECK(!dsVirtualPulseAbort(source, true, false));
  CHECK(dsVirtualPulseAbort(source, true, true));
  CHECK(dsEngineEventUnbindPulseSource(adapter));
}

struct DsVirtualCvTimelineEventTest {
  DsEngine* engine;
  DsEventAsyncOps ops;
  DsVirtualPulseSource* pulse;
  bool committed;
};

static DsTimelineProbe dsVirtualCvTimelineEventPeek(void* raw, uint32_t& time, uint64_t& token) {
  DsVirtualCvTimelineEventTest& event = *(DsVirtualCvTimelineEventTest*)raw;
  if (event.committed) return DS_TIMELINE_EMPTY;
  time = 0; token = 1; return DS_TIMELINE_ITEM;
}
static bool dsVirtualCvTimelineEventCommit(void* raw, uint64_t token) {
  DsVirtualCvTimelineEventTest& event = *(DsVirtualCvTimelineEventTest*)raw;
  if (token != 1 || event.committed) return false;
  event.committed = true; return true;
}
static DsTimelineDispatch dsVirtualCvTimelineEventDispatch(void* raw, byte source, uint32_t time,
    uint64_t token, bool resume) {
  DsVirtualCvTimelineEventTest& event = *(DsVirtualCvTimelineEventTest*)raw;
  if (source == 1) return dsVirtualPulseDispatch(event.pulse, source, time, token, resume);
  if (source || time || token != 1) return DS_TIMELINE_DISPATCH_ERROR;
  event.engine->serviceMicros = time;
  if (!resume) {
    DsEventRecord record = {}; record.target = 123; record.operation = DS_PARAM_TRIGGER;
    if (event.ops.begin(event.ops.context, *event.engine, record) != DS_EVENT_OP_ACCEPTED)
      return DS_TIMELINE_DISPATCH_ERROR;
  }
  DsEventOperationProgress result = event.ops.poll(event.ops.context, *event.engine);
  return result == DS_EVENT_OP_DONE ? DS_TIMELINE_ACCEPTED :
    result == DS_EVENT_OP_PENDING ? DS_TIMELINE_PENDING : DS_TIMELINE_DISPATCH_ERROR;
}

TEST(ds_virtual_cv_event_adapter_orders_retryable_high_and_low_in_timeline) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false; CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true; route.channel = 2; route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  DsVirtualPulseSource pulse = {}; CHECK(dsVirtualPulseInit(pulse, bank, 1, 0));
  DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  CHECK(dsEngineEventBindPulseSource(adapter, pulse));
  DsVirtualCvTimelineEventTest event = {&engine, dsEngineEventOperations(adapter), &pulse, false};
  DsTimelineSource sources[] = {{&event, dsVirtualCvTimelineEventPeek, dsVirtualCvTimelineEventCommit, 1, NULL},
    {&pulse, dsVirtualPulsePeek, dsVirtualPulseCommit, 0, dsVirtualPulseRelease}};
  DsTimeline timeline = {}; CHECK(dsTimelineInit(timeline, sources, 2, dsVirtualCvTimelineEventDispatch, &event, 0));
  CHECK(dsMidiQueueCc(1, 70, 1));
  CHECK_EQ(dsTimelineService(timeline, 0), DS_TIMELINE_WAIT); CHECK(pulse.highPending);
  linn::drainMidi(); host::clearSerialOutput();
  CHECK_EQ(dsTimelineService(timeline, 0), DS_TIMELINE_MORE); CHECK(event.committed);
  CHECK_EQ(dsTimelineService(timeline, 0), DS_TIMELINE_READY); CHECK(dsVirtualPulseAdvance(pulse, 0));
  linn::drainMidi();
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 10000), DS_TIMELINE_READY); CHECK(dsVirtualPulseAdvance(pulse, 10000));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 127, 0xb1, 74, 0};
  const std::vector<uint8_t>& out = host::serialOutput(); CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsTimelineClose(timeline)); CHECK(dsEngineEventUnbindPulseSource(adapter)); CHECK(dsVirtualPulseClose(pulse));
}

TEST(ds_virtual_cv_engine_services_pulses_and_cc_while_stopped) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualCvCcRoute route = bank.ccRoutes[0];
  route.enabled = true;
  route.channel = 2;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK_EQ(dsEngineParamSet(&engine, 124, false, 0.5), DS_PARAM_READY);
  CHECK(dsEngineService(engine, 1000, 1, 32));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 64};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsEngineParamTrigger(engine, 123));
  CHECK_EQ(bank.buses[0].voltage, 655360);
  CHECK(dsEngineService(engine, 11000, 1, 32));
  CHECK_EQ(bank.buses[0].voltage, 0);
  route.enabled = false;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, route));
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_shutdown_waits_for_release_and_final_cc) {
  linn::reset();
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  DsVirtualCvCcRoute route = bank.ccRoutes[1];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 1, route));
  CHECK(dsVirtualCvPlayerOn(bank, 1, 69, 127, 0));
  CHECK(dsVirtualCvPlayerOn(bank, 1, 70, 127, 0));
  CHECK(dsVirtualCvBankServiceCc(bank, 0));
  linn::drainMidi();
  CHECK(!dsVirtualCvBankShutdown(bank, 100, 1, true));
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK(bank.ccRoutes[1].enabled);
  CHECK(!dsVirtualCvBankShutdown(bank, 100, 1, true));
  CHECK_EQ(bank.players[1].activeNotes, 0);
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_RELEASE);
  CHECK(!dsVirtualCvBankShutdown(bank, 1100, 1, true));
  CHECK_EQ(bank.buses[1].voltage, 0);
  CHECK(bank.ccRoutes[1].enabled);
  CHECK(dsVirtualCvBankShutdown(bank, 40000, 1, true));
  CHECK(!bank.ccRoutes[1].enabled);
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 127, 0xb0, 74, 0};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
}

TEST(ds_virtual_cv_note_lifetimes_dedupe_retrigger_and_panic) {
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 64, 100, 10, 4, 0), DS_MIDI_ACCEPTED);
  dsMidiAgeNotes(notes);
  dsMidiAgeNotes(notes);
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 64, 100, 20, 4, 1000), DS_MIDI_DEDUPED);
  CHECK_EQ(dsMidiRemaining(notes, 192), 20);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 64, 100, 5, 0, 2000), DS_MIDI_ACCEPTED);
  CHECK_EQ(dsMidiRemaining(notes, 192), 20);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(notes.activeCount, 1);
  dsMidiBeginPanic(notes);
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 65, 100, 5, 0, 2000), DS_MIDI_BUSY);
  CHECK(dsVirtualCvNotesService(notes, bank, 2048, 2000));
  CHECK_EQ(notes.activeCount, 0);
  CHECK_EQ(bank.players[1].activeNotes, 0);
  CHECK(dsMidiEndPanic(notes));
  CHECK(!dsVirtualCvNotesService(notes, bank, 0, 2000));
}

TEST(ds_virtual_cv_note_lifetimes_cover_all_player_pitch_pairs) {
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  dsMidiNotesInit(notes);
  CHECK(dsVirtualCvBankInit(bank, 0));
  for (byte player = 0; player < 16; ++player) for (int note = 0; note < 128; ++note)
    CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, player, note, 100, 1, 0, 0), DS_MIDI_ACCEPTED);
  CHECK_EQ(notes.activeCount, 2048);
  for (byte player = 0; player < 16; ++player) CHECK_EQ(bank.players[player].activeNotes, 128);
  dsMidiAgeNotes(notes);
  for (int batch = 0; batch < 32; ++batch) CHECK(dsVirtualCvNotesService(notes, bank, 64, 1000));
  CHECK_EQ(notes.activeCount, 0);
  for (byte player = 0; player < 16; ++player) CHECK_EQ(bank.players[player].activeNotes, 0);
}

TEST(ds_virtual_cv_engine_ages_and_releases_owned_note_history) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(!dsEngineAttachVirtualNotes(engine, engine.runtime.notes));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  engine.runtime.lattice.enabled = true;
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 69, 127, 2, 0, 0), DS_MIDI_ACCEPTED);
  CHECK(dsEngineService(engine, 10417, 1, 32));
  CHECK_EQ(dsMidiRemaining(notes, 197), 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK(dsEngineService(engine, 20834, 1, 32));
  CHECK_EQ(notes.activeCount, 0);
  CHECK_EQ(bank.players[1].activeNotes, 0);
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_RELEASE);
  CHECK(dsEngineService(engine, 21834, 1, 32));
  CHECK_EQ(bank.envelopes[1].stage, DS_CV_ENV_IDLE);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK(engine.virtualNotes == NULL);
}

TEST(ds_virtual_cv_sequence_voice_routes_notes_and_cc) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  DsVirtualCvCcRoute route = bank.ccRoutes[1];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 1, route));
  engine.chord.muted = true;
  engine.tracks[1].sequence.muted = engine.tracks[2].sequence.muted = true;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 3), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].voice, 3);
  char voiceLabel[32];
  CHECK(dsPanelOptionText(DS_TARGET_SEQ_MUTE_1 + 1, 3, voiceLabel, sizeof(voiceLabel)));
  CHECK(strcmp(voiceLabel, "VIRTUAL CV 1 ENV 2") == 0);
  engine.tracks[0].duration = 2;
  engine.tracks[0].sequence.cursor.playing = true;
  engine.tracks[0].sequence.rows[0][0] = 1;
  engine.runtime.lattice.enabled = true;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(bank.buses[0].voltage, -180224);
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  CHECK(dsEngineService(engine, 20834, 1, 4));
  CHECK(dsEngineService(engine, 31250, 1, 4));
  CHECK_EQ(notes.activeCount, 0);
  CHECK_EQ(bank.players[1].activeNotes, 0);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsEngineShutdownVirtual(engine, 31250, 2048, true));
  CHECK(dsEngineShutdownVirtual(engine, 70417, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK_EQ(engine.tracks[0].voice, 3);
  double selectedVoice = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, selectedVoice), DS_PARAM_READY);
  CHECK(selectedVoice == 3);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 2), DS_PARAM_ERROR);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 4), DS_PARAM_READY);
  CHECK_EQ(engine.tracks[0].voice, 1);
  linn::drainMidi();
}

TEST(ds_virtual_cv_pending_sequence_keeps_original_voice) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 2), DS_PARAM_READY);
  DsSeqPending& pending = engine.tracks[0].pending;
  pending.count = 1;
  pending.next = 0;
  pending.notes[0] = 60;
  pending.velocity = 100;
  pending.channel = 1;
  pending.duration = 10;
  pending.dedupeTicks = 0;
  pending.voice = 2;
  dsMidiBeginPanic(notes);
  CHECK_EQ(dsEngineFlushSequence(engine, pending), DS_SEQ_PENDING);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_MUTE_1 + 1, false, 1), DS_PARAM_READY);
  CHECK(dsMidiEndPanic(notes));
  CHECK_EQ(dsEngineFlushSequence(engine, pending), DS_SEQ_PLAYED);
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[0].activeNotes, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK(dsEngineShutdownVirtual(engine, 0, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_pending_chord_keeps_original_voice) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 2), DS_PARAM_READY);
  engine.chord.pendingCount = 1;
  engine.chord.pendingNext = 0;
  engine.chord.pendingNotes[0] = 60;
  engine.chord.pendingVelocities[0] = 100;
  engine.chord.pendingChannel = 1;
  engine.chord.pendingDuration = 10;
  engine.chord.pendingDedupe = 0;
  engine.chord.pendingVoice = 2;
  dsMidiBeginPanic(notes);
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PENDING);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY);
  CHECK(dsMidiEndPanic(notes));
  CHECK_EQ(dsEngineFlushChord(engine), DS_SEQ_PLAYED);
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[0].activeNotes, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK(dsEngineShutdownVirtual(engine, 0, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_chord_voice_routes_and_releases_all_notes) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 3), DS_PARAM_READY);
  char label[32];
  CHECK(dsPanelOptionText(DS_TARGET_CHORD_VOICE, 3, label, sizeof(label)));
  CHECK(strcmp(label, "VIRTUAL CV 1 ENV 2") == 0);
  engine.chord.steps[0][0] = 1;
  engine.chord.duration = 1;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  engine.runtime.lattice.enabled = true;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(notes.activeCount, 3);
  CHECK_EQ(bank.players[1].activeNotes, 3);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK_EQ(bank.buses[0].voltage, -76459);
  CHECK(dsEngineService(engine, 20834, 1, 4));
  CHECK_EQ(notes.activeCount, 0);
  CHECK_EQ(bank.players[1].activeNotes, 0);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsEngineShutdownVirtual(engine, 20834, 2048, true));
  CHECK(dsEngineShutdownVirtual(engine, 21834, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK_EQ(engine.chord.voice, 3);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY);
  CHECK(host::serialOutput().empty());
}

TEST(ds_virtual_cv_harmonizer_voice_routes_lfo_notes_to_cc) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_VOICE, false, 3), DS_PARAM_READY);
  CHECK(dsEngineSetCvSource(engine, 1, 0, 0));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 1), DS_PARAM_READY);
  engine.cvHarmonizer.config.enabled = true;
  engine.cvHarmonizer.config.duration = 1;
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  DsVirtualCvCcRoute route = bank.ccRoutes[1];
  route.enabled = true;
  route.control = 74;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 1, route));
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  engine.runtime.lattice.enabled = true;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsEngineShutdownVirtual(engine, 10417, 2048, true));
  CHECK(dsEngineShutdownVirtual(engine, 50417, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
  CHECK_EQ(engine.cvVoice, 3);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_VOICE, false, 1), DS_PARAM_READY);
  linn::drainMidi();
}

TEST(ds_virtual_cv_harmonizer_pending_note_keeps_voice) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_VOICE, false, 3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 70.5), DS_PARAM_READY);
  engine.cvHarmonizer.config.enabled = true;
  dsMidiBeginPanic(notes);
  CHECK(dsEngineCvTrigger(engine, 0));
  CHECK(engine.cvPending.active);
  CHECK_EQ(engine.cvPending.voice, 3);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_VOICE, false, 1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 10), DS_PARAM_READY);
  CHECK(dsMidiEndPanic(notes));
  CHECK_EQ(dsEngineFlushCv(engine), DS_HARM_PLAYED);
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(bank.envelopes[1].peak, (89u * 655360u + 63u) / 127u);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK(!dsEngineShutdownVirtual(engine, 0, 2048, true));
  CHECK(dsEngineShutdownVirtual(engine, 600000, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_midi_harmonizer_pending_keeps_fractional_velocity_and_voice) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_VOICE, false, 3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 70.5), DS_PARAM_READY);
  dsMidiBeginPanic(notes);
  CHECK(dsEngineMidiInput(engine, 36, 100));
  CHECK_EQ(dsEngineFlushMidiInput(engine), DS_HARM_BUSY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_VOICE, false, 1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 10), DS_PARAM_READY);
  CHECK(dsMidiEndPanic(notes));
  CHECK_EQ(dsEngineFlushMidiInput(engine), DS_HARM_PLAYED);
  CHECK_EQ(notes.activeCount, 1);
  CHECK_EQ(bank.players[1].activeNotes, 1);
  CHECK_EQ(bank.envelopes[1].peak, (89u * 655360u + 63u) / 127u);
  CHECK_EQ(engine.runtime.notes.activeCount, 0);
  CHECK(!dsEngineShutdownVirtual(engine, 0, 2048, true));
  CHECK(dsEngineShutdownVirtual(engine, 600000, 2048, true));
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_async_clock_backpressure_ages_each_pulse_once) {
  linn::reset();
  host::setMicros(0);
  DsEngine engine;
  const uint16_t divisions[] = {1,12,48,24,48,12,24,24,24,2};
  const byte swings[] = {50,50,50,50,50,50,50,50,50,50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsVirtualCvTestDraw, NULL));
  DsVirtualCvBank bank;
  DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0));
  dsMidiNotesInit(notes);
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK(dsEngineAttachVirtualNotes(engine, notes));
  DsVirtualEnvelopeConfig config = {100, 100, 1000, 65535,
    DS_CV_NOW, DS_CV_NOW, DS_CV_LINEAR, false};
  bank.envelopes[1].config = config;
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsVirtualCvTestRead, NULL));
  DsAsyncEngine async;
  dsAsyncEngineInitState(async);
  CHECK(dsAsyncEngineInit(async, engine, dsEngineEventOperations(adapter), 4));
  CHECK(dsAsyncEngineSetMidiClockOutput(async, true));
  engine.runtime.lattice.enabled = true;
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 1, 69, 127, 2, 0, 0), DS_MIDI_ACCEPTED);
  for (int i = 0; i < 1023 && midiQueueHasRoom(4); ++i) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  host::advanceMicros(10417);
  CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  CHECK(async.runtime.continuation.active);
  CHECK_EQ(dsMidiRemaining(notes, 197), 2);
  for (int i = 0; i < 100 && async.runtime.continuation.active; ++i) {
    host::advanceMicros(100);
    handlePendingMidi(micros());
    CHECK(dsAsyncEngineService(async, micros(), 1, 16, 32));
  }
  CHECK(!async.runtime.continuation.active);
  CHECK_EQ(dsMidiRemaining(notes, 197), 1);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsAsyncEngineRelease(async));
  CHECK(!dsEngineShutdownVirtual(engine, micros(), 2048, true));
  host::advanceMicros(1000);
  CHECK(dsEngineShutdownVirtual(engine, micros(), 2048, true));
  CHECK(dsAsyncEngineRelease(async));
  CHECK(dsEngineDetachVirtualCv(engine));
  linn::drainMidi();
}

static void dsVirtualCvCheckVoiceReconciliation(const byte modes[4], const bool available[19]) {
  for (byte previous = 1; previous <= DS_VOICE_SILENT; ++previous) {
    byte voice = 0;
    CHECK(dsVirtualCvReconcileVoice(modes, previous, voice));
    CHECK_EQ(voice, available[previous] ? previous : DS_VOICE_SILENT);
  }
}

TEST(ds_virtual_cv_voice_options_match_pinned_upstream_filter) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/crow_voice_options.csv", "r");
  CHECK(file != NULL); if (!file) return;
  char line[120]; CHECK(std::fgets(line, sizeof(line), file) != NULL);
  byte previous[4] = {}, previousOption = 0; bool available[19] = {}; unsigned rows = 0, combinations = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned a = 0, b = 0, c = 0, d = 0, option = 0, raw = 0;
    CHECK_EQ(std::sscanf(line, "%u,%u,%u,%u,%u,%u", &a, &b, &c, &d, &option, &raw), 6);
    CHECK(raw >= 1 && raw <= DS_VOICE_SILENT); if (raw < 1 || raw > DS_VOICE_SILENT) break;
    byte modes[] = {(byte)a, (byte)b, (byte)c, (byte)d};
    if (memcmp(modes, previous, sizeof(modes))) {
      if (combinations) {
        byte count = 0; CHECK(dsVirtualCvVoiceCount(previous, count)); CHECK_EQ(count, previousOption);
        dsVirtualCvCheckVoiceReconciliation(previous, available);
      }
      memcpy(previous, modes, sizeof(modes)); memset(available, 0, sizeof(available)); ++combinations;
    }
    byte observedRaw = 0, observedOption = 0;
    CHECK(dsVirtualCvOptionToVoice(modes, option, observedRaw)); CHECK_EQ(observedRaw, raw);
    CHECK(dsVirtualCvVoiceToOption(modes, raw, observedOption)); CHECK_EQ(observedOption, option);
    available[raw] = true;
    previousOption = option; ++rows;
  }
  std::fclose(file);
  byte count = 0; CHECK(dsVirtualCvVoiceCount(previous, count)); CHECK_EQ(count, previousOption);
  dsVirtualCvCheckVoiceReconciliation(previous, available);
  CHECK_EQ(combinations, 320u); CHECK_EQ(rows, 1160u);
  byte invalid[] = {2, 3, 4, 6}; byte output = 99;
  CHECK(!dsVirtualCvVoiceCount(invalid, output)); CHECK_EQ(output, 99);
  byte modes[] = {2, 3, 4, 5};
  CHECK(!dsVirtualCvOptionToVoice(modes, 0, output)); CHECK_EQ(output, 99);
  CHECK(!dsVirtualCvVoiceToOption(modes, 17, output)); CHECK_EQ(output, 99);
  CHECK(!dsVirtualCvVoiceToOption(modes, 0, output)); CHECK_EQ(output, 99);
  CHECK(!dsVirtualCvOptionToVoice(modes, 5, output)); CHECK_EQ(output, 99);
  CHECK(!dsVirtualCvVoiceCount(modes, modes[0])); CHECK_EQ(modes[0], 2);
  CHECK(!dsVirtualCvVoiceToOption(modes, 1, modes[0])); CHECK_EQ(modes[0], 2);
  CHECK(!dsVirtualCvOptionToVoice(modes, 1, modes[0])); CHECK_EQ(modes[0], 2);
  CHECK(!dsVirtualCvReconcileVoice(modes, 0, output)); CHECK_EQ(output, 99);
  CHECK(!dsVirtualCvReconcileVoice(modes, 1, modes[0])); CHECK_EQ(modes[0], 2);
}

TEST(ds_engine_crow_voice_choices_follow_modes_and_preserve_raw_identity) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank = {}; DsMidiNotes notes = {};
  CHECK(dsVirtualCvBankInit(bank, 0)); dsMidiNotesInit(notes);
  CHECK(dsEngineAttachVirtualCv(engine, bank)); CHECK(dsEngineAttachVirtualNotes(engine, notes));
  double option = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CHORD_VOICE, false, option), DS_PARAM_READY); CHECK_EQ(option, 4.0);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY); CHECK_EQ(engine.chord.voice, DS_VOICE_SILENT);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 2), DS_PARAM_READY); CHECK_EQ(engine.chord.voice, 2);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 3), DS_PARAM_READY); CHECK_EQ(engine.chord.voice, 3);
  DsCoreSettings saved; CHECK(dsCoreSettingsCapture(engine, saved));
  bool found = false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i)
    if (dsCoreSettingsTargets[i] == DS_TARGET_CHORD_VOICE) { CHECK_EQ(saved.values[i], 3.0); found = true; }
  CHECK(found);
  DsPanelState panel; dsPanelInit(panel); CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_VOICE));
  DsPanelReadout readout; CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "VIRTUAL CV 1 ENV 2") == 0);
  engine.chord.pendingVoice = 3;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + 1, false, 1), DS_PARAM_READY);
  CHECK_EQ(engine.chord.voice, DS_VOICE_SILENT); CHECK_EQ(engine.chord.pendingVoice, 3);
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CHORD_VOICE, false, option), DS_PARAM_READY); CHECK_EQ(option, 1.0);
  CHECK(dsPanelDescribe(panel, engine, readout)); CHECK(strcmp(readout.value, "NONE") == 0);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 3), DS_PARAM_READY); CHECK_EQ(engine.chord.voice, 1);
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_virtual_cv_player_failure_preserves_bank_before_retry_audit) {
  for (byte off = 0; off < 2; ++off) {
    linn::reset(); DsVirtualCvBank bank; CHECK(dsVirtualCvBankInit(bank, 0));
    bank.slews[0].start = 0; bank.slews[0].target = 65536;
    bank.slews[0].startMicros = 0; bank.slews[0].durationMicros = 100; bank.slews[0].active = true;
    bank.slews[3].start = 0; bank.slews[3].target = 65536;
    bank.slews[3].startMicros = 100; bank.slews[3].durationMicros = 100; bank.slews[3].active = true;
    if (off) bank.players[0].activeNotes = 1;
    int32_t before = bank.buses[0].voltage;
    bool accepted = off ? dsVirtualCvPlayerOff(bank, 0, 50) : dsVirtualCvPlayerOn(bank, 0, 69, 100, 50);
    CHECK(!accepted); CHECK_EQ(bank.buses[0].voltage, before); CHECK(bank.slews[0].active);
    CHECK_EQ(bank.players[0].activeNotes, off ? 1 : 0);
    CHECK(off ? dsVirtualCvPlayerOff(bank, 0, 100) : dsVirtualCvPlayerOn(bank, 0, 69, 100, 100));
    CHECK_EQ(bank.players[0].activeNotes, off ? 0 : 1);
  }
}

TEST(ds_virtual_cv_note_request_failure_preserves_bank_audit) {
  linn::reset(); DsVirtualCvBank bank; DsMidiNotes notes;
  CHECK(dsVirtualCvBankInit(bank, 0)); dsMidiNotesInit(notes);
  bank.slews[0].start = 0; bank.slews[0].target = 65536;
  bank.slews[0].startMicros = 0; bank.slews[0].durationMicros = 100; bank.slews[0].active = true;
  bank.slews[3].start = 0; bank.slews[3].target = 65536;
  bank.slews[3].startMicros = 100; bank.slews[3].durationMicros = 100; bank.slews[3].active = true;
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 0, 69, 100, 3, 0, 50), DS_MIDI_BUSY);
  CHECK_EQ(bank.buses[0].voltage, 0); CHECK_EQ(notes.activeCount, 0);
  CHECK_EQ(dsVirtualCvNoteRequest(notes, bank, 0, 69, 100, 3, 0, 100), DS_MIDI_ACCEPTED);
  CHECK_EQ(notes.activeCount, 1);
}
