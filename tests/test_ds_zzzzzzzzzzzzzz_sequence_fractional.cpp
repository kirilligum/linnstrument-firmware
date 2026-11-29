/* Dreamsequence-derived tests, GPL-3.0. See licenses/README.md. */
#include <cmath>
TEST(ds_sequence_fractional_core_settings_roundtrip) {
  linn::reset(); DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  for (byte i = 0; i < 3; ++i) CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DYNAMICS_1 + i * DS_TARGET_SEQ_STRIDE, false, 50.25 + i), DS_PARAM_READY);
  DsCoreSettings captured, decoded = {}; byte encoded[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsCapture(engine, captured)); CHECK(dsCoreSettingsEncode(engine, captured, encoded, sizeof(encoded)));
  CHECK(dsCoreSettingsDecode(engine, decoded, encoded, sizeof(encoded)));
  for (byte i = 0; i < 3; ++i) {
    uint16_t target = DS_TARGET_SEQ_DYNAMICS_1 + i * DS_TARGET_SEQ_STRIDE; bool found = false;
    for (byte j = 0; j < DS_CORE_SETTINGS_COUNT; ++j) if (dsCoreSettingsTargets[j] == target) {
      CHECK(decoded.values[j] == 50.25 + i); found = true;
    }
    CHECK(found);
  }
}

static DsEventRead dsDynamicsStagingRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

TEST(ds_sequence_dynamics_exact_event_values) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsDynamicsStagingRead, NULL));
  DsEventRecord event = {};
  event.target = DS_TARGET_SEQ_DYNAMICS_1 + DS_TARGET_SEQ_STRIDE;
  event.operation = DS_PARAM_SET; event.value = 50.25;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  event.operation = DS_PARAM_INCREMENT; event.value = 0.5;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  double value = -1;
  CHECK_EQ(dsEngineParamGet(&engine, event.target, false, value), DS_PARAM_READY);
  CHECK(value == 50.75);
}

TEST(ds_sequence_dynamics_fractional_midi_and_modulation) {
  const int amounts[] = {0, 20, -20, 100};
  const int accents[] = {0, 25, -50, 0};
  for (byte index = 0; index < 3; ++index) for (byte scenario = 0; scenario < 4; ++scenario) {
    linn::reset();
    DsEngine engine; DsTestRandom random = {};
    CHECK(dsTestEngineInit(engine, random));
    DsEngineTrack& track = engine.tracks[index];
    track.sequence.cursor.playing = true; track.sequence.rows[0][0] = 1;
    track.accent = accents[scenario];
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DYNAMICS_1 + index * DS_TARGET_SEQ_STRIDE, false, 70.5), DS_PARAM_READY);
    engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + index].downbeat = scenario != 0;
    engine.lfos[0].wave = DS_LFO_SQUARE;
    DsModRoute route = {0, (int8_t)amounts[scenario], 100, (byte)(DS_MOD_SEQ1_DYNAMICS + index), true};
    CHECK(dsEngineSetRoute(engine, 0, route));
    CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, (DsLatticePart)(DS_LATTICE_SEQ_1 + index), false, 0));
    double effective = 70.5 - amounts[scenario];
    if (effective < 0) effective = 0; if (effective > 100) effective = 100;
    double base = effective * .01;
    double gain = base + base * (scenario ? accents[scenario] * .01 : 0.0);
    int expected = (int)std::floor(127 * gain);
    if (expected > 127) expected = 127;
    linn::drainMidi();
    const std::vector<byte>& output = host::serialOutput();
    CHECK_EQ(output.size(), expected ? 3u : 0u);
    if (expected && output.size() == 3) {
      CHECK_EQ(output[0], 0x90); CHECK_EQ(output[2], expected);
    }
    CHECK_EQ(track.dynamics, 70.5);
  }
}


struct DsSequenceDynamicsDrawContext { DsEngine* engine; bool changed; };
static byte dsSequenceDynamicsChangingDraw(void* raw, byte) {
  DsSequenceDynamicsDrawContext& context = *(DsSequenceDynamicsDrawContext*)raw;
  context.changed = dsEngineParamSet(context.engine, DS_TARGET_SEQ_DYNAMICS_1, false, 20.5) == DS_PARAM_READY;
  return 1;
}

TEST(ds_sequence_dynamics_draw_edit_applies_to_current_step) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DYNAMICS_1, false, 70.5), DS_PARAM_READY);
  DsSequenceDynamicsDrawContext context = {&engine, false};
  engine.randomDraw = dsSequenceDynamicsChangingDraw; engine.randomContext = &context;
  engine.tracks[0].sequence.cursor.playing = true; engine.tracks[0].sequence.rows[0][0] = 1;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_SEQ_1, false, 0));
  CHECK(context.changed);
  linn::drainMidi();
  const std::vector<byte>& output = host::serialOutput();
  CHECK_EQ(output.size(), 3u);
  if (output.size() == 3) CHECK_EQ(output[2], 26);
}
