/* Dreamsequence-derived tests, GPL-3.0. See licenses/README.md. */
#include <cmath>
#include <limits>

TEST(ds_sequence_fractional_accent_storage_and_midi) {
  const double accents[] = {-99.5, -50.5, 25.5, 99.5};
  const double dynamics[] = {17, 19, 70, 70.5, 79};
  for (byte trackIndex = 0; trackIndex < 3; ++trackIndex)
    for (double accent : accents) for (double dynamic : dynamics) for (int downbeat = 0; downbeat < 2; ++downbeat) {
      linn::reset();
      DsEngine engine; DsTestRandom random = {};
      CHECK(dsTestEngineInit(engine, random));
      uint16_t target = DS_TARGET_SEQ_ACCENT_1 + trackIndex * DS_TARGET_SEQ_STRIDE;
      CHECK_EQ(dsEngineParamSet(&engine, target, false, accent), DS_PARAM_READY);
      CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DYNAMICS_1 + trackIndex * DS_TARGET_SEQ_STRIDE, false, dynamic), DS_PARAM_READY);
      double actual = 0;
      CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY); CHECK(actual == accent);
      DsEngineTrack& track = engine.tracks[trackIndex];
      track.sequence.cursor.playing = true; track.sequence.rows[0][0] = 1;
      engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + trackIndex].downbeat = downbeat;
      CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, (DsLatticePart)(DS_LATTICE_SEQ_1 + trackIndex), false, 0));
      double base = dynamic * .01;
      double value = base + base * (downbeat ? accent * .01 : 0.0);
      int velocity = (int)std::floor(127 * value);
      if (velocity > 127) velocity = 127;
      linn::drainMidi();
      const std::vector<byte>& output = host::serialOutput();
      CHECK_EQ(output.size(), velocity ? 3u : 0u);
      if (velocity && output.size() == 3) CHECK_EQ(output[2], velocity);
    }
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte i = 0; i < 3; ++i)
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_ACCENT_1 + i * DS_TARGET_SEQ_STRIDE, false, -50.5 + i), DS_PARAM_READY);
  DsCoreSettings captured, decoded = {}; byte encoded[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsCapture(engine, captured));
  CHECK(dsCoreSettingsEncode(engine, captured, encoded, sizeof(encoded)));
  CHECK(dsCoreSettingsDecode(engine, decoded, encoded, sizeof(encoded)));
  for (byte i = 0; i < 3; ++i) {
    uint16_t target = DS_TARGET_SEQ_ACCENT_1 + i * DS_TARGET_SEQ_STRIDE; bool found = false;
    for (byte j = 0; j < DS_CORE_SETTINGS_COUNT; ++j) if (dsCoreSettingsTargets[j] == target) {
      CHECK(decoded.values[j] == -50.5 + i); found = true;
    }
    CHECK(found);
  }
}

static DsEventRead dsSequenceAccentRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

TEST(ds_sequence_fractional_accent_event_and_lfo_output) {
  for (byte track = 0; track < 3; ++track) {
    linn::reset();
    DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
    DsEngineEventAdapter adapter; dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsSequenceAccentRead, NULL));
    DsEventRecord event = {}; event.target = DS_TARGET_SEQ_ACCENT_1 + track * DS_TARGET_SEQ_STRIDE;
    event.operation = DS_PARAM_SET; event.value = -25.5;
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    event.operation = DS_PARAM_INCREMENT; event.value = 0.25;
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
    progress = DS_EVENT_OP_PENDING;
    for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    double actual = 0;
    CHECK_EQ(dsEngineParamGet(&engine, event.target, false, actual), DS_PARAM_READY); CHECK(actual == -25.25);
    CHECK_EQ(dsEngineParamSet(&engine, event.target, false, std::numeric_limits<double>::quiet_NaN()), DS_PARAM_ERROR);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DYNAMICS_1 + track * DS_TARGET_SEQ_STRIDE, false, 70.5), DS_PARAM_READY);
    engine.tracks[track].sequence.cursor.playing = true; engine.tracks[track].sequence.rows[0][0] = 1;
    engine.runtime.lattice.parts[DS_LATTICE_SEQ_1 + track].downbeat = true;
    engine.lfos[0].wave = DS_LFO_SQUARE;
    DsModRoute route = {0, 20, 100, (byte)(DS_MOD_SEQ1_DYNAMICS + track), true};
    CHECK(dsEngineSetRoute(engine, 0, route));
    CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, (DsLatticePart)(DS_LATTICE_SEQ_1 + track), false, 0));
    double base = 50.5 * .01;
    byte velocity = (byte)std::floor(127 * (base + base * (-25.25 * .01)));
    linn::drainMidi();
    const std::vector<byte>& output = host::serialOutput();
    CHECK_EQ(output.size(), 3u);
    if (output.size() == 3) CHECK_EQ(output[2], velocity);
  }
}
