/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// DSK1 is a standalone payload; the enclosing snapshot provides its CRC,
// generation and commit marker. Each record is little-endian bits, then the
// preset ID whose interval ordering is significant. Zero means custom/sorted.
static boolean dsMaskBankValidRecord(uint16_t bits, byte preset) {
  return !(bits & 0xf000u) && (!preset || (dsMaskPreset(preset) && dsMaskPresetBits(preset) == bits));
}

static boolean dsMaskBankOverlapsEngine(const DsEngine& engine, const byte* buffer, size_t length) {
  return dsStoreOverlaps(&engine, sizeof(engine), buffer, length);
}

boolean dsMaskBankEncode(const DsEngine& engine, byte* output, size_t length) {
  if (!output || length != DS_MASK_BANK_BYTES || dsMaskBankOverlapsEngine(engine, output, length) ||
      engine.harmony.scale < 1 || engine.harmony.scale > 9 ||
      memcmp(engine.harmony.masks, engine.scaleMasks[engine.harmony.scale - 1], sizeof(engine.harmony.masks)) ||
      memcmp(engine.harmony.maskPresets, engine.scaleMaskPresets[engine.harmony.scale - 1], sizeof(engine.harmony.maskPresets)))
    return false;
  for (byte scale = 0; scale < 9; ++scale)
    for (byte mask = 0; mask < 8; ++mask)
      if (!dsMaskBankValidRecord(engine.scaleMasks[scale][mask], engine.scaleMaskPresets[scale][mask])) return false;
  memcpy(output, "DSK1", 4);
  for (byte scale = 0; scale < 9; ++scale) for (byte mask = 0; mask < 8; ++mask) {
    uint16_t offset = 4 + (scale * 8 + mask) * 3;
    uint16_t bits = engine.scaleMasks[scale][mask];
    output[offset] = bits;
    output[offset + 1] = bits >> 8;
    output[offset + 2] = engine.scaleMaskPresets[scale][mask];
  }
  return true;
}

boolean dsMaskBankValidate(const byte* input, size_t length) {
  if (!input || length != DS_MASK_BANK_BYTES || memcmp(input, "DSK1", 4)) return false;
  for (byte scale = 0; scale < 9; ++scale) for (byte mask = 0; mask < 8; ++mask) {
    uint16_t offset = 4 + (scale * 8 + mask) * 3;
    uint16_t bits = input[offset] | ((uint16_t)input[offset + 1] << 8);
    if (!dsMaskBankValidRecord(bits, input[offset + 2])) return false;
  }
  return true;
}

// Validate all 72 records before touching live state. The owner must exclude
// playback and other mask edits for the duration of this bounded operation.
boolean dsMaskBankDecode(DsEngine& engine, const byte* input, size_t length) {
  if (!input || length != DS_MASK_BANK_BYTES || dsMaskBankOverlapsEngine(engine, input, length) ||
      engine.harmony.scale < 1 || engine.harmony.scale > 9 || !dsMaskBankValidate(input, length)) return false;
  for (byte scale = 0; scale < 9; ++scale) for (byte mask = 0; mask < 8; ++mask) {
    uint16_t offset = 4 + (scale * 8 + mask) * 3;
    engine.scaleMasks[scale][mask] = input[offset] | ((uint16_t)input[offset + 1] << 8);
    engine.scaleMaskPresets[scale][mask] = input[offset + 2];
  }
  memcpy(engine.harmony.masks, engine.scaleMasks[engine.harmony.scale - 1], sizeof(engine.harmony.masks));
  memcpy(engine.harmony.maskPresets, engine.scaleMaskPresets[engine.harmony.scale - 1], sizeof(engine.harmony.maskPresets));
  return true;
}

void dsMaskTransferInit(DsMaskBankTransfer& task) { memset(&task, 0, sizeof(task)); }

static boolean dsMaskTransferSource(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsMaskBankTransfer& task = *(DsMaskBankTransfer*)raw;
  if (offset > sizeof(task.bytes) || length > sizeof(task.bytes) - offset) return false;
  memcpy(output, task.bytes + offset, length);
  return true;
}

static boolean dsMaskTransferAvailable(const DsMaskBankTransfer& task) {
  return task.status == DS_MASK_TRANSFER_IDLE || task.status == DS_MASK_TRANSFER_DONE ||
    task.status == DS_MASK_TRANSFER_CANCELLED || task.status == DS_MASK_TRANSFER_FAILED;
}

// The owner retains both objects, excludes other snapshot writers and prevents
// concurrent mask edits or playback during load until the task is terminal.
boolean dsMaskTransferBeginSave(DsMaskBankTransfer& task, DsSnapshot& snapshot, DsEngine& engine) {
  if (!dsMaskTransferAvailable(task) || !dsMaskBankEncode(engine, task.bytes, sizeof(task.bytes))) return false;
  if (!dsSnapshotBeginWrite(snapshot, sizeof(task.bytes), dsMaskTransferSource, &task)) return false;
  task.snapshot = &snapshot;
  task.engine = &engine;
  task.pinned = task.commitAttempted = false;
  task.loading = false;
  task.status = DS_MASK_TRANSFER_WRITING;
  return true;
}

boolean dsMaskTransferBeginLoad(DsMaskBankTransfer& task, DsSnapshot& snapshot, DsEngine& engine) {
  if (!dsMaskTransferAvailable(task) || snapshot.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(snapshot) ||
      snapshot.latestLength != sizeof(task.bytes) || snapshot.pins == 255) return false;
  ++snapshot.pins;
  task.snapshot = &snapshot;
  task.engine = &engine;
  task.generation = snapshot.latestGeneration;
  task.expectedCrc = snapshot.latestCrc;
  task.bank = snapshot.latestBank;
  task.cursor = 0;
  task.crc = 0xffffffffu;
  task.pinned = true;
  task.commitAttempted = false;
  task.loading = true;
  task.status = DS_MASK_TRANSFER_READING;
  return true;
}

static void dsMaskTransferRelease(DsMaskBankTransfer& task) {
  if (task.pinned) {
    if (task.snapshot && task.snapshot->pins) --task.snapshot->pins;
    task.pinned = false;
  }
}

boolean dsMaskTransferCancel(DsMaskBankTransfer& task) {
  if (task.status == DS_MASK_TRANSFER_READING || task.status == DS_MASK_TRANSFER_WAITING) {
    dsMaskTransferRelease(task);
    task.status = DS_MASK_TRANSFER_CANCELLED;
    return true;
  }
  if (task.commitAttempted || (task.status != DS_MASK_TRANSFER_WRITING && task.status != DS_MASK_TRANSFER_VERIFYING &&
                               task.status != DS_MASK_TRANSFER_PUBLISHING)) return false;
  task.status = DS_MASK_TRANSFER_CANCELLING;
  return true;
}

DsMaskTransferStatus dsMaskTransferService(DsMaskBankTransfer& task) {
  if (!task.snapshot || !task.engine) return task.status;
  DsSnapshot& snapshot = *task.snapshot;
  if (task.status == DS_MASK_TRANSFER_READING) {
    if (!task.pinned || !dsSnapshotReadable(snapshot) || snapshot.latestBank != task.bank ||
        snapshot.latestGeneration != task.generation || snapshot.latestCrc != task.expectedCrc) {
      dsMaskTransferRelease(task);
      task.status = DS_MASK_TRANSFER_FAILED;
      return task.status;
    }
    uint16_t count = sizeof(task.bytes) - task.cursor;
    if (count > 64) count = 64;
    if (!dsSnapshotRead(snapshot, task.cursor, task.bytes + task.cursor, count)) return task.status;
    task.crc = dsStoreCrc(task.crc, task.bytes + task.cursor, count);
    task.cursor += count;
    if (task.cursor == sizeof(task.bytes)) {
      if (~task.crc != task.expectedCrc) { dsMaskTransferRelease(task); task.status = DS_MASK_TRANSFER_FAILED; }
      else task.status = DS_MASK_TRANSFER_WAITING;
    }
  }
  else if (task.status == DS_MASK_TRANSFER_WAITING) {
    if (!task.engine->runtime.lattice.pulsing && !dsSurfaceRuntimeBusy()) {
      boolean ok = dsMaskBankDecode(*task.engine, task.bytes, sizeof(task.bytes));
      dsMaskTransferRelease(task);
      task.status = ok ? DS_MASK_TRANSFER_DONE : DS_MASK_TRANSFER_FAILED;
    }
  }
  else if (task.status == DS_MASK_TRANSFER_WRITING) {
    if (snapshot.status != DS_SNAPSHOT_WRITING) task.status = DS_MASK_TRANSFER_FAILED;
    else if (dsSnapshotWriteService(snapshot) && snapshot.status == DS_SNAPSHOT_DONE) {
      if (dsSnapshotBeginVerify(snapshot)) task.status = DS_MASK_TRANSFER_VERIFYING;
      else task.status = DS_MASK_TRANSFER_CANCELLING;
    }
  }
  else if (task.status == DS_MASK_TRANSFER_VERIFYING) {
    if (snapshot.status != DS_SNAPSHOT_VERIFYING) task.status = DS_MASK_TRANSFER_FAILED;
    else if (dsSnapshotVerifyService(snapshot)) {
      if (snapshot.status == DS_SNAPSHOT_VERIFIED) task.status = DS_MASK_TRANSFER_PUBLISHING;
      else if (snapshot.status != DS_SNAPSHOT_VERIFYING) task.status = DS_MASK_TRANSFER_FAILED;
    }
  }
  else if (task.status == DS_MASK_TRANSFER_PUBLISHING) {
    if (!snapshot.pins) {
      task.commitAttempted = true;
      if (dsSnapshotPublish(snapshot)) task.status = DS_MASK_TRANSFER_DONE;
    }
  }
  else if (task.status == DS_MASK_TRANSFER_CANCELLING) {
    if (dsSnapshotAbort(snapshot)) task.status = DS_MASK_TRANSFER_CANCELLED;
  }
  return task.status;
}
