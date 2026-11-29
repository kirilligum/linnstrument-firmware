/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_generator_event_follows_track_selection_without_retargeting_pending_work) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsGeneratorEvent event;
  DsGeneratorSession session;
  dsGeneratorEventInitState(event);
  CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 20, 3, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 20, 3, false), DS_PANEL_IGNORED);
  CHECK_EQ(engine.selectedTrack, 1);
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_GENERATE;
  record.operation = DS_EVENT_INVOKE;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(session.original.selectedTrack, 1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 21, 3, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 21, 3, false), DS_PANEL_IGNORED);
  CHECK_EQ(engine.selectedTrack, 2);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10000 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK(engine.tracks[1].sequence.rows[0][0] != 0);
  CHECK_EQ(engine.tracks[2].sequence.rows[0][0], 0);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 7, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 7, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.selectedTrack, 0);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(session.original.selectedTrack, 0);
  ops.cancel(ops.context);
  CHECK(dsEngineEventUnbindGenerator(adapter));
}

TEST(ds_generator_event_uses_live_song_and_algorithm_controls) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  double value = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CHORD_ALGORITHM, false, value), DS_PARAM_ERROR);
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsGeneratorEvent event;
  DsGeneratorSession session;
  dsGeneratorEventInitState(event);
  CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_ALGORITHM, false, 3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_ALGORITHM, false, 10), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 12), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DIVISION_1, false, 10), DS_PARAM_READY);
  engine.chord.steps[0][0] = 4;
  engine.tracks[0].sequence.rows[0][0] = 16;
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_SEQ_GENERATE;
  record.operation = DS_EVENT_INVOKE;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(session.original.tonic, 12);
  CHECK_EQ(session.original.chordRows[0], 4);
  CHECK_EQ(session.original.sequence.rows[0], 16);
  CHECK_EQ(session.original.sequence.division, 10);
  CHECK_EQ(session.original.chordAlgorithm, 3);
  CHECK_EQ(session.original.sequenceAlgorithm, 10);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_ALGORITHM, false, 2), DS_PARAM_BUSY);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10000 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(progress, DS_EVENT_OP_DONE);
  CHECK_EQ(song.sequenceAlgorithm, 10);
  CHECK(dsEngineEventUnbindGenerator(adapter));
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_SEQ_ALGORITHM, false, value), DS_PARAM_ERROR);
}

TEST(ds_engine_generator_events_map_upstream_actions) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_generators.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned cases = 0;
  while (std::fgets(line, sizeof(line), file)) {
    unsigned target, position;
    char called[32], positionType[16];
    int fields = std::sscanf(line, "%u,%31[^,],%15[^,],%u", &target, called, positionType, &position);
    CHECK_EQ(fields, 4);
    if (fields != 4) continue;
    DsGeneratorScope scope = std::strcmp(called, "chord_lite") == 0 ? DS_GEN_CHORD_LITE :
      std::strcmp(called, "sequence") == 0 ? DS_GEN_SEQUENCE : DS_GEN_FULL;
    CHECK(std::strcmp(positionType, "number") == 0);
    CHECK_EQ(position, 0u);
    DsEngine engine;
    DsGeneratorSong song;
    DsGeneratorRandom random;
    CHECK(dsGenEngineSetup(engine, song, random));
    engine.tracks[0].sequence.cursor.position = 5;
    engine.tracks[0].sequence.cursor.queuedPattern = 1;
    engine.tracks[1].sequence.cursor.position = 6;
    DsRegistryEventTest source = {};
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
    DsGeneratorEvent event;
    DsGeneratorSession session;
    dsGeneratorEventInitState(event);
    CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
    DsEventAsyncOps ops = dsEngineEventOperations(adapter);
    DsEventRecord record = {};
    record.target = target;
    record.operation = DS_EVENT_INVOKE;
    CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
    CHECK_EQ(session.scope, scope);
    CHECK(!dsEngineEventUnbindGenerator(adapter));
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (int i = 0; i < 10000 && progress == DS_EVENT_OP_PENDING; ++i)
      progress = ops.poll(ops.context, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
    CHECK(dsGeneratorSongEqual(song, session.staged));
    CHECK_EQ(engine.tracks[0].sequence.cursor.position, 0);
    CHECK_EQ(engine.tracks[0].sequence.cursor.queuedPattern, 1);
    CHECK_EQ(engine.tracks[1].sequence.cursor.position, 6);
    CHECK_EQ(engine.chord.steps[0][0], song.chordRows[0]);
    CHECK_EQ(engine.tracks[0].sequence.rows[0][0], song.sequence.rows[0]);
    CHECK(dsEngineEventUnbindGenerator(adapter));
    CHECK(!event.bound);
    ++cases;
  }
  std::fclose(file);
  CHECK_EQ(cases, 3u);
}

TEST(ds_engine_generator_event_cancel_and_conflict_are_safe) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSong original = song;
  engine.tracks[0].sequence.cursor.position = 5;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsGeneratorEvent event;
  DsGeneratorSession session;
  dsGeneratorEventInitState(event);
  CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  CHECK(!dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_GENERATE;
  record.operation = DS_EVENT_INVOKE;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_BUSY);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  ops.cancel(ops.context);
  CHECK_EQ(session.status, DS_GEN_CANCELLED);
  CHECK(dsGeneratorSongEqual(song, original));
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 5);
  CHECK_EQ(engine.chord.steps[0][0], 0);
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
  engine.chord.steps[0][0] = 7;
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10000 && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(progress, DS_EVENT_OP_ERROR);
  CHECK_EQ(engine.chord.steps[0][0], 7);
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 5);
  CHECK(dsGeneratorSongEqual(song, original));
  CHECK(dsEngineEventUnbindGenerator(adapter));
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_FAILED);
}

TEST(ds_engine_generator_event_runs_through_async_lanes) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  engine.tracks[0].sequence.cursor.position = 7;
  DsRegistryEventTest source = {};
  source.count = 1;
  source.records[0].target = DS_TARGET_SEQ_GENERATE;
  source.records[0].operation = DS_EVENT_INVOKE;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsGeneratorEvent event;
  DsGeneratorSession session;
  dsGeneratorEventInitState(event);
  CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  DsEventAsyncTask task;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEngineEventOperations(adapter), 1, 1, 1));
  for (int i = 0; i < 10000 && task.status == DS_EVENT_ASYNC_RUNNING; ++i)
    dsEventAsyncService(task, engine, 1);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(engine.tracks[0].sequence.cursor.position, 0);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], song.sequence.rows[0]);
  CHECK_EQ(session.scope, DS_GEN_SEQUENCE);
  CHECK(song.sequence.rows[0] != 0);
  engine.tracks[0].sequence.cursor.playing = true;
  CHECK(dsEngineDispatch(&engine, engine.runtime.lattice, DS_LATTICE_SEQ_1, false, 0));
  linn::drainMidi();
  CHECK(!host::serialOutput().empty());
}

static DsCustomChordStatus dsGeneratorEventLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  return *(bool*)raw ? DS_CUSTOM_BUSY : DS_CUSTOM_DEFAULT;
}

TEST(ds_engine_generator_event_retries_busy_apply_without_replay) {
  linn::reset();
  DsEngine engine;
  DsGeneratorSong song;
  DsGeneratorRandom random;
  CHECK(dsGenEngineSetup(engine, song, random));
  DsGeneratorSong original = song;
  bool busy = true;
  engine.chord.hasCurrentChord = true;
  engine.chordLookup = dsGeneratorEventLookup;
  engine.chordLookupContext = &busy;
  DsRegistryEventTest source = {};
  DsEngineEventAdapter adapter;
  dsEngineEventAdapterInitState(adapter);
  CHECK(dsEngineEventAdapterInit(adapter, engine, dsRegistryEventRead, &source));
  DsGeneratorEvent event;
  DsGeneratorSession session;
  dsGeneratorEventInitState(event);
  CHECK(dsEngineEventBindGenerator(adapter, event, song, session, 4096, 32));
  DsEventAsyncOps ops = dsEngineEventOperations(adapter);
  DsEventRecord record = {};
  record.target = DS_TARGET_GENERATE;
  record.operation = DS_EVENT_INVOKE;
  CHECK_EQ(ops.begin(ops.context, engine, record), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 10000 && session.status != DS_GEN_DONE && progress == DS_EVENT_OP_PENDING; ++i)
    progress = ops.poll(ops.context, engine);
  CHECK_EQ(session.status, DS_GEN_DONE);
  CHECK_EQ(progress, DS_EVENT_OP_PENDING);
  uint32_t state = random.state;
  for (byte i = 0; i < 3; ++i) {
    CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_PENDING);
    CHECK_EQ(random.state, state);
    CHECK(dsGeneratorSongEqual(song, original));
    CHECK_EQ(engine.harmony.scale, original.scale);
  }
  busy = false;
  CHECK_EQ(ops.poll(ops.context, engine), DS_EVENT_OP_DONE);
  CHECK_EQ(random.state, state);
  CHECK_EQ(engine.harmony.scale, song.scale);
}
