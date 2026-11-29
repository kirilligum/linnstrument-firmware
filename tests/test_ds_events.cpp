/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

// TEST-003
TEST(ds_stock_edit_full_pool_replace_delete_and_last_key) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  byte events[256 * 33] = {};
  byte chords[64 * 6] = {};
  DsStockSongRecords song = {events, chords, {}, {256, 64}};
  DsEventRecord value = {};
  value.target = DS_TARGET_TONIC;
  value.operation = DS_PARAM_SET;
  value.order = 1;
  value.probability = 100;
  for (int row = 255; row >= 0; --row) {
    uint16_t key = 2 * row + 1;
    value.value = row % 13;
    CHECK_EQ(dsStockSongEditEvent(song, engine, key / 240 + 1, key % 240 / 15 + 1, key % 15 + 1, &value),
      DS_STOCK_EDIT_CHANGED);
  }
  CHECK_EQ(song.counts.events, 256);
  for (uint16_t row = 0; row < 256; ++row) {
    const byte* bytes = events + row * 33;
    CHECK_EQ((uint16_t)(bytes[0] | bytes[1] << 8), 2 * row + 1);
  }
  DsEventRecord saved = {};
  value.value = 12;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 1, 1, 2, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongReadEvent(&song, 1, 1, 2, saved), DS_EVENT_READY);
  CHECK_EQ(saved.value, 12.0);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 1, 1, 2, &value), DS_STOCK_EDIT_UNCHANGED);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 64, 16, 15, &value), DS_STOCK_EDIT_FULL);
  CHECK_EQ(dsStockSongReadEvent(&song, 64, 16, 15, saved), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 1, 1, 2, NULL), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongReadEvent(&song, 64, 16, 15, saved), DS_EVENT_READY);
  CHECK_EQ(saved.value, 12.0);
  CHECK_EQ(dsStockSongReadEvent(&song, 1, 1, 2, saved), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongReadEvent(&song, 64, 16, 16, saved), DS_EVENT_CORRUPT);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 1, 1, 1, &value), DS_STOCK_EDIT_FULL);
  CHECK_EQ(song.counts.events, 256);
  value.value = 13;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 64, 16, 15, &value), DS_STOCK_EDIT_INVALID);
  CHECK_EQ(dsStockSongReadEvent(&song, 64, 16, 15, saved), DS_EVENT_READY);
  CHECK_EQ(saved.value, 12.0);

  for (byte key = 0; key < 64; ++key)
    CHECK_EQ(dsStockSongEditChord(song, 1, 0, key / 16 + 1, key % 16, 2, key), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.chords, 64);
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 1, 0, 1, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 3, 14, 15, 1, 0), DS_STOCK_EDIT_FULL);
  CHECK_EQ(dsStockSongEditChord(song, 1, 0, 1, 0, 0, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(song, 9, 3, 14, 15, 1, 0), DS_STOCK_EDIT_CHANGED);
  byte name = 0;
  uint32_t intervals = 0xffffffffu;
  CHECK_EQ(dsStockSongReadChord(song, 9, 3, 14, 15, name, intervals), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 1);
  CHECK_EQ(intervals, 0u);
  CHECK_EQ(dsStockSongReadChord(song, 1, 0, 1, 0, name, intervals), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsStockSongEditChord(song, 9, 3, 14, 15, 0, 1), DS_STOCK_EDIT_INVALID);
  CHECK_EQ(song.counts.chords, 64);
}

TEST(ds_stock_edit_event_batch_preserves_order_and_rejects_overflow) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  byte events[7 * DS_STOCK_EVENT_BYTES] = {};
  DsStockSongRecords song = {events, NULL, {}, {7, 0}};
  const byte slots[][3] = {{1, 1, 1}, {2, 1, 1}, {2, 6, 6}, {2, 16, 15}, {3, 1, 1}, {64, 16, 15}};
  DsEventRecord value = {};
  value.target = DS_TARGET_TONIC;
  value.operation = DS_PARAM_SET;
  value.order = 1;
  value.probability = 100;
  value.value = -2;
  for (const auto& address : slots)
    CHECK_EQ(dsStockSongEditEvent(song, engine, address[0], address[1], address[2], &value), DS_STOCK_EDIT_CHANGED);

  byte original[sizeof(events)];
  memcpy(original, events, sizeof(events));
  byte mask[30] = {};
  mask[0] = 7;
  mask[29] = 0x80;
  value.value = 4;
  CHECK_EQ(dsStockSongEditEventBatch(song, engine, 2, mask, &value), DS_STOCK_EDIT_FULL);
  CHECK_EQ(song.counts.events, 6);
  CHECK_EQ(memcmp(original, events, sizeof(events)), 0);

  mask[0] = 3;
  CHECK_EQ(dsStockSongEditEventBatch(song, engine, 2, mask, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.events, 7);
  DsEventRecord read = {};
  CHECK_EQ(dsStockSongReadEvent(&song, 2, 1, 2, read), DS_EVENT_READY);
  CHECK_EQ(read.value, 4.0);
  for (const auto& address : slots) {
    CHECK_EQ(dsStockSongReadEvent(&song, address[0], address[1], address[2], read), DS_EVENT_READY);
    CHECK_EQ(read.value, address[0] == 2 && address[1] != 6 ? 4.0 : -2.0);
  }
  memset(mask, 0xff, sizeof(mask));
  CHECK_EQ(dsStockSongEditEventBatch(song, engine, 2, mask, NULL), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.events, 3);
  for (const auto& address : slots) {
    CHECK_EQ(dsStockSongReadEvent(&song, address[0], address[1], address[2], read),
             address[0] == 2 ? DS_EVENT_ABSENT : DS_EVENT_READY);
  }
}

TEST(ds_stock_edit_segment_copy_relocates_source_and_rejects_overflow) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  byte events[4 * 33] = {};
  DsStockSongRecords song = {events, NULL, {}, {4, 0}};
  DsEventRecord value = {};
  value.target = DS_TARGET_TONIC;
  value.operation = DS_PARAM_SET;
  value.order = 1;
  value.probability = 100;
  value.value = 3;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 1, 1, 3, &value), DS_STOCK_EDIT_CHANGED);
  value.value = -12;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 2, 1, 1, &value), DS_STOCK_EDIT_CHANGED);
  value.value = 12;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 2, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
  value.value = 4;
  CHECK_EQ(dsStockSongEditEvent(song, engine, 3, 1, 4, &value), DS_STOCK_EDIT_CHANGED);
  byte before[sizeof(events)];
  memcpy(before, events, sizeof(events));
  CHECK_EQ(dsStockSongCopySegment(song, 2, 1), DS_STOCK_EDIT_FULL);
  CHECK_EQ(song.counts.events, 4);
  CHECK_EQ(memcmp(before, events, sizeof(events)), 0);
  CHECK_EQ(dsStockSongCopySegment(song, 2, 2), DS_STOCK_EDIT_UNCHANGED);
  CHECK_EQ(dsStockSongCopySegment(song, 0, 2), DS_STOCK_EDIT_INVALID);
  CHECK_EQ(dsStockSongEditEvent(song, engine, 3, 1, 4, NULL), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongCopySegment(song, 2, 1), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.events, 4);
  DsEventRecord saved = {};
  for (byte segment = 1; segment <= 2; ++segment) {
    CHECK_EQ(dsStockSongReadEvent(&song, segment, 1, 1, saved), DS_EVENT_READY);
    CHECK_EQ(saved.value, -12.0);
    CHECK_EQ(dsStockSongReadEvent(&song, segment, 16, 15, saved), DS_EVENT_READY);
    CHECK_EQ(saved.value, 12.0);
  }
  CHECK_EQ(dsStockSongReadEvent(&song, 1, 1, 3, saved), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongCopySegment(song, 3, 2), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.events, 2);
  CHECK_EQ(dsStockSongReadEvent(&song, 2, 16, 15, saved), DS_EVENT_ABSENT);
  CHECK_EQ(dsStockSongCopySegment(song, 1, 64), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(song.counts.events, 4);
  CHECK_EQ(dsStockSongReadEvent(&song, 64, 16, 15, saved), DS_EVENT_READY);
  CHECK_EQ(saved.value, 12.0);
}

struct DsEventTestSource {
  DsEventRecord records[15];
  bool present[15];
  byte failLane;
  byte draws;
  byte applied;
  uint16_t targets[15];
};

static DsEventRead dsEventTestRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& record) {
  DsEventTestSource& source = *(DsEventTestSource*)raw;
  if (segment != 64 || step != 16 || lane == source.failLane) return DS_EVENT_BUSY;
  if (!source.present[lane - 1]) return DS_EVENT_ABSENT;
  record = source.records[lane - 1];
  return DS_EVENT_READY;
}

static bool dsEventTestApply(void* raw, DsEngine&, const DsEventRecord& record) {
  DsEventTestSource& source = *(DsEventTestSource*)raw;
  source.targets[source.applied++] = record.target;
  return true;
}

static byte dsEventTestRandom(void* raw, byte maximum) {
  DsEventTestSource& source = *(DsEventTestSource*)raw;
  ++source.draws;
  return maximum;
}

TEST(ds_events_lane_order_and_probability_draws) {
  linn::reset();
  DsEngine engine = {};
  DsEventTestSource source = {};
  for (byte i = 0; i < 15; ++i) {
    source.present[i] = true;
    source.records[i].target = i + 1;
    source.records[i].order = 2;
    source.records[i].probability = 100;
  }
  source.records[1].probability = 0;
  source.records[3].order = 1;
  DsEventRunner runner = {dsEventTestRead, dsEventTestApply, dsEventTestRandom, &source};
  CHECK(dsEventRunStep(&runner, engine, 64, 16, 2));
  CHECK_EQ(source.applied, 13);
  CHECK_EQ(source.draws, 1);
  CHECK_EQ(source.targets[0], 1);
  CHECK_EQ(source.targets[1], 3);
  CHECK_EQ(source.targets[12], 15);
  CHECK(dsEventRunStep(&runner, engine, 64, 16, 1));
  CHECK_EQ(source.applied, 14);
  CHECK_EQ(source.targets[13], 4);
  CHECK_EQ(source.draws, 1);
}

TEST(ds_events_busy_read_does_not_apply_prefix) {
  linn::reset();
  DsEngine engine = {};
  DsEventTestSource source = {};
  source.present[0] = true;
  source.records[0].order = 1;
  source.records[0].probability = 100;
  source.failLane = 15;
  DsEventRunner runner = {dsEventTestRead, dsEventTestApply, dsEventTestRandom, &source};
  CHECK(!dsEventRunStep(&runner, engine, 64, 16, 1));
  CHECK_EQ(source.applied, 0);
  CHECK_EQ(source.draws, 0);
}

static DsEventRead dsEventIntegrationRead(void*, byte segment, byte step, byte lane, DsEventRecord& record) {
  if (segment != 1 || step != 1 || lane != 15) return DS_EVENT_ABSENT;
  record = {};
  record.target = 1;
  record.order = 1;
  record.probability = 100;
  record.value = 4;
  return DS_EVENT_READY;
}

static bool dsEventIntegrationApply(void* raw, DsEngine& engine, const DsEventRecord& record) {
  ++*(int*)raw;
  if (record.target != 1 || record.value != 4) return false;
  return dsSprocketQueueDivision(engine.runtime.lattice.parts[DS_LATTICE_CHORD], 4);
}

static byte dsEventIntegrationRandom(void*, byte) { return 1; }

TEST(ds_events_engine_pre_action_changes_next_chord_division) {
  linn::reset();
  DsEngine engine;
  const uint16_t divisions[] = {1, 12, 48, 24, 2, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsEngineInit(engine, 0, 120, divisions, swings, dsEventIntegrationRandom, NULL));
  int applied = 0;
  DsEventRunner runner = {dsEventIntegrationRead, dsEventIntegrationApply, dsEventIntegrationRandom, &applied};
  CHECK(dsEngineSetArranger(engine, true, dsEventRunStep, &runner));
  CHECK(dsEngineService(engine, 10417, 1, 8));
  CHECK_EQ(applied, 1);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CHORD].division, 4);
  CHECK_EQ(engine.chord.position, 1);
}
