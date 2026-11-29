/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

// TEST-002
TEST(ds_stock_codec_header_golden_and_rejection) {
  linn::reset();
  const DsStockSongCounts capacity = {256, 64};
  const DsStockSongCounts counts = {1, 1};
  const byte golden[] = {'L', 'D', 'S', 'Q', 1, 0, 1, 0, 1, 0, 0xfa, 0x07, 0, 0};
  byte header[sizeof(golden)] = {};
  CHECK(dsStockSongEncodeHeader(header, counts, capacity));
  CHECK_EQ(memcmp(header, golden, sizeof(golden)), 0);
  DsStockSongCounts decoded = {};
  CHECK_EQ(dsStockSongDecodeHeader(golden, 2042, capacity, decoded), DS_STOCK_SONG_OK);
  CHECK_EQ(decoded.events, 1);
  CHECK_EQ(decoded.chords, 1);
  const DsStockSongCounts smaller = {1, 0};
  CHECK_EQ(dsStockSongDecodeHeader(golden, 2042, smaller, decoded), DS_STOCK_SONG_INVALID);
  CHECK_EQ(dsStockSongDecodeHeader(golden, 2041, capacity, decoded), DS_STOCK_SONG_INVALID);
  CHECK_EQ(dsStockSongDecodeHeader(golden, 13, capacity, decoded), DS_STOCK_SONG_INVALID);
  memcpy(header, golden, sizeof(header));
  header[4] = 2;
  CHECK_EQ(dsStockSongDecodeHeader(header, 2042, capacity, decoded), DS_STOCK_SONG_UNSUPPORTED);
  CHECK_EQ(decoded.events, 1);
  CHECK_EQ(decoded.chords, 1);
}

TEST(ds_stock_codec_preserves_last_key_payloads) {
  linn::reset();
  DsEventRecord event = {};
  event.target = 0x234;
  event.order = 2;
  event.probability = 75;
  event.value = 0.125;
  event.minimum = -0.5;
  event.maximum = 1.25;
  const byte golden[] = {0xff, 0x3b, 1, 0x34, 2, 0, 2, 75, 0,
    0, 0, 0, 0, 0, 0, 0xc0, 0x3f,
    0, 0, 0, 0, 0, 0, 0xe0, 0xbf,
    0, 0, 0, 0, 0, 0, 0xf4, 0x3f};
  byte encoded[sizeof(golden)] = {};
  CHECK(dsStockSongEncodeEvent(encoded, 15359, event));
  CHECK_EQ(memcmp(encoded, golden, sizeof(golden)), 0);
  uint16_t key = 0;
  DsEventRecord decoded = {};
  CHECK(dsStockSongDecodeEvent(golden, key, decoded));
  CHECK_EQ(key, 15359);
  CHECK_EQ(decoded.value, 0.125);
  CHECK_EQ(decoded.minimum, -0.5);
  memcpy(encoded, golden, sizeof(encoded));
  encoded[2] = 0;
  CHECK(!dsStockSongDecodeEvent(encoded, key, decoded));
  CHECK(!dsStockSongEncodeEvent(encoded, 15360, event));
  CHECK_EQ(key, 15359);

  const byte emptyChord[] = {0x7f, 0x1f, 1, 0, 0, 0};
  byte chord[sizeof(emptyChord)] = {};
  CHECK(dsStockSongEncodeChord(chord, 8063, 1, 0));
  CHECK_EQ(memcmp(chord, emptyChord, sizeof(chord)), 0);
  byte name = 0;
  uint32_t intervals = 0xffffffffu;
  CHECK(dsStockSongDecodeChord(emptyChord, key, name, intervals));
  CHECK_EQ(key, 8063);
  CHECK_EQ(name, 1);
  CHECK_EQ(intervals, 0u);
  CHECK(!dsStockSongEncodeChord(chord, 8063, 0, 0));
  CHECK(!dsStockSongEncodeChord(chord, 8064, 1, 0));
  chord[2] = 0;
  CHECK(!dsStockSongDecodeChord(chord, key, name, intervals));
}

struct DsStoreFake {
  byte bytes[512];
  int remaining;
};
struct DsStoreSource { const byte* bytes; uint32_t size; };

struct DsStockTestOutput {
  byte bytes[2075];
  uint32_t offset;
  uint32_t limit;
  uint16_t calls;
};

static bool dsStockTestWrite(void* raw, uint32_t offset, const byte* bytes, uint16_t size) {
  DsStockTestOutput& output = *(DsStockTestOutput*)raw;
  ++output.calls;
  if (offset != output.offset || !size || size > 64 || offset > output.limit || size > output.limit - offset)
    return false;
  memcpy(output.bytes + offset, bytes, size);
  output.offset += size;
  return true;
}

static bool dsStoreFakeRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsStoreFake& fake = *(DsStoreFake*)raw;
  if (offset > sizeof(fake.bytes) || size > sizeof(fake.bytes) - offset) return false;
  memcpy(out, fake.bytes + offset, size);
  return true;
}
static bool dsStoreFakeWrite(void* raw, uint32_t offset, const byte* input, uint16_t size) {
  DsStoreFake& fake = *(DsStoreFake*)raw;
  if (offset > sizeof(fake.bytes) || size > sizeof(fake.bytes) - offset) return false;
  uint16_t count = fake.remaining < 0 || fake.remaining >= size ? size : fake.remaining;
  memcpy(fake.bytes + offset, input, count);
  if (fake.remaining >= 0) fake.remaining -= count;
  return count == size;
}
static bool dsStoreSourceRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsStoreSource& source = *(DsStoreSource*)raw;
  if (offset > source.size || size > source.size - offset) return false;
  memcpy(out, source.bytes + offset, size);
  return true;
}

static DsStockSongReader dsStockTestRead(DsStoreSource& source, DsEngine& engine,
                                             DsSongSettingsImage& result, DsSongSettingsScratch& scratch) {
  DsStockSongReader reader;
  dsStockSongBeginRead(reader, source.bytes, source.size, {256, 64}, result);
  DsStockSongReadStatus status = reader.status;
  for (int step = 0; step < 64 && status == DS_STOCK_READ_PENDING; ++step)
    status = dsStockSongReadService(reader, engine, scratch);
  return reader;
}

TEST(ds_stock_codec_stream_checks_order_and_checksum) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank virtualBank;
  CHECK(dsVirtualCvBankInit(virtualBank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualBank));
  DsGeneratorSong song = {};
  song.chordAlgorithm = song.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &song;
  engine.generator = &generator;
  DsSongSettingsImage settings = {};
  DsSongSettingsScratch scratch;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 70.5), DS_PARAM_READY);
  engine.tracks[0].sequence.rows[0][0] = 0x105;
  engine.lfos[0].rateMilliHz = 1234;
  CHECK(dsSongSettingsEncodeBlocks(engine, settings, scratch));

  const DsStockSongCounts counts = {2, 1};
  byte bytes[2075] = {};
  CHECK(dsStockSongEncodeHeader(bytes, counts, {256, 64}));
  uint16_t pos = 14;
  const byte* sections[] = {settings.pattern, settings.masks, settings.core, settings.midi, settings.cv,
    settings.generator, settings.lfo, settings.virtualCv, settings.native};
  const uint16_t sizes[] = {DS_PATTERN_BANK_BYTES, DS_MASK_BANK_BYTES, DS_CORE_SETTINGS_BYTES,
    DS_MIDI_HARMONIZER_CONFIG_BYTES, DS_CV_SOURCE_CONFIG_BYTES, DS_GENERATOR_CONFIG_BYTES,
    DS_LFO_CONFIG_BYTES, DS_VIRTUAL_CONFIG_BYTES, DS_NATIVE_SETTINGS_BYTES};
  for (byte i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
    memcpy(bytes + pos, sections[i], sizes[i]);
    pos += sizes[i];
  }
  CHECK_EQ(pos, 1999);
  const uint16_t firstEvent = pos;
  DsEventRecord event = {};
  event.target = DS_TARGET_TONIC;
  event.operation = DS_PARAM_SET;
  event.order = 1;
  event.probability = 100;
  event.value = 5;
  CHECK(dsStockSongEncodeEvent(bytes + pos, 0, event));
  pos += 33;
  const uint16_t lastEvent = pos;
  CHECK(dsStockSongEncodeEvent(bytes + pos, 15359, event));
  pos += 33;
  CHECK(dsStockSongEncodeChord(bytes + pos, 8063, 1, 0));
  pos += 6;
  CHECK_EQ(pos + 4, sizeof(bytes));
  dsStorePut32(bytes + pos, ~dsStoreCrc(0xffffffffu, bytes, pos));

  DsStockTestOutput output = {};
  output.limit = sizeof(bytes);
  DsStockSongWriter writer;
  const DsStockSongCounts capacity = {256, 64};
  dsStockSongBeginWrite(writer, dsStockTestWrite, &output, counts, capacity);
  for (int step = 0; step < 64 && writer.status == DS_STOCK_WRITE_PENDING; ++step)
    dsStockSongWriteService(writer, settings, bytes + firstEvent, bytes + pos - 6);
  CHECK_EQ(writer.status, DS_STOCK_WRITE_DONE);
  CHECK_EQ(output.offset, sizeof(bytes));
  CHECK_EQ(memcmp(output.bytes, bytes, sizeof(bytes)), 0);
  DsStoreSource source = {output.bytes, sizeof(bytes)};
  DsSongSettingsImage decoded = {};
  DsStockSongReader reader = dsStockTestRead(source, engine, decoded, scratch);
  CHECK_EQ(reader.status, DS_STOCK_READ_READY);
  CHECK(decoded.valid);
  CHECK_EQ(memcmp(decoded.core, settings.core, sizeof(decoded.core)), 0);

  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 0), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_DYNAMICS, false, 100), DS_PARAM_READY);
  engine.tracks[0].sequence.rows[0][0] = 0;
  engine.lfos[0].rateMilliHz = 800;
  DsStockSongApply apply = {};
  byte liveEvents[2 * DS_STOCK_EVENT_BYTES] = {};
  byte liveChords[DS_STOCK_CHORD_BYTES] = {};
  DsStockSongRecords live = {liveEvents, liveChords, {}, {2, 1}};
  const DsStockSongReader unverified = {};
  CHECK(!dsStockSongApplyBegin(apply, engine, unverified, live, scratch));
  CHECK_EQ(engine.harmony.tonic, 0);
  engine.runtime.lattice.enabled = true;
  DsStockSongRecords tooSmall = {liveEvents, liveChords, {}, {1, 1}};
  CHECK(!dsStockSongApplyBegin(apply, engine, reader, live, scratch));
  CHECK_EQ(engine.harmony.tonic, 0);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsStockSongApplyBegin(apply, engine, reader, tooSmall, scratch));
  CHECK(dsStockSongApplyBegin(apply, engine, reader, live, scratch));
  for (int step = 0; step < 96 && apply.status != DS_STOCK_APPLY_DONE && apply.status != DS_STOCK_APPLY_INVALID; ++step)
    dsStockSongApplyService(apply, engine, reader, live, scratch);
  CHECK_EQ(apply.status, DS_STOCK_APPLY_DONE);
  CHECK_EQ(engine.harmony.tonic, 2);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], 0x105);
  CHECK_EQ(engine.lfos[0].rateMilliHz, 1234);
  double dynamics = 0;
  CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CHORD_DYNAMICS, false, dynamics), DS_PARAM_READY);
  CHECK_EQ(dynamics, 70.5);
  CHECK_EQ(live.counts.events, 2u);
  CHECK_EQ(live.counts.chords, 1u);
  CHECK_EQ(memcmp(liveEvents, output.bytes + firstEvent, sizeof(liveEvents)), 0);
  CHECK_EQ(memcmp(liveChords, output.bytes + pos - 6, sizeof(liveChords)), 0);
  DsEventRecord restored = {};
  CHECK_EQ(dsStockSongReadEvent(&live, 64, 16, 15, restored), DS_EVENT_READY);
  CHECK_EQ(restored.value, 5.0);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());

  output.offset = 0;
  output.limit = pos;
  dsStockSongBeginWrite(writer, dsStockTestWrite, &output, counts, capacity);
  for (int step = 0; step < 64 && writer.status == DS_STOCK_WRITE_PENDING; ++step)
    dsStockSongWriteService(writer, settings, bytes + firstEvent, bytes + pos - 6);
  CHECK_EQ(writer.status, DS_STOCK_WRITE_IO);
  CHECK_EQ(output.offset, pos);
  const uint16_t calls = output.calls;
  CHECK_EQ(dsStockSongWriteService(writer, settings, bytes + firstEvent, bytes + pos - 6), DS_STOCK_WRITE_IO);
  CHECK_EQ(output.calls, calls);
  dsStockSongBeginWrite(writer, dsStockTestWrite, &output, counts, {1, 1});
  CHECK_EQ(writer.status, DS_STOCK_WRITE_INVALID);
  CHECK_EQ(output.calls, calls);

  const auto tonic = engine.harmony.tonic;

  source.bytes = bytes;
  bytes[pos] ^= 1;
  CHECK_EQ(dsStockTestRead(source, engine, decoded, scratch).status, DS_STOCK_READ_INVALID);
  CHECK(!decoded.valid);
  bytes[lastEvent] = bytes[firstEvent];
  bytes[lastEvent + 1] = bytes[firstEvent + 1];
  dsStorePut32(bytes + pos, ~dsStoreCrc(0xffffffffu, bytes, pos));
  reader = dsStockTestRead(source, engine, decoded, scratch);
  CHECK_EQ(reader.status, DS_STOCK_READ_INVALID);
  CHECK(!decoded.valid);
  CHECK(!dsStockSongApplyBegin(apply, engine, reader, live, scratch));
  CHECK_EQ(engine.harmony.tonic, tonic);
  CHECK_EQ(memcmp(liveEvents, output.bytes + firstEvent, sizeof(liveEvents)), 0);
}
static void dsStoreScanAll(DsSnapshot& store) {
  CHECK(dsSnapshotBeginScan(store));
  for (int i = 0; i < 20 && store.status == DS_SNAPSHOT_SCANNING; ++i) CHECK(dsSnapshotScanService(store));
  CHECK(store.status != DS_SNAPSHOT_SCANNING);
}
static void dsStoreWriteAll(DsSnapshot& store, DsStoreSource& source) {
  CHECK(dsSnapshotBeginWrite(store, source.size, dsStoreSourceRead, &source));
  for (int i = 0; i < 20 && store.status == DS_SNAPSHOT_WRITING; ++i) CHECK(dsSnapshotWriteService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_DONE);
}
static void dsStoreCommitAll(DsSnapshot& store) {
  CHECK(dsSnapshotBeginVerify(store));
  while (store.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(store));
  CHECK(dsSnapshotPublish(store));
}

TEST(ds_store_snapshot_copy_pins_verifies_and_recovers) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  DsStoreDevice left = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, 256};
  DsStoreDevice right = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 256, 256};
  DsSnapshot source, destination;
  CHECK(dsSnapshotInit(source, left));
  CHECK(dsSnapshotInit(destination, right));
  dsStoreScanAll(source);
  dsStoreScanAll(destination);
  byte content[] = {4, 7, 2, 9, 1};
  DsStoreSource data = {content, sizeof(content)};
  dsStoreWriteAll(source, data);
  dsStoreCommitAll(source);
  DsSnapshotCopy copy;
  dsSnapshotCopyInit(copy);
  CHECK(!dsSnapshotCopyBegin(copy, source, source));
  DsStoreDevice overlapping = left;
  overlapping.base = 128;
  DsSnapshot alias;
  CHECK(dsSnapshotInit(alias, overlapping));
  dsStoreScanAll(alias);
  CHECK(!dsSnapshotCopyBegin(copy, source, alias));
  CHECK(dsSnapshotCopyBegin(copy, source, destination));
  CHECK_EQ(source.pins, 1);
  for (int i = 0; i < 30 && copy.status != DS_COPY_PUBLISHING; ++i) dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_PUBLISHING);
  fake.remaining = 0;
  dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_PUBLISHING);
  CHECK(!dsSnapshotCopyCancel(copy));
  CHECK_EQ(source.pins, 1);
  fake.remaining = -1;
  dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_DONE);
  CHECK_EQ(source.pins, 0);
  byte result[sizeof(content)];
  CHECK(dsSnapshotRead(destination, 0, result, sizeof(result)));
  CHECK(!memcmp(content, result, sizeof(content)));

  CHECK(dsSnapshotCopyBegin(copy, source, destination));
  CHECK(dsSnapshotCopyCancel(copy));
  fake.remaining = 0;
  dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_CANCELLING);
  CHECK_EQ(source.pins, 1);
  fake.remaining = -1;
  dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_CANCELLED);
  CHECK_EQ(source.pins, 0);
  fake.bytes[24] ^= 1;
  CHECK(dsSnapshotCopyBegin(copy, source, destination));
  for (int i = 0; i < 40 && copy.status != DS_COPY_FAILED; ++i) dsSnapshotCopyService(copy);
  CHECK_EQ(copy.status, DS_COPY_FAILED);
  CHECK_EQ(source.pins, 0);
  DsSnapshot recovered;
  CHECK(dsSnapshotInit(recovered, right));
  dsStoreScanAll(recovered);
  CHECK(dsSnapshotRead(recovered, 0, result, sizeof(result)));
  CHECK(!memcmp(content, result, sizeof(content)));
}

TEST(ds_store_recovers_old_or_new_snapshot_at_each_write_interruption) {
  linn::reset();
  DsStoreFake initial;
  memset(initial.bytes, 0xff, sizeof(initial.bytes));
  initial.remaining = -1;
  byte first[180], second[180], third[180];
  for (int i = 0; i < 180; ++i) { first[i] = i * 7; second[i] = i * 11 + 3; third[i] = i * 13 + 5; }
  DsStoreSource a = {first, sizeof(first)}, b = {second, sizeof(second)}, c = {third, sizeof(third)};
  DsStoreDevice device = {&initial, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(initial.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_EMPTY);
  dsStoreWriteAll(store, a);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  dsStoreWriteAll(store, b);
  dsStoreCommitAll(store);
  for (int cut = 0; cut <= 206; ++cut) {
    DsStoreFake fake = initial;
    fake.remaining = cut;
    device.context = &fake;
    CHECK(dsSnapshotInit(store, device));
    dsStoreScanAll(store);
    CHECK_EQ(store.status, DS_SNAPSHOT_READY);
    CHECK(dsSnapshotBeginWrite(store, c.size, dsStoreSourceRead, &c));
    for (int i = 0; i < 20 && store.status == DS_SNAPSHOT_WRITING; ++i)
      if (!dsSnapshotWriteService(store)) break;
    if (store.status == DS_SNAPSHOT_DONE) {
      CHECK(dsSnapshotBeginVerify(store));
      while (store.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(store));
      if (store.status == DS_SNAPSHOT_VERIFIED) dsSnapshotPublish(store);
    }
    DsSnapshot recovered;
    CHECK(dsSnapshotInit(recovered, device));
    dsStoreScanAll(recovered);
    CHECK_EQ(recovered.status, DS_SNAPSHOT_READY);
    CHECK_EQ(recovered.latestLength, sizeof(first));
    if (recovered.status == DS_SNAPSHOT_READY && recovered.latestBank < 2) {
      byte selected[180] = {};
      CHECK(dsSnapshotRead(recovered, 0, selected, 64));
      CHECK(dsSnapshotRead(recovered, 64, selected + 64, 64));
      CHECK(dsSnapshotRead(recovered, 128, selected + 128, 52));
      CHECK(!dsSnapshotRead(recovered, 179, selected, 2));
      CHECK(!dsSnapshotRead(recovered, UINT32_MAX, selected, 1));
      CHECK(!memcmp(selected, cut >= 205 ? third : second, sizeof(first)));
    }
  }
}

TEST(ds_store_detects_corruption_and_falls_back_to_valid_snapshot) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte data[] = {1, 2, 3, 4};
  DsStoreSource source = {data, sizeof(data)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  dsStoreWriteAll(store, source);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  data[0] = 8;
  dsStoreWriteAll(store, source);
  dsStoreCommitAll(store);
  fake.bytes[256 + 24] ^= 1;
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_READY);
  CHECK(store.degraded);
  CHECK_EQ(store.latestBank, 0);
  CHECK_EQ(fake.bytes[24], 1);
  fake.bytes[24] ^= 1;
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_CORRUPT);
  CHECK(!dsSnapshotBeginWrite(store, source.size, dsStoreSourceRead, &source));
}

TEST(ds_store_validates_region_size_and_generation_wrap) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  device.size = 47;
  CHECK(!dsSnapshotInit(store, device));
  device.size = sizeof(fake.bytes);
  device.base = UINT32_MAX - 100;
  CHECK(!dsSnapshotInit(store, device));
  device.base = 0;
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotInit(store, store.device));
  CHECK(store.device.read != NULL);
  CHECK(store.device.write != NULL);
  CHECK_EQ(store.bankSize, 256u);
  if (!store.device.read || !store.device.write || !store.bankSize) return;
  dsStoreScanAll(store);
  byte data[] = {42};
  DsStoreSource source = {data, sizeof(data)};
  CHECK(!dsSnapshotBeginWrite(store, 233, dsStoreSourceRead, &source));
  dsStoreWriteAll(store, source);
  dsStoreCommitAll(store);
  dsStorePut32(fake.bytes + 8, UINT32_MAX);
  dsStorePut32(fake.bytes + 20, ~dsStoreCrc(0xffffffffu, fake.bytes + 1, 19));
  dsStoreScanAll(store);
  CHECK_EQ(store.latestGeneration, UINT32_MAX);
  dsStoreWriteAll(store, source);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_READY);
  CHECK_EQ(store.latestGeneration, 0u);
  CHECK_EQ(store.latestBank, 1);
  dsStorePut32(fake.bytes + 8, 0);
  dsStorePut32(fake.bytes + 20, ~dsStoreCrc(0xffffffffu, fake.bytes + 1, 19));
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_CORRUPT);
}

TEST(ds_store_retries_partial_write_without_advancing_cursor) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte data[100];
  for (int i = 0; i < 100; ++i) data[i] = i + 1;
  DsStoreSource source = {data, sizeof(data)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  CHECK(dsSnapshotBeginWrite(store, source.size, dsStoreSourceRead, &source));
  CHECK(dsSnapshotWriteService(store));
  fake.remaining = 17;
  CHECK(!dsSnapshotWriteService(store));
  CHECK_EQ(store.cursor, 0u);
  fake.remaining = -1;
  for (int i = 0; i < 20 && store.status == DS_SNAPSHOT_WRITING; ++i) CHECK(dsSnapshotWriteService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_DONE);
  CHECK(store.source == NULL);
  CHECK(store.sourceContext == NULL);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  CHECK_EQ(store.status, DS_SNAPSHOT_READY);
  byte result[64] = {};
  CHECK(dsSnapshotRead(store, 0, result, sizeof(result)));
  CHECK(!memcmp(result, data, sizeof(result)));
  CHECK(dsSnapshotRead(store, 64, result, 36));
  CHECK(!memcmp(result, data + 64, 36));
}

TEST(ds_store_abort_releases_source_ownership) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte data[] = {1, 2, 3};
  DsStoreSource source = {data, sizeof(data)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  CHECK(dsSnapshotBeginWrite(store, source.size, dsStoreSourceRead, &source));
  CHECK(dsSnapshotWriteService(store));
  CHECK(dsSnapshotAbort(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_EMPTY);
  CHECK(store.source == NULL);
  CHECK(store.sourceContext == NULL);
}

TEST(ds_store_recovers_published_bank_until_verified_candidate_is_committed) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte first[] = {1, 2, 3}, second[] = {4, 5, 6};
  DsStoreSource a = {first, sizeof(first)}, b = {second, sizeof(second)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  dsStoreWriteAll(store, a);
  dsStoreCommitAll(store);
  CHECK(dsSnapshotBeginWrite(store, b.size, dsStoreSourceRead, &b));
  for (int stage = 0; stage < 12; ++stage) {
    if (store.status == DS_SNAPSHOT_WRITING) CHECK(dsSnapshotWriteService(store));
    else if (store.status == DS_SNAPSHOT_DONE) CHECK(dsSnapshotBeginVerify(store));
    else if (store.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(store));
    DsSnapshot recovered;
    CHECK(dsSnapshotInit(recovered, device));
    dsStoreScanAll(recovered);
    CHECK_EQ(recovered.status, DS_SNAPSHOT_READY);
    byte result[3] = {};
    CHECK(dsSnapshotRead(recovered, 0, result, sizeof(result)));
    CHECK(!memcmp(result, first, sizeof(first)));
    if (store.status == DS_SNAPSHOT_VERIFIED) break;
  }
  CHECK_EQ(store.status, DS_SNAPSHOT_VERIFIED);
  store.pins = 1;
  CHECK(!dsSnapshotPublish(store));
  CHECK_EQ(fake.bytes[store.bank * store.bankSize], 0);
  store.pins = 0;
  CHECK(dsSnapshotPublish(store));
  DsSnapshot recovered;
  CHECK(dsSnapshotInit(recovered, device));
  dsStoreScanAll(recovered);
  byte result[3] = {};
  CHECK(dsSnapshotRead(recovered, 0, result, sizeof(result)));
  CHECK(!memcmp(result, second, sizeof(second)));
}

TEST(ds_store_verifies_candidate_before_publication) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte first[] = {1, 2, 3, 4};
  byte second[] = {5, 6, 7, 8};
  DsStoreSource a = {first, sizeof(first)}, b = {second, sizeof(second)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  dsStoreWriteAll(store, a);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  dsStoreWriteAll(store, b);
  fake.bytes[256 + 24] ^= 1;
  CHECK(dsSnapshotBeginVerify(store));
  while (store.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_READY);
  CHECK(store.degraded);
  CHECK_EQ(store.latestBank, 0);
  byte output[4] = {};
  CHECK(dsSnapshotRead(store, 0, output, sizeof(output)));
  CHECK(!memcmp(output, first, sizeof(output)));
  CHECK(!dsSnapshotPublish(store));
  dsStoreWriteAll(store, b);
  fake.bytes[256 + 8] ^= 1;
  dsStorePut32(fake.bytes + 256 + 20, ~dsStoreCrc(0xffffffffu, fake.bytes + 256 + 1, 19));
  CHECK(dsSnapshotBeginVerify(store));
  CHECK(dsSnapshotVerifyService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_READY);
  CHECK_EQ(store.latestBank, 0);
}

struct DsStorePatchSource { DsSnapshot* snapshot; uint32_t position; byte value; };
static bool dsStorePatchRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsStorePatchSource& patch = *(DsStorePatchSource*)raw;
  if (!dsSnapshotRead(*patch.snapshot, offset, output, length)) return false;
  if (patch.position >= offset && patch.position - offset < length) output[patch.position - offset] = patch.value;
  return true;
}

TEST(ds_store_saves_patch_while_reading_previous_snapshot) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  byte data[100];
  for (int i = 0; i < 100; ++i) data[i] = i;
  DsStoreSource source = {data, sizeof(data)};
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  dsStoreScanAll(store);
  dsStoreWriteAll(store, source);
  dsStoreCommitAll(store);
  dsStoreScanAll(store);
  DsStorePatchSource patch = {&store, 70, 222};
  CHECK(dsSnapshotBeginWrite(store, sizeof(data), dsStorePatchRead, &patch));
  for (int i = 0; i < 20 && store.status == DS_SNAPSHOT_WRITING; ++i) CHECK(dsSnapshotWriteService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_DONE);
  byte result[36] = {};
  CHECK(dsSnapshotRead(store, 64, result, sizeof(result)));
  CHECK_EQ(result[6], 70);
  CHECK(dsSnapshotBeginVerify(store));
  while (store.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(store));
  CHECK_EQ(store.status, DS_SNAPSHOT_VERIFIED);
  CHECK(dsSnapshotPublish(store));
  CHECK(dsSnapshotRead(store, 64, result, sizeof(result)));
  CHECK_EQ(result[6], 222);
}

TEST(ds_snapshot_recovery_verifies_named_bank_before_becoming_readable) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, 0, sizeof(fake.bytes)};
  DsSnapshot committed;
  CHECK(dsSnapshotInit(committed, device));
  dsStoreScanAll(committed);
  byte data[] = {3, 5, 7};
  DsStoreSource source = {data, sizeof(data)};
  dsStoreWriteAll(committed, source);
  dsStoreCommitAll(committed);
  DsSnapshot unscanned;
  CHECK(dsSnapshotInit(unscanned, device));
  CHECK(dsSnapshotBeginRecover(unscanned, committed.latestBank, committed.latestGeneration,
                                committed.latestLength, committed.latestCrc));
  CHECK(!dsSnapshotReadable(unscanned));
  CHECK(dsSnapshotCancelSelect(unscanned));
  CHECK_EQ(unscanned.status, DS_SNAPSHOT_IDLE);
  fake.bytes[24] ^= 1;
  CHECK(dsSnapshotBeginRecover(unscanned, committed.latestBank, committed.latestGeneration,
                                committed.latestLength, committed.latestCrc));
  DsSnapshotSelectResult result = DS_SNAPSHOT_SELECT_PENDING;
  for (byte i = 0; i < 8 && result == DS_SNAPSHOT_SELECT_PENDING; ++i) result = dsSnapshotSelectService(unscanned);
  CHECK_EQ(result, DS_SNAPSHOT_SELECT_MISMATCH);
  CHECK_EQ(unscanned.status, DS_SNAPSHOT_CORRUPT);
  CHECK(!dsSnapshotReadable(unscanned));
}
