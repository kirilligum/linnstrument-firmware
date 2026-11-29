/* Dreamsequence-derived tests, GPL-3.0. See licenses/README.md. */
#include <cmath>
#include <limits>

TEST(ds_fractional_sequence_probability_boundaries) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  const double infinity = std::numeric_limits<double>::infinity();
  for (byte index = 0; index < 3; ++index) {
    uint16_t target = DS_TARGET_SEQ_PROBABILITY_1 + index * DS_TARGET_SEQ_STRIDE;
    for (int whole = 0; whole <= 100; ++whole) {
      double samples[] = {std::nextafter((double)whole, -infinity), (double)whole,
                          std::nextafter((double)whole, infinity)};
      for (double input : samples) {
        double expected = input < 0 ? 0 : input > 100 ? 100 : input;
        CHECK_EQ(dsEngineParamSet(&engine, target, false, input), DS_PARAM_READY);
        double actual = -1;
        CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY);
        CHECK(actual == expected);
        CHECK(engine.tracks[index].sequence.probability == expected);
      }
    }
    double before = -1;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, before), DS_PARAM_READY);
    CHECK_EQ(dsEngineParamSet(&engine, target, false, std::numeric_limits<double>::quiet_NaN()), DS_PARAM_ERROR);
    double after = -1;
    CHECK_EQ(dsEngineParamGet(&engine, target, false, after), DS_PARAM_READY);
    CHECK(after == before);
  }
}

TEST(ds_fractional_sequence_probability_roundtrips_and_controls_notes) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  const double values[] = {0, 0.5, 50.5, 99.5, 100};
  for (byte index = 0; index < 3; ++index) {
    uint16_t target = DS_TARGET_SEQ_PROBABILITY_1 + index * DS_TARGET_SEQ_STRIDE;
    DsSeqTrack& track = engine.tracks[index].sequence;
    track.rows[0][0] = 1;
    track.cursor.playing = true;
    for (double value : values) {
      CHECK_EQ(dsEngineParamSet(&engine, target, false, value), DS_PARAM_READY);
      double actual = -1;
      CHECK_EQ(dsEngineParamGet(&engine, target, false, actual), DS_PARAM_READY);
      CHECK(actual == value);
      byte threshold = (byte)value;
      CHECK(track.probability == value);
      for (int draw : {1, 50, 51, 100}) {
        track.cursor.activePattern = 0; track.cursor.position = 0; track.cursor.playing = true;
        DsSeqStep step = {};
        CHECK(dsSeqRenderStep(track, engine.harmony, false, draw, NULL, 0, step));
        CHECK_EQ(step.count, draw <= threshold ? 1 : 0);
      }
    }
    CHECK_EQ(dsEngineParamSet(&engine, target, false, 50.5 + index), DS_PARAM_READY);
  }
  DsCoreSettings saved, restored = {};
  byte bytes[DS_CORE_SETTINGS_BYTES];
  CHECK(dsCoreSettingsCapture(engine, saved));
  CHECK(dsCoreSettingsEncode(engine, saved, bytes, sizeof(bytes)));
  CHECK(dsCoreSettingsDecode(engine, restored, bytes, sizeof(bytes)));
  for (byte index = 0; index < 3; ++index) {
    uint16_t target = DS_TARGET_SEQ_PROBABILITY_1 + index * DS_TARGET_SEQ_STRIDE;
    bool found = false;
    for (byte i = 0; i < DS_CORE_SETTINGS_COUNT; ++i) if (dsCoreSettingsTargets[i] == target) {
      CHECK(restored.values[i] == 50.5 + index);
      CHECK_EQ(dsEngineParamSet(&engine, target, false, restored.values[i]), DS_PARAM_READY);
      found = true;
    }
    CHECK(found);
  }
}

static DsEventRead dsProbabilityTestRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

TEST(ds_fractional_sequence_probability_event_actions) {
  linn::reset();
  DsEngine engine; DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsProbabilityTestRead, NULL));
  DsEventRecord event = {};
  event.target = DS_TARGET_SEQ_PROBABILITY_1 + DS_TARGET_SEQ_STRIDE;
  event.operation = DS_PARAM_SET; event.value = 50.5;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  double value = -1;
  CHECK_EQ(dsEngineParamGet(&engine, event.target, false, value), DS_PARAM_READY);
  CHECK(value == 50.5);
  CHECK(engine.tracks[1].sequence.probability == 50.5);
  event.operation = DS_PARAM_INCREMENT; event.value = 0.5;
  CHECK_EQ(dsEngineEventBegin(&adapter, engine, event), DS_EVENT_OP_ACCEPTED);
  progress = DS_EVENT_OP_PENDING;
  for (byte i = 0; i < 16 && progress == DS_EVENT_OP_PENDING; ++i) progress = dsEngineEventPoll(&adapter, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(dsEngineParamGet(&engine, event.target, false, value), DS_PARAM_READY);
  CHECK(value == 51.0);
  CHECK_EQ(engine.tracks[1].sequence.probability, 51);
}

static DsCustomChordStatus dsProbabilityReentrantEdit(void* raw, byte, byte, byte, byte, uint32_t&) {
  DsEngine& engine = *(DsEngine*)raw;
  dsEngineParamSet(&engine, DS_TARGET_SEQ_PROBABILITY_1 + 2 * DS_TARGET_SEQ_STRIDE, false, 50.5);
  return DS_CUSTOM_DEFAULT;
}
TEST(ds_fractional_sequence_probability_reentrant_edit_invalidates_reset) {
  linn::reset();
  DsEngine engine; DsGeneratorSong song; DsGeneratorRandom random;
  DsGeneratorSession session = {}; DsGeneratorEngineGuard guard = {};
  CHECK(dsPrepareResetFixture(engine, song, random, session, guard));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_PROBABILITY_1 + 2 * DS_TARGET_SEQ_STRIDE, false, 50.25), DS_PARAM_READY);
  engine.chordLookup = dsProbabilityReentrantEdit; engine.chordLookupContext = &engine;
  DsPreparedGeneratorReset plan = {};
  CHECK_EQ(dsGeneratorPrepareReset(engine, session, guard, plan, NULL, NULL), DS_PARAM_ERROR);
  CHECK(!plan.ready); CHECK(engine.tracks[2].sequence.probability == 50.5);
}

// TEST-007
TEST(ds_fractional_probability_playback_thresholds_and_invalid_values) {
  linn::reset(); DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  DsSeqTrack& track = engine.tracks[0].sequence; track.rows[0][0] = 1;
  const double inf = std::numeric_limits<double>::infinity();
  for (int boundary = 1; boundary <= 100; ++boundary) {
    double samples[] = {std::nextafter((double)boundary, -inf), (double)boundary, std::nextafter((double)boundary, inf)};
    for (double value : samples) {
      if (value > 100) continue;
      CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_PROBABILITY_1, false, value), DS_PARAM_READY);
      track.cursor.position=0; track.cursor.playing=true; DsSeqStep step={};
      CHECK(dsSeqRenderStep(track, engine.harmony, false, boundary, NULL, 0, step));
      CHECK_EQ(step.count, value >= boundary ? 1 : 0);
    }
  }
  track.cursor.position=0; track.cursor.playing=true;
  const double invalid[] = {-0.5, 100.5, inf, std::numeric_limits<double>::quiet_NaN()};
  for (double value : invalid) {
    track.probability=value; DsSeqCursor before=track.cursor; DsSeqStep step={};
    CHECK(!dsSeqRenderStep(track, engine.harmony, false, 1, NULL, 0, step));
    CHECK(!memcmp(&before,&track.cursor,sizeof(before)));
  }
}

struct DsProbabilityChangingDraw { DsEngine* engine; byte calls; };
static byte dsProbabilityChangingDraw(void* raw, byte maximum) {
  DsProbabilityChangingDraw& state=*(DsProbabilityChangingDraw*)raw; ++state.calls;
  if (state.calls==1) dsEngineParamSet(state.engine, DS_TARGET_SEQ_PROBABILITY_1, false, 0.5);
  return maximum ? 1 : 0;
}
TEST(ds_fractional_probability_draw_edit_affects_current_step) {
  linn::reset(); DsEngine engine; DsTestRandom random={}; CHECK(dsTestEngineInit(engine,random));
  DsProbabilityChangingDraw state={&engine,0}; engine.randomDraw=dsProbabilityChangingDraw; engine.randomContext=&state;
  DsSeqTrack& track=engine.tracks[0].sequence; track.cursor.playing=true; track.rows[0][0]=3; track.poolMode=4;
  CHECK(dsEngineDispatch(&engine,engine.runtime.lattice,DS_LATTICE_SEQ_1,false,0));
  CHECK_EQ(state.calls,1); CHECK(track.probability==0.5);
  linn::drainMidi(); CHECK(host::serialOutput().empty());
}
