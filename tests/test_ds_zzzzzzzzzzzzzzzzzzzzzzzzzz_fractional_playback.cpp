TEST(ds_fractional_chord_velocity_reaches_midi_without_ramp_or_modulation) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 70.5), DS_PARAM_READY);
  CHECK(dsEngineAdvanceChord(engine));
  linn::drainMidi();
  const byte expected[] = {0x90, 48, 89, 0x90, 52, 89, 0x90, 55, 89};
  std::vector<byte> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  if (output.size() == sizeof(expected))
    for (size_t i = 0; i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_fractional_chord_lfo_modulation_reaches_midi) {
  const int amounts[] = {20, -20, 100};
  const byte velocities[] = {64, 114, 0};
  for (byte c = 0; c < 3; ++c) {
    linn::reset();
    DsEngine engine; DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    engine.chord.steps[0][0] = 1;
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 70.5), DS_PARAM_READY);
    engine.lfos[0].wave = DS_LFO_SQUARE;
    DsModRoute route = {0, (int8_t)amounts[c], 100, DS_MOD_CHORD_DYNAMICS, true};
    CHECK(dsEngineSetRoute(engine, 0, route));
    CHECK(dsEngineAdvanceChord(engine));
    linn::drainMidi();
    const byte expected[] = {0x90, 48, velocities[c], 0x90, 52, velocities[c], 0x90, 55, velocities[c]};
    std::vector<byte> output = host::serialOutput();
    CHECK_EQ(output.size(), velocities[c] ? sizeof(expected) : 0);
    if (velocities[c] && output.size() == sizeof(expected))
      for (size_t i = 0; i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
    CHECK_EQ(engine.chord.dynamics, 70.5);
  }
}

TEST(ds_fractional_chord_event_updates_midi_velocity) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_CHORD_DYNAMICS;
  event.order = 2; event.probability = 100; event.operation = DS_PARAM_SET; event.value = 70.5;
  CHECK(dsEventDraftValidate(engine, event, false));
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  engine.chord.steps[0][0] = 1;
  CHECK(dsEngineAdvanceChord(engine));
  linn::drainMidi();
  const byte expected[] = {0x90, 48, 89, 0x90, 52, 89, 0x90, 55, 89};
  std::vector<byte> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  if (output.size() == sizeof(expected))
    for (size_t i = 0; i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}
