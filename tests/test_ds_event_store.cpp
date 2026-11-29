/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static uint64_t dsEventStoreTestBits(const double& value) {
  uint64_t bits;
  memcpy(&bits, &value, sizeof(bits));
  return bits;
}
static void dsEventStoreTestSetBits(double& value, uint64_t bits) { memcpy(&value, &bits, sizeof(bits)); }

TEST(ds_event_store_codec_preserves_binary64_and_detects_invalid_records) {
  linn::reset();
  DsEventRecord event = {};
  event.target = 0x8123;
  event.order = 2;
  event.probability = 100;
  event.flags = 0xe7;
  dsEventStoreTestSetBits(event.value, UINT64_C(0x4330000000000001));
  dsEventStoreTestSetBits(event.minimum, UINT64_C(0x8000000000000000));
  dsEventStoreTestSetBits(event.maximum, UINT64_C(0x7ff8000000004321));
  byte encoded[DS_EVENT_STORE_RECORD_SIZE];
  for (byte op = 0; op <= DS_EVENT_INVOKE; ++op) {
    event.operation = op;
    CHECK(dsEventStoreEncode(&event, encoded, sizeof(encoded)));
    CHECK_EQ(encoded[0], 1);
    CHECK_EQ(encoded[1], 0x23);
    CHECK_EQ(encoded[2], 0x81);
    CHECK_EQ(encoded[7], 1);
    CHECK_EQ(encoded[14], 0x43);
    DsEventRecord decoded = {};
    CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), decoded), DS_EVENT_READY);
    CHECK_EQ(decoded.target, event.target);
    CHECK_EQ(decoded.operation, op);
    CHECK_EQ(decoded.order, 2);
    CHECK_EQ(decoded.flags, event.flags);
    CHECK_EQ(dsEventStoreTestBits(decoded.value), dsEventStoreTestBits(event.value));
    CHECK_EQ(dsEventStoreTestBits(decoded.minimum), dsEventStoreTestBits(event.minimum));
    CHECK_EQ(dsEventStoreTestBits(decoded.maximum), dsEventStoreTestBits(event.maximum));
  }
  DsEventRecord unchanged = event;
  CHECK(dsEventStoreEncode(NULL, encoded, sizeof(encoded)));
  CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), unchanged), DS_EVENT_ABSENT);
  CHECK_EQ(unchanged.target, event.target);
  encoded[30] = 1;
  CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), unchanged), DS_EVENT_CORRUPT);
  CHECK_EQ(unchanged.target, event.target);
  CHECK(dsEventStoreEncode(&event, encoded, sizeof(encoded)));
  encoded[4] = 0;
  CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), unchanged), DS_EVENT_CORRUPT);
  CHECK_EQ(unchanged.target, event.target);
  memset(encoded, 0xa5, sizeof(encoded));
  event.probability = 101;
  CHECK(!dsEventStoreEncode(&event, encoded, sizeof(encoded)));
  for (byte i = 0; i < sizeof(encoded); ++i) CHECK_EQ(encoded[i], 0xa5);
  CHECK(!dsEventStoreEncode(NULL, encoded, sizeof(encoded) - 1));
}

const uint32_t DS_TEST_SNAPSHOT_STORE_BYTES = 2u * 1024u * 1024u;
struct DsEventStoreTestDevice {
  std::vector<byte> data;
  bool blocked, ambiguousCommit, failWrite;
  unsigned accesses, writes;
  uint16_t maxWrite;
};
static bool dsEventStoreTestRead(void* raw, uint32_t address, byte* output, uint16_t length) {
  DsEventStoreTestDevice& device = *(DsEventStoreTestDevice*)raw;
  ++device.accesses;
  if (device.blocked || address > device.data.size() || length > device.data.size() - address) return false;
  memcpy(output, device.data.data() + address, length);
  return true;
}
static bool dsEventStoreTestWrite(void* raw, uint32_t address, const byte* input, uint16_t length) {
  DsEventStoreTestDevice& device = *(DsEventStoreTestDevice*)raw;
  if (device.blocked || address > device.data.size() || length > device.data.size() - address) return false;
  ++device.writes;
  device.maxWrite = max(device.maxWrite, length);
  if (device.failWrite) {
    memcpy(device.data.data() + address, input, length / 2);
    return false;
  }
  memcpy(device.data.data() + address, input, length);
  if (device.ambiguousCommit && length == 1 && input[0] == 0xa5) {
    device.ambiguousCommit = false;
    return false;
  }
  return true;
}
static DsStoreDevice dsEventStoreTestBacking(DsEventStoreTestDevice& device) {
  return {&device, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)device.data.size()};
}
static bool dsEventStoreNorErase(void* raw, uint32_t address) {
  DsEventStoreTestDevice& device = *(DsEventStoreTestDevice*)raw;
  if (device.blocked || (address & 4095u) || address > device.data.size() ||
      4096u > device.data.size() - address) return false;
  memset(device.data.data() + address, 0xff, 4096);
  return true;
}
static bool dsEventStoreNorProgram(void* raw, uint32_t address, const byte* input, uint8_t length) {
  DsEventStoreTestDevice& device = *(DsEventStoreTestDevice*)raw;
  if (device.blocked || address > device.data.size() || length > device.data.size() - address ||
      (address & 255u) + length > 256u) return false;
  for (byte i = 0; i < length; ++i) device.data[address + i] &= input[i];
  return true;
}
static bool dsEventStoreNorPoll(void* raw, bool& ready) {
  DsEventStoreTestDevice& device = *(DsEventStoreTestDevice*)raw;
  if (device.blocked) return false;
  ready = true;
  return true;
}
static bool dsEventStoreTestSource(void* raw, uint32_t address, byte* output, uint16_t length) {
  std::vector<byte>& source = *(std::vector<byte>*)raw;
  if (address > source.size() || length > source.size() - address) return false;
  memcpy(output, source.data() + address, length);
  return true;
}
struct DsTestSwapSource { DsSnapshot* snapshot; };
static bool dsTestSwapSegmentsRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsTestSwapSource& source = *(DsTestSwapSource*)raw;
  const uint32_t segmentBytes = 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  if (!source.snapshot || offset > DS_EVENT_STORE_BYTES || length > DS_EVENT_STORE_BYTES - offset) return false;
  while (length) {
    uint32_t segment = offset / segmentBytes;
    uint32_t within = offset % segmentBytes;
    uint16_t count = segmentBytes - within < length ? segmentBytes - within : length;
    uint32_t physical = segment == 0 ? 1 : segment == 1 ? 0 : segment;
    if (!dsSnapshotRead(*source.snapshot, physical * segmentBytes + within, output, count)) return false;
    offset += count;
    output += count;
    length -= count;
  }
  return true;
}

static bool dsEventStoreTestSave(DsSnapshot& store, std::vector<byte>& source) {
  if (!dsSnapshotBeginWrite(store, source.size(), dsEventStoreTestSource, &source)) return false;
  while (store.status == DS_SNAPSHOT_WRITING) if (!dsSnapshotWriteService(store)) return false;
  if (!dsSnapshotBeginVerify(store)) return false;
  while (store.status == DS_SNAPSHOT_VERIFYING) if (!dsSnapshotVerifyService(store)) return false;
  if (!dsSnapshotPublish(store)) return false;
  return store.status == DS_SNAPSHOT_READY;
}

TEST(ds_slot_save_owns_snapshot_and_targets_selected_slot) {
  linn::reset();
  DsEventStoreTestDevice source = {std::vector<byte>((DS_SONG_SOURCE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice sourceDevice = {&source, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)source.data.size()};
  DsSnapshot song;
  CHECK(dsSnapshotInit(song, sourceDevice));
  CHECK(dsSnapshotBeginScan(song));
  while (song.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(song));
  std::vector<byte> payload(DS_SONG_SOURCE_BYTES);
  for (uint32_t i = 0; i < payload.size(); ++i) payload[i] = (i * 17u + i / 251u) & 255u;
  CHECK(dsEventStoreTestSave(song, payload));
  DsEventStoreTestDevice flash = {std::vector<byte>(DS_NOR_LIBRARY_BYTES, 0xff), false};
  DsStoreDevice device = {&flash, dsEventStoreTestRead, NULL, 0, (uint32_t)flash.data.size()};
  DsNorIo io = {&flash, dsEventStoreTestRead, dsEventStoreNorErase, dsEventStoreNorProgram, dsEventStoreNorPoll};
  DsSlotSaveTask task;
  dsSlotSaveInit(task);
  CHECK(!dsSlotSaveBegin(task, song, device, io, 16));
  CHECK_EQ(song.pins, 0);
  CHECK(dsSlotSaveBegin(task, song, device, io, 15));
  CHECK_EQ(song.pins, 1);
  CHECK(dsSlotSaveCancel(task));
  CHECK_EQ(task.status, DS_SLOT_SAVE_CANCELLED);
  CHECK_EQ(song.pins, 0);
  dsSlotSaveInit(task);
  CHECK(dsSlotSaveBegin(task, song, device, io, 15));
  for (int i = 0; i < 150000 && task.status != DS_SLOT_SAVE_DONE && task.status != DS_SLOT_SAVE_FAILED; ++i) {
    if (task.archive.write.commitAttempted) CHECK(!dsSlotSaveCancel(task));
    dsSlotSaveService(task);
  }
  CHECK_EQ(task.status, DS_SLOT_SAVE_DONE);
  CHECK_EQ(song.pins, 0);
  uint32_t base = 15u * DS_NOR_SONG_SLOT_BYTES;
  CHECK_EQ(flash.data[base], 0xa5);
  CHECK(!memcmp(flash.data.data() + base + DS_NOR_HEADER_BYTES, payload.data(), payload.size()));
  CHECK_EQ(flash.data[base - 1], 0xff);
  CHECK_EQ(flash.data[base + DS_NOR_SONG_SLOT_BYTES / 2], 0xff);
  DsStoreDevice selected;
  CHECK(dsNorSongSlot(device, 15, selected));
  DsNorScan recovered;
  CHECK(dsNorScanInit(recovered, selected));
  CHECK(dsNorScanBegin(recovered));
  while (recovered.status == DS_NOR_SCAN_SCANNING) CHECK(dsNorScanService(recovered));
  CHECK_EQ(recovered.status, DS_NOR_SCAN_READY);
  CHECK_EQ(recovered.latest.payloadCrc, song.latestCrc);
  dsSlotSaveInit(task);
  CHECK(dsSlotSaveBegin(task, song, device, io, 15));
  for (int i = 0; i < 20000 && task.status == DS_SLOT_SAVE_SCANNING; ++i) dsSlotSaveService(task);
  CHECK_EQ(task.status, DS_SLOT_SAVE_WRITING);
  dsSlotSaveService(task);
  CHECK(dsSlotSaveCancel(task));
  for (int i = 0; i < 10 && task.status == DS_SLOT_SAVE_WRITING; ++i) dsSlotSaveService(task);
  CHECK_EQ(task.status, DS_SLOT_SAVE_CANCELLED);
  CHECK_EQ(song.pins, 0);
  CHECK(dsNorScanBegin(recovered));
  while (recovered.status == DS_NOR_SCAN_SCANNING) CHECK(dsNorScanService(recovered));
  CHECK_EQ(recovered.status, DS_NOR_SCAN_READY);
  CHECK_EQ(recovered.latest.payloadCrc, song.latestCrc);
  CHECK_EQ(recovered.latest.generation, 0u);
}

TEST(ds_mask_bank_snapshot_roundtrip_preserves_all_scales_and_preset_order) {
  linn::reset();
  DsTestRandom random = {};
  DsEngine source;
  CHECK(dsTestEngineInit(source, random));
  for (byte scale = 1; scale <= 9; ++scale) for (byte mask = 1; mask <= 8; ++mask)
    CHECK(dsEngineSetScaleMask(source, scale, mask, ((scale * 137u + mask * 31u) & 0x0fff)));
  CHECK(dsEngineSetMaskPreset(source, 1, 2, 20));
  std::vector<byte> bytes(DS_MASK_BANK_BYTES);
  CHECK(dsMaskBankEncode(source, bytes.data(), bytes.size()));
  CHECK(!memcmp(bytes.data(), "DSK1", 4));
  CHECK(!dsMaskBankEncode(source, bytes.data(), bytes.size() - 1));
  CHECK(!dsMaskBankEncode(source, (byte*)&source, DS_MASK_BANK_BYTES));
  DsEventStoreTestDevice fake = {std::vector<byte>((bytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, bytes));
  std::vector<byte> loaded(DS_MASK_BANK_BYTES);
  for (uint16_t offset = 0; offset < loaded.size(); offset += 64) {
    uint16_t count = loaded.size() - offset;
    if (count > 64) count = 64;
    CHECK(dsSnapshotRead(snapshot, offset, loaded.data() + offset, count));
  }
  DsEngine restored;
  DsTestRandom second = {};
  CHECK(dsTestEngineInit(restored, second));
  CHECK_EQ(dsEngineParamSet(&restored, DS_TARGET_SCALE, false, 3), DS_PARAM_READY);
  CHECK(dsMaskBankDecode(restored, loaded.data(), loaded.size()));
  for (byte scale = 0; scale < 9; ++scale) for (byte mask = 0; mask < 8; ++mask) {
    CHECK_EQ(restored.scaleMasks[scale][mask], source.scaleMasks[scale][mask]);
    CHECK_EQ(restored.scaleMaskPresets[scale][mask], source.scaleMaskPresets[scale][mask]);
  }
  CHECK_EQ(restored.harmony.masks[7], source.scaleMasks[2][7]);
  CHECK_EQ(dsEngineParamSet(&restored, DS_TARGET_SCALE, false, 1), DS_PARAM_READY);
  int32_t note = -1;
  CHECK(dsMapNote(restored.harmony, 12, 4, 0, note));
  CHECK_EQ(note, 2);
  std::vector<byte> before(DS_MASK_BANK_BYTES), after(DS_MASK_BANK_BYTES);
  CHECK(dsMaskBankEncode(restored, before.data(), before.size()));
  loaded[0] ^= 1;
  CHECK(!dsMaskBankDecode(restored, loaded.data(), loaded.size()));
  loaded[0] ^= 1;
  loaded[5] |= 0x80;
  CHECK(!dsMaskBankDecode(restored, loaded.data(), loaded.size()));
  loaded[5] &= 0x7f;
  loaded[4 + 3 + 2] = 47;
  CHECK(!dsMaskBankDecode(restored, loaded.data(), loaded.size()));
  loaded[4 + 3 + 2] = 19;
  CHECK(!dsMaskBankDecode(restored, loaded.data(), loaded.size()));
  CHECK(!dsMaskBankDecode(restored, loaded.data(), loaded.size() - 1));
  CHECK(!dsMaskBankDecode(restored, (const byte*)&restored, DS_MASK_BANK_BYTES));
  CHECK(dsMaskBankEncode(restored, after.data(), after.size()));
  CHECK(before == after);
  restored.harmony.masks[0] ^= 1;
  CHECK(!dsMaskBankEncode(restored, after.data(), after.size()));
}

TEST(ds_mask_transfer_retries_and_loads_only_verified_complete_bank) {
  linn::reset();
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsEngineSetMaskPreset(engine, 1, 2, 20));
  DsEventStoreTestDevice fake = {std::vector<byte>((DS_MASK_BANK_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  DsMaskBankTransfer task;
  dsMaskTransferInit(task);
  CHECK(dsMaskTransferBeginSave(task, snapshot, engine));
  CHECK(dsEngineSetScaleMask(engine, 1, 2, 0x001)); // Save uses the captured state.
  fake.blocked = true;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_WRITING);
  fake.blocked = false;
  snapshot.pins = 1;
  for (int i = 0; i < 30 && task.status != DS_MASK_TRANSFER_PUBLISHING; ++i) dsMaskTransferService(task);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_PUBLISHING);
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_PUBLISHING);
  CHECK(!task.commitAttempted);
  snapshot.pins = 0;
  fake.ambiguousCommit = true;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_PUBLISHING);
  CHECK(task.commitAttempted);
  CHECK(!dsMaskTransferCancel(task));
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_DONE);
  CHECK(dsMaskTransferBeginLoad(task, snapshot, engine));
  CHECK_EQ(snapshot.pins, 1);
  fake.blocked = true;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_READING);
  CHECK_EQ(task.cursor, 0);
  fake.blocked = false;
  engine.runtime.lattice.pulsing = true;
  for (int i = 0; i < 10 && task.status != DS_MASK_TRANSFER_WAITING; ++i) dsMaskTransferService(task);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_WAITING);
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_WAITING);
  CHECK_EQ(engine.harmony.masks[1], 1);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_DONE);
  CHECK_EQ(snapshot.pins, 0);
  CHECK_EQ(engine.harmony.maskPresets[1], 20);
  int32_t note = -1;
  CHECK(dsMapNote(engine.harmony, 12, 4, 0, note));
  CHECK_EQ(note, 2);
  CHECK(dsMaskTransferBeginLoad(task, snapshot, engine));
  CHECK(dsMaskTransferCancel(task));
  CHECK_EQ(snapshot.pins, 0);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_CANCELLED);
  CHECK(dsEngineSetScaleMask(engine, 1, 2, 0x001));
  CHECK(dsMaskTransferBeginLoad(task, snapshot, engine));
  uint32_t address = snapshot.latestBank * snapshot.bankSize + 24 + 7;
  fake.data[address] ^= 1;
  for (int i = 0; i < 10 && task.status == DS_MASK_TRANSFER_READING; ++i) dsMaskTransferService(task);
  CHECK_EQ(task.status, DS_MASK_TRANSFER_FAILED);
  CHECK_EQ(snapshot.pins, 0);
  CHECK_EQ(engine.harmony.masks[1], 1);
  fake.data[address] ^= 1;
  CHECK(dsMaskTransferBeginSave(task, snapshot, engine));
  CHECK(dsMaskTransferCancel(task));
  fake.blocked = true;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_CANCELLING);
  fake.blocked = false;
  CHECK_EQ(dsMaskTransferService(task), DS_MASK_TRANSFER_CANCELLED);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
}

TEST(ds_mapped_event_reader_shifts_segments_without_copying_records) {
  linn::reset();
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  CHECK(dsEventSegmentMapValid(map));
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  for (byte segment = 0; segment < 64; ++segment) {
    DsEventRecord event = {};
    event.target = segment + 1;
    event.order = 1;
    event.probability = 100;
    CHECK(dsEventStoreEncode(&event, source.data() + (uint32_t)segment * 16 * 15 * DS_EVENT_STORE_RECORD_SIZE,
                             DS_EVENT_STORE_RECORD_SIZE));
  }
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  CHECK(dsEventSegmentMapShift(map, map, 2, 2));
  CHECK(dsEventSegmentMapShift(map, map, 64, -1));
  CHECK(dsEventSegmentMapValid(map));
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, store, 0, map));
  map.segment[0] = 255; // The bound phase owns a copy of the map.
  for (byte i = 0; i < 64; ++i) {
    DsEventRecord event = {};
    DsEventRead result = dsMappedEventReaderRead(&reader, i + 1, 1, 1, event);
    if (i == 1 || i == 2 || i == 63) CHECK_EQ(result, DS_EVENT_ABSENT);
    else {
      CHECK_EQ(result, DS_EVENT_READY);
      CHECK_EQ(event.target, i == 0 ? 1 : i == 62 ? 62 : i - 1);
    }
  }
  DsEventRecord event = {};
  CHECK_EQ(dsMappedEventReaderRead(&reader, 0, 1, 1, event), DS_EVENT_CORRUPT);
  byte oldBank = store.latestBank;
  store.latestBank = 1 - oldBank;
  CHECK_EQ(dsMappedEventReaderRead(&reader, 2, 1, 1, event), DS_EVENT_CORRUPT);
  store.latestBank = oldBank;
  CHECK(dsMappedEventReaderUnbind(reader));
  CHECK_EQ(dsMappedEventReaderRead(&reader, 2, 1, 1, event), DS_EVENT_CORRUPT);
  dsEventSegmentMapIdentity(map);
  map.segment[1] = map.segment[0];
  CHECK(!dsEventSegmentMapValid(map));
  CHECK(!dsMappedEventReaderBind(reader, store, 0, map));
  DsEventSegmentMap unchanged = map;
  CHECK(!dsEventSegmentMapShift(map, map, 1, 1));
  CHECK(!memcmp(&map, &unchanged, sizeof(map)));
  dsEventSegmentMapIdentity(map);
  unchanged = map;
  CHECK(!dsEventSegmentMapShift(map, map, 0, 1));
  CHECK(!memcmp(&map, &unchanged, sizeof(map)));
}

TEST(ds_mapped_manifest_recovers_atomic_shift_and_rejects_wrong_backing) {
  linn::reset();
  std::vector<byte> backingSource(DS_EVENT_STORE_BYTES, 0);
  DsEventStoreTestDevice backingFake = {std::vector<byte>((backingSource.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite,
                                 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, backingSource));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  byte arranger[64] = {};
  arranger[0] = 1;
  arranger[1] = 4;
  DsMappedManifest original;
  CHECK(dsMappedManifestCreate(original, reader, arranger));
  std::vector<byte> oldBytes(DS_MAPPED_MANIFEST_BYTES), newBytes(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(original, oldBytes.data(), oldBytes.size()));
  DsMappedManifest shifted = original;
  CHECK(dsEventSegmentMapShift(original.map, shifted.map, 2, 1));
  shifted.arranger[1] = 0;
  shifted.arranger[2] = 4;
  CHECK(dsMappedManifestEncode(shifted, newBytes.data(), newBytes.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((DS_MAPPED_MANIFEST_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite,
                              0, (uint32_t)metaFake.data.size()};
  DsSnapshot meta;
  CHECK(dsSnapshotInit(meta, metaDevice));
  CHECK(dsSnapshotBeginScan(meta));
  while (meta.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(meta));
  CHECK(dsEventStoreTestSave(meta, oldBytes));
  std::vector<byte> initial = metaFake.data;
  for (int cut = 0; cut < 16; ++cut) {
    metaFake.data = initial;
    CHECK(dsSnapshotInit(meta, metaDevice));
    CHECK(dsSnapshotBeginScan(meta));
    while (meta.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(meta));
    CHECK(dsSnapshotBeginWrite(meta, newBytes.size(), dsEventStoreTestSource, &newBytes));
    for (int i = 0; i < cut; ++i) {
      if (meta.status == DS_SNAPSHOT_WRITING) CHECK(dsSnapshotWriteService(meta));
      else if (meta.status == DS_SNAPSHOT_DONE) CHECK(dsSnapshotBeginVerify(meta));
      else if (meta.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(meta));
      else if (meta.status == DS_SNAPSHOT_VERIFIED) CHECK(dsSnapshotPublish(meta));
    }
    DsSnapshot recovered;
    CHECK(dsSnapshotInit(recovered, metaDevice));
    CHECK(dsSnapshotBeginScan(recovered));
    while (recovered.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recovered));
    CHECK_EQ(recovered.status, DS_SNAPSHOT_READY);
    byte bytes[DS_MAPPED_MANIFEST_BYTES];
    CHECK(dsSnapshotRead(recovered, 0, bytes, 64));
    CHECK(dsSnapshotRead(recovered, 64, bytes + 64, 64));
    CHECK(dsSnapshotRead(recovered, 128, bytes + 128, 32));
    CHECK(!memcmp(bytes, oldBytes.data(), sizeof(bytes)) || !memcmp(bytes, newBytes.data(), sizeof(bytes)));
    DsMappedManifest decoded;
    CHECK(dsMappedManifestDecode(decoded, bytes, sizeof(bytes), backing));
    uint32_t crc = backing.latestCrc;
    backing.latestCrc ^= 1;
    CHECK(!dsMappedManifestDecode(decoded, bytes, sizeof(bytes), backing));
    backing.latestCrc = crc;
    uint32_t generation = backing.latestGeneration;
    backing.latestGeneration++;
    CHECK(!dsMappedManifestDecode(decoded, bytes, sizeof(bytes), backing));
    backing.latestGeneration = generation;
    bytes[29] = 1;
    CHECK(!dsMappedManifestDecode(decoded, bytes, sizeof(bytes), backing));
  }
  CHECK(dsMappedEventReaderUnbind(reader));
  uint32_t originalCrc = backing.latestCrc;
  DsSnapshot reopened;
  CHECK(dsSnapshotInit(reopened, backingDevice));
  CHECK(dsSnapshotBeginScan(reopened));
  while (reopened.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(reopened));
  CHECK_EQ(reopened.latestCrc, originalCrc);
  CHECK(dsMappedManifestMatches(original, reopened));
  backingSource[0] = 1;
  CHECK(dsEventStoreTestSave(reopened, backingSource));
  CHECK(reopened.latestCrc != originalCrc);
  uint32_t newCrc = reopened.latestCrc;
  DsSnapshot rescanned;
  CHECK(dsSnapshotInit(rescanned, backingDevice));
  CHECK(dsSnapshotBeginScan(rescanned));
  while (rescanned.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(rescanned));
  CHECK_EQ(rescanned.latestCrc, newCrc);
  CHECK(!dsMappedManifestMatches(original, rescanned));
}

TEST(ds_mapped_recovery_selects_the_manifest_backing_after_interrupted_update) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord oldEvent = {};
  oldEvent.target = 9; oldEvent.order = 1; oldEvent.probability = 100;
  CHECK(dsEventStoreEncode(&oldEvent, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, device));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  byte arranger[64] = {1};
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, reader, arranger));
  CHECK(dsMappedEventReaderUnbind(reader));
  byte encoded[DS_MAPPED_MANIFEST_BYTES];
  CHECK(dsMappedManifestEncode(manifest, encoded, sizeof(encoded)));
  DsEventRecord newEvent = oldEvent;
  newEvent.target = 10;
  CHECK(dsEventStoreEncode(&newEvent, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreTestSave(backing, source));
  DsSnapshot reopened;
  CHECK(dsSnapshotInit(reopened, device));
  CHECK(dsSnapshotBeginScan(reopened));
  while (reopened.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(reopened));
  CHECK(reopened.latestBank != manifest.bank);
  DsMappedManifest parsed;
  CHECK(!dsMappedManifestDecode(parsed, encoded, sizeof(encoded), reopened));
  CHECK(dsMappedManifestInspect(parsed, encoded, sizeof(encoded)));
  CHECK(dsMappedEventReaderBind(reader, reopened, 0, map));
  CHECK(!dsMappedManifestBeginSelect(parsed, reopened));
  CHECK(dsMappedEventReaderUnbind(reader));
  DsMappedManifest wrong = parsed;
  wrong.backingBase++;
  CHECK(!dsMappedManifestBeginSelect(wrong, reopened));
  wrong = parsed;
  wrong.generation++;
  byte selectedBefore = reopened.latestBank;
  CHECK(dsMappedManifestBeginSelect(wrong, reopened));
  CHECK_EQ(dsSnapshotSelectService(reopened), DS_SNAPSHOT_SELECT_MISMATCH);
  CHECK_EQ(reopened.latestBank, selectedBefore);
  CHECK(dsMappedManifestBeginSelect(parsed, reopened));
  fake.blocked = true;
  CHECK_EQ(dsSnapshotSelectService(reopened), DS_SNAPSHOT_SELECT_IO_WAIT);
  CHECK_EQ(reopened.status, DS_SNAPSHOT_SELECTING);
  CHECK(!dsMappedEventReaderBind(reader, reopened, 0, map));
  CHECK(dsSnapshotCancelSelect(reopened));
  fake.blocked = false;
  CHECK(dsMappedManifestBeginSelect(parsed, reopened));
  DsSnapshotSelectResult result = DS_SNAPSHOT_SELECT_PENDING;
  for (int i = 0; i < 8000 && result == DS_SNAPSHOT_SELECT_PENDING; ++i) result = dsSnapshotSelectService(reopened);
  CHECK_EQ(result, DS_SNAPSHOT_SELECT_DONE);
  CHECK_EQ(reopened.latestBank, parsed.bank);
  CHECK(dsMappedManifestDecode(parsed, encoded, sizeof(encoded), reopened));
  CHECK(dsMappedEventReaderBind(reader, reopened, 0, parsed.map));
  DsEventRecord observed = {};
  CHECK_EQ(dsMappedEventReaderRead(&reader, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, oldEvent.target);
  CHECK(dsMappedEventReaderUnbind(reader));
  CHECK(dsSnapshotBeginScan(reopened));
  while (reopened.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(reopened));
  byte newestBank = reopened.latestBank;
  uint32_t newestGeneration = reopened.latestGeneration;
  fake.data[parsed.bank * reopened.bankSize + 24] ^= 1;
  CHECK(dsMappedManifestBeginSelect(parsed, reopened));
  result = DS_SNAPSHOT_SELECT_PENDING;
  for (int i = 0; i < 8000 && result == DS_SNAPSHOT_SELECT_PENDING; ++i) result = dsSnapshotSelectService(reopened);
  CHECK_EQ(result, DS_SNAPSHOT_SELECT_MISMATCH);
  CHECK_EQ(reopened.status, DS_SNAPSHOT_READY);
  CHECK_EQ(reopened.latestBank, newestBank);
  CHECK_EQ(reopened.latestGeneration, newestGeneration);
  CHECK(dsMappedEventReaderBind(reader, reopened, 0, map));
  CHECK_EQ(dsMappedEventReaderRead(&reader, 1, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, newEvent.target);
  CHECK(dsMappedEventReaderUnbind(reader));
}

TEST(ds_mapped_event_edit_clears_reused_segment_without_leaking_old_events) {
  linn::reset();
  const uint32_t offset = 7;
  const uint32_t segmentBytes = 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  std::vector<byte> source(offset + DS_EVENT_STORE_BYTES + 1, 0);
  source[0] = 0x35;
  source.back() = 0x7a;
  DsEventRecord stale = {};
  stale.target = 1; stale.order = 1; stale.probability = 100;
  for (uint32_t slot = 0; slot < 240; ++slot)
    CHECK(dsEventStoreEncode(&stale, source.data() + offset + 63u * segmentBytes + slot * DS_EVENT_STORE_RECORD_SIZE,
                             DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&stale, source.data() + offset + 62u * segmentBytes, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, store, offset));
  DsEventEdit edit;
  dsEventEditInit(edit);
  DsEventRecord replacement = stale;
  replacement.target = 42;
  CHECK(!dsEventEditMappedBegin(edit, store, offset, 64, 16, 15, &replacement, true));
  CHECK(dsEventEditMappedBegin(edit, store, offset, 63, 16, 15, &replacement, true));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  DsEventRecord observed = {};
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 1);
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_WAITING);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, store, offset));
  for (int step = 1; step <= 16; ++step) for (int lane = 1; lane <= 15; ++lane) {
    DsEventRead result = dsEventSnapshotRead(&reader, 64, step, lane, observed);
    CHECK_EQ(result, step == 16 && lane == 15 ? DS_EVENT_READY : DS_EVENT_ABSENT);
    if (result == DS_EVENT_READY) CHECK_EQ(observed.target, 42);
  }
  CHECK_EQ(dsEventSnapshotRead(&reader, 63, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 1);
  CHECK(dsEventSnapshotUnbind(reader));
  byte sentinel = 0;
  CHECK(dsSnapshotRead(store, 0, &sentinel, 1));
  CHECK_EQ(sentinel, 0x35);
  CHECK(dsSnapshotRead(store, source.size() - 1, &sentinel, 1));
  CHECK_EQ(sentinel, 0x7a);
}

TEST(ds_mapped_shift_publishes_atomically_and_preserves_active_readers) {
  linn::reset();
  std::vector<byte> eventBytes(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 42;
  event.order = 1;
  event.probability = 100;
  CHECK(dsEventStoreEncode(&event, eventBytes.data() + 240 * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((eventBytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, eventBytes));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  engine.arranger.raw[0] = 1;
  engine.arranger.raw[1] = 2;
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  DsMappedManifest current;
  CHECK(dsMappedManifestCreate(current, reader, engine.arranger.raw));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(current, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((DS_MAPPED_MANIFEST_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsMappedShift task;
  dsMappedShiftInit(task);
  CHECK(dsMappedShiftBegin(task, engine, metadata, backing, current, 2, 1));
  CHECK_EQ(backing.pins, 2);
  metaFake.blocked = true;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_CHECKING);
  metaFake.blocked = false;
  ++metadata.pins;
  int calls = 0;
  while (task.status != DS_MAPPED_SHIFT_WAITING && calls++ < 30) dsMappedShiftService(task);
  CHECK_EQ(task.status, DS_MAPPED_SHIFT_WAITING);
  CHECK(calls < 30);
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_WAITING);
  CHECK_EQ(engine.arranger.raw[1], 2);
  DsEventRecord observed = {};
  CHECK_EQ(dsMappedEventReaderRead(&reader, 2, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 42);
  --metadata.pins;
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_WAITING);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(backing.pins, 1);
  CHECK_EQ(engine.arranger.raw[1], 0);
  CHECK_EQ(engine.arranger.raw[2], 2);
  CHECK_EQ(dsMappedEventReaderRead(&reader, 2, 1, 1, observed), DS_EVENT_READY);
  CHECK(dsMappedEventReaderUnbind(reader));
  CHECK(dsMappedEventReaderBind(reader, backing, 0, current.map));
  CHECK_EQ(dsMappedEventReaderRead(&reader, 2, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(dsMappedEventReaderRead(&reader, 3, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 42);
  byte saved[DS_MAPPED_MANIFEST_BYTES];
  CHECK(dsSnapshotRead(metadata, 0, saved, 64));
  CHECK(dsSnapshotRead(metadata, 64, saved + 64, 64));
  CHECK(dsSnapshotRead(metadata, 128, saved + 128, 32));
  DsMappedManifest recovered;
  CHECK(dsMappedManifestDecode(recovered, saved, sizeof(saved), backing));
  CHECK(dsMappedShiftSame(current, recovered));
  CHECK(dsMappedShiftBegin(task, engine, metadata, backing, current, 2, -1));
  calls = 0;
  while (task.status != DS_MAPPED_SHIFT_WAITING && calls++ < 30) dsMappedShiftService(task);
  CHECK_EQ(task.status, DS_MAPPED_SHIFT_WAITING);
  engine.arranger.raw[3] = 3;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_CONFLICT_CANCELLING);
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_CONFLICT);
  CHECK_EQ(current.arranger[1], 0);
  CHECK_EQ(metadata.status, DS_SNAPSHOT_READY);
  engine.arranger.raw[3] = 0;
  CHECK(dsMappedShiftBegin(task, engine, metadata, backing, current, 2, -1));
  for (int i = 0; i < 5; ++i) dsMappedShiftService(task);
  CHECK(dsMappedShiftCancel(task));
  metaFake.blocked = true;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_CANCELLING);
  metaFake.blocked = false;
  CHECK_EQ(dsMappedShiftService(task), DS_MAPPED_SHIFT_CANCELLED);
  CHECK_EQ(metadata.status, DS_SNAPSHOT_READY);
  CHECK_EQ(backing.pins, 1);
  CHECK(!dsMappedShiftBegin(task, engine, backing, backing, current, 2, 1));
  byte first = current.map.segment[0];
  current.map.segment[0] = current.map.segment[3];
  current.map.segment[3] = first;
  CHECK(dsMappedShiftBegin(task, engine, metadata, backing, current, 2, 1));
  for (int i = 0; i < 3 && task.status == DS_MAPPED_SHIFT_CHECKING; ++i) dsMappedShiftService(task);
  CHECK_EQ(task.status, DS_MAPPED_SHIFT_CONFLICT);
  CHECK_EQ(metadata.status, DS_SNAPSHOT_READY);
  CHECK_EQ(backing.pins, 1);
  CHECK(dsMappedEventReaderUnbind(reader));
}

TEST(ds_chord_snapshot_covers_all_addresses_and_preserves_metadata) {
  linn::reset();
  const uint32_t offset = 9;
  std::vector<byte> source(offset + DS_CHORD_STORE_BYTES + 7, 0);
  bool encodedAll = true;
  for (uint32_t i = 0; i < DS_CHORD_STORE_SLOTS; ++i) {
    byte name = i % 35;
    uint32_t mask = name ? (i * 7919u) & 0xffffffu : 0;
    if (!dsChordStoreEncode(name, mask, source.data() + offset + i * 4, 4)) encodedAll = false;
  }
  CHECK(encodedAll);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(!dsChordSnapshotInit(reader, snapshot, offset + 8));
  CHECK(dsChordSnapshotInit(reader, snapshot, offset));
  unsigned mismatches = 0;
  for (uint32_t i = 0; i < DS_CHORD_STORE_SLOTS; ++i) {
    byte scale = i / (4 * 14 * 16) + 1;
    byte pattern = (i / (14 * 16)) % 4;
    byte degree = (i / 16) % 14 + 1;
    byte step = i % 16;
    byte name = 99;
    uint32_t mask = UINT32_MAX;
    DsCustomChordStatus status = dsChordSnapshotGet(reader, scale, pattern, degree, step, name, mask);
    byte expectedName = i % 35;
    uint32_t expectedMask = expectedName ? (i * 7919u) & 0xffffffu : 0;
    if (status != (expectedName ? DS_CUSTOM_PRESENT : DS_CUSTOM_DEFAULT) ||
        name != expectedName || mask != expectedMask) ++mismatches;
  }
  CHECK_EQ(mismatches, 0u);
  byte name = 12;
  uint32_t mask = 123;
  CHECK_EQ(dsChordSnapshotGet(reader, 0, 0, 1, 0, name, mask), DS_CUSTOM_CORRUPT);
  CHECK_EQ(name, 12);
  CHECK_EQ(mask, 123u);
  fake.blocked = true;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 1, name, mask), DS_CUSTOM_BUSY);
  CHECK_EQ(name, 12);
  CHECK_EQ(mask, 123u);
  fake.blocked = false;
  byte encoded[] = {1, 0, 0, 0};
  CHECK_EQ(dsChordStoreDecode(encoded, sizeof(encoded), name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(mask, 0u);
  encoded[0] = 0; encoded[1] = 1;
  CHECK_EQ(dsChordStoreDecode(encoded, sizeof(encoded), name, mask), DS_CUSTOM_CORRUPT);
  encoded[0] = 35;
  CHECK_EQ(dsChordStoreDecode(encoded, sizeof(encoded), name, mask), DS_CUSTOM_CORRUPT);
  CHECK(!dsChordStoreEncode(0, 1, encoded, sizeof(encoded)));
  CHECK(!dsChordStoreEncode(1, 0x1000000u, encoded, sizeof(encoded)));
  CHECK(!dsChordStoreEncode(35, 0, encoded, sizeof(encoded)));
}

TEST(ds_chord_snapshot_labels_report_busy_corrupt_and_complete_results) {
  linn::reset();
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  CHECK(dsChordStoreEncode(1, 0, source.data() + 4, 4));
  CHECK(dsChordStoreEncode(34, 0x489, source.data() + (DS_CHORD_STORE_SLOTS - 1) * 4, 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 0));
  char label[48] = "unchanged";
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 0, label, sizeof(label)), DS_CHORD_LABEL_DEFAULT);
  CHECK(std::strcmp(label, "C") == 0);
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 1, label, sizeof(label)), DS_CHORD_LABEL_CUSTOM);
  CHECK(std::strcmp(label, "C*") == 0);
  CHECK_EQ(dsChordSnapshotLabel(reader, 9, 0, 3, 14, 15, label, sizeof(label)), DS_CHORD_LABEL_CUSTOM);
  CHECK(std::strcmp(label, "BbHalf Diminished 7") == 0);
  char small[3] = "OK";
  CHECK_EQ(dsChordSnapshotLabel(reader, 9, 0, 3, 14, 15, small, sizeof(small)), DS_CHORD_LABEL_TOO_SMALL);
  CHECK(std::strcmp(small, "OK") == 0);
  fake.blocked = true;
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 1, small, sizeof(small)), DS_CHORD_LABEL_BUSY);
  CHECK(std::strcmp(small, "OK") == 0);
  fake.blocked = false;
  uint32_t address = snapshot.device.base + snapshot.latestBank * snapshot.bankSize + 24 + 4;
  fake.data[address] = 35;
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 1, small, sizeof(small)), DS_CHORD_LABEL_CORRUPT);
  CHECK(std::strcmp(small, "OK") == 0);
  CHECK_EQ(dsChordSnapshotLabel(reader, 0, 0, 0, 1, 1, small, sizeof(small)), DS_CHORD_LABEL_CORRUPT);
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 0, (char*)&reader, 1), DS_CHORD_LABEL_INVALID);
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 0, (char*)&snapshot, 1), DS_CHORD_LABEL_INVALID);
  CHECK_EQ(dsChordSnapshotLabel(reader, 1, 0, 0, 1, 0, NULL, 1), DS_CHORD_LABEL_INVALID);
}

TEST(ds_chord_snapshot_provider_drives_the_engine) {
  linn::reset();
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  CHECK(dsChordStoreEncode(2, 1u | (1u << 7) | (1u << 16), source.data(), 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 0));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chordLookup = dsChordSnapshotLookup;
  engine.chordLookupContext = &reader;
  engine.chord.steps[0][0] = 1;
  fake.blocked = true;
  CHECK(!dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.chord.position, 0);
  fake.blocked = false;
  CHECK(dsEngineAdvanceChord(engine));
  CHECK_EQ(engine.harmony.rawCount, 3);
  CHECK_EQ(engine.harmony.raw[1], 7);
  CHECK_EQ(engine.harmony.raw[2], 16);
}

TEST(ds_chord_edit_publishes_only_after_reader_barrier) {
  linn::reset();
  const uint32_t offset = 3;
  std::vector<byte> source(offset + DS_CHORD_STORE_BYTES + 1, 0);
  source[0] = 0x72;
  source.back() = 0x59;
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, offset));
  DsEventEdit edit;
  dsEventEditInit(edit);
  CHECK(!dsChordEditBegin(edit, snapshot, offset, 9, 3, 14, 16, 34, 0x800001));
  CHECK(!dsChordEditBegin(edit, snapshot, offset, 9, 3, 14, 15, 35, 0x800001));
  CHECK(dsChordEditBegin(edit, snapshot, offset, 9, 3, 14, 15, 34, 0x800001));
  snapshot.pins = 1;
  for (int i = 0; i < 3000 && edit.status != DS_EVENT_EDIT_WAITING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  byte name = 77;
  uint32_t mask = 7;
  CHECK_EQ(dsChordSnapshotGet(reader, 9, 3, 14, 15, name, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(name, 0);
  CHECK_EQ(mask, 0u);
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_WAITING);
  snapshot.pins = 0;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK_EQ(dsChordSnapshotGet(reader, 9, 3, 14, 15, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 34);
  CHECK_EQ(mask, 0x800001u);
  byte edge;
  CHECK(dsSnapshotRead(snapshot, 0, &edge, 1));
  CHECK_EQ(edge, 0x72);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &edge, 1));
  CHECK_EQ(edge, 0x59);
  CHECK(dsChordEditBegin(edit, snapshot, offset, 9, 3, 14, 15, 1, 0));
  CHECK(dsEventEditCancel(edit));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLED);
  CHECK_EQ(dsChordSnapshotGet(reader, 9, 3, 14, 15, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 34);
  CHECK_EQ(mask, 0x800001u);
}

TEST(ds_chord_snapshot_rotation_moves_all_records_and_pattern_atomically) {
  linn::reset();
  const uint32_t patternOffset = 3;
  const uint32_t chordOffset = patternOffset + 64;
  std::vector<byte> source(chordOffset + DS_CHORD_STORE_BYTES + 1, 0);
  source[0] = 0x76; source.back() = 0x98;
  for (byte p = 0; p < 4; ++p) for (byte step = 0; step < 16; ++step)
    source[patternOffset + p * 16 + step] = (step + p) % 15;
  bool encodedAll = true;
  for (uint32_t i = 0; i < DS_CHORD_STORE_SLOTS; ++i) {
    byte name = i % 35;
    uint32_t mask = name ? (i * 7919u) & 0xffffffu : 0;
    if (!dsChordStoreEncode(name, mask, source.data() + chordOffset + i * 4, 4)) encodedAll = false;
  }
  CHECK(encodedAll);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, chordOffset));
  DsEventEdit edit;
  dsEventEditInit(edit);
  CHECK(!dsChordSnapshotRotationBegin(edit, snapshot, patternOffset, chordOffset, 2, 5, 0));
  CHECK(!dsChordSnapshotRotationBegin(edit, snapshot, patternOffset, patternOffset + 63, 2, 5, 1));
  CHECK(dsChordSnapshotRotationBegin(edit, snapshot, patternOffset, chordOffset, 2, 5, -2));
  snapshot.pins = 1;
  for (int i = 0; i < 3000 && edit.status != DS_EVENT_EDIT_WAITING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  byte patterns[64];
  CHECK(dsSnapshotRead(snapshot, patternOffset, patterns, sizeof(patterns)));
  CHECK_EQ(patterns[32], 2);
  snapshot.pins = 0;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsSnapshotRead(snapshot, patternOffset, patterns, sizeof(patterns)));
  unsigned mismatches = 0;
  for (byte p = 0; p < 4; ++p) for (byte y = 0; y < 16; ++y) {
    byte originalStep = p == 2 && y < 5 ? (y + 2) % 5 : y;
    if (patterns[p * 16 + y] != (originalStep + p) % 15) ++mismatches;
    for (byte s = 1; s <= 9; ++s) for (byte d = 1; d <= 14; ++d) {
      uint32_t originalIndex = (((uint32_t)(s - 1) * 4 + p) * 14 + d - 1) * 16 + originalStep;
      byte expectedName = originalIndex % 35;
      uint32_t expectedMask = expectedName ? (originalIndex * 7919u) & 0xffffffu : 0;
      byte name = 99;
      uint32_t mask = UINT32_MAX;
      DsCustomChordStatus status = dsChordSnapshotGet(reader, s, p, d, y, name, mask);
      if (status != (expectedName ? DS_CUSTOM_PRESENT : DS_CUSTOM_DEFAULT) ||
          name != expectedName || mask != expectedMask) ++mismatches;
    }
  }
  CHECK_EQ(mismatches, 0u);
  byte edge;
  CHECK(dsSnapshotRead(snapshot, 0, &edge, 1));
  CHECK_EQ(edge, 0x76);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &edge, 1));
  CHECK_EQ(edge, 0x98);
  CHECK(dsChordSnapshotRotationBegin(edit, snapshot, patternOffset, chordOffset, 1, 16, 3));
  CHECK(dsEventEditCancel(edit));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLED);
  CHECK(dsSnapshotRead(snapshot, patternOffset, patterns, sizeof(patterns)));
  CHECK_EQ(patterns[32], 4);
}

TEST(ds_live_chord_rotation_publishes_with_engine_and_rejects_conflicts) {
  linn::reset();
  const uint32_t patternOffset = 1;
  const uint32_t chordOffset = patternOffset + 64;
  std::vector<byte> source(chordOffset + DS_CHORD_STORE_BYTES, 0);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chord.lengths[2] = 5;
  for (byte i = 0; i < 16; ++i) {
    engine.chord.steps[2][i] = (i % 14) + 1;
    source[patternOffset + 32 + i] = engine.chord.steps[2][i];
  }
  uint32_t firstIndex = (2 * 14u) * 16;
  CHECK(dsChordStoreEncode(3, 0x201, source.data() + chordOffset + firstIndex * 4, 4));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, chordOffset));
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  engine.chord.steps[2][0] = 9;
  CHECK(!dsLiveChordRotationBegin(task, engine, snapshot, patternOffset, chordOffset, 2, 1, true));
  engine.chord.steps[2][0] = 1;
  CHECK(dsLiveChordRotationBegin(task, engine, snapshot, patternOffset, chordOffset, 2, 1, true));
  snapshot.pins = 1;
  for (int i = 0; i < 3000 && task.edit.status != DS_EVENT_EDIT_WAITING; ++i) dsLiveChordRotationService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  CHECK_EQ(engine.chord.steps[2][0], 1);
  snapshot.pins = 0;
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  engine.runtime.lattice.pulsing = false;
  dsSurfaceRuntimeServicing = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  dsSurfaceRuntimeServicing = false;
  fake.blocked = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  CHECK_EQ(engine.chord.steps[2][0], 1);
  fake.blocked = false;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_DONE);
  CHECK_EQ(engine.chord.steps[2][0], 5);
  byte name = 0;
  uint32_t mask = 0;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 2, 1, 1, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 3);
  CHECK_EQ(mask, 0x201u);
  CHECK(dsLiveChordRotationBegin(task, engine, snapshot, patternOffset, chordOffset, 2, 1, true));
  for (int i = 0; i < 3000 && task.edit.status != DS_EVENT_EDIT_WAITING; ++i) dsLiveChordRotationService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  engine.chord.steps[2][0] = 7;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CONFLICT_CANCELLING);
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CONFLICT);
  CHECK_EQ(engine.chord.steps[2][0], 7);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 2, 1, 1, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 3);
  CHECK_EQ(mask, 0x201u);
  engine.chord.steps[2][0] = 5;
  CHECK(dsLiveChordRotationBegin(task, engine, snapshot, patternOffset, chordOffset, 2, -1, true));
  CHECK(dsLiveChordRotationCancel(task));
  fake.blocked = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CANCELLING);
  fake.blocked = false;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CANCELLED);
  CHECK_EQ(engine.chord.steps[2][0], 5);
}

TEST(ds_mode_custom_chord_edit_publishes_safely_and_preserves_playback) {
  linn::reset();
  std::vector<byte> source(DS_CHORD_STORE_BYTES, 0);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot = {};
  boot.status = DS_STORAGE_BOOT_READY;
  DsSnapshot& snapshot = boot.stores[1];
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  snapshot.protectedBank = snapshot.latestBank;
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, 0));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.chordLookup = dsChordSnapshotLookup;
  engine.chordLookupContext = &reader;
  engine.chord.steps[0][0] = 7;
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  DsMode mode = {};
  mode.phase = DS_MODE_ACTIVE;
  mode.engine = &engine;
  mode.liveChord = &task;
  mode.storageBoot = &boot;
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 2, 145), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 2, 145), DS_PANEL_BUSY);
  snapshot.pins = 1;
  for (int i = 0; i < 3000 && task.edit.status != DS_EVENT_EDIT_WAITING; ++i)
    dsLiveChordRotationService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  byte name = 99;
  uint32_t mask = UINT32_MAX;
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_DEFAULT);
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  snapshot.pins = 0;
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  engine.runtime.lattice.pulsing = false;
  dsSurfaceRuntimeServicing = true;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  dsSurfaceRuntimeServicing = false;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_DONE);
  CHECK_EQ(engine.chord.steps[0][0], 7);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 2);
  CHECK_EQ(mask, 145u);
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 3, 137), DS_PANEL_BUSY);
  snapshot.protectedBank = snapshot.latestBank; // Owner's root checkpoint completed.
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 3, 137), DS_PANEL_APPLIED);
  CHECK(dsLiveChordRotationCancel(task));
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_CANCELLED);
  CHECK_EQ(dsChordSnapshotGet(reader, 1, 0, 1, 0, name, mask), DS_CUSTOM_PRESENT);
  CHECK_EQ(name, 2);
  CHECK_EQ(mask, 145u);
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 35, 137), DS_PANEL_ERROR);
}

TEST(ds_chord_transpose_matches_upstream_and_preserves_all_custom_records) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/chord_transpose.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int direction, degree, sourceDegree, root, seventh, high;
  unsigned rows = 0;
  while (std::fgets(line, sizeof(line), file)) {
    CHECK_EQ(std::sscanf(line, "%d,%d,%d,%d,%d,%d", &direction, &degree, &sourceDegree, &root, &seventh, &high), 6);
    CHECK(direction == -1 || direction == 1);
    CHECK_EQ(sourceDegree, degree <= 7 ? degree + 7 : degree - 7);
    CHECK_EQ(root, 0);
    CHECK_EQ(seventh, 7);
    CHECK_EQ(high, 23);
    ++rows;
  }
  std::fclose(file);
  CHECK_EQ(rows, 28u);
  for (byte scale = 1; scale <= 9; ++scale) for (byte d = 1; d <= 14; ++d) {
    byte other = d <= 7 ? d + 7 : d - 7;
    CHECK_EQ(dsTriadInterval(scale, d, 0) - dsTriadInterval(scale, other, 0), d <= 7 ? -12 : 12);
  }
  const uint32_t patternOffset = 3;
  const uint32_t chordOffset = patternOffset + 64;
  std::vector<byte> source(chordOffset + DS_CHORD_STORE_BYTES + 1, 0);
  source[0] = 0x76; source.back() = 0x98;
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  for (byte y = 0; y < 16; ++y) {
    byte value = y < 14 ? y + 1 : 0;
    engine.chord.steps[2][y] = value;
    source[patternOffset + 32 + y] = value;
  }
  bool encodedAll = true;
  for (uint32_t i = 0; i < DS_CHORD_STORE_SLOTS; ++i) {
    byte name = i % 35;
    uint32_t mask = name ? (i * 7919u) & 0xffffffu : 0;
    if (!dsChordStoreEncode(name, mask, source.data() + chordOffset + i * 4, 4)) encodedAll = false;
  }
  CHECK(encodedAll);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsChordSnapshotReader reader = {};
  CHECK(dsChordSnapshotInit(reader, snapshot, chordOffset));
  DsLiveChordRotation task;
  dsLiveChordRotationInit(task);
  CHECK(dsLiveChordTransposeBegin(task, engine, snapshot, patternOffset, chordOffset, 2));
  snapshot.pins = 1;
  for (int i = 0; i < 3000 && task.edit.status != DS_EVENT_EDIT_WAITING; ++i) dsLiveChordRotationService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_RUNNING);
  CHECK_EQ(engine.chord.steps[2][0], 1);
  snapshot.pins = 0;
  CHECK_EQ(dsLiveChordRotationService(task), DS_LIVE_CHORD_DONE);
  byte storedPatterns[64];
  CHECK(dsSnapshotRead(snapshot, patternOffset, storedPatterns, sizeof(storedPatterns)));
  unsigned mismatches = 0;
  for (byte p = 0; p < 4; ++p) for (byte y = 0; y < 16; ++y) {
    byte expected = p == 2 && y < 14 ? (y < 7 ? y + 8 : y - 6) : 0;
    if (engine.chord.steps[p][y] != expected || storedPatterns[p * 16 + y] != expected) ++mismatches;
    for (byte s = 1; s <= 9; ++s) for (byte d = 1; d <= 14; ++d) {
      byte oldDegree = p == 2 ? (d <= 7 ? d + 7 : d - 7) : d;
      uint32_t old = (((uint32_t)(s - 1) * 4 + p) * 14 + oldDegree - 1) * 16 + y;
      byte expectedName = old % 35;
      uint32_t expectedMask = expectedName ? (old * 7919u) & 0xffffffu : 0;
      byte name = 99;
      uint32_t mask = UINT32_MAX;
      DsCustomChordStatus status = dsChordSnapshotGet(reader, s, p, d, y, name, mask);
      if (status != (expectedName ? DS_CUSTOM_PRESENT : DS_CUSTOM_DEFAULT) ||
          name != expectedName || mask != expectedMask) ++mismatches;
    }
  }
  CHECK_EQ(mismatches, 0u);
  byte edge;
  CHECK(dsSnapshotRead(snapshot, 0, &edge, 1));
  CHECK_EQ(edge, 0x76);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &edge, 1));
  CHECK_EQ(edge, 0x98);
}
struct DsEventStoreRunner { DsEventSnapshotReader* reader; unsigned applied; };
static DsEventRead dsEventStoreRunnerRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  return dsEventSnapshotRead(((DsEventStoreRunner*)raw)->reader, segment, step, lane, event);
}
static bool dsEventStoreRunnerApply(void* raw, DsEngine&, const DsEventRecord&) {
  ++((DsEventStoreRunner*)raw)->applied;
  return true;
}
static byte dsEventStoreRunnerDraw(void*, byte) { return 1; }

// TEST-002
TEST(ds_event_store_snapshot_reader_covers_full_grid_and_rejects_stale_binding) {
  linn::reset();
  const uint32_t offset = 17;
  const uint32_t length = offset + DS_EVENT_STORE_BYTES;
  std::vector<byte> source(length, 0);
  DsEventRecord populated = {};
  populated.operation = DS_PARAM_SET;
  bool encodedAll = true;
  for (uint32_t index = 1; index < DS_EVENT_STORE_SLOTS - 2; ++index) {
    populated.target = index % 150 + 1;
    populated.order = index % 2 + 1;
    populated.probability = index % 101;
    populated.value = index;
    if (!dsEventStoreEncode(&populated, source.data() + offset + index * DS_EVENT_STORE_RECORD_SIZE,
                            DS_EVENT_STORE_RECORD_SIZE)) encodedAll = false;
  }
  CHECK(encodedAll);
  DsEventRecord first = {};
  first.target = 9; first.operation = DS_PARAM_INCREMENT; first.order = 1; first.probability = 100;
  first.value = -4503599627370496.0;
  DsEventRecord last = first;
  last.target = 150; last.order = 2; last.value = 4503599627370495.0;
  CHECK(dsEventStoreEncode(&first, source.data() + offset, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&last, source.data() + offset + (DS_EVENT_STORE_SLOTS - 1) * DS_EVENT_STORE_RECORD_SIZE,
                           DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((length + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_EMPTY);
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(!dsEventSnapshotBind(reader, snapshot, offset + 1));
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  DsEventSnapshotReader secondReader;
  dsEventSnapshotReaderInit(secondReader);
  CHECK(dsEventSnapshotBind(secondReader, snapshot, offset));
  CHECK_EQ(snapshot.pins, 2);
  CHECK(dsEventSnapshotUnbind(secondReader));
  CHECK_EQ(snapshot.pins, 1);
  CHECK(!dsSnapshotBeginScan(snapshot));
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  snapshot.pins = 255;
  CHECK(!dsEventSnapshotBind(secondReader, snapshot, offset));
  snapshot.pins = 1;
  DsEventRecord result = {};
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.target, first.target);
  CHECK_EQ(result.value, first.value);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 15, result), DS_EVENT_READY);
  CHECK_EQ(result.target, last.target);
  CHECK_EQ(result.value, last.value);
  unsigned mismatches = 0;
  for (uint32_t index = 1; index < DS_EVENT_STORE_SLOTS - 2; ++index) {
    byte segment = index / (16 * 15) + 1;
    byte step = (index / 15) % 16 + 1;
    byte lane = index % 15 + 1;
    if (dsEventSnapshotRead(&reader, segment, step, lane, result) != DS_EVENT_READY ||
        result.target != index % 150 + 1 || result.order != index % 2 + 1 ||
        result.probability != index % 101 || result.value != index) ++mismatches;
  }
  CHECK_EQ(mismatches, 0u);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 15, result), DS_EVENT_READY);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 14, result), DS_EVENT_ABSENT);
  CHECK_EQ(result.target, last.target);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 16, result), DS_EVENT_CORRUPT);
  DsEventStoreRunner runnerState = {&reader, 0};
  DsEventRunner runner = {dsEventStoreRunnerRead, dsEventStoreRunnerApply, dsEventStoreRunnerDraw, &runnerState};
  DsEngine engine = {};
  fake.blocked = true;
  CHECK(!dsEventRunStep(&runner, engine, 1, 1, 1));
  CHECK_EQ(runnerState.applied, 0u);
  fake.blocked = false;
  CHECK(dsEventRunStep(&runner, engine, 1, 1, 1));
  CHECK_EQ(runnerState.applied, 8u);
  ++snapshot.latestGeneration;
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_CORRUPT);
  --snapshot.latestGeneration;
  fake.blocked = true;
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_BUSY);
  fake.blocked = false;
  first.value = 23;
  CHECK(dsEventStoreEncode(&first, source.data() + offset, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsSnapshotBeginWrite(snapshot, source.size(), dsEventStoreTestSource, &source));
  CHECK(!dsSnapshotBeginScan(snapshot));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.value, -4503599627370496.0);
  while (snapshot.status == DS_SNAPSHOT_WRITING) CHECK(dsSnapshotWriteService(snapshot));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.value, -4503599627370496.0);
  CHECK(!dsSnapshotBeginScan(snapshot));
  CHECK(dsEventSnapshotBind(secondReader, snapshot, offset));
  CHECK_EQ(dsEventSnapshotRead(&secondReader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.value, -4503599627370496.0);
  CHECK(dsEventSnapshotUnbind(secondReader));
  CHECK(dsSnapshotBeginVerify(snapshot));
  unsigned verificationReadFailures = 0;
  while (snapshot.status == DS_SNAPSHOT_VERIFYING) {
    CHECK(dsSnapshotVerifyService(snapshot));
    if (dsEventSnapshotRead(&reader, 1, 1, 1, result) != DS_EVENT_READY ||
        result.value != -4503599627370496.0) ++verificationReadFailures;
  }
  CHECK_EQ(verificationReadFailures, 0u);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_VERIFIED);
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.value, -4503599627370496.0);
  CHECK(!dsSnapshotPublish(snapshot));
  DsEventSnapshotReader stale = reader;
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(!dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventSnapshotRead(&stale, 1, 1, 1, result), DS_EVENT_CORRUPT);
  CHECK(dsSnapshotPublish(snapshot));
  CHECK_EQ(dsEventSnapshotRead(&stale, 1, 1, 1, result), DS_EVENT_CORRUPT);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 1, result), DS_EVENT_READY);
  CHECK_EQ(result.value, 23);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 15, result), DS_EVENT_READY);
  CHECK_EQ(result.target, last.target);
  CHECK(dsEventSnapshotUnbind(reader));
}

struct DsEventSnapshotPhaseTest { bool busy, pending; unsigned acquired, released, begun, cancelled; };
static byte dsEventSnapshotPhaseTestDraw(void*, byte) { return 1; }
static DsEventOperationResult dsEventSnapshotPhaseTestBegin(void* raw, DsEngine&, const DsEventRecord& event) {
  DsEventSnapshotPhaseTest& test = *(DsEventSnapshotPhaseTest*)raw;
  if (event.target != 9 || event.value != 3) return DS_EVENT_OP_FAILED;
  ++test.begun;
  return DS_EVENT_OP_ACCEPTED;
}
static DsEventOperationProgress dsEventSnapshotPhaseTestPoll(void* raw, DsEngine&) {
  return ((DsEventSnapshotPhaseTest*)raw)->pending ? DS_EVENT_OP_PENDING : DS_EVENT_OP_DONE;
}
static void dsEventSnapshotPhaseTestCancel(void* raw) { ++((DsEventSnapshotPhaseTest*)raw)->cancelled; }
static DsEventOperationResult dsEventSnapshotPhaseTestLease(void* raw, DsEngine&, boolean acquire) {
  DsEventSnapshotPhaseTest& test = *(DsEventSnapshotPhaseTest*)raw;
  if (acquire) {
    if (test.busy) return DS_EVENT_OP_BUSY;
    ++test.acquired;
  }
  else ++test.released;
  return DS_EVENT_OP_ACCEPTED;
}

TEST(ds_mapped_event_edit_commits_bank_and_manifest_without_mixing_playback) {
  linn::reset();
  const uint32_t segmentBytes = 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord stale = {};
  stale.target = 9; stale.order = 1; stale.probability = 100; stale.value = 3;
  CHECK(dsEventStoreEncode(&stale, source.data() + 63u * segmentBytes, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  CHECK(dsEventSegmentMapShift(map, map, 1, 1));
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, reader, engine.arranger.raw));
  CHECK(dsMappedEventReaderUnbind(reader));
  std::vector<byte> bytes(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, bytes.data(), bytes.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((bytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, bytes));
  DsEventSnapshotPhaseTest delegateState = {};
  DsEventAsyncOps delegate = {&delegateState, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsEventAsyncOps playback = dsMappedEventPhaseOperations(phase);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  DsMappedEventEdit task;
  dsMappedEventEditInit(task);
  DsEventRecord replacement = stale;
  replacement.target = 42;
  CHECK(dsMappedEventEditBegin(task, phase, engine, 1, 16, 15, &replacement));
  CHECK_EQ(task.physical, 63);
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_BARRIER && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_BARRIER);
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_BARRIER);
  DsEventRecord observed = {};
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_BACKING_COMMIT);
  CHECK(phase.publishBarrier);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_BUSY);
  CHECK(!dsMappedEventEditCancel(task));
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_METADATA_COMMIT);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_BUSY);
  DsEventStoreTestDevice rebootBacking = backingFake;
  DsEventStoreTestDevice rebootMeta = metaFake;
  DsStoreDevice rebootBackingDevice = {&rebootBacking, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)rebootBacking.data.size()};
  DsStoreDevice rebootMetaDevice = {&rebootMeta, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)rebootMeta.data.size()};
  DsSnapshot recoveredBacking, recoveredMeta;
  CHECK(dsSnapshotInit(recoveredBacking, rebootBackingDevice));
  CHECK(dsSnapshotBeginScan(recoveredBacking));
  while (recoveredBacking.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recoveredBacking));
  CHECK(dsSnapshotInit(recoveredMeta, rebootMetaDevice));
  CHECK(dsSnapshotBeginScan(recoveredMeta));
  while (recoveredMeta.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recoveredMeta));
  byte recoveredBytes[DS_MAPPED_MANIFEST_BYTES];
  CHECK(dsSnapshotRead(recoveredMeta, 0, recoveredBytes, 64));
  CHECK(dsSnapshotRead(recoveredMeta, 64, recoveredBytes + 64, 64));
  CHECK(dsSnapshotRead(recoveredMeta, 128, recoveredBytes + 128, 32));
  DsMappedManifest recovered;
  CHECK(dsMappedManifestInspect(recovered, recoveredBytes, sizeof(recoveredBytes)));
  CHECK(dsMappedManifestBeginSelect(recovered, recoveredBacking));
  DsSnapshotSelectResult selection = DS_SNAPSHOT_SELECT_PENDING;
  for (int i = 0; i < 8000 && selection == DS_SNAPSHOT_SELECT_PENDING; ++i)
    selection = dsSnapshotSelectService(recoveredBacking);
  CHECK_EQ(selection, DS_SNAPSHOT_SELECT_DONE);
  CHECK(dsMappedManifestMatches(recovered, recoveredBacking));
  CHECK_EQ(recovered.map.segment[0], 255);
  metaFake.ambiguousCommit = true;
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_METADATA_COMMIT);
  CHECK(phase.publishBarrier);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_BUSY);
  rebootBacking.data = backingFake.data;
  rebootMeta.data = metaFake.data;
  CHECK(dsSnapshotInit(recoveredBacking, rebootBackingDevice));
  CHECK(dsSnapshotBeginScan(recoveredBacking));
  while (recoveredBacking.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recoveredBacking));
  CHECK(dsSnapshotInit(recoveredMeta, rebootMetaDevice));
  CHECK(dsSnapshotBeginScan(recoveredMeta));
  while (recoveredMeta.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recoveredMeta));
  CHECK(dsSnapshotRead(recoveredMeta, 0, recoveredBytes, 64));
  CHECK(dsSnapshotRead(recoveredMeta, 64, recoveredBytes + 64, 64));
  CHECK(dsSnapshotRead(recoveredMeta, 128, recoveredBytes + 128, 32));
  CHECK(dsMappedManifestDecode(recovered, recoveredBytes, sizeof(recoveredBytes), recoveredBacking));
  CHECK_EQ(recovered.map.segment[0], 63);
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_DONE);
  CHECK(!phase.publishBarrier);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 1, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 42);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventEditBegin(task, phase, engine, 1, 1, 1, &replacement));
  for (int i = 0; i < 5; ++i) dsMappedEventEditService(task);
  CHECK(dsMappedEventEditCancel(task));
  backingFake.blocked = true;
  CHECK_EQ(dsMappedEventEditService(task), DS_MAPPED_EVENT_CANCELLING);
  backingFake.blocked = false;
  for (int i = 0; i < 4 && task.status == DS_MAPPED_EVENT_CANCELLING; ++i) dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_CANCELLED);
  CHECK(!phase.publishBarrier);
}

TEST(ds_mapped_segment_copy_publishes_saved_events_and_clears_from_blank) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 42; event.order = 2; event.probability = 73; event.value = 12;
  CHECK(dsEventStoreEncode(&event, source.data() + 239u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  // Stale bytes in an unallocated physical segment must not survive allocation.
  CHECK(dsEventStoreEncode(&event, source.data() + 240u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&event, source.data() + 481u * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  map.segment[1] = map.segment[2] = 255;
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, reader, engine.arranger.raw));
  CHECK(dsMappedEventReaderUnbind(reader));
  std::vector<byte> bytes(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, bytes.data(), bytes.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((bytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, bytes));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsEventAsyncOps playback = dsMappedEventPhaseOperations(phase);
  DsMappedEventEdit task;
  dsMappedEventEditInit(task);
  CHECK(!dsMappedEventSegmentCopyBegin(task, phase, engine, 0, 2));
  CHECK(!dsMappedEventSegmentCopyBegin(task, phase, engine, 1, 1));
  CHECK(!dsMappedEventSegmentCopyBegin(task, phase, engine, 3, 2));
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventSegmentCopyBegin(task, phase, engine, 1, 2));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_BARRIER && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_BARRIER);
  DsEventRecord observed = {};
  CHECK_EQ(playback.read(playback.context, 2, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  for (int i = 0; i < 10 && task.status != DS_MAPPED_EVENT_DONE; ++i) dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 42);
  CHECK_EQ(playback.read(playback.context, 2, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.probability, 73);
  CHECK_EQ(playback.read(playback.context, 2, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventSegmentCopyBegin(task, phase, engine, 3, 2));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 2, 16, 15, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.read(playback.context, 1, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 42);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  byte mask[30] = {};
  CHECK(!dsMappedEventBatchBegin(task, phase, engine, 3, mask, &event));
  const uint16_t slots[] = {0, 14, 15, 239};
  for (byte i = 0; i < 4; ++i) mask[slots[i] / 8] |= 1u << (slots[i] % 8);
  uint32_t generation = metadata.latestGeneration;
  CHECK(dsMappedEventBatchBegin(task, phase, engine, 3, mask, &event));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(metadata.latestGeneration, generation + 1);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  for (byte i = 0; i < 4; ++i) {
    CHECK_EQ(playback.read(playback.context, 3, slots[i] / 15 + 1, slots[i] % 15 + 1, observed), DS_EVENT_READY);
    CHECK_EQ(observed.target, 42);
  }
  CHECK_EQ(playback.read(playback.context, 3, 2, 2, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.read(playback.context, 3, 1, 2, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventBatchBegin(task, phase, engine, 3, mask, NULL));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  for (byte i = 0; i < 4; ++i)
    CHECK_EQ(playback.read(playback.context, 3, slots[i] / 15 + 1, slots[i] % 15 + 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventSegmentCopyBegin(task, phase, engine, 3, 3, 2));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(engine.arranger.raw[2], 2);
  CHECK_EQ(manifest.arranger[2], 2);
  CHECK_EQ(playback.lease(playback.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(playback.read(playback.context, 3, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(playback.lease(playback.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK(dsMappedEventSegmentCopyBegin(task, phase, engine, 3, 3, 2));
  for (int i = 0; i < 20000 && task.status != DS_MAPPED_EVENT_DONE && task.status != DS_MAPPED_EVENT_FAILED; ++i)
    dsMappedEventEditService(task);
  CHECK_EQ(task.status, DS_MAPPED_EVENT_DONE);
  CHECK_EQ(engine.arranger.raw[2], 0);
  CHECK_EQ(manifest.arranger[2], 0);

}

TEST(ds_mapped_event_phase_pins_manifest_until_playback_releases_it) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  CHECK(dsEventStoreEncode(&event, source.data() + 240 * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  engine.arranger.raw[0] = 1;
  engine.arranger.raw[1] = 2;
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader initial;
  dsMappedEventReaderInit(initial);
  CHECK(dsMappedEventReaderBind(initial, backing, 0, map));
  DsMappedManifest current;
  CHECK(dsMappedManifestCreate(current, initial, engine.arranger.raw));
  CHECK(dsMappedEventReaderUnbind(initial));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(current, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest delegateState = {};
  DsEventAsyncOps delegate = {&delegateState, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, current, delegate));
  DsEventAsyncOps ops = dsMappedEventPhaseOperations(phase);
  delegateState.busy = true;
  CHECK_EQ(ops.lease(ops.context, engine, true), DS_EVENT_OP_BUSY);
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  delegateState.busy = false;
  CHECK_EQ(ops.lease(ops.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(metadata.pins, 1);
  CHECK_EQ(backing.pins, 1);
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  CHECK(dsMappedShiftBegin(shift, engine, metadata, backing, current, 2, 1));
  for (int i = 0; i < 30 && shift.status != DS_MAPPED_SHIFT_WAITING; ++i) dsMappedShiftService(shift);
  CHECK_EQ(shift.status, DS_MAPPED_SHIFT_WAITING);
  CHECK_EQ(dsMappedShiftService(shift), DS_MAPPED_SHIFT_WAITING);
  DsEventRecord observed = {};
  CHECK_EQ(ops.read(ops.context, 2, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 9);
  CHECK_EQ(ops.lease(ops.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(dsMappedShiftService(shift), DS_MAPPED_SHIFT_DONE);
  CHECK_EQ(backing.pins, 0);
  CHECK_EQ(ops.lease(ops.context, engine, true), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(ops.read(ops.context, 2, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(ops.read(ops.context, 3, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 9);
  CHECK_EQ(ops.lease(ops.context, engine, false), DS_EVENT_OP_ACCEPTED);
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  CHECK_EQ(delegateState.acquired, 2u);
  CHECK_EQ(delegateState.released, 2u);
}

TEST(ds_mapped_event_grid_scans_all_slots_and_rejects_stale_cache) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  const uint32_t base = 63u * 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  DsEventRecord event = {};
  event.target = 9; event.order = 1; event.probability = 100; event.value = 3;
  for (byte step = 1; step <= 16; ++step) {
    byte lane = step == 16 ? 15 : step % 15 + 1;
    uint32_t slot = (step - 1) * 15u + lane - 1;
    CHECK(dsEventStoreEncode(&event, source.data() + base + slot * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  }
  DsEventStoreTestDevice backingFake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice backingDevice = {&backingFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)backingFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, backingDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, reader, engine.arranger.raw));
  CHECK(dsMappedEventReaderUnbind(reader));
  std::vector<byte> encoded(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, encoded.data(), encoded.size()));
  DsEventStoreTestDevice metaFake = {std::vector<byte>((encoded.size() + 24) * 2, 0xff), false};
  DsStoreDevice metaDevice = {&metaFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)metaFake.data.size()};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metaDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, encoded));
  DsEventSnapshotPhaseTest state = {};
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsMappedEventPhase phase;
  CHECK(dsMappedEventPhaseInit(phase, metadata, backing, manifest, delegate));
  DsMode mode;
  dsModeInit(mode);
  mode.phase = DS_MODE_ACTIVE;
  mode.engine = &engine;
  mode.mappedPhase = &phase;
  DsMappedShift shift;
  dsMappedShiftInit(shift);
  mode.mappedShift = &shift;
  DsMappedEventEdit edit;
  dsMappedEventEditInit(edit);
  CHECK(dsModeAttachMappedEventEdit(mode, edit));
  DsMappedEventGrid grid;
  dsMappedEventGridInit(grid);
  CHECK(!dsMappedEventGridBegin(grid, mode, 0));
  CHECK(dsMappedEventGridBegin(grid, mode, 64));
  CHECK_EQ(metadata.pins, 1);
  CHECK_EQ(backing.pins, 1);
  backingFake.blocked = true;
  uint32_t now = mode.liveShiftLastService + 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(grid.cursor, 0);
  CHECK(dsMappedEventGridClose(grid));
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  backingFake.blocked = false;
  CHECK(dsMappedEventGridBegin(grid, mode, 64));
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 64, 1, 1, &event), DS_PANEL_APPLIED);
  for (int i = 0; i < 240; ++i) { now += 1000; dsModeServiceLiveShift(mode, now); }
  CHECK_EQ(grid.status, DS_MAPPED_GRID_READY);
  CHECK(dsMappedEventGridFresh(grid));
  CHECK_EQ(edit.status, DS_MAPPED_EVENT_CHECKING);
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  for (byte step = 1; step <= 16; ++step) {
    byte lane = step == 16 ? 15 : step % 15 + 1;
    CHECK_EQ(grid.slots[step - 1], 1u << (lane - 1));
  }
  for (int i = 0; i < 20000 && edit.status != DS_MAPPED_EVENT_DONE && edit.status != DS_MAPPED_EVENT_FAILED; ++i) {
    now += 1000;
    dsModeServiceLiveShift(mode, now);
  }
  CHECK_EQ(edit.status, DS_MAPPED_EVENT_DONE);
  CHECK(!dsMappedEventGridFresh(grid));
  CHECK(dsMappedEventGridBegin(grid, mode, 64));
  for (int i = 0; i < 240; ++i) { now += 1000; dsModeServiceLiveShift(mode, now); }
  CHECK(dsMappedEventGridFresh(grid));
  CHECK_EQ(grid.slots[0], 3);
  CHECK_EQ(grid.slots[15], 1u << 14);
  uint32_t address = backing.latestBank * backing.bankSize + 24 + base;
  byte tag = backingFake.data[address];
  backingFake.data[address] = 2;
  CHECK(dsMappedEventGridBegin(grid, mode, 64));
  now += 1000;
  CHECK(dsModeServiceLiveShift(mode, now));
  CHECK_EQ(grid.status, DS_MAPPED_GRID_FAILED);
  CHECK(!dsMappedEventGridFresh(grid));
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  backingFake.data[address] = tag;
  CHECK(dsModeDrainLiveShift(mode));
  CHECK(mode.mappedEventGrid == NULL);
  CHECK_EQ(grid.status, DS_MAPPED_GRID_IDLE);
}

TEST(ds_event_store_async_phase_pins_retries_and_releases_on_cancel) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = 9; event.operation = DS_PARAM_SET; event.order = 1; event.probability = 100; event.value = 3;
  CHECK(dsEventStoreEncode(&event, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventSnapshotPhaseTest state = {};
  state.busy = true;
  DsEventAsyncOps delegate = {&state, NULL, dsEventSnapshotPhaseTestDraw, dsEventSnapshotPhaseTestBegin,
    dsEventSnapshotPhaseTestPoll, dsEventSnapshotPhaseTestCancel, dsEventSnapshotPhaseTestLease};
  DsEventSnapshotPhase phase;
  CHECK(dsEventSnapshotPhaseInit(phase, snapshot, 0, delegate));
  DsEventAsyncTask task;
  DsEngine engine = {};
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEventSnapshotPhaseOperations(phase), 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(task, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(snapshot.pins, 0);
  CHECK_EQ(state.acquired, 0u);
  state.busy = false;
  fake.blocked = true;
  CHECK_EQ(dsEventAsyncService(task, engine, 1), DS_EVENT_ASYNC_RUNNING);
  CHECK_EQ(snapshot.pins, 1);
  CHECK(dsSnapshotBeginWrite(snapshot, source.size(), dsEventStoreTestSource, &source));
  CHECK_EQ(state.begun, 0u);
  DsEventAsyncTask competing;
  dsEventAsyncInit(competing);
  CHECK(dsEventAsyncBegin(competing, dsEventSnapshotPhaseOperations(phase), 1, 1, 1));
  CHECK_EQ(dsEventAsyncService(competing, engine, 1), DS_EVENT_ASYNC_RUNNING);
  dsEventAsyncCancel(competing);
  CHECK_EQ(snapshot.pins, 1);
  fake.blocked = false;
  for (int i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i) {
    CHECK(dsSnapshotWriteService(snapshot));
    dsEventAsyncService(task, engine, 4);
  }
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_WRITING);
  CHECK_EQ(state.begun, 1u);
  CHECK_EQ(state.acquired, 1u);
  CHECK_EQ(state.released, 1u);
  CHECK_EQ(snapshot.pins, 0);
  state.pending = true;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEventSnapshotPhaseOperations(phase), 1, 1, 1));
  for (int i = 0; i < 100 && task.stage != 3; ++i) dsEventAsyncService(task, engine, 4);
  CHECK_EQ(task.stage, 3);
  CHECK_EQ(snapshot.pins, 1);
  dsEventAsyncCancel(task);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_CANCELLED);
  CHECK_EQ(state.cancelled, 1u);
  CHECK_EQ(state.released, 2u);
  CHECK_EQ(snapshot.pins, 0);

  while (snapshot.status == DS_SNAPSHOT_WRITING) CHECK(dsSnapshotWriteService(snapshot));
  CHECK(dsSnapshotBeginVerify(snapshot));
  state.pending = false;
  unsigned beforeVerification = state.begun;
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEventSnapshotPhaseOperations(phase), 1, 1, 1));
  for (int i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i) {
    CHECK(dsSnapshotVerifyService(snapshot));
    dsEventAsyncService(task, engine, 4);
  }
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(state.begun, beforeVerification + 1);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_VERIFYING);
  CHECK_EQ(snapshot.pins, 0);
  while (snapshot.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(snapshot));
  CHECK(dsSnapshotPublish(snapshot));
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);

  event.target = DS_TARGET_SEQ_CHANNEL_1;
  event.value = 4;
  CHECK(dsEventStoreEncode(&event, source.data(), DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsTestRandom random = {};
  DsEngine realEngine;
  CHECK(dsTestEngineInit(realEngine, random));
  DsEngineEventAdapter engineAdapter;
  dsEngineEventAdapterInitState(engineAdapter);
  CHECK(dsEngineEventAdapterInit(engineAdapter, realEngine, dsEventSnapshotRead, &phase.reader));
  CHECK(dsEventSnapshotPhaseInit(phase, snapshot, 0, dsEngineEventOperations(engineAdapter)));
  dsEventAsyncInit(task);
  CHECK(dsEventAsyncBegin(task, dsEventSnapshotPhaseOperations(phase), 1, 1, 1));
  for (int i = 0; i < 100 && task.status == DS_EVENT_ASYNC_RUNNING; ++i) dsEventAsyncService(task, realEngine, 4);
  CHECK_EQ(task.status, DS_EVENT_ASYNC_DONE);
  CHECK_EQ(realEngine.tracks[0].channel, 4);
  CHECK(realEngine.randomOwner == NULL);
  CHECK_EQ(snapshot.pins, 0);
}

TEST(ds_event_edit_transaction_preserves_playback_and_retries_failed_candidate) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord original = {};
  original.target = 9; original.operation = DS_PARAM_SET; original.order = 1;
  original.probability = 100; original.value = 3;
  DsEventRecord neighbor = original;
  neighbor.target = 10;
  CHECK(dsEventStoreEncode(&original, source.data() + 2 * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreEncode(&neighbor, source.data() + 3 * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  DsEventEdit edit;
  dsEventEditInit(edit);
  DsEventRecord replacement = original;
  replacement.target = 0x8123;
  replacement.value = -17.25;
  CHECK(!dsEventEditBegin(edit, snapshot, 0, 1, 1, 16, &replacement));
  replacement.order = 0;
  CHECK(!dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, &replacement));
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  replacement.order = 1;
  CHECK(dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, &replacement));
  CHECK_EQ(edit.patchOffset, 62u);
  CHECK(!dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, &replacement));
  fake.blocked = true;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_COPYING);
  CHECK_EQ(snapshot.cursor, 0u);
  fake.blocked = false;
  bool coherent = true;
  DsEventRecord observed = {};
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING && edit.status != DS_EVENT_EDIT_FAILED; ++i) {
    dsEventEditService(edit);
    if (i % 1024 == 0 && (dsEventSnapshotRead(&reader, 1, 1, 3, observed) != DS_EVENT_READY ||
                           observed.target != original.target || observed.value != original.value)) coherent = false;
  }
  CHECK(coherent);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, original.target);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, replacement.target);
  CHECK_EQ(observed.value, replacement.value);
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 4, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, neighbor.target);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, NULL));
  for (int i = 0; i < 10000 && edit.status == DS_EVENT_EDIT_COPYING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_VERIFYING);
  fake.data[snapshot.bank * snapshot.bankSize + 24 + edit.patchOffset] ^= 1;
  for (int i = 0; i < 10000 && edit.status == DS_EVENT_EDIT_VERIFYING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_FAILED);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, replacement.target);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, NULL));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_DONE && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_ABSENT);
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 4, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, neighbor.target);
  CHECK(dsEventSnapshotUnbind(reader));

  CHECK(dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, &replacement));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  fake.ambiguousCommit = true;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_WAITING);
  CHECK_EQ(fake.data[snapshot.bank * snapshot.bankSize], 0xa5);
  DsSnapshot uncertain;
  CHECK(dsSnapshotInit(uncertain, device));
  CHECK(dsSnapshotBeginScan(uncertain));
  while (uncertain.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(uncertain));
  DsEventSnapshotReader uncertainReader;
  dsEventSnapshotReaderInit(uncertainReader);
  CHECK(dsEventSnapshotBind(uncertainReader, uncertain, 0));
  CHECK_EQ(dsEventSnapshotRead(&uncertainReader, 1, 1, 3, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, replacement.target);
  CHECK(dsEventSnapshotUnbind(uncertainReader));
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_ABSENT);
  CHECK(dsEventEditCancel(edit));
  CHECK(!dsEventEditCancel(edit));
  fake.blocked = true;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLING);
  fake.blocked = false;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLED);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_ABSENT);
  CHECK(dsEventSnapshotUnbind(reader));
  DsSnapshot recovered;
  CHECK(dsSnapshotInit(recovered, device));
  CHECK(dsSnapshotBeginScan(recovered));
  while (recovered.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(recovered));
  CHECK_EQ(recovered.status, DS_SNAPSHOT_READY);
  CHECK(dsEventSnapshotBind(reader, recovered, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_ABSENT);
  CHECK(dsEventSnapshotUnbind(reader));

  CHECK(dsEventEditBegin(edit, snapshot, 0, 1, 1, 3, &replacement));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING; ++i) dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  fake.ambiguousCommit = true;
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, 0));
  CHECK_EQ(dsEventSnapshotRead(&reader, 1, 1, 3, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, replacement.target);
  CHECK(dsEventSnapshotUnbind(reader));
}

TEST(ds_event_edit_range_copy_overlap_and_clear_preserve_snapshot) {
  linn::reset();
  const uint32_t offset = 37;
  std::vector<byte> source(offset + DS_EVENT_STORE_BYTES + 29, 0);
  source[0] = 0x76;
  source.back() = 0x98;
  DsEventRecord event = {};
  event.operation = DS_PARAM_SET; event.order = 1; event.probability = 100;
  for (uint32_t i = 0; i < 240; ++i) {
    event.target = i + 1;
    event.value = i + 0.25;
    CHECK(dsEventStoreEncode(i % 7 ? &event : NULL, source.data() + offset + i * DS_EVENT_STORE_RECORD_SIZE,
                             DS_EVENT_STORE_RECORD_SIZE));
  }
  event.target = 400;
  CHECK(dsEventStoreEncode(&event, source.data() + offset + (DS_EVENT_STORE_SLOTS - 1) * DS_EVENT_STORE_RECORD_SIZE,
                           DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  DsEventEdit edit;
  dsEventEditInit(edit);
  CHECK(!dsEventRangeBegin(edit, snapshot, offset, 0, 0, 0, false));
  CHECK(!dsEventRangeBegin(edit, snapshot, offset, UINT32_MAX, 0, 1, false));
  CHECK(!dsEventRangeBegin(edit, snapshot, offset, 0, DS_EVENT_STORE_SLOTS - 1, 2, false));
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(dsEventRangeBegin(edit, snapshot, offset, 0, 63u * 240, 240, false));
  DsEventRecord observed = {};
  bool playbackStable = true;
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING && edit.status != DS_EVENT_EDIT_FAILED; ++i) {
    dsEventEditService(edit);
    if (i % 1024 == 0 && (dsEventSnapshotRead(&reader, 64, 16, 15, observed) != DS_EVENT_READY ||
                           observed.target != 400)) playbackStable = false;
  }
  CHECK(playbackStable);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  unsigned mismatches = 0;
  for (uint32_t i = 0; i < 240; ++i) {
    DsEventRead status = dsEventSnapshotRead(&reader, 64, i / 15 + 1, i % 15 + 1, observed);
    if (i % 7 == 0) { if (status != DS_EVENT_ABSENT) ++mismatches; }
    else if (status != DS_EVENT_READY || observed.target != i + 1 || observed.value != i + 0.25) ++mismatches;
  }
  CHECK_EQ(mismatches, 0u);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsEventRangeBegin(edit, snapshot, offset, 0, 1, 30, false));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_DONE && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  mismatches = 0;
  for (uint32_t i = 0; i < 30; ++i) {
    uint32_t dest = i + 1;
    DsEventRead status = dsEventSnapshotRead(&reader, 1, dest / 15 + 1, dest % 15 + 1, observed);
    if (i % 7 == 0) { if (status != DS_EVENT_ABSENT) ++mismatches; }
    else if (status != DS_EVENT_READY || observed.target != i + 1 || observed.value != i + 0.25) ++mismatches;
  }
  CHECK_EQ(mismatches, 0u);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsEventRangeBegin(edit, snapshot, offset, UINT32_MAX, DS_EVENT_STORE_SLOTS - 15, 15, true));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_DONE && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  for (byte lane = 1; lane <= 15; ++lane)
    CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, lane, observed), DS_EVENT_ABSENT);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 15, 14, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 224);
  CHECK(dsEventSnapshotUnbind(reader));
  byte sentinel = 0;
  CHECK(dsSnapshotRead(snapshot, 0, &sentinel, 1));
  CHECK_EQ(sentinel, 0x76);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &sentinel, 1));
  CHECK_EQ(sentinel, 0x98);
  CHECK(dsEventRangeBegin(edit, snapshot, offset, 0, 0, DS_EVENT_STORE_SLOTS, true));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_DONE && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, offset));
  mismatches = 0;
  for (uint32_t i = 0; i < DS_EVENT_STORE_SLOTS; ++i) {
    byte segment = i / (16 * 15) + 1;
    byte step = (i / 15) % 16 + 1;
    byte lane = i % 15 + 1;
    if (dsEventSnapshotRead(&reader, segment, step, lane, observed) != DS_EVENT_ABSENT) ++mismatches;
  }
  CHECK_EQ(mismatches, 0u);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsSnapshotRead(snapshot, 0, &sentinel, 1));
  CHECK_EQ(sentinel, 0x76);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &sentinel, 1));
  CHECK_EQ(sentinel, 0x98);
}

TEST(ds_arranger_shift_mapping_matches_upstream_fixture) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/arranger_shift.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[128];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  unsigned position, destination, source;
  int shift;
  unsigned rows = 0;
  while (std::fgets(line, sizeof(line), file)) {
    CHECK_EQ(std::sscanf(line, "%u,%d,%u,%u", &position, &shift, &destination, &source), 4);
    CHECK_EQ(dsArrangerShiftSource(destination - 1, position, shift), (int)source - 1);
    ++rows;
  }
  std::fclose(file);
  CHECK_EQ(rows, 2048u);
  CHECK_EQ(dsArrangerShiftSource(0, 0, 1), -2);
  CHECK_EQ(dsArrangerShiftSource(64, 1, 1), -2);
  CHECK_EQ(dsArrangerShiftSource(0, 1, 0), -2);
}

TEST(ds_arranger_shift_transaction_moves_patterns_and_events_together) {
  linn::reset();
  const uint32_t arrangerOffset = 3;
  const uint32_t eventOffset = arrangerOffset + 64;
  std::vector<byte> source(eventOffset + DS_EVENT_STORE_BYTES + 2, 0);
  source[0] = 0x76; source.back() = 0x98;
  DsEventRecord event = {};
  event.operation = DS_PARAM_SET; event.order = 1; event.probability = 100;
  bool encodedAll = true;
  for (uint32_t segment = 0; segment < 64; ++segment) {
    source[arrangerOffset + segment] = segment % 4 + 1;
    for (uint32_t slot = 0; slot < 240; ++slot) {
      event.target = segment + 1;
      event.value = segment * 240 + slot + 1;
      if (!dsEventStoreEncode(&event, source.data() + eventOffset + (segment * 240 + slot) * DS_EVENT_STORE_RECORD_SIZE,
                              DS_EVENT_STORE_RECORD_SIZE)) encodedAll = false;
    }
  }
  CHECK(encodedAll);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  DsEventEdit edit;
  dsEventEditInit(edit);
  CHECK(!dsArrangerShiftBegin(edit, snapshot, arrangerOffset, arrangerOffset + 63, 2, 2));
  CHECK(!dsArrangerShiftBegin(edit, snapshot, arrangerOffset, eventOffset, 2, 0));
  fake.blocked = true;
  CHECK(!dsArrangerShiftBegin(edit, snapshot, arrangerOffset, eventOffset, 2, 2));
  fake.blocked = false;
  CHECK(dsArrangerShiftBegin(edit, snapshot, arrangerOffset, eventOffset, 2, 2));
  for (int i = 0; i < 20; ++i) dsEventEditService(edit);
  CHECK(dsEventEditCancel(edit));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLED);
  DsEventRecord observed = {};
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 64);
  CHECK_EQ(observed.value, 15360);
  CHECK(dsArrangerShiftBegin(edit, snapshot, arrangerOffset, eventOffset, 2, 2));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_WAITING && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(dsEventSnapshotRead(&reader, 64, 16, 15, observed), DS_EVENT_READY);
  CHECK_EQ(observed.target, 64);
  CHECK_EQ(observed.value, 15360);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  byte patterns[64];
  CHECK(dsSnapshotRead(snapshot, arrangerOffset, patterns, sizeof(patterns)));
  unsigned mismatches = 0;
  for (byte i = 0; i < 64; ++i) {
    int old = dsArrangerShiftSource(i, 2, 2);
    if (patterns[i] != (old < 0 ? 0 : old % 4 + 1)) ++mismatches;
    for (uint32_t slot = 0; slot < 240; ++slot) {
      DsEventRead result = dsEventSnapshotRead(&reader, i + 1, slot / 15 + 1, slot % 15 + 1, observed);
      if (old < 0 ? result != DS_EVENT_ABSENT : result != DS_EVENT_READY ||
          observed.target != old + 1 || observed.value != old * 240 + slot + 1) ++mismatches;
    }
  }
  CHECK_EQ(mismatches, 0u);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK(dsArrangerShiftBegin(edit, snapshot, arrangerOffset, eventOffset, 64, -2));
  for (int i = 0; i < 20000 && edit.status != DS_EVENT_EDIT_DONE && edit.status != DS_EVENT_EDIT_FAILED; ++i)
    dsEventEditService(edit);
  CHECK_EQ(edit.status, DS_EVENT_EDIT_DONE);
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  CHECK(dsSnapshotRead(snapshot, arrangerOffset, patterns, sizeof(patterns)));
  mismatches = 0;
  for (byte i = 0; i < 64; ++i) {
    int previous = dsArrangerShiftSource(i, 64, -2);
    int old = previous < 0 ? -1 : dsArrangerShiftSource(previous, 2, 2);
    if (patterns[i] != (old < 0 ? 0 : old % 4 + 1)) ++mismatches;
    for (uint32_t slot = 0; slot < 240; ++slot) {
      DsEventRead result = dsEventSnapshotRead(&reader, i + 1, slot / 15 + 1, slot % 15 + 1, observed);
      if (old < 0 ? result != DS_EVENT_ABSENT : result != DS_EVENT_READY ||
          observed.target != old + 1 || observed.value != old * 240 + slot + 1) ++mismatches;
    }
  }
  CHECK_EQ(mismatches, 0u);
  CHECK(dsEventSnapshotUnbind(reader));
  byte sentinel = 0;
  CHECK(dsSnapshotRead(snapshot, 0, &sentinel, 1));
  CHECK_EQ(sentinel, 0x76);
  CHECK(dsSnapshotRead(snapshot, source.size() - 1, &sentinel, 1));
  CHECK_EQ(sentinel, 0x98);
}

TEST(ds_live_arranger_shift_commits_coherently_and_preserves_conflicts) {
  linn::reset();
  const uint32_t arrangerOffset = 0, eventOffset = 64;
  std::vector<byte> source(eventOffset + DS_EVENT_STORE_BYTES, 0);
  for (byte i = 0; i < 64; ++i) source[i] = i % 4 + 1;
  DsEventRecord event = {};
  event.operation = DS_PARAM_SET; event.order = 1; event.probability = 100;
  event.target = 2; event.value = 42;
  CHECK(dsEventStoreEncode(&event, source.data() + eventOffset + 240 * DS_EVENT_STORE_RECORD_SIZE,
                           DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  memcpy(engine.arranger.raw, source.data(), 64);
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  engine.arranger.position = 2;
  engine.arranger.queued = 2;
  engine.arranger.loop = true;
  DsLiveArrangerShift task;
  dsLiveArrangerShiftInit(task);
  engine.arranger.raw[4] = 4;
  CHECK(!dsLiveArrangerShiftBegin(task, engine, snapshot, arrangerOffset, eventOffset, 2, 1));
  engine.arranger.raw[4] = source[4];
  DsEventSnapshotReader reader;
  dsEventSnapshotReaderInit(reader);
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  CHECK(dsLiveArrangerShiftBegin(task, engine, snapshot, arrangerOffset, eventOffset, 2, 1));
  for (int i = 0; i < 20000 && task.edit.status != DS_EVENT_EDIT_WAITING && task.status == DS_LIVE_SHIFT_RUNNING; ++i)
    dsLiveArrangerShiftService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  CHECK_EQ(task.status, DS_LIVE_SHIFT_RUNNING);
  CHECK_EQ(engine.arranger.raw[1], 2);
  DsEventRecord observed = {};
  CHECK_EQ(dsEventSnapshotRead(&reader, 2, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.value, 42);
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_RUNNING);
  CHECK(dsEventSnapshotUnbind(reader));
  CHECK_EQ(dsEventEditService(task.edit), DS_EVENT_EDIT_WAITING);
  CHECK_EQ(engine.arranger.raw[1], 2);
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_RUNNING);
  CHECK_EQ(engine.arranger.raw[1], 2);
  engine.runtime.lattice.pulsing = false;
  dsSurfaceRuntimeServicing = true;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_RUNNING);
  dsSurfaceRuntimeServicing = false;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_DONE);
  CHECK_EQ(engine.arranger.raw[0], 1);
  CHECK_EQ(engine.arranger.raw[1], 0);
  CHECK_EQ(engine.arranger.raw[2], 2);
  CHECK_EQ(engine.arranger.padded[1], 1);
  CHECK_EQ(engine.arranger.position, 2);
  CHECK_EQ(engine.arranger.queued, 2);
  CHECK(engine.arranger.loop);
  byte stored[64];
  CHECK(dsSnapshotRead(snapshot, arrangerOffset, stored, sizeof(stored)));
  CHECK(!memcmp(stored, engine.arranger.raw, sizeof(stored)));
  CHECK(dsEventSnapshotBind(reader, snapshot, eventOffset));
  CHECK_EQ(dsEventSnapshotRead(&reader, 2, 1, 1, observed), DS_EVENT_ABSENT);
  CHECK_EQ(dsEventSnapshotRead(&reader, 3, 1, 1, observed), DS_EVENT_READY);
  CHECK_EQ(observed.value, 42);
  CHECK(dsEventSnapshotUnbind(reader));

  CHECK(dsLiveArrangerShiftBegin(task, engine, snapshot, arrangerOffset, eventOffset, 4, -1));
  for (int i = 0; i < 20000 && task.edit.status != DS_EVENT_EDIT_WAITING && task.status == DS_LIVE_SHIFT_RUNNING; ++i)
    dsLiveArrangerShiftService(task);
  CHECK_EQ(task.edit.status, DS_EVENT_EDIT_WAITING);
  engine.arranger.raw[3] = 4;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_CONFLICT_CANCELLING);
  fake.blocked = true;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_CONFLICT_CANCELLING);
  fake.blocked = false;
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_CONFLICT);
  CHECK_EQ(engine.arranger.raw[3], 4);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(dsSnapshotRead(snapshot, arrangerOffset, stored, sizeof(stored)));
  CHECK_EQ(stored[3], 3);
  CHECK(!dsLiveArrangerShiftBegin(task, engine, snapshot, arrangerOffset, eventOffset, 4, -1));
  memcpy(engine.arranger.raw, stored, sizeof(stored));
  CHECK(dsArrangerRebuild(engine.arranger, 1));
  CHECK(dsLiveArrangerShiftBegin(task, engine, snapshot, arrangerOffset, eventOffset, 4, -1));
  for (int i = 0; i < 20; ++i) dsLiveArrangerShiftService(task);
  CHECK(dsLiveArrangerShiftCancel(task));
  CHECK_EQ(dsLiveArrangerShiftService(task), DS_LIVE_SHIFT_CANCELLED);
  CHECK_EQ(snapshot.status, DS_SNAPSHOT_READY);
  CHECK(!memcmp(engine.arranger.raw, stored, sizeof(stored)));
}

TEST(ds_canonical_event_source_materializes_shifted_map_and_handles_busy) {
  linn::reset();
  std::vector<byte> source(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord record = {};
  record.target = 42;
  record.order = 1;
  record.probability = 100;
  const uint32_t original = 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  CHECK(dsEventStoreEncode(&record, source.data() + original, DS_EVENT_STORE_RECORD_SIZE));
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot store;
  CHECK(dsSnapshotInit(store, device));
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
  CHECK(dsEventStoreTestSave(store, source));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  CHECK(dsEventSegmentMapShift(map, map, 2, 2));
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, store, 0, map));
  DsCanonicalEventSource canonical = {dsMappedEventReaderRead, &reader};
  const uint32_t mapped = 3u * 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  byte output[64];
  CHECK(dsCanonicalEventSourceRead(&canonical, mapped - 2, output, sizeof(output)));
  CHECK_EQ(canonical.status, DS_CANONICAL_READY);
  CHECK_EQ(output[0], 0);
  CHECK_EQ(output[1], 0);
  DsEventRecord decoded = {};
  CHECK_EQ(dsEventStoreDecode(output + 2, DS_EVENT_STORE_RECORD_SIZE, decoded), DS_EVENT_READY);
  CHECK_EQ(decoded.target, 42);
  for (byte i = 33; i < 64; ++i) CHECK_EQ(output[i], 0);
  memset(output, 0xa5, sizeof(output));
  fake.blocked = true;
  CHECK(!dsCanonicalEventSourceRead(&canonical, mapped - 2, output, sizeof(output)));
  CHECK_EQ(canonical.status, DS_CANONICAL_WAIT);
  for (byte i = 0; i < 64; ++i) CHECK_EQ(output[i], 0xa5);
  fake.blocked = false;
  CHECK(!dsCanonicalEventSourceRead(&canonical, DS_EVENT_STORE_BYTES - 1, output, 2));
  CHECK_EQ(canonical.status, DS_CANONICAL_INVALID);
  CHECK(dsMappedEventReaderUnbind(reader));
  CHECK(!dsCanonicalEventSourceRead(&canonical, mapped, output, 1));
  CHECK_EQ(canonical.status, DS_CANONICAL_CORRUPT);
}

TEST(ds_joined_source_streams_sections_and_commits_snapshot) {
  linn::reset();
  DsEventStoreTestDevice first = {std::vector<byte>({1, 2, 3}), false};
  DsEventStoreTestDevice second = {std::vector<byte>({4, 5, 6, 7}), false};
  DsJoinedSourcePart parts[] = {{dsEventStoreTestRead, &first, 3}, {dsEventStoreTestRead, &second, 4}};
  DsJoinedSource joined;
  CHECK(dsJoinedSourceInit(joined, parts, 2));
  CHECK_EQ(joined.length, 7);
  byte output[7] = {};
  CHECK(dsJoinedSourceRead(&joined, 0, output, sizeof(output)));
  const byte expected[] = {1, 2, 3, 4, 5, 6, 7};
  CHECK(!memcmp(output, expected, sizeof(output)));
  memset(output, 0xa5, sizeof(output));
  second.blocked = true;
  CHECK(!dsJoinedSourceRead(&joined, 0, output, sizeof(output)));
  CHECK_EQ(joined.failedPart, 1);
  for (byte i = 0; i < sizeof(output); ++i) CHECK_EQ(output[i], 0xa5);
  second.blocked = false;
  CHECK(dsJoinedSourceRead(&joined, 0, output, sizeof(output)));
  CHECK_EQ(joined.failedPart, 255);
  CHECK(!dsJoinedSourceRead(&joined, 6, output, 2));
  DsJoinedSourcePart invalid[] = {{dsEventStoreTestRead, &first, UINT32_MAX}, {dsEventStoreTestRead, &second, 1}};
  CHECK(!dsJoinedSourceInit(joined, invalid, 2));
  CHECK_EQ(joined.length, 7);
  DsEventStoreTestDevice target = {std::vector<byte>(128, 0xff), false};
  DsStoreDevice device = {&target, dsEventStoreTestRead, dsEventStoreTestWrite, 0, 128};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsSnapshotBeginWrite(snapshot, joined.length, dsJoinedSourceRead, &joined));
  while (snapshot.status == DS_SNAPSHOT_WRITING) CHECK(dsSnapshotWriteService(snapshot));
  CHECK(dsSnapshotBeginVerify(snapshot));
  while (snapshot.status == DS_SNAPSHOT_VERIFYING) CHECK(dsSnapshotVerifyService(snapshot));
  CHECK(dsSnapshotPublish(snapshot));
  memset(output, 0, sizeof(output));
  CHECK(dsSnapshotRead(snapshot, 0, output, sizeof(output)));
  CHECK(!memcmp(output, expected, sizeof(output)));
}

TEST(ds_snapshot_stream_waits_cancels_and_retries_ambiguous_publish) {
  linn::reset();
  byte firstBytes[40];
  memset(firstBytes, 11, sizeof(firstBytes));
  DsMemorySource first = {firstBytes, sizeof(firstBytes)};
  DsEventStoreTestDevice second = {std::vector<byte>(30, 22), false};
  DsJoinedSourcePart parts[] = {{dsMemorySourceRead, &first, sizeof(firstBytes)},
                                {dsEventStoreTestRead, &second, 30}};
  DsJoinedSource source;
  CHECK(dsJoinedSourceInit(source, parts, 2));
  DsEventStoreTestDevice target = {std::vector<byte>(256, 0xff), false};
  DsStoreDevice device = {&target, dsEventStoreTestRead, dsEventStoreTestWrite, 0, 256};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  std::vector<byte> oldData(70, 9);
  CHECK(dsEventStoreTestSave(snapshot, oldData));
  DsSnapshotStream task;
  dsSnapshotStreamInit(task);
  CHECK(dsSnapshotStreamBegin(task, snapshot, source));
  second.blocked = true;
  for (byte i = 0; i < 8; ++i) dsSnapshotStreamService(task);
  CHECK_EQ(task.status, DS_STREAM_WRITING);
  CHECK_EQ(source.failedPart, 1);
  CHECK(dsSnapshotStreamCancel(task, true));
  CHECK_EQ(dsSnapshotStreamService(task), DS_STREAM_FAILED);
  byte check[70];
  CHECK(dsSnapshotRead(snapshot, 0, check, 40));
  CHECK(dsSnapshotRead(snapshot, 40, check + 40, 30));
  for (byte i = 0; i < sizeof(check); ++i) CHECK_EQ(check[i], 9);
  second.blocked = false;
  CHECK(dsSnapshotStreamBegin(task, snapshot, source));
  for (int i = 0; i < 100 && task.status != DS_STREAM_PUBLISHING; ++i) dsSnapshotStreamService(task);
  CHECK_EQ(task.status, DS_STREAM_PUBLISHING);
  target.ambiguousCommit = true;
  CHECK_EQ(dsSnapshotStreamService(task), DS_STREAM_PUBLISHING);
  CHECK(task.commitAttempted);
  CHECK(!dsSnapshotStreamCancel(task, false));
  CHECK_EQ(dsSnapshotStreamService(task), DS_STREAM_DONE);
  CHECK(dsSnapshotRead(snapshot, 0, check, 40));
  CHECK(dsSnapshotRead(snapshot, 40, check + 40, 30));
  for (byte i = 0; i < 40; ++i) CHECK_EQ(check[i], 11);
  for (byte i = 40; i < 70; ++i) CHECK_EQ(check[i], 22);
}

TEST(ds_snapshot_upload_preserves_old_bank_and_checks_transfer_crc) {
  linn::reset();
  DsEventStoreTestDevice target = {std::vector<byte>(512, 0xff), false};
  DsStoreDevice device = {&target, dsEventStoreTestRead, dsEventStoreTestWrite, 0, 512};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  std::vector<byte> oldData(100, 9), candidate(100, 42);
  CHECK(dsEventStoreTestSave(snapshot, oldData));
  snapshot.protectedBank = snapshot.latestBank;
  byte oldBank = snapshot.latestBank;
  DsSnapshotUpload upload;
  dsSnapshotUploadInit(upload);
  uint32_t crc = ~dsStoreCrc(0xffffffffu, candidate.data(), candidate.size());
  CHECK(dsSnapshotUploadBegin(upload, snapshot, candidate.size(), crc ^ 1));
  CHECK(!dsSnapshotUploadOffer(upload, 1, candidate.data(), 64));
  CHECK(dsSnapshotUploadOffer(upload, 0, candidate.data(), 64));
  target.blocked = true;
  for (int i = 0; i < 5; ++i) dsSnapshotUploadService(upload);
  CHECK_EQ(upload.cursor, 0u);
  CHECK(upload.pending);
  target.blocked = false;
  for (int i = 0; i < 5 && upload.cursor == 0; ++i) dsSnapshotUploadService(upload);
  CHECK_EQ(upload.cursor, 64u);
  CHECK(dsSnapshotUploadOffer(upload, 64, candidate.data() + 64, 36));
  for (int i = 0; i < 100 && upload.status != DS_UPLOAD_FAILED; ++i) dsSnapshotUploadService(upload);
  CHECK_EQ(upload.status, DS_UPLOAD_FAILED);
  CHECK_EQ(snapshot.latestBank, oldBank);
  byte readback[64];
  CHECK(dsSnapshotRead(snapshot, 0, readback, sizeof(readback)));
  for (byte value : readback) CHECK_EQ(value, 9);

  dsSnapshotUploadInit(upload);
  CHECK(dsSnapshotUploadBegin(upload, snapshot, candidate.size(), crc));
  CHECK(dsSnapshotUploadOffer(upload, 0, candidate.data(), 64));
  for (int i = 0; i < 10 && upload.cursor == 0; ++i) dsSnapshotUploadService(upload);
  CHECK_EQ(upload.cursor, 64u);
  CHECK(dsSnapshotUploadOffer(upload, 64, candidate.data() + 64, 36));
  for (int i = 0; i < 100 && upload.status != DS_UPLOAD_DONE; ++i) dsSnapshotUploadService(upload);
  CHECK_EQ(upload.status, DS_UPLOAD_DONE);
  CHECK_EQ(snapshot.protectedBank, oldBank);
  CHECK(snapshot.latestBank != oldBank);
  CHECK(dsSnapshotRead(snapshot, 0, readback, sizeof(readback)));
  for (byte value : readback) CHECK_EQ(value, 42);
}

TEST(ds_song_event_lease_pins_backing_and_metadata_until_release) {
  linn::reset();
  std::vector<byte> events(DS_EVENT_STORE_BYTES, 0);
  DsEventRecord event = {};
  event.target = DS_TARGET_TONIC;
  for (uint32_t slot = 0; slot < DS_EVENT_STORE_SLOTS; ++slot) {
    event.target = slot == 1 ? DS_TARGET_MIDI_EVENT_END - 1 : DS_TARGET_TONIC;
    event.order = slot % 2 + 1;
    event.probability = slot % 101;
    event.value = slot == 1 ? 128 : (int32_t)(slot % 25) - 12;
    CHECK(dsEventStoreEncode(&event, events.data() + slot * DS_EVENT_STORE_RECORD_SIZE, DS_EVENT_STORE_RECORD_SIZE));
  }
  DsEventStoreTestDevice eventFake = {std::vector<byte>((events.size() + 24) * 2, 0xff), false};
  DsStoreDevice eventDevice = {&eventFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)eventFake.data.size()};
  DsSnapshot backing;
  CHECK(dsSnapshotInit(backing, eventDevice));
  CHECK(dsSnapshotBeginScan(backing));
  while (backing.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(backing));
  CHECK(dsEventStoreTestSave(backing, events));
  DsEventSegmentMap map;
  dsEventSegmentMapIdentity(map);
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  CHECK(dsMappedEventReaderBind(reader, backing, 0, map));
  byte arranger[64] = {};
  arranger[0] = 3;
  DsMappedManifest manifest;
  CHECK(dsMappedManifestCreate(manifest, reader, arranger));
  CHECK(dsMappedEventReaderUnbind(reader));
  std::vector<byte> metadataBytes(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(manifest, metadataBytes.data(), metadataBytes.size()));
  DsEventStoreTestDevice metadataFake = {std::vector<byte>(512, 0xff), false};
  DsStoreDevice metadataDevice = {&metadataFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, 512};
  DsSnapshot metadata;
  CHECK(dsSnapshotInit(metadata, metadataDevice));
  CHECK(dsSnapshotBeginScan(metadata));
  while (metadata.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(metadata));
  CHECK(dsEventStoreTestSave(metadata, metadataBytes));
  DsMappedEventPhase phase = {};
  phase.metadata = &metadata;
  phase.backing = &backing;
  phase.manifest = &manifest;
  DsSongEventLease lease;
  dsSongEventLeaseInit(lease);
  manifest.arranger[0] = 2;
  bool acceptedStaleLease = dsSongEventLeaseBegin(lease, phase);
  CHECK(!acceptedStaleLease);
  if (acceptedStaleLease) CHECK(dsSongEventLeaseRelease(lease));
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  manifest.arranger[0] = 3;
  metadataFake.blocked = true;
  CHECK(!dsSongEventLeaseBegin(lease, phase));
  CHECK_EQ(metadata.pins, 0);
  metadataFake.blocked = false;
  CHECK(dsSongEventLeaseBegin(lease, phase));
  CHECK_EQ(metadata.pins, 1);
  CHECK_EQ(backing.pins, 1);
  CHECK_EQ(lease.arranger[0], 3);
  byte encoded[DS_EVENT_STORE_RECORD_SIZE];
  CHECK(dsSongEventLeaseRead(&lease, 0, encoded, sizeof(encoded)));
  DsEventRecord decoded = {};
  CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), decoded), DS_EVENT_READY);
  CHECK_EQ(decoded.target, DS_TARGET_TONIC);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  engine.arranger.raw[0] = 3;
  engine.arrangerEnabled = true;
  engine.chord.activePattern = 2;
  engine.tracks[0].sequence.cursor.activePattern = 1;
  engine.tracks[1].sequence.cursor.activePattern = 2;
  engine.tracks[2].sequence.cursor.activePattern = 3;
  engine.selectedTrack = 2;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_MIDI_DYNAMICS, false, 31.25), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 72.75), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, 10), DS_PARAM_READY);
  DsGeneratorSong song = {};
  song.chordAlgorithm = 1;
  song.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &song;
  engine.generator = &generator;
  DsVirtualCvBank virtualBank;
  CHECK(dsVirtualCvBankInit(virtualBank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualBank));
  DsSongSettingsImage image;
  dsSongSettingsImageInit(image);
  DsSongSettingsScratch scratch;
  CHECK(dsSongSettingsCapture(engine, lease, image, scratch));
  CHECK(image.valid);
  CHECK(memcmp(image.pattern, "DSP1", 4) == 0);
  CHECK(memcmp(image.midi, "DSI2", 4) == 0);
  CHECK(memcmp(image.cv, "DSH1", 4) == 0);
  engine.arranger.raw[0] = 2;
  CHECK(!dsSongSettingsCapture(engine, lease, image, scratch));
  CHECK(!image.valid);
  engine.arranger.raw[0] = 3;
  engine.ccRoutes[0].enabled = true;
  engine.ccRoutes[0].channel = 1;
  engine.ccRoutes[0].control = 10;
  virtualBank.ccRoutes[0].enabled = true;
  virtualBank.ccRoutes[0].channel = 1;
  virtualBank.ccRoutes[0].control = 10;
  CHECK(!dsSongSettingsCapture(engine, lease, image, scratch));
  CHECK(!image.valid);
  engine.ccRoutes[0].enabled = false;
  virtualBank.ccRoutes[0].enabled = false;
  CHECK(dsSongSettingsCapture(engine, lease, image, scratch));
  std::vector<byte> chordBytes(DS_CHORD_STORE_BYTES, 0);
  for (uint32_t slot = 0; slot < DS_CHORD_STORE_SLOTS; ++slot)
    CHECK(dsChordStoreEncode(slot % 34 + 1, (slot * 4241u) & 0xffffffu,
                             chordBytes.data() + slot * DS_CHORD_STORE_RECORD_SIZE, DS_CHORD_STORE_RECORD_SIZE));
  CHECK(dsChordStoreEncode(12, 0x010891, chordBytes.data(), DS_CHORD_STORE_RECORD_SIZE));
  DsEventStoreTestDevice chordFake = {std::vector<byte>((chordBytes.size() + 24) * 2, 0xff), false};
  DsStoreDevice chordDevice = {&chordFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)chordFake.data.size()};
  DsSnapshot chordSnapshot;
  CHECK(dsSnapshotInit(chordSnapshot, chordDevice));
  CHECK(dsSnapshotBeginScan(chordSnapshot));
  while (chordSnapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(chordSnapshot));
  CHECK(dsEventStoreTestSave(chordSnapshot, chordBytes));
  DsSnapshotSliceLease chordLease;
  dsSnapshotSliceLeaseInit(chordLease);
  CHECK(dsSnapshotSliceLeaseBegin(chordLease, chordSnapshot, 0, DS_CHORD_STORE_BYTES));
  DsSongSource source;
  dsSongSourceInit(source);
  ++image.eventGeneration;
  bool acceptedStaleImage = dsSongSourceBegin(source, image, lease, chordLease);
  CHECK(!acceptedStaleImage);
  if (acceptedStaleImage) CHECK(dsSongSourceEnd(source));
  --image.eventGeneration;
  CHECK(dsSongSourceBegin(source, image, lease, chordLease));
  CHECK_EQ(source.joined.length, DS_SONG_SOURCE_BYTES);
  CHECK(!dsSongSettingsCapture(engine, lease, image, scratch));
  CHECK(image.valid);
  CHECK(!dsSongEventLeaseRelease(lease));
  CHECK(!dsSnapshotSliceLeaseRelease(chordLease));
  lease.inUse = false;
  byte lockCheck = 0xa5;
  CHECK(!dsSongSourceRead(&source, 0, &lockCheck, 1));
  CHECK_EQ(source.status, DS_CANONICAL_CORRUPT);
  CHECK_EQ(lockCheck, 0xa5);
  lease.inUse = true;
  DsEventStoreTestDevice songFake = {std::vector<byte>((DS_SONG_SOURCE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice songDevice = {&songFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)songFake.data.size()};
  DsSnapshot songSnapshot;
  CHECK(dsSnapshotInit(songSnapshot, songDevice));
  CHECK(dsSnapshotBeginScan(songSnapshot));
  while (songSnapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(songSnapshot));
  DsSongSaveTask save;
  dsSongSaveInit(save);
  CHECK(!dsSongSaveBegin(save, source, backing));
  CHECK(dsSongSaveBegin(save, source, songSnapshot));
  CHECK(!dsSongSourceEnd(source));
  for (int i = 0; i < 30000 && save.stream.status != DS_STREAM_DONE && save.stream.status != DS_STREAM_FAILED; ++i)
    dsSongSaveService(save);
  CHECK_EQ(save.stream.status, DS_STREAM_DONE);
  byte header[DS_SONG_SOURCE_HEADER_BYTES];
  CHECK(dsSnapshotRead(songSnapshot, 0, header, sizeof(header)));
  CHECK(!memcmp(header, "DST5", 4));
  CHECK_EQ(dsStoreGet32(header + 4), DS_SONG_SOURCE_BYTES);
  CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES, encoded, sizeof(encoded)));
  CHECK_EQ(dsEventStoreDecode(encoded, sizeof(encoded), decoded), DS_EVENT_READY);
  CHECK_EQ(decoded.target, DS_TARGET_TONIC);
  byte chord[DS_CHORD_STORE_RECORD_SIZE];
  CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES, chord, sizeof(chord)));
  CHECK(!memcmp(chord, chordBytes.data(), sizeof(chord)));
  byte copied[64];
  for (uint32_t offset = 0; offset < DS_EVENT_STORE_BYTES; offset += sizeof(copied)) {
    uint16_t count = DS_EVENT_STORE_BYTES - offset > sizeof(copied) ? sizeof(copied) : DS_EVENT_STORE_BYTES - offset;
    CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES + offset, copied, count));
    CHECK(!memcmp(copied, events.data() + offset, count));
  }
  for (uint32_t offset = 0; offset < DS_CHORD_STORE_BYTES; offset += sizeof(copied)) {
    uint16_t count = DS_CHORD_STORE_BYTES - offset > sizeof(copied) ? sizeof(copied) : DS_CHORD_STORE_BYTES - offset;
    CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + offset, copied, count));
    CHECK(!memcmp(copied, chordBytes.data() + offset, count));
  }
  byte magic[4];
  CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES, magic, sizeof(magic)));
  CHECK(!memcmp(magic, "DSP1", 4));
  DsSnapshotSliceLease loadedLease;
  dsSnapshotSliceLeaseInit(loadedLease);
  CHECK(dsSnapshotSliceLeaseBegin(loadedLease, songSnapshot, 0, DS_SONG_SOURCE_BYTES));
  DsSongSettingsImage loaded;
  dsSongSettingsImageInit(loaded);
  DsSongSettingsScratch loadScratch;
  DsSongInspectTask inspect;
  dsSongInspectInit(inspect);
  CHECK(dsSongInspectBegin(inspect, loadedLease, engine, loaded, loadScratch));
  CHECK(!dsSnapshotSliceLeaseRelease(loadedLease));
  songFake.blocked = true;
  CHECK_EQ(dsSongInspectService(inspect), DS_INSPECT_HEADER);
  CHECK_EQ(loadedLease.status, DS_CANONICAL_WAIT);
  songFake.blocked = false;
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_DONE);
  CHECK(loaded.valid);
  CHECK(!memcmp(loaded.pattern, image.pattern, sizeof(image.pattern)));
  uint32_t expectedEventCrc = 0xffffffffu, expectedChordCrc = 0xffffffffu;
  for (uint32_t offset = 0; offset < events.size(); offset += sizeof(copied)) {
    uint16_t count = events.size() - offset > sizeof(copied) ? sizeof(copied) : events.size() - offset;
    expectedEventCrc = dsStoreCrc(expectedEventCrc, events.data() + offset, count);
  }
  for (uint32_t offset = 0; offset < chordBytes.size(); offset += sizeof(copied)) {
    uint16_t count = chordBytes.size() - offset > sizeof(copied) ? sizeof(copied) : chordBytes.size() - offset;
    expectedChordCrc = dsStoreCrc(expectedChordCrc, chordBytes.data() + offset, count);
  }
  CHECK_EQ(inspect.eventCrc, expectedEventCrc);
  CHECK_EQ(inspect.chordCrc, expectedChordCrc);
  DsEventStoreTestDevice extractedEventsFake = {std::vector<byte>((DS_EVENT_STORE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice extractedEventsDevice = {&extractedEventsFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0,
    (uint32_t)extractedEventsFake.data.size()};
  DsSnapshot extractedEvents;
  CHECK(dsSnapshotInit(extractedEvents, extractedEventsDevice));
  CHECK(dsSnapshotBeginScan(extractedEvents));
  while (extractedEvents.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(extractedEvents));
  DsSongExtractTask extract;
  dsSongExtractInit(extract);
  CHECK(dsSongExtractBegin(extract, inspect, loadedLease, extractedEvents, false));
  CHECK(!dsSnapshotSliceLeaseRelease(loadedLease));
  for (int i = 0; i < 30000 && extract.active; ++i) dsSongExtractService(extract);
  CHECK_EQ(extract.stream.status, DS_STREAM_DONE);
  CHECK_EQ(extractedEvents.latestCrc, ~expectedEventCrc);
  DsEventStoreTestDevice extractedChordsFake = {std::vector<byte>((DS_CHORD_STORE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice extractedChordsDevice = {&extractedChordsFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0,
    (uint32_t)extractedChordsFake.data.size()};
  DsSnapshot extractedChords;
  CHECK(dsSnapshotInit(extractedChords, extractedChordsDevice));
  CHECK(dsSnapshotBeginScan(extractedChords));
  while (extractedChords.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(extractedChords));
  uint32_t changedChord = songSnapshot.device.base + songSnapshot.latestBank * songSnapshot.bankSize + 24 +
    DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES;
  songFake.data[changedChord] ^= 1;
  CHECK(dsSongExtractBegin(extract, inspect, loadedLease, extractedChords, true));
  for (int i = 0; i < 30000 && extract.active; ++i) dsSongExtractService(extract);
  CHECK_EQ(extract.stream.status, DS_STREAM_FAILED);
  CHECK(!extractedChords.found);
  songFake.data[changedChord] ^= 1;
  CHECK(dsSongExtractBegin(extract, inspect, loadedLease, extractedChords, true));
  for (int i = 0; i < 30000 && extract.active; ++i) dsSongExtractService(extract);
  CHECK_EQ(extract.stream.status, DS_STREAM_DONE);
  CHECK_EQ(extractedChords.latestCrc, ~expectedChordCrc);
  byte preparedManifest[DS_MAPPED_MANIFEST_BYTES];
  CHECK(dsSongManifestPrepare(inspect, extractedEvents, preparedManifest, sizeof(preparedManifest)));
  DsMappedManifest prepared;
  CHECK(dsMappedManifestDecode(prepared, preparedManifest, sizeof(preparedManifest), extractedEvents));
  CHECK_EQ(prepared.arranger[0], image.pattern[4 + 64 + 4 + 3 * (128 + 4 + 24)]);
  loaded.pattern[4] ^= 1;
  CHECK(!dsSongManifestPrepare(inspect, extractedEvents, preparedManifest, sizeof(preparedManifest)));
  loaded.pattern[4] ^= 1;
  // Exercise the four stores and root together on one simulated 2 MiB device.
  DsEventStoreTestDevice unifiedFake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  DsStoreDevice unifiedDevice = dsEventStoreTestBacking(unifiedFake);
  DsStorageLayout unifiedLayout;
  CHECK(dsStorageLayoutInit(unifiedLayout, unifiedDevice));
  DsStoreDevice* unifiedRegions[] = {&unifiedLayout.events, &unifiedLayout.chords, &unifiedLayout.manifest,
    &unifiedLayout.staging, &unifiedLayout.root};
  DsSnapshot unifiedStores[5];
  for (byte i = 0; i < 5; ++i) {
    CHECK(dsSnapshotInit(unifiedStores[i], *unifiedRegions[i]));
    CHECK(dsSnapshotBeginScan(unifiedStores[i]));
    while (unifiedStores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(unifiedStores[i]));
  }
  DsSnapshotStream unifiedCopy;
  dsSnapshotStreamInit(unifiedCopy);
  bool copyStarted = dsSnapshotStreamBeginSource(unifiedCopy, unifiedStores[3], dsSnapshotSliceLeaseRead,
                                                  &loadedLease, DS_SONG_SOURCE_BYTES);
  CHECK(copyStarted);
  if (!copyStarted) return;
  for (int i = 0; i < 30000 && unifiedCopy.status != DS_STREAM_PUBLISHING && unifiedCopy.status != DS_STREAM_FAILED; ++i)
    dsSnapshotStreamService(unifiedCopy);
  CHECK_EQ(unifiedCopy.status, DS_STREAM_PUBLISHING);
  CHECK_EQ(unifiedStores[3].expectedCrc, loadedLease.crc);
  CHECK_EQ(dsSnapshotStreamService(unifiedCopy), DS_STREAM_DONE);
  DsSnapshotSliceLease unifiedLease;
  dsSnapshotSliceLeaseInit(unifiedLease);
  CHECK(dsSnapshotSliceLeaseBegin(unifiedLease, unifiedStores[3], 0, DS_SONG_SOURCE_BYTES));
  DsSongSettingsImage unifiedImage;
  dsSongSettingsImageInit(unifiedImage);
  DsEngine unifiedCandidate;
  DsTestRandom unifiedRandom = {};
  CHECK(dsTestEngineInit(unifiedCandidate, unifiedRandom));
  unifiedCandidate.runtime.lattice.enabled = false;
  DsVirtualCvBank unifiedVirtual;
  CHECK(dsVirtualCvBankInit(unifiedVirtual, 0));
  CHECK(dsEngineAttachVirtualCv(unifiedCandidate, unifiedVirtual));
  DsGeneratorSong unifiedGeneratorSong = {};
  DsGeneratorEvent unifiedGenerator = {};
  unifiedGenerator.bound = true;
  unifiedGenerator.song = &unifiedGeneratorSong;
  unifiedCandidate.generator = &unifiedGenerator;
  DsSongInspectTask unifiedInspect;
  dsSongInspectInit(unifiedInspect);
  CHECK(dsSongInspectBegin(unifiedInspect, unifiedLease, unifiedCandidate, unifiedImage, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(unifiedInspect.status); ++i) dsSongInspectService(unifiedInspect);
  CHECK_EQ(unifiedInspect.status, DS_INSPECT_DONE);
  // Reuse the inspected engine's storage for the quarantined candidate.
  CHECK(dsEngineDetachVirtualCv(unifiedCandidate));
  unifiedCandidate.generator = NULL;
  CHECK(dsTestEngineInit(unifiedCandidate, unifiedRandom));
  unifiedCandidate.runtime.lattice.enabled = false;
  CHECK(dsVirtualCvBankInit(unifiedVirtual, 0));
  CHECK(dsEngineAttachVirtualCv(unifiedCandidate, unifiedVirtual));
  unifiedCandidate.generator = &unifiedGenerator;
  DsSnapshot* unifiedCandidates[] = {&unifiedStores[0], &unifiedStores[1], &unifiedStores[2],
                                      &unifiedStores[3], &unifiedStores[4]};
  DsSongTransaction transaction;
  dsSongTransactionInit(transaction);
  CHECK(!dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, false));
  CHECK(dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, true));
  CHECK(dsSongTransactionCancel(transaction));
  CHECK_EQ(transaction.status, DS_SONG_TX_CANCELLED);
  CHECK(dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, true));
  CHECK_EQ(dsSongTransactionService(transaction), DS_SONG_TX_EVENTS);
  CHECK(transaction.started);
  CHECK_EQ(dsSongTransactionService(transaction), DS_SONG_TX_EVENTS);
  CHECK(dsSongTransactionCancel(transaction));
  for (int step = 0; step < 10 && transaction.status == DS_SONG_TX_EVENTS; ++step)
    dsSongTransactionService(transaction);
  CHECK_EQ(transaction.status, DS_SONG_TX_CANCELLED);
  CHECK_EQ(unifiedStores[4].status, DS_SNAPSHOT_EMPTY);
  CHECK(!unifiedImage.inUse);
  CHECK(!unifiedLease.inUse);
  CHECK(dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, true));
  transaction.requestLow = 0x89abcdefu;
  transaction.requestHigh = 0x01234567u;
  linn::drainMidi();
  bool poisonedManifestScratch = false;
  for (int step = 0; step < 100000 && transaction.status >= DS_SONG_TX_EVENTS &&
       transaction.status <= DS_SONG_TX_ROOT; ++step) {
    if (!poisonedManifestScratch && transaction.status == DS_SONG_TX_MANIFEST && !transaction.started) {
      memset(&transaction.job, 0xff, sizeof(transaction.job));
      poisonedManifestScratch = true;
    }
    dsSongTransactionService(transaction);
  }
  CHECK(poisonedManifestScratch);
  CHECK_EQ(transaction.status, DS_SONG_TX_DONE);
  CHECK_EQ(unifiedCandidate.chord.activePattern, 2);
  CHECK_EQ(unifiedCandidate.tracks[0].sequence.cursor.activePattern, 1);
  CHECK_EQ(unifiedCandidate.tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(unifiedCandidate.tracks[2].sequence.cursor.activePattern, 3);
  CHECK_EQ(unifiedCandidate.dedupeTicks, 48);
  CHECK(unifiedCandidate.midiHarmonizer.dynamics == 31.25);
  CHECK(unifiedCandidate.cvHarmonizer.config.dynamics == 72.75);
  CHECK(midiOutQueue.empty());
  uint32_t committedRootGeneration = unifiedStores[4].latestGeneration;
  CHECK(dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, true));
  for (int step = 0; step < 100000 && transaction.status >= DS_SONG_TX_EVENTS &&
       transaction.status < DS_SONG_TX_APPLY; ++step) dsSongTransactionService(transaction);
  CHECK_EQ(transaction.status, DS_SONG_TX_APPLY);
  unifiedCandidate.runtime.lattice.enabled = true;
  CHECK_EQ(dsSongTransactionService(transaction), DS_SONG_TX_FAILED);
  unifiedCandidate.runtime.lattice.enabled = false;
  CHECK_EQ(unifiedStores[4].latestGeneration, committedRootGeneration);
  CHECK_EQ(unifiedStores[0].protectedBank, 1 - unifiedStores[0].latestBank);
  ++unifiedStores[4].pins;
  CHECK(!dsSongTransactionRollbackBegin(transaction));
  CHECK(unifiedLease.active);
  --unifiedStores[4].pins;
  CHECK(dsSongTransactionRollbackBegin(transaction));
  CHECK(!unifiedLease.active);
  CHECK(!dsSongTransactionBegin(transaction, unifiedInspect, unifiedCandidate, unifiedCandidates, true));
  for (int step = 0; step < 100000 && transaction.status == DS_SONG_TX_RECOVERING; ++step)
    dsSongTransactionRollbackService(transaction);
  CHECK_EQ(transaction.status, DS_SONG_TX_RECOVERED);
  CHECK_EQ(unifiedStores[0].latestBank, unifiedStores[0].protectedBank);
  CHECK_EQ(unifiedStores[0].latestGeneration, 0u);
  DsStorageBootTask unifiedBoot;
  CHECK(dsStorageBootInit(unifiedBoot, unifiedDevice));
  CHECK(dsStorageBootBegin(unifiedBoot));
  for (int i = 0; i < 100000 && (unifiedBoot.status == DS_STORAGE_BOOT_SCANNING ||
       unifiedBoot.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(unifiedBoot);
  CHECK_EQ(unifiedBoot.status, DS_STORAGE_BOOT_READY);
  DsSnapshot* rebootedStores = unifiedBoot.stores;
  uint32_t importedCandidateCrc = unifiedBoot.recovery.record.references[3].crc;
  CHECK_EQ(rebootedStores[0].latestCrc, ~expectedEventCrc);
  CHECK_EQ(rebootedStores[1].latestCrc, ~expectedChordCrc);
  byte rebootedManifest[DS_MAPPED_MANIFEST_BYTES];
  CHECK(dsSnapshotRead(rebootedStores[2], 0, rebootedManifest, 64));
  CHECK(dsSnapshotRead(rebootedStores[2], 64, rebootedManifest + 64, 64));
  CHECK(dsSnapshotRead(rebootedStores[2], 128, rebootedManifest + 128, DS_MAPPED_MANIFEST_BYTES - 128));
  DsMappedManifest rebootedMapped;
  CHECK(dsMappedManifestDecode(rebootedMapped, rebootedManifest, sizeof(rebootedManifest), rebootedStores[0]));
  DsBootLoadTask populatedLoad;
  dsBootLoadInit(populatedLoad);
  CHECK(dsBootLoadBegin(populatedLoad, unifiedBoot, unifiedCandidate, unifiedImage, loadScratch, true));
  for (int step = 0; step < 100000 && populatedLoad.status < DS_BOOT_LOAD_EVENTS; ++step)
    dsBootLoadService(populatedLoad);
  CHECK_EQ(populatedLoad.status, DS_BOOT_LOAD_EVENTS);
  byte firstSegment = populatedLoad.reader.map.segment[0];
  populatedLoad.reader.map.segment[0] = populatedLoad.reader.map.segment[1];
  populatedLoad.reader.map.segment[1] = firstSegment;
  for (int step = 0; step < 100000 && populatedLoad.status == DS_BOOT_LOAD_EVENTS; ++step)
    dsBootLoadService(populatedLoad);
  CHECK_EQ(populatedLoad.status, DS_BOOT_LOAD_FAILED);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(rebootedStores[i].pins, 0);
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_TONIC, false, 3), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_MIDI_DYNAMICS, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_CV_DYNAMICS, false, 6), DS_PARAM_READY);
  CHECK(dsBootLoadBegin(populatedLoad, unifiedBoot, unifiedCandidate, unifiedImage, loadScratch, true));
  linn::drainMidi();
  for (int step = 0; step < 100000 && populatedLoad.status >= DS_BOOT_LOAD_INSPECT &&
       populatedLoad.status <= DS_BOOT_LOAD_APPLY; ++step) dsBootLoadService(populatedLoad);
  CHECK_EQ(populatedLoad.status, DS_BOOT_LOAD_DONE);
  CHECK_EQ(unifiedCandidate.harmony.tonic, 0);
  CHECK_EQ(unifiedCandidate.chord.activePattern, 2);
  CHECK_EQ(unifiedCandidate.tracks[2].sequence.cursor.activePattern, 3);
  CHECK(unifiedCandidate.midiHarmonizer.dynamics == 31.25);
  CHECK(unifiedCandidate.cvHarmonizer.config.dynamics == 72.75);
  CHECK(midiOutQueue.empty());
  for (byte i = 0; i < 5; ++i) CHECK_EQ(rebootedStores[i].pins, 0);
  byte originalProtection = unifiedBoot.stores[0].protectedBank;
  unifiedBoot.stores[0].protectedBank = 1 - originalProtection;
  CHECK(!dsLiveEditReserve(unifiedBoot));
  unifiedBoot.stores[0].protectedBank = originalProtection;
  CHECK(dsLiveEditReserve(unifiedBoot));
  CHECK_EQ(unifiedBoot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(!dsLiveEditReserve(unifiedBoot));
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_TONIC, false, 5), DS_PARAM_READY);
  // Publish a physically reordered bank with a matching non-identity map.
  // The logical song stays identical to the staged canonical event stream.
  DsTestSwapSource swapSource = {&rebootedStores[0]};
  DsSnapshotStream swapStream;
  dsSnapshotStreamInit(swapStream);
  CHECK(dsSnapshotStreamBeginSource(swapStream, rebootedStores[0], dsTestSwapSegmentsRead,
                                    &swapSource, DS_EVENT_STORE_BYTES));
  for (int step = 0; step < 40000 && swapStream.status != DS_STREAM_DONE &&
       swapStream.status != DS_STREAM_FAILED; ++step) dsSnapshotStreamService(swapStream);
  CHECK_EQ(swapStream.status, DS_STREAM_DONE);
  DsMappedEventReader swappedReader;
  dsMappedEventReaderInit(swappedReader);
  DsEventSegmentMap swappedMap;
  dsEventSegmentMapIdentity(swappedMap);
  swappedMap.segment[0] = 1;
  swappedMap.segment[1] = 0;
  CHECK(dsMappedEventReaderBind(swappedReader, rebootedStores[0], 0, swappedMap));
  DsMappedManifest swappedManifest;
  CHECK(dsMappedManifestCreate(swappedManifest, swappedReader, rebootedMapped.arranger));
  CHECK(dsMappedEventReaderUnbind(swappedReader));
  std::vector<byte> swappedBytes(DS_MAPPED_MANIFEST_BYTES);
  CHECK(dsMappedManifestEncode(swappedManifest, swappedBytes.data(), swappedBytes.size()));
  CHECK(dsEventStoreTestSave(rebootedStores[2], swappedBytes));
  uint32_t oldRootGeneration = rebootedStores[4].latestGeneration;
  DsBlankFinishTask liveCommit;
  dsBlankFinishInit(liveCommit);
  unifiedCandidate.chord.hasCurrentChord = true;
  CHECK(!dsSongCandidateIdle(unifiedCandidate));
  CHECK(dsSongCaptureIdle(unifiedCandidate));
  unifiedCandidate.runtime.notes.activeCount = 1;
  CHECK(!dsLiveCommitBegin(liveCommit, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  unifiedCandidate.runtime.notes.activeCount = 0;
  CHECK(dsLiveCommitBegin(liveCommit, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  CHECK(unifiedBoot.liveWriter);
  DsRootRecoveryTask busyRollback;
  dsRootRecoveryInit(busyRollback);
  CHECK(!dsLiveEditRollbackBegin(busyRollback, unifiedBoot));
  CHECK_EQ(dsBlankFinishService(liveCommit), DS_BLANK_FINISH_SAVING);
  CHECK(dsBlankFinishCancel(liveCommit));
  for (int step = 0; step < 10 && liveCommit.status == DS_BLANK_FINISH_SAVING; ++step)
    dsBlankFinishService(liveCommit);
  CHECK_EQ(liveCommit.status, DS_BLANK_FINISH_CANCELLED);
  CHECK(!unifiedBoot.liveWriter);
  CHECK(unifiedBoot.liveReserved);
  CHECK_EQ(rebootedStores[4].latestGeneration, oldRootGeneration);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(rebootedStores[i].pins, 0);
  CHECK(dsLiveCommitBegin(liveCommit, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  for (int step = 0; step < 100000 && liveCommit.status == DS_BLANK_FINISH_SAVING; ++step)
    dsBlankFinishService(liveCommit);
  CHECK_EQ(liveCommit.status, DS_BLANK_FINISH_ROOT);
  DsBlankFinishTask competing;
  dsBlankFinishInit(competing);
  CHECK(!dsLiveCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  CHECK_EQ(competing.status, DS_BLANK_FINISH_IDLE);
  unifiedBoot.liveWriter = false; // Exercise the protected-bank guard independently.
  CHECK(!dsLiveCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  CHECK_EQ(competing.status, DS_BLANK_FINISH_IDLE);
  unifiedBoot.liveWriter = true;
  DsEventStoreTestDevice interruptedFake = unifiedFake;
  DsStoreDevice interruptedDevice = dsEventStoreTestBacking(interruptedFake);
  DsStorageBootTask interruptedBoot;
  CHECK(dsStorageBootInit(interruptedBoot, interruptedDevice));
  CHECK(dsStorageBootBegin(interruptedBoot));
  for (int step = 0; step < 100000 && (interruptedBoot.status == DS_STORAGE_BOOT_SCANNING ||
       interruptedBoot.status == DS_STORAGE_BOOT_RECOVERING); ++step) dsStorageBootService(interruptedBoot);
  CHECK_EQ(interruptedBoot.status, DS_STORAGE_BOOT_READY);
  CHECK_EQ(interruptedBoot.stores[4].latestGeneration, oldRootGeneration);
  for (byte i = 0; i < 4; ++i) CHECK_EQ(interruptedBoot.stores[i].latestBank, rebootedStores[i].protectedBank);
  for (int step = 0; step < 30 && liveCommit.status == DS_BLANK_FINISH_ROOT &&
       (!liveCommit.started || liveCommit.job.root.stream.status != DS_STREAM_PUBLISHING); ++step)
    dsBlankFinishService(liveCommit);
  CHECK_EQ(liveCommit.job.root.stream.status, DS_STREAM_PUBLISHING);
  unifiedFake.ambiguousCommit = true;
  CHECK_EQ(dsBlankFinishService(liveCommit), DS_BLANK_FINISH_ROOT);
  CHECK(liveCommit.liveRootAttempted);
  CHECK(!dsBlankFinishCancel(liveCommit));
  for (int step = 0; step < 30 && liveCommit.status == DS_BLANK_FINISH_ROOT; ++step)
    dsBlankFinishService(liveCommit);
  CHECK_EQ(liveCommit.status, DS_BLANK_FINISH_DONE);
  CHECK_EQ(unifiedFake.maxWrite, 64u);
  CHECK_EQ(rebootedStores[4].latestGeneration, oldRootGeneration + 1);
  CHECK_EQ(unifiedBoot.status, DS_STORAGE_BOOT_READY);
  CHECK(unifiedBoot.recovery.record.receiptHistorical);
  CHECK_EQ(unifiedBoot.recovery.record.requestLow, 0x89abcdefu);
  CHECK_EQ(unifiedBoot.recovery.record.requestHigh, 0x01234567u);
  CHECK_EQ(unifiedBoot.recovery.record.requestCrc, importedCandidateCrc);
  for (byte i = 0; i < 4; ++i) {
    CHECK_EQ(unifiedBoot.recovery.record.references[i].generation, rebootedStores[i].latestGeneration);
    CHECK_EQ(unifiedBoot.recovery.record.references[i].bank, rebootedStores[i].latestBank);
  }
  CHECK(!unifiedBoot.liveWriter);
  CHECK(!unifiedBoot.liveReserved);
  CHECK(!liveCommit.live);
  CHECK(!dsLiveCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  DsBlankFinishTask badPublished = liveCommit;
  badPublished.live = true;
  unifiedBoot.status = DS_STORAGE_BOOT_INCOMPLETE;
  unifiedBoot.liveReserved = unifiedBoot.liveWriter = true;
  ++unifiedBoot.stores[0].latestGeneration;
  CHECK_EQ(dsBlankFinishService(badPublished), DS_BLANK_FINISH_FAILED);
  CHECK_EQ(unifiedBoot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(!unifiedBoot.liveReserved);
  CHECK(!unifiedBoot.liveWriter);
  --unifiedBoot.stores[0].latestGeneration;
  DsRootRecoveryTask unreservedRollback;
  dsRootRecoveryInit(unreservedRollback);
  bool wronglyAccepted = dsLiveEditRollbackBegin(unreservedRollback, unifiedBoot);
  CHECK(!wronglyAccepted);
  if (wronglyAccepted) CHECK(dsRootRecoveryCancel(unreservedRollback));
  unifiedBoot.status = DS_STORAGE_BOOT_READY;
  CHECK(dsLiveEditReserve(unifiedBoot));
  CHECK_EQ(dsBlankFinishService(liveCommit), DS_BLANK_FINISH_DONE);
  CHECK(unifiedBoot.liveReserved);
  CHECK(!unifiedBoot.liveWriter);
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_TONIC, false, 6), DS_PARAM_READY);
  unifiedCandidate.runtime.lattice.enabled = true;
  unifiedCandidate.runtime.notes.activeCount = 1;
  CHECK(!dsLiveCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch));
  bool unfencedBackground = dsLiveBackgroundCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch, false);
  CHECK(!unfencedBackground);
  if (unfencedBackground) return;
  unifiedCandidate.runtime.lattice.pulsing = true;
  CHECK(!dsLiveBackgroundCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch, true));
  unifiedCandidate.runtime.lattice.pulsing = false;
  CHECK(dsLiveBackgroundCommitBegin(competing, unifiedBoot, unifiedCandidate, swappedManifest, unifiedImage, loadScratch, true));
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_TONIC, false, 7), DS_PARAM_READY);
  DsMappedEventReader backgroundReader;
  dsMappedEventReaderInit(backgroundReader);
  CHECK(dsMappedEventReaderBind(backgroundReader, rebootedStores[0], swappedManifest.eventOffset, swappedManifest.map));
  for (int step = 0; step < 100000 && competing.status >= DS_BLANK_FINISH_SAVING &&
       competing.status <= DS_BLANK_FINISH_ROOT; ++step) dsBlankFinishService(competing);
  CHECK_EQ(competing.status, DS_BLANK_FINISH_DONE);
  if (competing.status != DS_BLANK_FINISH_DONE) return;
  CHECK_EQ(rebootedStores[0].pins, 1);
  DsEventRecord backgroundEvent = {};
  DsEventRead backgroundRead = DS_EVENT_BUSY;
  for (int step = 0; step < 100 && backgroundRead == DS_EVENT_BUSY; ++step)
    backgroundRead = dsMappedEventReaderRead(&backgroundReader, 1, 1, 1, backgroundEvent);
  CHECK(backgroundRead == DS_EVENT_READY || backgroundRead == DS_EVENT_ABSENT);
  CHECK(dsMappedEventReaderUnbind(backgroundReader));
  CHECK(unifiedCandidate.runtime.lattice.enabled);
  CHECK_EQ(unifiedCandidate.runtime.notes.activeCount, 1);
  CHECK_EQ(unifiedBoot.status, DS_STORAGE_BOOT_READY);
  CHECK_EQ(rebootedStores[4].latestGeneration, oldRootGeneration + 2);
  CHECK(unifiedCandidate.chord.hasCurrentChord);
  unifiedCandidate.runtime.lattice.enabled = false;
  unifiedCandidate.runtime.notes.activeCount = 0;
  unifiedCandidate.chord.hasCurrentChord = false;
  CHECK_EQ(dsEngineParamSet(&unifiedCandidate, DS_TARGET_TONIC, false, -2), DS_PARAM_READY);
  DsStorageBootTask swappedBoot;
  CHECK(dsStorageBootInit(swappedBoot, unifiedDevice));
  CHECK(dsStorageBootBegin(swappedBoot));
  for (int step = 0; step < 100000 && (swappedBoot.status == DS_STORAGE_BOOT_SCANNING ||
       swappedBoot.status == DS_STORAGE_BOOT_RECOVERING); ++step) dsStorageBootService(swappedBoot);
  CHECK_EQ(swappedBoot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsBootLoadBegin(populatedLoad, swappedBoot, unifiedCandidate, unifiedImage, loadScratch, true));
  for (int step = 0; step < 100000 && populatedLoad.status >= DS_BOOT_LOAD_INSPECT &&
       populatedLoad.status <= DS_BOOT_LOAD_APPLY; ++step) dsBootLoadService(populatedLoad);
  CHECK_EQ(populatedLoad.status, DS_BOOT_LOAD_DONE);
  CHECK_EQ(populatedLoad.manifest.map.segment[0], 1);
  CHECK_EQ(populatedLoad.manifest.map.segment[1], 0);
  CHECK_EQ(unifiedCandidate.harmony.tonic, 6);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(swappedBoot.stores[i].pins, 0);
  DsMappedEventPhase recoveredPhase = {};
  recoveredPhase.metadata = &swappedBoot.stores[2];
  recoveredPhase.backing = &swappedBoot.stores[0];
  recoveredPhase.manifest = &populatedLoad.manifest;
  DsSongEventLease recoveredEvents;
  dsSongEventLeaseInit(recoveredEvents);
  bool recoveredEventLease = dsSongEventLeaseBegin(recoveredEvents, recoveredPhase);
  CHECK(recoveredEventLease);
  if (!recoveredEventLease) return;
  bool recoveredAllEvents = true;
  for (uint32_t offset = 0; offset < DS_EVENT_STORE_BYTES; offset += sizeof(copied)) {
    uint16_t count = DS_EVENT_STORE_BYTES - offset > sizeof(copied) ? sizeof(copied) : DS_EVENT_STORE_BYTES - offset;
    if (!dsSongEventLeaseRead(&recoveredEvents, offset, copied, count) || memcmp(copied, events.data() + offset, count)) {
      recoveredAllEvents = false;
      break;
    }
  }
  CHECK(recoveredAllEvents);
  CHECK(dsSongEventLeaseRelease(recoveredEvents));
  bool recoveredAllChords = true;
  for (uint32_t offset = 0; offset < DS_CHORD_STORE_BYTES; offset += sizeof(copied)) {
    uint16_t count = DS_CHORD_STORE_BYTES - offset > sizeof(copied) ? sizeof(copied) : DS_CHORD_STORE_BYTES - offset;
    if (!dsSnapshotRead(swappedBoot.stores[1], offset, copied, count) || memcmp(copied, chordBytes.data() + offset, count)) {
      recoveredAllChords = false;
      break;
    }
  }
  CHECK(recoveredAllChords);
  DsNativeSettings loadedNative = {};
  CHECK(dsNativeSettingsDecode(loadedNative, loaded.native, sizeof(loaded.native)));
  CHECK(loadedNative.arrangerEnabled);
  CHECK_EQ(loadedNative.chordPattern, 2);
  CHECK_EQ(loadedNative.dedupeIndex, 10);
  CHECK_EQ(loadedNative.sequencePattern[0], 1);
  CHECK_EQ(loadedNative.sequencePattern[1], 2);
  CHECK_EQ(loadedNative.sequencePattern[2], 3);
  CHECK_EQ(loadedNative.selectedTrack, 2);
  CHECK_EQ(engine.harmony.tonic, 0);
  // Round-trip the full populated song through the verified NOR reader and a
  // separate FRAM staging snapshot before semantic inspection.
  const uint32_t norBankBytes = (DS_SONG_SOURCE_BYTES + DS_NOR_HEADER_BYTES + 4095u) & ~4095u;
  DsEventStoreTestDevice norFake = {std::vector<byte>(2 * norBankBytes, 0xff), false};
  DsStoreDevice norDevice = {&norFake, dsEventStoreTestRead, NULL, 0, (uint32_t)norFake.data.size()};
  DsNorIo norIo = {&norFake, dsEventStoreTestRead, dsEventStoreNorErase, dsEventStoreNorProgram, dsEventStoreNorPoll};
  DsNorScan norScan;
  CHECK(dsNorScanInit(norScan, norDevice));
  CHECK(dsNorScanBegin(norScan));
  while (norScan.status == DS_NOR_SCAN_SCANNING) CHECK(dsNorScanService(norScan));
  CHECK_EQ(norScan.status, DS_NOR_SCAN_EMPTY);
  DsSnapshotSliceLease archiveLease;
  dsSnapshotSliceLeaseInit(archiveLease);
  CHECK(dsSnapshotSliceLeaseBegin(archiveLease, songSnapshot, 0, DS_SONG_SOURCE_BYTES));
  DsNorArchiveTask archive;
  dsNorArchiveInit(archive);
  CHECK(dsNorArchiveBegin(archive, archiveLease, norScan, norIo));
  for (int i = 0; i < 100000 && archive.lease; ++i) dsNorArchiveService(archive);
  CHECK_EQ(archive.write.status, DS_NOR_WRITE_DONE);
  CHECK(dsSnapshotSliceLeaseRelease(archiveLease));
  CHECK(dsNorScanBegin(norScan));
  while (norScan.status == DS_NOR_SCAN_SCANNING) CHECK(dsNorScanService(norScan));
  CHECK_EQ(norScan.status, DS_NOR_SCAN_READY);
  DsNorReadLease norLease;
  dsNorReadLeaseInit(norLease);
  CHECK(dsNorReadLeaseBegin(norLease, norScan));
  DsEventStoreTestDevice stageFake = {std::vector<byte>((DS_SONG_SOURCE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice stageDevice = {&stageFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)stageFake.data.size()};
  DsSnapshot stageSnapshot;
  CHECK(dsSnapshotInit(stageSnapshot, stageDevice));
  CHECK(dsSnapshotBeginScan(stageSnapshot));
  while (stageSnapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stageSnapshot));
  DsNorStageTask staging;
  dsNorStageInit(staging);
  CHECK(dsNorStageBegin(staging, norLease, stageSnapshot));
  for (int i = 0; i < 30000 && staging.lease; ++i) dsNorStageService(staging);
  CHECK_EQ(staging.stream.status, DS_STREAM_DONE);
  CHECK_EQ(stageSnapshot.latestCrc, songSnapshot.latestCrc);
  for (uint32_t offset = 0; offset < DS_SONG_SOURCE_BYTES; offset += sizeof(copied)) {
    uint16_t count = DS_SONG_SOURCE_BYTES - offset > sizeof(copied) ? sizeof(copied) : DS_SONG_SOURCE_BYTES - offset;
    CHECK(dsSnapshotRead(stageSnapshot, offset, copied, count));
    CHECK(!memcmp(copied, norFake.data.data() + DS_NOR_HEADER_BYTES + offset, count));
  }
  DsSnapshotSliceLease stageLease;
  dsSnapshotSliceLeaseInit(stageLease);
  CHECK(dsSnapshotSliceLeaseBegin(stageLease, stageSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, stageLease, engine, loaded, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_DONE);
  CHECK(loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(stageLease));
  CHECK(dsNorReadLeaseRelease(norLease));
  CHECK(dsSongInspectBegin(inspect, loadedLease, engine, loaded, loadScratch));
  CHECK(dsSongInspectCancel(inspect));
  CHECK_EQ(inspect.status, DS_INSPECT_CANCELLED);
  CHECK(!loaded.valid);
  uint32_t songAddress = songSnapshot.device.base + songSnapshot.latestBank * songSnapshot.bankSize + 24;
  uint32_t lfoOffset = DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES +
    DS_PATTERN_BANK_BYTES + DS_MASK_BANK_BYTES + DS_CORE_SETTINGS_BYTES + DS_MIDI_HARMONIZER_CONFIG_BYTES +
    DS_CV_SOURCE_CONFIG_BYTES + DS_GENERATOR_CONFIG_BYTES;
  songFake.data[songAddress + lfoOffset + 6] ^= 1;
  CHECK(dsSongInspectBegin(inspect, loadedLease, engine, loaded, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_CORRUPT);
  CHECK(!loaded.valid);
  CHECK_EQ(engine.harmony.tonic, 0);
  songFake.data[songAddress + lfoOffset + 6] ^= 1;
  CHECK(dsSnapshotSliceLeaseRelease(loadedLease));
  std::vector<byte> unknownSong(DS_SONG_SOURCE_BYTES);
  for (uint32_t offset = 0; offset < unknownSong.size(); offset += 64) {
    uint16_t count = unknownSong.size() - offset > 64 ? 64 : unknownSong.size() - offset;
    CHECK(dsSnapshotRead(songSnapshot, offset, unknownSong.data() + offset, count));
  }
  DsEventRecord unsupported = event;
  DsEventStoreTestDevice unknownFake = {std::vector<byte>((DS_SONG_SOURCE_BYTES + 24) * 2, 0xff), false};
  DsStoreDevice unknownDevice = {&unknownFake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)unknownFake.data.size()};
  DsSnapshot unknownSnapshot;
  CHECK(dsSnapshotInit(unknownSnapshot, unknownDevice));
  CHECK(dsSnapshotBeginScan(unknownSnapshot));
  while (unknownSnapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(unknownSnapshot));
  // Earlier song versions must not be played as DST5.
  unknownSong[3] = '4';
  CHECK(dsEventStoreTestSave(unknownSnapshot, unknownSong));
  DsSnapshotSliceLease unknownLease;
  dsSnapshotSliceLeaseInit(unknownLease);
  CHECK(dsSnapshotSliceLeaseBegin(unknownLease, unknownSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, unknownLease, engine, loaded, loadScratch));
  while (dsSongInspectActive(inspect.status)) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_UNSUPPORTED);
  CHECK(!loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(unknownLease));
  unknownSong[3] = '3';
  CHECK(dsEventStoreTestSave(unknownSnapshot, unknownSong));
  dsSnapshotSliceLeaseInit(unknownLease);
  CHECK(dsSnapshotSliceLeaseBegin(unknownLease, unknownSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, unknownLease, engine, loaded, loadScratch));
  while (dsSongInspectActive(inspect.status)) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_UNSUPPORTED);
  CHECK(!loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(unknownLease));
  unknownSong[3] = '5';
  const uint32_t nativeIndex = DS_SONG_SOURCE_BYTES - DS_NATIVE_SETTINGS_BYTES + 6;
  byte savedDedupe = unknownSong[nativeIndex];
  unknownSong[nativeIndex] = 1; // Valid selection, inconsistent with the stored MIDI threshold.
  CHECK(dsEventStoreTestSave(unknownSnapshot, unknownSong));
  CHECK(dsSnapshotSliceLeaseBegin(unknownLease, unknownSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, unknownLease, engine, loaded, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_CORRUPT);
  CHECK(!loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(unknownLease));
  unknownSong[nativeIndex] = savedDedupe;
  unsupported.target = 65535;
  CHECK(dsEventStoreEncode(&unsupported, unknownSong.data() + DS_SONG_SOURCE_HEADER_BYTES, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreTestSave(unknownSnapshot, unknownSong));
  CHECK(dsSnapshotSliceLeaseBegin(unknownLease, unknownSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, unknownLease, engine, loaded, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_UNSUPPORTED);
  CHECK(!loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(unknownLease));
  unsupported.target = DS_TARGET_TONIC;
  unsupported.operation = DS_EVENT_INVOKE;
  CHECK(dsEventStoreEncode(&unsupported, unknownSong.data() + DS_SONG_SOURCE_HEADER_BYTES, DS_EVENT_STORE_RECORD_SIZE));
  CHECK(dsEventStoreTestSave(unknownSnapshot, unknownSong));
  CHECK(dsSnapshotSliceLeaseBegin(unknownLease, unknownSnapshot, 0, DS_SONG_SOURCE_BYTES));
  CHECK(dsSongInspectBegin(inspect, unknownLease, engine, loaded, loadScratch));
  for (int i = 0; i < 10000 && dsSongInspectActive(inspect.status); ++i) dsSongInspectService(inspect);
  CHECK_EQ(inspect.status, DS_INSPECT_CORRUPT);
  CHECK(!loaded.valid);
  CHECK(dsSnapshotSliceLeaseRelease(unknownLease));
  uint32_t chordAddress = chordSnapshot.device.base + chordSnapshot.latestBank * chordSnapshot.bankSize + 24;
  byte savedName = chordFake.data[chordAddress];
  chordFake.data[chordAddress] = 35;
  byte unchanged = 0xa5;
  CHECK(!dsSongSourceRead(&source, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + 1, &unchanged, 1));
  CHECK_EQ(source.status, DS_CANONICAL_CORRUPT);
  CHECK_EQ(unchanged, 0xa5);
  CHECK(dsSongSaveBegin(save, source, songSnapshot));
  for (int i = 0; i < 30000 && save.stream.status != DS_STREAM_DONE && save.stream.status != DS_STREAM_FAILED; ++i)
    dsSongSaveService(save);
  CHECK_EQ(save.stream.status, DS_STREAM_FAILED);
  CHECK(dsSnapshotRead(songSnapshot, DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES, chord, sizeof(chord)));
  CHECK(!memcmp(chord, chordBytes.data(), sizeof(chord)));
  chordFake.data[chordAddress] = savedName;
  CHECK(dsSongSourceEnd(source));
  CHECK(dsSnapshotSliceLeaseRelease(chordLease));
  ++metadata.latestGeneration;
  CHECK(!dsSongEventLeaseRead(&lease, 0, encoded, sizeof(encoded)));
  CHECK_EQ(lease.source.status, DS_CANONICAL_CORRUPT);
  --metadata.latestGeneration;
  metadata.status = DS_SNAPSHOT_SCANNING;
  CHECK(!dsSongEventLeaseRead(&lease, 0, encoded, sizeof(encoded)));
  CHECK_EQ(lease.source.status, DS_CANONICAL_WAIT);
  metadata.status = DS_SNAPSHOT_READY;
  CHECK(dsSongEventLeaseRelease(lease));
  CHECK_EQ(metadata.pins, 0);
  CHECK_EQ(backing.pins, 0);
  CHECK(!dsSongEventLeaseRead(&lease, 0, encoded, sizeof(encoded)));
}

TEST(ds_snapshot_slice_lease_pins_and_detects_changed_source) {
  linn::reset();
  std::vector<byte> data(100);
  for (byte i = 0; i < 100; ++i) data[i] = i;
  DsEventStoreTestDevice fake = {std::vector<byte>(256, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, 256};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, data));
  DsSnapshotSliceLease lease;
  dsSnapshotSliceLeaseInit(lease);
  CHECK(!dsSnapshotSliceLeaseBegin(lease, snapshot, 80, 21));
  CHECK(dsSnapshotSliceLeaseBegin(lease, snapshot, 16, 32));
  CHECK_EQ(snapshot.pins, 1);
  byte output[16];
  CHECK(dsSnapshotSliceLeaseRead(&lease, 4, output, sizeof(output)));
  for (byte i = 0; i < sizeof(output); ++i) CHECK_EQ(output[i], i + 20);
  memset(output, 0xa5, sizeof(output));
  fake.blocked = true;
  CHECK(!dsSnapshotSliceLeaseRead(&lease, 4, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_WAIT);
  for (byte i = 0; i < sizeof(output); ++i) CHECK_EQ(output[i], 0xa5);
  fake.blocked = false;
  ++snapshot.latestGeneration;
  CHECK(!dsSnapshotSliceLeaseRead(&lease, 4, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_CORRUPT);
  --snapshot.latestGeneration;
  CHECK(!dsSnapshotSliceLeaseRead(&lease, 20, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_INVALID);
  CHECK(dsSnapshotSliceLeaseRelease(lease));
  CHECK_EQ(snapshot.pins, 0);
  CHECK(!dsSnapshotSliceLeaseRead(&lease, 0, output, 1));
}

TEST(ds_chord_propagation_atomically_copies_custom_and_default_across_patterns) {
  linn::reset();
  const uint32_t offset = 3;
  std::vector<byte> source(offset + DS_CHORD_STORE_BYTES + 1, 0);
  source[0] = 0x72;
  source.back() = 0x59;
  for (uint32_t i = 0; i < DS_CHORD_STORE_SLOTS; ++i) {
    byte name = 1 + i % 34;
    CHECK(dsChordStoreEncode(name, (i * 7919u) & 0xffffffu, source.data() + offset + i * 4, 4));
  }
  uint32_t defaultIndex;
  CHECK(dsChordStoreIndex(3, 2, 9, 7, defaultIndex));
  memset(source.data() + offset + defaultIndex * 4, 0, 4);
  DsEventStoreTestDevice fake = {std::vector<byte>((source.size() + 24) * 2, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsSnapshot snapshot;
  CHECK(dsSnapshotInit(snapshot, device));
  CHECK(dsSnapshotBeginScan(snapshot));
  while (snapshot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(snapshot));
  CHECK(dsEventStoreTestSave(snapshot, source));
  DsEventEdit edit;
  dsEventEditInit(edit);
  CHECK(!dsChordPropagationBegin(edit, snapshot, offset, 0, 0, 1, 0));
  CHECK(!dsChordPropagationBegin(edit, snapshot, offset, 1, 4, 1, 0));
  CHECK(!dsChordPropagationBegin(edit, snapshot, offset, 1, 0, 15, 0));
  fake.blocked = true;
  CHECK(!dsChordPropagationBegin(edit, snapshot, offset, 9, 3, 14, 15));
  fake.blocked = false;
  for (byte pass = 0; pass < 2; ++pass) {
    byte scale = pass ? 3 : 9, degree = pass ? 9 : 14;
    byte pattern = pass ? 2 : 3, step = pass ? 7 : 15;
    uint32_t sourceIndex;
    CHECK(dsChordStoreIndex(scale, pattern, degree, step, sourceIndex));
    byte value[4];
    memcpy(value, source.data() + offset + sourceIndex * 4, 4);
    CHECK(dsChordPropagationBegin(edit, snapshot, offset, scale, pattern, degree, step));
    snapshot.pins = 1;
    for (int i = 0; i < 3000 && edit.status != DS_EVENT_EDIT_WAITING; ++i) dsEventEditService(edit);
    CHECK_EQ(edit.status, DS_EVENT_EDIT_WAITING);
    byte before[4];
    uint32_t dest;
    CHECK(dsChordStoreIndex(scale, 0, degree, 0, dest));
    CHECK(dsSnapshotRead(snapshot, offset + dest * 4, before, 4));
    CHECK(memcmp(before, source.data() + offset + dest * 4, 4) == 0);
    snapshot.pins = 0;
    CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_DONE);
    for (byte p = 0; p < 4; ++p) for (byte y = 0; y < 16; ++y) {
      uint32_t index;
      CHECK(dsChordStoreIndex(scale, p, degree, y, index));
      memcpy(source.data() + offset + index * 4, value, 4);
    }
    std::vector<byte> actual(source.size());
    for (uint32_t i = 0; i < actual.size(); i += 64) {
      uint16_t n = min((uint32_t)64, (uint32_t)actual.size() - i);
      CHECK(dsSnapshotRead(snapshot, i, actual.data() + i, n));
    }
    CHECK(actual == source);
  }
  CHECK(dsChordPropagationBegin(edit, snapshot, offset, 9, 0, 13, 0));
  CHECK(dsEventEditCancel(edit));
  CHECK_EQ(dsEventEditService(edit), DS_EVENT_EDIT_CANCELLED);
  byte unchanged[4];
  uint32_t index;
  CHECK(dsChordStoreIndex(9, 1, 13, 3, index));
  CHECK(dsSnapshotRead(snapshot, offset + index * 4, unchanged, 4));
  CHECK(memcmp(unchanged, source.data() + offset + index * 4, 4) == 0);
}
