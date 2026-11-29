/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_root_record_names_four_banks_and_selects_previous_generation) {
  linn::reset();
  DsStoreFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.remaining = -1;
  DsSnapshot stores[4];
  const DsSnapshot* pointers[4];
  byte contents[4] = {1, 2, 3, 4};
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsStoreFakeRead, dsStoreFakeWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    dsStoreScanAll(stores[i]);
    DsStoreSource input = {contents + i, 1};
    dsStoreWriteAll(stores[i], input);
    dsStoreCommitAll(stores[i]);
    pointers[i] = &stores[i];
  }
  DsRootRecord captured;
  CHECK(dsRootRecordCapture(captured, pointers));
  byte encoded[DS_ROOT_RECORD_BYTES];
  CHECK(dsRootRecordEncode(captured, encoded, sizeof(encoded)));
  DsRootRecord decoded;
  CHECK(dsRootRecordDecode(decoded, encoded, sizeof(encoded)));
  CHECK_EQ(decoded.references[2].base, 256u);
  CHECK_EQ(decoded.references[2].generation, 0u);
  CHECK_EQ(decoded.requestLow, 0u);
  CHECK_EQ(decoded.requestHigh, 0u);
  DsRootRecord withReceipt = captured;
  withReceipt.requestLow = 0x89abcdefu;
  withReceipt.requestHigh = 0x01234567u;
  byte receiptBytes[DS_ROOT_RECORD_BYTES];
  CHECK(dsRootRecordEncode(withReceipt, receiptBytes, sizeof(receiptBytes)));
  CHECK(!memcmp(receiptBytes, "DSR2", 4));
  DsRootRecord decodedReceipt;
  CHECK(dsRootRecordDecode(decodedReceipt, receiptBytes, sizeof(receiptBytes)));
  CHECK_EQ(decodedReceipt.requestLow, withReceipt.requestLow);
  CHECK_EQ(decodedReceipt.requestHigh, withReceipt.requestHigh);
  CHECK_EQ(decodedReceipt.references[3].crc, captured.references[3].crc);
  receiptBytes[96] = 1;
  CHECK(!dsRootRecordDecode(decodedReceipt, receiptBytes, sizeof(receiptBytes)));
  receiptBytes[96] = 0;
  memset(receiptBytes + 88, 0, 8);
  CHECK(!dsRootRecordDecode(decodedReceipt, receiptBytes, sizeof(receiptBytes)));
  contents[2] = 9;
  DsStoreSource replacement = {contents + 2, 1};
  dsStoreWriteAll(stores[2], replacement);
  dsStoreCommitAll(stores[2]);
  CHECK_EQ(stores[2].latestGeneration, 1u);
  CHECK(dsRootRecordBeginSelect(decoded, 2, stores[2]));
  DsSnapshotSelectResult result = DS_SNAPSHOT_SELECT_PENDING;
  for (byte i = 0; i < 8 && result == DS_SNAPSHOT_SELECT_PENDING; ++i)
    result = dsSnapshotSelectService(stores[2]);
  CHECK_EQ(result, DS_SNAPSHOT_SELECT_DONE);
  byte output = 0;
  CHECK(dsSnapshotRead(stores[2], 0, &output, 1));
  CHECK_EQ(output, 3);
  CHECK(!dsRootRecordBeginSelect(decoded, 2, stores[1]));
  CHECK(!dsRootRecordBeginSelect(decoded, 4, stores[2]));
  encoded[100] = 1;
  CHECK(!dsRootRecordDecode(decoded, encoded, sizeof(encoded)));
  CHECK_EQ(decoded.references[2].base, 256u);
  encoded[100] = 0;
  encoded[4 + 21] = 0; // Second reference now overlaps the first.
  CHECK(!dsRootRecordDecode(decoded, encoded, sizeof(encoded)));
  CHECK_EQ(decoded.references[2].base, 256u);
}

TEST(ds_root_publish_preserves_prior_root_on_candidate_change) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  byte contents[4] = {1, 2, 3, 4};
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> value(1, contents[i]);
    CHECK(dsEventStoreTestSave(stores[i], value));
    pointers[i] = &stores[i];
  }
  DsStoreDevice rootDevice = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask task;
  dsRootPublishInit(task);
  CHECK(dsRootPublishBegin(task, root, pointers));
  for (byte i = 0; i < 4; ++i) CHECK_EQ(stores[i].pins, 1);
  for (int i = 0; i < 30 && task.stream.status != DS_STREAM_PUBLISHING; ++i) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_PUBLISHING);
  fake.ambiguousCommit = true; // Marker reached storage but acknowledgement was lost.
  CHECK_EQ(dsRootPublishService(task), DS_STREAM_PUBLISHING);
  CHECK(task.stream.commitAttempted);
  CHECK(!dsRootPublishCancel(task));
  for (int i = 0; i < 30 && task.active; ++i) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  for (byte i = 0; i < 4; ++i) CHECK_EQ(stores[i].pins, 0);
  byte previous[DS_ROOT_RECORD_BYTES], current[DS_ROOT_RECORD_BYTES];
  CHECK(dsSnapshotRead(root, 0, previous, 64));
  CHECK(dsSnapshotRead(root, 64, previous + 64, 64));
  CHECK(dsRootPublishBegin(task, root, pointers));
  CHECK(!dsRootPublishBegin(task, root, pointers));
  stores[2].latestGeneration++;
  for (int i = 0; i < 30 && task.active; ++i) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_FAILED);
  stores[2].latestGeneration--;
  CHECK(dsSnapshotRead(root, 0, current, 64));
  CHECK(dsSnapshotRead(root, 64, current + 64, 64));
  CHECK(!memcmp(previous, current, sizeof(previous)));
  for (byte i = 0; i < 4; ++i) CHECK_EQ(stores[i].pins, 0);
}

TEST(ds_root_carries_verified_import_receipt_across_saves) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> value(1, i + 1);
    CHECK(dsEventStoreTestSave(stores[i], value));
    pointers[i] = &stores[i];
  }
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, device));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask task = {};
  CHECK(dsRootPublishBeginReceipt(task, root, pointers, 0x1234, 0x5678));
  while (task.active) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  DsRootRecord previous = task.record;
  uint32_t importedCrc = previous.references[3].crc;
  std::vector<byte> replacement(1, 99);
  CHECK(dsEventStoreTestSave(stores[3], replacement));
  CHECK(stores[3].latestCrc != importedCrc);
  DsRootRecord forged = previous;
  forged.requestLow ^= 1;
  CHECK(!dsRootPublishBeginCarry(task, root, pointers, forged));
  CHECK(dsRootPublishBeginCarry(task, root, pointers, previous));
  while (task.active) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  CHECK(task.record.receiptHistorical);
  CHECK_EQ(task.record.requestCrc, importedCrc);
  byte encoded[DS_ROOT_RECORD_BYTES];
  CHECK(dsSnapshotRead(root, 0, encoded, 64));
  CHECK(dsSnapshotRead(root, 64, encoded + 64, 64));
  CHECK(!memcmp(encoded, "DSR3", 4));
  DsRootRecord recovered = {};
  CHECK(dsRootRecordDecode(recovered, encoded, sizeof(encoded)));
  CHECK_EQ(recovered.requestLow, 0x1234u);
  CHECK_EQ(recovered.requestHigh, 0x5678u);
  CHECK_EQ(recovered.requestCrc, importedCrc);
  CHECK_EQ(recovered.references[3].crc, stores[3].latestCrc);
  CHECK(recovered.receiptHistorical);
  CHECK(dsSongRestoreSameRoot(recovered, task.record));
  DsRootRecord changedReceipt = recovered;
  changedReceipt.requestCrc ^= 1;
  CHECK(!dsSongRestoreSameRoot(recovered, changedReceipt));
  changedReceipt = recovered;
  changedReceipt.receiptHistorical = false;
  CHECK(!dsSongRestoreSameRoot(recovered, changedReceipt));
  encoded[100] = 1;
  CHECK(!dsRootRecordDecode(recovered, encoded, sizeof(encoded)));
  encoded[100] = 0;
  memset(encoded + 88, 0, 8);
  CHECK(!dsRootRecordDecode(recovered, encoded, sizeof(encoded)));
}

static void dsRootTestRecovery(DsEventStoreTestDevice& source) {
  DsEventStoreTestDevice fake = source;
  DsSnapshot stores[4], root;
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    CHECK_EQ(stores[i].status, DS_SNAPSHOT_READY);
  }
  DsStoreDevice rootDevice = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  CHECK_EQ(root.status, DS_SNAPSHOT_READY);
  byte bytes[DS_ROOT_RECORD_BYTES];
  CHECK(dsSnapshotRead(root, 0, bytes, 64));
  CHECK(dsSnapshotRead(root, 64, bytes + 64, 64));
  DsRootRecord record = {};
  bool decoded = dsRootRecordDecode(record, bytes, sizeof(bytes));
  CHECK(decoded);
  if (!decoded) return;
  uint32_t generation = record.references[0].generation;
  CHECK(generation == 0 || generation == 1);
  for (byte i = 0; i < 4; ++i) {
    CHECK_EQ(record.references[i].generation, generation);
    bool started = dsRootRecordBeginSelect(record, i, stores[i]);
    CHECK(started);
    if (!started) continue;
    DsSnapshotSelectResult selected = DS_SNAPSHOT_SELECT_PENDING;
    for (byte step = 0; step < 8 && selected == DS_SNAPSHOT_SELECT_PENDING; ++step)
      selected = dsSnapshotSelectService(stores[i]);
    CHECK_EQ(selected, DS_SNAPSHOT_SELECT_DONE);
    byte value = 0;
    CHECK(dsSnapshotRead(stores[i], 0, &value, 1));
    CHECK_EQ(value, i + (generation ? 11 : 1));
  }
}

TEST(ds_root_publish_recovers_a_complete_generation_at_each_service_boundary) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> data(1, i + 1);
    CHECK(dsEventStoreTestSave(stores[i], data));
    pointers[i] = &stores[i];
  }
  DsStoreDevice rootDevice = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask task;
  dsRootPublishInit(task);
  CHECK(dsRootPublishBegin(task, root, pointers));
  for (byte i = 0; i < 30 && task.active; ++i) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  for (byte i = 0; i < 4; ++i) {
    std::vector<byte> data(1, i + 11);
    CHECK(dsEventStoreTestSave(stores[i], data));
  }
  CHECK(dsRootPublishBegin(task, root, pointers));
  dsRootTestRecovery(fake);
  for (byte i = 0; i < 30 && task.active; ++i) {
    dsRootPublishService(task);
    dsRootTestRecovery(fake);
  }
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
}

TEST(ds_root_recovery_checks_root_crc_and_selects_each_verified_bank) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  const DsSnapshot* readable[4];
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> data(1, i + 1);
    CHECK(dsEventStoreTestSave(stores[i], data));
    pointers[i] = &stores[i]; readable[i] = &stores[i];
  }
  DsStoreDevice rootDevice = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask publisher;
  dsRootPublishInit(publisher);
  CHECK(dsRootPublishBegin(publisher, root, pointers));
  for (byte i = 0; i < 30 && publisher.active; ++i) dsRootPublishService(publisher);
  CHECK_EQ(publisher.stream.status, DS_STREAM_DONE);
  for (byte i = 0; i < 4; ++i) {
    std::vector<byte> data(1, i + 11);
    CHECK(dsEventStoreTestSave(stores[i], data));
  }
  DsRootRecord newer;
  CHECK(dsRootRecordCapture(newer, readable));
  DsRootRecoveryTask recovery;
  dsRootRecoveryInit(recovery);
  CHECK(dsRootRecoveryBegin(recovery, root, pointers));
  CHECK_EQ(root.pins, 1);
  CHECK(dsRootRecoveryCancel(recovery));
  CHECK_EQ(recovery.status, DS_ROOT_RECOVERY_CANCELLED);
  CHECK_EQ(root.pins, 0);
  CHECK(dsRootRecoveryBegin(recovery, root, pointers));
  fake.blocked = true;
  CHECK_EQ(dsRootRecoveryService(recovery), DS_ROOT_RECOVERY_READING);
  fake.blocked = false;
  for (byte i = 0; i < 40 && dsRootRecoveryActive(recovery.status); ++i) dsRootRecoveryService(recovery);
  CHECK_EQ(recovery.status, DS_ROOT_RECOVERY_DONE);
  CHECK_EQ(root.pins, 0);
  for (byte i = 0; i < 4; ++i) {
    byte value = 0;
    CHECK(dsSnapshotRead(stores[i], 0, &value, 1));
    CHECK_EQ(value, i + 1);
  }
  byte encoded[DS_ROOT_RECORD_BYTES];
  CHECK(dsSnapshotRead(root, 0, encoded, 64));
  CHECK(dsSnapshotRead(root, 64, encoded + 64, 64));
  DsRootRecord mixed;
  CHECK(dsRootRecordDecode(mixed, encoded, sizeof(encoded)));
  mixed.references[0] = newer.references[0];
  CHECK(dsRootRecordEncode(mixed, encoded, sizeof(encoded)));
  uint32_t address = root.device.base + root.latestBank * root.bankSize + 24;
  memcpy(fake.data.data() + address, encoded, sizeof(encoded)); // Corrupt bytes after the scan.
  CHECK(dsRootRecoveryBegin(recovery, root, pointers));
  for (byte i = 0; i < 40 && dsRootRecoveryActive(recovery.status); ++i) dsRootRecoveryService(recovery);
  CHECK_EQ(recovery.status, DS_ROOT_RECOVERY_FAILED);
  CHECK_EQ(root.pins, 0);
}

struct DsRootCutDevice { std::vector<byte> data; int remaining; };
static bool dsRootCutRead(void* raw, uint32_t address, byte* output, uint16_t length) {
  DsRootCutDevice& device = *(DsRootCutDevice*)raw;
  if (address > device.data.size() || length > device.data.size() - address) return false;
  memcpy(output, device.data.data() + address, length);
  return true;
}
static bool dsRootCutWrite(void* raw, uint32_t address, const byte* input, uint16_t length) {
  DsRootCutDevice& device = *(DsRootCutDevice*)raw;
  if (address > device.data.size() || length > device.data.size() - address) return false;
  uint16_t count = device.remaining < length ? device.remaining : length;
  memcpy(device.data.data() + address, input, count);
  device.remaining -= count;
  return count == length;
}

TEST(ds_root_publish_recovers_after_every_interrupted_write_byte) {
  linn::reset();
  DsEventStoreTestDevice baseline = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&baseline, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> data(1, i + 1);
    CHECK(dsEventStoreTestSave(stores[i], data));
    pointers[i] = &stores[i];
  }
  DsStoreDevice rootDevice = {&baseline, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask initial;
  dsRootPublishInit(initial);
  CHECK(dsRootPublishBegin(initial, root, pointers));
  for (byte i = 0; i < 30 && initial.active; ++i) dsRootPublishService(initial);
  CHECK_EQ(initial.stream.status, DS_STREAM_DONE);
  for (byte i = 0; i < 4; ++i) {
    std::vector<byte> data(1, i + 11);
    CHECK(dsEventStoreTestSave(stores[i], data));
  }
  // One invalidation byte, 128 payload bytes, 23 header bytes, one marker.
  for (int budget = 0; budget <= 153; ++budget) {
    DsRootCutDevice cut = {baseline.data, budget};
    DsSnapshot candidate[4], cutRoot;
    DsSnapshot* selected[4];
    for (byte i = 0; i < 4; ++i) {
      DsStoreDevice device = {&cut, dsRootCutRead, dsRootCutWrite, (uint32_t)i * 128, 128};
      CHECK(dsSnapshotInit(candidate[i], device));
      CHECK(dsSnapshotBeginScan(candidate[i]));
      while (candidate[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(candidate[i]));
      selected[i] = &candidate[i];
    }
    DsStoreDevice device = {&cut, dsRootCutRead, dsRootCutWrite, 512, 304};
    CHECK(dsSnapshotInit(cutRoot, device));
    CHECK(dsSnapshotBeginScan(cutRoot));
    while (cutRoot.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(cutRoot));
    DsRootPublishTask task;
    dsRootPublishInit(task);
    CHECK(dsRootPublishBegin(task, cutRoot, selected));
    for (byte i = 0; i < 30 && task.active; ++i) dsRootPublishService(task);
    DsEventStoreTestDevice afterCut = {cut.data, false};
    dsRootTestRecovery(afterCut);
  }
}

TEST(ds_root_protects_committed_banks_until_next_root_publish) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[4], root;
  DsSnapshot* pointers[4];
  for (byte i = 0; i < 4; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, (uint32_t)i * 128, 128};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    std::vector<byte> data(1, i + 1);
    CHECK(dsEventStoreTestSave(stores[i], data));
    pointers[i] = &stores[i];
  }
  DsStoreDevice rootDevice = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 512, 304};
  CHECK(dsSnapshotInit(root, rootDevice));
  CHECK(dsSnapshotBeginScan(root));
  while (root.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(root));
  DsRootPublishTask task;
  dsRootPublishInit(task);
  CHECK(dsRootPublishBegin(task, root, pointers));
  while (task.active) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  CHECK_EQ(stores[0].protectedBank, stores[0].latestBank);
  std::vector<byte> replacement(1, 42);
  CHECK(dsEventStoreTestSave(stores[0], replacement));
  byte next = 43;
  DsStoreSource source = {&next, 1};
  CHECK(!dsSnapshotBeginWrite(stores[0], 1, dsStoreSourceRead, &source));
  CHECK(dsRootPublishBegin(task, root, pointers));
  while (task.active) dsRootPublishService(task);
  CHECK_EQ(task.stream.status, DS_STREAM_DONE);
  CHECK_EQ(stores[0].protectedBank, stores[0].latestBank);
  CHECK(dsSnapshotBeginWrite(stores[0], 1, dsStoreSourceRead, &source));
  CHECK(dsSnapshotAbort(stores[0]));
}

TEST(ds_song_transaction_rollback_rejects_damaged_committed_bank) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(816, 0xff), false};
  DsSnapshot stores[5];
  DsSnapshot* pointers[4];
  for (byte i = 0; i < 5; ++i) {
    DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite,
      i < 4 ? (uint32_t)i * 128 : 512u, i < 4 ? 128u : 304u};
    CHECK(dsSnapshotInit(stores[i], device));
    CHECK(dsSnapshotBeginScan(stores[i]));
    while (stores[i].status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(stores[i]));
    if (i < 4) {
      std::vector<byte> data(1, i + 1);
      CHECK(dsEventStoreTestSave(stores[i], data));
      pointers[i] = &stores[i];
    }
  }
  DsRootPublishTask publish;
  dsRootPublishInit(publish);
  CHECK(dsRootPublishBegin(publish, stores[4], pointers));
  while (publish.active) dsRootPublishService(publish);
  CHECK_EQ(publish.stream.status, DS_STREAM_DONE);
  DsSnapshotSliceLease stage;
  dsSnapshotSliceLeaseInit(stage);
  CHECK(dsSnapshotSliceLeaseBegin(stage, stores[3], 0, 1));
  DsSongInspectTask inspection = {};
  inspection.lease = &stage;
  DsSongTransaction transaction;
  dsSongTransactionInit(transaction);
  transaction.status = DS_SONG_TX_FAILED;
  transaction.inspection = &inspection;
  for (byte i = 0; i < 5; ++i) transaction.stores[i] = &stores[i];
  fake.data[24] ^= 1;
  CHECK(dsSongTransactionRollbackBegin(transaction));
  for (int i = 0; i < 100 && transaction.status == DS_SONG_TX_RECOVERING; ++i)
    dsSongTransactionRollbackService(transaction);
  CHECK_EQ(transaction.status, DS_SONG_TX_RECOVERY_FAILED);
  CHECK(!stage.active);
  CHECK(!dsSongTransactionRollbackBegin(transaction));
}
