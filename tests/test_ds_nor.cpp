/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_nor_header_commits_by_clearing_bits_and_rejects_corruption) {
  linn::reset();
  byte bytes[DS_NOR_HEADER_BYTES];
  memset(bytes, 0xff, sizeof(bytes));
  DsNorHeader decoded = {7, 8, 9};
  CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524288, decoded), DS_NOR_HEADER_EMPTY);
  DsNorHeader original = {0xfedcba98u, 524264u, 0x12345678u};
  CHECK(dsNorHeaderEncode(original, 524288, bytes, sizeof(bytes)));
  CHECK_EQ(bytes[0], 0xff);
  CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524288, decoded), DS_NOR_HEADER_UNCOMMITTED);
  CHECK_EQ(decoded.generation, 7u);
  for (byte count = 0; count < sizeof(bytes); ++count) {
    byte interrupted[DS_NOR_HEADER_BYTES];
    memset(interrupted, 0xff, sizeof(interrupted));
    memcpy(interrupted + 1, bytes + 1, count);
    CHECK_EQ(dsNorHeaderInspect(interrupted, sizeof(interrupted), 524288, decoded),
             count ? DS_NOR_HEADER_UNCOMMITTED : DS_NOR_HEADER_EMPTY);
  }
  bytes[0] &= 0xa5;
  CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524288, decoded), DS_NOR_HEADER_COMMITTED);
  CHECK_EQ(decoded.generation, original.generation);
  CHECK_EQ(decoded.length, original.length);
  CHECK_EQ(decoded.payloadCrc, original.payloadCrc);
  CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524287, decoded), DS_NOR_HEADER_CORRUPT);
  for (byte i = 1; i < sizeof(bytes); ++i) {
    bytes[i] ^= 1;
    CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524288, decoded), DS_NOR_HEADER_CORRUPT);
    bytes[i] ^= 1;
  }
  bytes[0] = 0x85;
  CHECK_EQ(dsNorHeaderInspect(bytes, sizeof(bytes), 524288, decoded), DS_NOR_HEADER_CORRUPT);
  original.length++;
  CHECK(!dsNorHeaderEncode(original, 524288, bytes, sizeof(bytes)));
}

struct DsNorFake {
  byte bytes[512];
  bool failRead;
};
static bool dsNorFakeRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsNorFake& fake = *(DsNorFake*)raw;
  if (fake.failRead || offset > sizeof(fake.bytes) || length > sizeof(fake.bytes) - offset) return false;
  memcpy(output, fake.bytes + offset, length);
  return true;
}
static void dsNorFakeBank(DsNorFake& fake, byte bank, uint32_t generation, byte seed, bool commit) {
  byte* bytes = fake.bytes + bank * 256;
  memset(bytes, 0xff, 256);
  for (byte i = 0; i < 100; ++i) bytes[DS_NOR_HEADER_BYTES + i] = seed + i;
  DsNorHeader header = {generation, 100, ~dsStoreCrc(0xffffffffu, bytes + DS_NOR_HEADER_BYTES, 100)};
  CHECK(dsNorHeaderEncode(header, 256, bytes, DS_NOR_HEADER_BYTES));
  if (commit) bytes[0] &= 0xa5;
}
static void dsNorScanAll(DsNorScan& scan) {
  CHECK(dsNorScanBegin(scan));
  for (byte i = 0; i < 20 && scan.status == DS_NOR_SCAN_SCANNING; ++i) CHECK(dsNorScanService(scan));
  CHECK(scan.status != DS_NOR_SCAN_SCANNING);
}

TEST(ds_nor_scanner_recovers_latest_verified_bank) {
  linn::reset();
  DsNorFake fake;
  memset(fake.bytes, 0xff, sizeof(fake.bytes));
  fake.failRead = false;
  DsStoreDevice device = {&fake, dsNorFakeRead, NULL, 0, sizeof(fake.bytes)};
  DsNorScan scan;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_EMPTY);
  dsNorFakeBank(fake, 0, UINT32_MAX, 8, true);
  dsNorFakeBank(fake, 1, 0, 23, false);
  CHECK(dsNorScanBegin(scan));
  fake.failRead = true;
  CHECK(!dsNorScanService(scan));
  CHECK_EQ(scan.bank, 0);
  fake.failRead = false;
  while (scan.status == DS_NOR_SCAN_SCANNING) CHECK(dsNorScanService(scan));
  CHECK_EQ(scan.status, DS_NOR_SCAN_READY);
  CHECK_EQ(scan.latestBank, 0);
  fake.bytes[256] &= 0xa5;
  dsNorScanAll(scan);
  CHECK_EQ(scan.latestBank, 1);
  CHECK_EQ(scan.latest.generation, 0u);
  fake.bytes[256 + DS_NOR_HEADER_BYTES + 10] ^= 1;
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_READY);
  CHECK(scan.degraded);
  CHECK_EQ(scan.latestBank, 0);
  dsNorFakeBank(fake, 1, UINT32_MAX, 23, true);
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_CORRUPT);
  dsNorFakeBank(fake, 1, 0x7fffffffu, 23, true);
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_CORRUPT);
  fake.bytes[0] = 0;
  fake.bytes[256] = 0;
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_CORRUPT);
}

struct DsNorWriteFake {
  std::vector<byte> bytes;
  byte pending[64];
  uint32_t address;
  uint8_t length, busy;
  bool erasing, failStart, failPoll, dropStart;
};
static bool dsNorWriteFakeRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsNorWriteFake& fake = *(DsNorWriteFake*)raw;
  if (fake.busy || offset > fake.bytes.size() || length > fake.bytes.size() - offset) return false;
  memcpy(output, fake.bytes.data() + offset, length);
  return true;
}
static bool dsNorWriteFakeErase(void* raw, uint32_t address) {
  DsNorWriteFake& fake = *(DsNorWriteFake*)raw;
  if (fake.dropStart) return false;
  if (fake.busy || (address & 4095u) || address > fake.bytes.size() || 4096 > fake.bytes.size() - address) return false;
  fake.address = address;
  fake.erasing = true;
  fake.busy = 2;
  return !fake.failStart;
}
static bool dsNorWriteFakeProgram(void* raw, uint32_t address, const byte* input, byte length) {
  DsNorWriteFake& fake = *(DsNorWriteFake*)raw;
  if (fake.dropStart) return false;
  if (fake.busy || !length || length > sizeof(fake.pending) || address > fake.bytes.size() ||
      length > fake.bytes.size() - address || (address & 255u) + length > 256) return false;
  fake.address = address;
  fake.length = length;
  memcpy(fake.pending, input, length);
  fake.erasing = false;
  fake.busy = 2;
  return !fake.failStart;
}
static bool dsNorWriteFakePoll(void* raw, bool& ready) {
  DsNorWriteFake& fake = *(DsNorWriteFake*)raw;
  if (fake.failPoll) return false;
  if (fake.busy && --fake.busy == 0) {
    if (fake.erasing) memset(fake.bytes.data() + fake.address, 0xff, 4096);
    else for (byte i = 0; i < fake.length; ++i) fake.bytes[fake.address + i] &= fake.pending[i];
  }
  ready = !fake.busy;
  return true;
}
static bool dsNorWriteTestSource(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (offset > 140 || length > 140 - offset) return false;
  memcpy(output, (byte*)raw + offset, length);
  return true;
}
static void dsNorWriteFakePowerCut(DsNorWriteFake& fake, bool completeMarker) {
  if (!fake.busy) return;
  if (fake.erasing) memset(fake.bytes.data() + fake.address + (completeMarker ? 0 : 2048), 0xff, 2048);
  else {
    if (fake.length == 1 && !completeMarker) {
      fake.bytes[fake.address] &= 0xe5;
      fake.busy = 0;
      return;
    }
    byte count = fake.length == 1 ? (completeMarker ? 1 : 0) : fake.length / 2;
    for (byte i = 0; i < count; ++i) fake.bytes[fake.address + i] &= fake.pending[i];
  }
  fake.busy = 0;
}

TEST(ds_nor_writer_recovers_old_or_new_after_each_service) {
  linn::reset();
  DsNorWriteFake fake = {std::vector<byte>(16384, 0xff)};
  DsStoreDevice device = {&fake, dsNorWriteFakeRead, NULL, 0, 16384};
  DsNorIo io = {&fake, dsNorWriteFakeRead, dsNorWriteFakeErase, dsNorWriteFakeProgram, dsNorWriteFakePoll};
  DsNorScan scan;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  byte first[140], second[140];
  for (int i = 0; i < 140; ++i) { first[i] = i * 3; second[i] = i * 7 + 5; }
  uint32_t firstCrc = ~dsStoreCrc(0xffffffffu, first, sizeof(first));
  uint32_t secondCrc = ~dsStoreCrc(0xffffffffu, second, sizeof(second));
  DsNorWrite job;
  dsNorWriteInit(job);
  fake.failStart = true;
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(first), firstCrc, dsNorWriteTestSource, first));
  CHECK(!dsNorScanBegin(scan));
  for (int i = 0; i < 400 && job.status != DS_NOR_WRITE_DONE; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_DONE);
  CHECK_EQ(scan.latestBank, 0);
  dsNorWriteInit(job);
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(second), secondCrc, dsNorWriteTestSource, second));
  for (int i = 0; i < 400 && job.status != DS_NOR_WRITE_DONE; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_DONE);
  CHECK_EQ(scan.latestBank, 1);
  dsNorWriteInit(job);
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(first), firstCrc, dsNorWriteTestSource, first));
  for (int i = 0; i < 400 && job.status != DS_NOR_WRITE_DONE; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_DONE);
  CHECK_EQ(scan.latestBank, 0);
  uint32_t savedGeneration = scan.latest.generation;
  fake.failStart = false;
  DsNorWriteFake saved = fake;
  fake.dropStart = true;
  dsNorWriteInit(job);
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(second), secondCrc, dsNorWriteTestSource, second));
  for (int i = 0; i < 20 && job.status != DS_NOR_WRITE_FAILED; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_FAILED);
  DsNorScan afterDroppedStart;
  CHECK(dsNorScanInit(afterDroppedStart, device));
  dsNorScanAll(afterDroppedStart);
  CHECK_EQ(afterDroppedStart.latestBank, 0);
  fake = saved;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  dsNorWriteInit(job);
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(second), secondCrc, dsNorWriteTestSource, second));
  for (int i = 0; i < 400 && job.status != DS_NOR_WRITE_VERIFYING; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_VERIFYING);
  fake.bytes[8192 + DS_NOR_HEADER_BYTES] &= 0xfe;
  for (int i = 0; i < 20 && job.status != DS_NOR_WRITE_FAILED; ++i) dsNorWriteService(job);
  CHECK_EQ(job.status, DS_NOR_WRITE_FAILED);
  DsNorScan afterCorruption;
  CHECK(dsNorScanInit(afterCorruption, device));
  dsNorScanAll(afterCorruption);
  CHECK_EQ(afterCorruption.latestBank, 0);
  unsigned completion = 0;
  for (unsigned cut = 0; cut < 400; ++cut) {
    fake = saved;
    CHECK(dsNorScanInit(scan, device));
    dsNorScanAll(scan);
    dsNorWriteInit(job);
    CHECK(dsNorWriteBegin(job, scan, io, sizeof(second), secondCrc, dsNorWriteTestSource, second));
    for (unsigned step = 0; step < cut && job.status != DS_NOR_WRITE_DONE; ++step) dsNorWriteService(job);
    bool finished = job.status == DS_NOR_WRITE_DONE;
    if (job.commitAttempted && !finished) CHECK(!dsNorWriteCancel(job));
    dsNorWriteFakePowerCut(fake, (cut & 1) != 0);
    DsNorScan recovered;
    CHECK(dsNorScanInit(recovered, device));
    dsNorScanAll(recovered);
    CHECK_EQ(recovered.status, DS_NOR_SCAN_READY);
    if (recovered.status == DS_NOR_SCAN_READY && recovered.latestBank < 2) {
      const byte* value = fake.bytes.data() + recovered.latestBank * 8192 + DS_NOR_HEADER_BYTES;
      bool oldSong = !memcmp(value, first, sizeof(first));
      bool newSong = !memcmp(value, second, sizeof(second));
      CHECK(oldSong || newSong);
      if (oldSong) CHECK_EQ(recovered.latest.generation, savedGeneration);
      if (newSong) CHECK_EQ(recovered.latest.generation, savedGeneration + 1);
    }
    if (finished) { completion = cut; break; }
  }
  CHECK(completion > 0 && completion < 400);
}

TEST(ds_nor_writer_cancel_waits_for_active_erase) {
  linn::reset();
  DsNorWriteFake fake = {std::vector<byte>(16384, 0xff)};
  DsStoreDevice device = {&fake, dsNorWriteFakeRead, NULL, 0, 16384};
  DsNorIo io = {&fake, dsNorWriteFakeRead, dsNorWriteFakeErase, dsNorWriteFakeProgram, dsNorWriteFakePoll};
  DsNorScan scan;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  byte content[140] = {};
  DsNorWrite job;
  dsNorWriteInit(job);
  CHECK(dsNorWriteBegin(job, scan, io, sizeof(content), ~dsStoreCrc(0xffffffffu, content, sizeof(content)),
                        dsNorWriteTestSource, content));
  dsNorWriteService(job);
  CHECK(job.commandPending);
  CHECK(dsNorWriteCancel(job));
  fake.failPoll = true;
  CHECK_EQ(dsNorWriteService(job), DS_NOR_WRITE_CANCELLING);
  CHECK(job.commandPending);
  fake.failPoll = false;
  CHECK_EQ(dsNorWriteService(job), DS_NOR_WRITE_CANCELLING);
  CHECK_EQ(dsNorWriteService(job), DS_NOR_WRITE_CANCELLED);
  CHECK_EQ(scan.status, DS_NOR_SCAN_IDLE);
  dsNorScanAll(scan);
  CHECK_EQ(scan.status, DS_NOR_SCAN_EMPTY);
}

TEST(ds_nor_read_lease_pins_verified_bank_and_preserves_output_on_failure) {
  linn::reset();
  DsNorFake fake = {};
  dsNorFakeBank(fake, 0, 3, 10, true);
  dsNorFakeBank(fake, 1, 4, 40, true);
  DsStoreDevice device = {&fake, dsNorFakeRead, NULL, 0, sizeof(fake.bytes)};
  DsNorScan scan;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  DsNorReadLease lease;
  dsNorReadLeaseInit(lease);
  CHECK(dsNorReadLeaseBegin(lease, scan));
  CHECK(!dsNorScanBegin(scan));
  byte output[8];
  memset(output, 0xaa, sizeof(output));
  CHECK(dsNorReadLeaseRead(&lease, 7, output, sizeof(output)));
  for (byte i = 0; i < sizeof(output); ++i) CHECK_EQ(output[i], 47 + i);
  memset(output, 0xaa, sizeof(output));
  fake.failRead = true;
  CHECK(!dsNorReadLeaseRead(&lease, 7, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_WAIT);
  for (byte i = 0; i < sizeof(output); ++i) CHECK_EQ(output[i], 0xaa);
  fake.failRead = false;
  CHECK(!dsNorReadLeaseRead(&lease, 99, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_INVALID);
  scan.latest.generation++;
  CHECK(!dsNorReadLeaseRead(&lease, 0, output, sizeof(output)));
  CHECK_EQ(lease.status, DS_CANONICAL_CORRUPT);
  scan.latest.generation--;
  CHECK(dsNorReadLeaseRead(&lease, 0, output, sizeof(output)));
  CHECK(dsNorReadLeaseRelease(lease));
  CHECK(!dsNorReadLeaseRelease(lease));
  CHECK(dsNorScanBegin(scan));
}

TEST(ds_nor_read_lease_blocks_writer_until_release) {
  linn::reset();
  DsNorWriteFake fake = {std::vector<byte>(16384, 0xff)};
  byte payload[100];
  memset(payload, 42, sizeof(payload));
  DsNorHeader header = {5, sizeof(payload), ~dsStoreCrc(0xffffffffu, payload, sizeof(payload))};
  CHECK(dsNorHeaderEncode(header, 8192, fake.bytes.data(), DS_NOR_HEADER_BYTES));
  fake.bytes[0] &= 0xa5;
  memcpy(fake.bytes.data() + DS_NOR_HEADER_BYTES, payload, sizeof(payload));
  DsStoreDevice device = {&fake, dsNorWriteFakeRead, NULL, 0, 16384};
  DsNorIo io = {&fake, dsNorWriteFakeRead, dsNorWriteFakeErase, dsNorWriteFakeProgram, dsNorWriteFakePoll};
  DsNorScan scan;
  CHECK(dsNorScanInit(scan, device));
  dsNorScanAll(scan);
  DsNorReadLease lease;
  dsNorReadLeaseInit(lease);
  CHECK(dsNorReadLeaseBegin(lease, scan));
  DsNorWrite writer;
  dsNorWriteInit(writer);
  CHECK(!dsNorWriteBegin(writer, scan, io, sizeof(payload), header.payloadCrc, dsNorWriteTestSource, payload));
  CHECK_EQ(writer.status, DS_NOR_WRITE_IDLE);
  CHECK(dsNorReadLeaseRelease(lease));
  CHECK(dsNorWriteBegin(writer, scan, io, sizeof(payload), header.payloadCrc, dsNorWriteTestSource, payload));
  CHECK(dsNorWriteCancel(writer));
  CHECK_EQ(dsNorWriteService(writer), DS_NOR_WRITE_CANCELLED);
}

TEST(ds_nor_song_slots_partition_sixteen_full_capacity_projects) {
  linn::reset();
  DsNorFake fake = {};
  DsStoreDevice device = {&fake, dsNorFakeRead, NULL, 4096, DS_NOR_LIBRARY_BYTES};
  DsStoreDevice previous = {};
  for (byte i = 0; i < DS_NOR_SONG_SLOT_COUNT; ++i) {
    DsStoreDevice slot;
    CHECK(dsNorSongSlot(device, i, slot));
    CHECK_EQ(slot.base, device.base + (uint32_t)i * DS_NOR_SONG_SLOT_BYTES);
    CHECK_EQ(slot.size, DS_NOR_SONG_SLOT_BYTES);
    if (i) CHECK_EQ(slot.base, previous.base + previous.size);
    DsNorScan scan;
    CHECK(dsNorScanInit(scan, slot));
    CHECK_EQ(scan.bankSize, 524288u);
    CHECK(DS_SONG_SOURCE_BYTES <= scan.bankSize - DS_NOR_HEADER_BYTES);
    previous = slot;
  }
  CHECK_EQ(previous.base + previous.size, device.base + DS_NOR_LIBRARY_BYTES);
  DsStoreDevice output = previous;
  CHECK(!dsNorSongSlot(device, 16, output));
  CHECK_EQ(output.base, previous.base);
  device.base = 1;
  CHECK(!dsNorSongSlot(device, 0, output));
  device.base = UINT32_MAX - DS_NOR_LIBRARY_BYTES + 1;
  CHECK(!dsNorSongSlot(device, 0, output));
}
