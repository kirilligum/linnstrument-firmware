TEST(ds_fractional_ramp_parameter_roundtrip_and_midi) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.steps[0][0] = 1;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 70.5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_RAMP, false, 50.5), DS_PARAM_READY);
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CHORD_RAMP, false, value), DS_PARAM_READY);
  CHECK(value == 50.5);
  DsCoreSettings saved, decoded;
  byte encoded[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsCapture(engine, saved));
  CHECK(dsCoreSettingsEncode(engine, saved, encoded, sizeof(encoded)));
  CHECK(dsCoreSettingsDecode(engine, decoded, encoded, sizeof(encoded)));
  boolean found = false;
  for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) if (dsCoreSettingsTargets[i] == DS_TARGET_CHORD_RAMP) {
    CHECK(decoded.values[i] == 50.5); found = true;
  }
  CHECK(found);
  CHECK(dsEngineAdvanceChord(engine));
  linn::drainMidi();
  const byte expected[] = {0x90, 48, 89, 0x90, 52, 112, 0x90, 55, 127};
  std::vector<byte> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  if (output.size() == sizeof(expected))
    for (size_t i = 0; i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}

TEST(ds_fractional_ramp_event_with_lfo_reaches_midi) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsEventRecord event = {};
  event.target = DS_TARGET_CHORD_RAMP;
  event.order = 2; event.probability = 100; event.operation = DS_PARAM_SET; event.value = -50.5;
  CHECK(dsEventDraftValidate(engine, event, false));
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  engine.lfos[0].wave = DS_LFO_SQUARE;
  DsModRoute route = {0, -20, 100, DS_MOD_CHORD_DYNAMICS, true};
  CHECK(dsEngineSetRoute(engine, 0, route));
  engine.chord.steps[0][0] = 1;
  CHECK(dsEngineAdvanceChord(engine));
  linn::drainMidi();
  const byte expected[] = {0x90, 48, 114, 0x90, 52, 85, 0x90, 55, 56};
  std::vector<byte> output = host::serialOutput();
  CHECK_EQ(output.size(), sizeof(expected));
  if (output.size() == sizeof(expected))
    for (size_t i = 0; i < sizeof(expected); ++i) CHECK_EQ(output[i], expected[i]);
}
