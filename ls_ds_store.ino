/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Shared out-of-line to avoid duplicating ownership guards in each codec.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
boolean dsStoreOverlaps(const void* first, size_t firstSize, const void* second, size_t secondSize) {
  uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
  return a <= b ? b - a < firstSize : a - b < secondSize;
}

static uint32_t dsStoreCrc(uint32_t crc, const byte* bytes, uint16_t length) {
  for (uint16_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (byte bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return crc;
}

static uint32_t dsStoreGet32(const byte* bytes) {
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static void dsStorePut32(byte* bytes, uint32_t value) {
  for (byte i = 0; i < 4; ++i) bytes[i] = value >> (8 * i);
}

// The supplied region belongs exclusively to this store. The device and source
// callbacks must not be used concurrently by another writer during an operation.
// Do not reinitialize the store while readers are bound.
boolean dsSnapshotInit(DsSnapshot& store, const DsStoreDevice& device) {
  if (!device.read || !device.write || device.size < 48 || (device.size & 1u) ||
      device.base > UINT32_MAX - device.size) return false;
  DsStoreDevice checked = device;
  memset(&store, 0, sizeof(store));
  store.device = checked;
  store.bankSize = checked.size / 2;
  store.latestBank = 255;
  store.protectedBank = 255;
  store.status = DS_SNAPSHOT_IDLE;
  return true;
}

boolean dsSnapshotBeginScan(DsSnapshot& store) {
  if (store.pins || (store.status != DS_SNAPSHOT_IDLE &&
      store.status != DS_SNAPSHOT_READY && store.status != DS_SNAPSHOT_EMPTY &&
      store.status != DS_SNAPSHOT_CORRUPT)) return false;
  store.bank = 0;
  store.phase = 0;
  store.found = store.degraded = false;
  store.latestBank = 255;
  store.status = DS_SNAPSHOT_SCANNING;
  return true;
}

// Each call performs at most one 64-byte device read. A false callback leaves
// the operation retryable; a corrupt committed bank is never treated as empty.
boolean dsSnapshotScanService(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_SCANNING) return false;
  uint32_t address = store.device.base + store.bank * store.bankSize;
  if (store.phase == 0) {
    if (!store.device.read(store.device.context, address, store.buffer, 24)) return false;
    if (store.buffer[0] == 0 || store.buffer[0] == 255) store.phase = 2;
    else if (store.buffer[0] != 0xa5 || memcmp(store.buffer + 1, "DSS1", 4) ||
             store.buffer[5] != 1 || store.buffer[6] || store.buffer[7] ||
             dsStoreGet32(store.buffer + 20) != ~dsStoreCrc(0xffffffffu, store.buffer + 1, 19) ||
             dsStoreGet32(store.buffer + 12) > store.bankSize - 24) {
      store.degraded = true;
      store.phase = 2;
    }
    else {
      store.generation = dsStoreGet32(store.buffer + 8);
      store.length = dsStoreGet32(store.buffer + 12);
      store.expectedCrc = dsStoreGet32(store.buffer + 16);
      store.cursor = 0;
      store.crc = 0xffffffffu;
      store.phase = 1;
    }
  }
  else if (store.phase == 1 && store.cursor < store.length) {
    uint32_t remaining = store.length - store.cursor;
    uint16_t count = remaining < sizeof(store.buffer) ? remaining : sizeof(store.buffer);
    if (!store.device.read(store.device.context, address + 24 + store.cursor, store.buffer, count)) return false;
    store.crc = dsStoreCrc(store.crc, store.buffer, count);
    store.cursor += count;
  }
  if (store.phase == 1 && store.cursor == store.length) {
    if (~store.crc != store.expectedCrc) store.degraded = true;
    else if (!store.found) {
      store.found = true;
      store.latestBank = store.bank;
      store.latestLength = store.length;
      store.latestGeneration = store.generation;
      store.latestCrc = store.expectedCrc;
    }
    else {
      uint32_t difference = store.generation - store.latestGeneration;
      if (!difference || difference == 0x80000000u) {
        store.status = DS_SNAPSHOT_CORRUPT;
        return true;
      }
      if (difference < 0x80000000u) {
        store.latestBank = store.bank;
        store.latestLength = store.length;
        store.latestGeneration = store.generation;
        store.latestCrc = store.expectedCrc;
      }
    }
    store.phase = 2;
  }
  if (store.phase == 2) {
    if (++store.bank == 2) store.status = store.found ? DS_SNAPSHOT_READY :
      store.degraded ? DS_SNAPSHOT_CORRUPT : DS_SNAPSHOT_EMPTY;
    else store.phase = 0;
  }
  return true;
}

boolean dsSnapshotReadable(const DsSnapshot& store) {
  return store.found && store.latestBank < 2 &&
    (store.status == DS_SNAPSHOT_READY || store.status == DS_SNAPSHOT_WRITING || store.status == DS_SNAPSHOT_DONE ||
     store.status == DS_SNAPSHOT_VERIFYING || store.status == DS_SNAPSHOT_VERIFIED);
}

// Both selection paths validate a named bank before exposing its contents.
static __attribute__((noinline)) boolean dsSnapshotBeginNamedBank(DsSnapshot& store, byte bank,
    uint32_t generation, uint32_t length, uint32_t crc) {
  if (store.pins || bank > 1 || length > store.bankSize - 24) return false;
  store.bank = bank;
  store.generation = generation;
  store.length = length;
  store.expectedCrc = crc;
  store.crc = 0xffffffffu;
  store.cursor = 0;
  store.phase = 0;
  store.status = DS_SNAPSHOT_SELECTING;
  return true;
}

// Select a specifically identified committed bank after a manifest recovery.
// The caller exclusively owns the store until selection completes or cancels.
boolean dsSnapshotBeginSelect(DsSnapshot& store, byte bank, uint32_t generation,
                               uint32_t length, uint32_t crc) {
  if (store.status != DS_SNAPSHOT_READY || !store.found) return false;
  return dsSnapshotBeginNamedBank(store, bank, generation, length, crc);
}

// The verified root supplies the bank identity; the complete bank is checked
// before it becomes readable. The caller exclusively owns the unscanned store.
boolean dsSnapshotBeginRecover(DsSnapshot& store, byte bank, uint32_t generation,
                                uint32_t length, uint32_t crc) {
  if (store.status != DS_SNAPSHOT_IDLE || store.found) return false;
  return dsSnapshotBeginNamedBank(store, bank, generation, length, crc);
}

// A mismatch leaves the formerly selected bank unchanged. A read failure can
// be retried and never changes the selected identity.
DsSnapshotSelectResult dsSnapshotSelectService(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_SELECTING) return DS_SNAPSHOT_SELECT_INVALID;
  uint32_t address = store.device.base + store.bank * store.bankSize;
  if (!store.phase) {
    if (!store.device.read(store.device.context, address, store.buffer, 24)) return DS_SNAPSHOT_SELECT_IO_WAIT;
    if (store.buffer[0] != 0xa5 || memcmp(store.buffer + 1, "DSS1", 4) ||
        store.buffer[5] != 1 || store.buffer[6] || store.buffer[7] ||
        dsStoreGet32(store.buffer + 8) != store.generation || dsStoreGet32(store.buffer + 12) != store.length ||
        dsStoreGet32(store.buffer + 16) != store.expectedCrc ||
        dsStoreGet32(store.buffer + 20) != ~dsStoreCrc(0xffffffffu, store.buffer + 1, 19)) {
      store.status = store.found ? DS_SNAPSHOT_READY : DS_SNAPSHOT_CORRUPT;
      return DS_SNAPSHOT_SELECT_MISMATCH;
    }
    store.phase = 1;
  }
  else if (store.cursor < store.length) {
    uint32_t remaining = store.length - store.cursor;
    uint16_t count = remaining < sizeof(store.buffer) ? remaining : sizeof(store.buffer);
    if (!store.device.read(store.device.context, address + 24 + store.cursor, store.buffer, count))
      return DS_SNAPSHOT_SELECT_IO_WAIT;
    store.crc = dsStoreCrc(store.crc, store.buffer, count);
    store.cursor += count;
  }
  if (store.phase == 1 && store.cursor == store.length) {
    if (~store.crc != store.expectedCrc) {
      store.status = store.found ? DS_SNAPSHOT_READY : DS_SNAPSHOT_CORRUPT;
      return DS_SNAPSHOT_SELECT_MISMATCH;
    }
    store.status = DS_SNAPSHOT_READY;
    store.found = true;
    store.latestBank = store.bank;
    store.latestGeneration = store.generation;
    store.latestLength = store.length;
    store.latestCrc = store.expectedCrc;
    return DS_SNAPSHOT_SELECT_DONE;
  }
  return DS_SNAPSHOT_SELECT_PENDING;
}

boolean dsSnapshotCancelSelect(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_SELECTING) return false;
  store.status = store.found ? DS_SNAPSHOT_READY : DS_SNAPSHOT_IDLE;
  return true;
}

boolean dsSnapshotRead(DsSnapshot& store, uint32_t offset, byte* output, uint16_t length) {
  if (!dsSnapshotReadable(store) || !output || !length ||
      length > sizeof(store.buffer) || offset > store.latestLength || length > store.latestLength - offset)
    return false;
  uint32_t address = store.device.base + store.latestBank * store.bankSize + 24 + offset;
  return store.device.read(store.device.context, address, output, length);
}

// Existing readers keep the active bank while the inactive bank is written.
// The source is immutable until DONE; publication waits for readers to unpin.
boolean dsSnapshotBeginWrite(DsSnapshot& store, uint32_t length, DsStoreRead source, void* context) {
  if ((store.status != DS_SNAPSHOT_READY && store.status != DS_SNAPSHOT_EMPTY) || !source ||
      length > store.bankSize - 24) return false;
  byte targetBank = store.found ? 1 - store.latestBank : 0;
  if (targetBank == store.protectedBank) return false;
  store.bank = targetBank;
  store.generation = store.found ? store.latestGeneration + 1 : 0;
  store.length = length;
  store.source = source;
  store.sourceContext = context;
  store.cursor = 0;
  store.crc = 0xffffffffu;
  store.phase = 0;
  store.status = DS_SNAPSHOT_WRITING;
  return true;
}

boolean dsSnapshotWriteService(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_WRITING) return false;
  uint32_t address = store.device.base + store.bank * store.bankSize;
  if (store.phase == 0) {
    byte invalid = 0;
    if (!store.device.write(store.device.context, address, &invalid, 1)) return false;
    store.phase = 1;
  }
  else if (store.phase == 1) {
    if (store.cursor == store.length) store.phase = 2;
    else {
      uint32_t remaining = store.length - store.cursor;
      uint16_t count = remaining < sizeof(store.buffer) ? remaining : sizeof(store.buffer);
      if (!store.source(store.sourceContext, store.cursor, store.buffer, count) ||
          !store.device.write(store.device.context, address + 24 + store.cursor, store.buffer, count)) return false;
      store.crc = dsStoreCrc(store.crc, store.buffer, count);
      store.cursor += count;
    }
  }
  else if (store.phase == 2) {
    memcpy(store.buffer, "DSS1", 4);
    store.buffer[4] = 1;
    store.buffer[5] = store.buffer[6] = 0;
    dsStorePut32(store.buffer + 7, store.generation);
    dsStorePut32(store.buffer + 11, store.length);
    dsStorePut32(store.buffer + 15, ~store.crc);
    dsStorePut32(store.buffer + 19, ~dsStoreCrc(0xffffffffu, store.buffer, 19));
    if (!store.device.write(store.device.context, address + 1, store.buffer, 23)) return false;
    store.phase = 3;
  }
  else if (store.phase == 3) {
    store.source = NULL;
    store.sourceContext = NULL;
    store.status = DS_SNAPSHOT_DONE;
  }
  return true;
}

// Verify the newly written bank without disturbing readers of the old bank.
boolean dsSnapshotBeginVerify(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_DONE) return false;
  store.expectedCrc = ~store.crc;
  store.crc = 0xffffffffu;
  store.cursor = 0;
  store.phase = 0;
  store.status = DS_SNAPSHOT_VERIFYING;
  return true;
}

static void dsSnapshotVerifyFail(DsSnapshot& store) {
  store.degraded = true;
  store.status = store.found ? DS_SNAPSHOT_READY : DS_SNAPSHOT_CORRUPT;
}

boolean dsSnapshotVerifyService(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_VERIFYING) return false;
  uint32_t bankAddress = store.device.base + store.bank * store.bankSize;
  if (store.phase == 0) {
    if (!store.device.read(store.device.context, bankAddress, store.buffer, 24)) return false;
    if (store.buffer[0] != 0 || memcmp(store.buffer + 1, "DSS1", 4) ||
        store.buffer[5] != 1 || store.buffer[6] || store.buffer[7] ||
        dsStoreGet32(store.buffer + 8) != store.generation || dsStoreGet32(store.buffer + 12) != store.length ||
        dsStoreGet32(store.buffer + 16) != store.expectedCrc ||
        dsStoreGet32(store.buffer + 20) != ~dsStoreCrc(0xffffffffu, store.buffer + 1, 19)) {
      dsSnapshotVerifyFail(store);
      return true;
    }
    store.phase = 1;
    return true;
  }
  if (store.cursor < store.length) {
    uint32_t remaining = store.length - store.cursor;
    uint16_t count = remaining < sizeof(store.buffer) ? remaining : sizeof(store.buffer);
    if (!store.device.read(store.device.context, bankAddress + 24 + store.cursor, store.buffer, count)) return false;
    store.crc = dsStoreCrc(store.crc, store.buffer, count);
    store.cursor += count;
  }
  if (store.cursor == store.length) {
    if (~store.crc == store.expectedCrc) store.status = DS_SNAPSHOT_VERIFIED;
    else dsSnapshotVerifyFail(store);
  }
  return true;
}

boolean dsSnapshotPublish(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_VERIFIED || store.pins) return false;
  byte committed = 0xa5;
  uint32_t address = store.device.base + store.bank * store.bankSize;
  store.status = DS_SNAPSHOT_COMMITTING;
  boolean written = store.device.write(store.device.context, address, &committed, 1);
  if (!written) {
    store.status = DS_SNAPSHOT_VERIFIED;
    return false;
  }
  store.latestBank = store.bank;
  store.latestLength = store.length;
  store.latestGeneration = store.generation;
  store.latestCrc = store.expectedCrc;
  store.found = true;
  store.status = DS_SNAPSHOT_READY;
  return true;
}

// A failed callback may have committed the marker. Keep retrying invalidation
// until it is durable before declaring cancellation complete.
boolean dsSnapshotAbort(DsSnapshot& store) {
  if (store.status != DS_SNAPSHOT_WRITING && store.status != DS_SNAPSHOT_DONE &&
      store.status != DS_SNAPSHOT_VERIFYING && store.status != DS_SNAPSHOT_VERIFIED) return false;
  byte invalid = 0;
  uint32_t address = store.device.base + store.bank * store.bankSize;
  if (!store.device.write(store.device.context, address, &invalid, 1)) return false;
  store.source = NULL;
  store.sourceContext = NULL;
  store.status = store.found ? DS_SNAPSHOT_READY : DS_SNAPSHOT_EMPTY;
  return true;
}
