/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsEventTrace { byte count; byte segments[8]; byte steps[8]; byte orders[8]; };
static byte dsArrangerRandom(void*, byte) { return 1; }
static bool dsArrangerTrace(void* raw, DsEngine& engine, byte segment, byte step, byte order) {
  DsEventTrace& trace = *(DsEventTrace*)raw;
  if (trace.count >= 8) return false;
  trace.segments[trace.count] = segment;
  trace.steps[trace.count] = step;
  trace.orders[trace.count++] = order;
  if (segment == 1 && step == 1 && order == 1) {
    return dsSprocketQueueDivision(engine.runtime.lattice.parts[DS_LATTICE_CHORD], 4);
  }
  if (order == 2) return engine.chord.position == step;
  return true;
}

TEST(ds_arranger_engine_event_order_and_one_shot) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1, 12, 48, 24, 2, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsArrangerRandom, NULL));
  engine.arranger.raw[1] = 2;
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  engine.chord.lengths[0] = 1;
  engine.chord.lengths[1] = 1;
  engine.chord.steps[0][0] = 1;
  engine.chord.steps[1][0] = 5;
  engine.chord.duration = 1;
  DsEventTrace trace = {};
  CHECK(!dsEngineSetArranger(engine, true, NULL, NULL));
  CHECK(dsEngineSetArranger(engine, true, dsArrangerTrace, &trace));
  CHECK(dsEngineService(engine, 10417, 1, 16));
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.chord.activePattern, 0);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].division, 4);
  CHECK(dsEngineService(engine, 52084, 4, 16));
  CHECK_EQ(engine.arranger.position, 2);
  CHECK_EQ(engine.chord.activePattern, 1);
  CHECK_EQ(engine.harmony.degree, 5);
  CHECK(dsEngineService(engine, 93750, 4, 16));
  CHECK(engine.arrangementEnded);
  CHECK(engine.runtime.notes.panic);
  CHECK(!engine.runtime.fault);
  CHECK_EQ(trace.count, 4);
  const byte expectedSegment[] = {1, 1, 2, 2};
  const byte expectedOrder[] = {1, 2, 1, 2};
  for (byte i = 0; i < trace.count && i < 4; ++i) {
    CHECK_EQ(trace.segments[i], expectedSegment[i]);
    CHECK_EQ(trace.steps[i], 1);
    CHECK_EQ(trace.orders[i], expectedOrder[i]);
  }
}

TEST(ds_arranger_engine_previews_shortened_arrangement_without_mutation) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1, 12, 48, 24, 2, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsArrangerRandom, NULL));
  engine.chord.lengths[0] = 1;
  engine.chord.position = 1;
  engine.arranger.position = 3;
  engine.arranger.queued = 2;
  engine.arranger.loop = true;
  byte segment = 0, step = 0, pattern = 0;
  boolean boundary = false;
  CHECK_EQ(dsEngineArrangerTarget(engine, segment, step, pattern, boundary), DS_ARRANGER_STEP);
  CHECK(boundary);
  CHECK_EQ(segment, 1);
  CHECK_EQ(step, 1);
  CHECK_EQ(pattern, 1);
  CHECK_EQ(engine.arranger.position, 3);
  CHECK_EQ(engine.arranger.queued, 2);
  CHECK_EQ(dsArrangerAdvance(engine.arranger, pattern), DS_ARRANGER_STEP);
  CHECK_EQ(engine.arranger.position, 1);
  CHECK_EQ(engine.arranger.queued, 0);
}

TEST(ds_arranger_engine_one_shot_resets_arrangement_on_both_dispatchers) {
  for (byte asynchronous = 0; asynchronous < 2; ++asynchronous) {
    linn::reset();
    DsEngine engine;
    const uint16_t divisions[] = {1, 12, 48, 24, 2, 12, 24, 24, 24, 2};
    const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
    CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsArrangerRandom, NULL));
    DsEventTrace trace = {};
    CHECK(dsEngineSetArranger(engine, true, dsArrangerTrace, &trace));
    engine.arranger.raw[0] = 2;
    CHECK(dsArrangerRebuild(engine.arranger, 1));
    engine.arranger.position = 3;
    engine.arranger.queued = 2;
    engine.chord.activePattern = 0;
    engine.chord.position = engine.chord.lengths[0];
    engine.chord.queuedPattern = 2;
    DsLattice& lattice = engine.runtime.lattice;
    if (asynchronous) {
      DsAsyncEngine task = {};
      task.engine = &engine;
      CHECK_EQ(dsAsyncEngineDispatch(&task, lattice, DS_LATTICE_CHORD, false, 0, false), DS_LATTICE_ASYNC_READY);
    }
    else CHECK(dsEngineDispatch(&engine, lattice, DS_LATTICE_CHORD, false, 0));
    CHECK(engine.arrangementEnded);
    CHECK(engine.runtime.notes.panic);
    CHECK_EQ(engine.arranger.position, 0);
    CHECK_EQ(engine.arranger.queued, 0);
    CHECK_EQ(engine.chord.activePattern, 1);
    CHECK_EQ(engine.chord.position, 0);
    CHECK_EQ(engine.chord.queuedPattern, 255);
  }
}
