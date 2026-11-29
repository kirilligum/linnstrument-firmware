/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsMappedShiftSame(const DsMappedManifest& a, const DsMappedManifest& b) {
  return a.backingBase == b.backingBase && a.backingSize == b.backingSize &&
    a.generation == b.generation && a.length == b.length && a.crc == b.crc &&
    a.eventOffset == b.eventOffset && a.bank == b.bank &&
    !memcmp(a.arranger, b.arranger, 64) && !memcmp(a.map.segment, b.map.segment, 64);
}

static boolean dsMappedShiftSource(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsMappedShift& task = *(DsMappedShift*)raw;
  if (offset > sizeof(task.bytes) || length > sizeof(task.bytes) - offset) return false;
  memcpy(output, task.bytes + offset, length);
  return true;
}

void dsMappedShiftInit(DsMappedShift& task) { memset(&task, 0, sizeof(task)); }

// Both stores, the engine and current manifest remain owned by the caller and
// alive until completion. Metadata and backing must be disjoint on the same
// physical device; only this task may write metadata during the transaction.
// Every mapped playback phase must pin metadata before copying current and
// retain that pin until the phase releases its copied map.
static boolean dsMappedEditBegin(DsMappedShift& task, DsEngine& engine, DsSnapshot& metadata,
                                 DsSnapshot& backing, DsMappedManifest& current,
                                 const DsMappedManifest& candidate, byte position, byte pattern, boolean shiftOperation) {
  if (task.status != DS_MAPPED_SHIFT_IDLE && task.status != DS_MAPPED_SHIFT_DONE &&
      task.status != DS_MAPPED_SHIFT_CANCELLED && task.status != DS_MAPPED_SHIFT_CONFLICT &&
      task.status != DS_MAPPED_SHIFT_FAILED) return false;
  if (&metadata == &backing || metadata.status != DS_SNAPSHOT_READY || metadata.latestLength != DS_MAPPED_MANIFEST_BYTES ||
      !dsMappedManifestMatches(current, backing) || !dsMappedManifestMatches(candidate, backing) ||
      memcmp(current.arranger, engine.arranger.raw, 64)) return false;
  if (metadata.device.context == backing.device.context && metadata.device.read == backing.device.read &&
      metadata.device.write == backing.device.write &&
      !(metadata.device.base + metadata.device.size <= backing.device.base ||
        backing.device.base + backing.device.size <= metadata.device.base)) return false;
  if (!dsMappedManifestEncode(current, task.bytes, sizeof(task.bytes))) return false;
  dsEventSnapshotReaderInit(task.backing);
  if (!dsEventSnapshotBind(task.backing, backing, current.eventOffset)) return false;
  task.metadata = &metadata;
  task.engine = &engine;
  task.current = &current;
  task.original = current;
  task.candidate = candidate;
  task.cursor = 0;
  task.position = position;
  task.pattern = pattern;
  task.shiftOperation = shiftOperation;
  task.status = DS_MAPPED_SHIFT_CHECKING;
  return true;
}

boolean dsMappedShiftBegin(DsMappedShift& task, DsEngine& engine, DsSnapshot& metadata,
                           DsSnapshot& backing, DsMappedManifest& current, byte position, int8_t amount) {
  if (dsArrangerShiftSource(0, position, amount) == -2) return false;
  DsMappedManifest candidate = current;
  if (!dsEventSegmentMapShift(current.map, candidate.map, position, amount)) return false;
  for (byte i = 0; i < 64; ++i) {
    int16_t from = dsArrangerShiftSource(i, position, amount);
    candidate.arranger[i] = from < 0 ? 0 : current.arranger[from];
  }
  return dsMappedEditBegin(task, engine, metadata, backing, current, candidate, position, 0, true);
}

boolean dsMappedAssignBegin(DsMappedShift& task, DsEngine& engine, DsSnapshot& metadata,
                            DsSnapshot& backing, DsMappedManifest& current, byte position, byte pattern) {
  if (position < 1 || position > 64 || pattern < 1 || pattern > 4) return false;
  DsMappedManifest candidate = current;
  byte& value = candidate.arranger[position - 1];
  value = value == pattern ? 0 : pattern;
  return dsMappedEditBegin(task, engine, metadata, backing, current, candidate, position, pattern, false);
}

static void dsMappedShiftFinish(DsMappedShift& task, DsMappedShiftStatus result) {
  if (task.backing.snapshot && !dsEventSnapshotUnbind(task.backing)) result = DS_MAPPED_SHIFT_FAILED;
  task.status = result;
}

boolean dsMappedShiftCancel(DsMappedShift& task) {
  if (task.status == DS_MAPPED_SHIFT_CHECKING) {
    dsMappedShiftFinish(task, DS_MAPPED_SHIFT_CANCELLED);
    return true;
  }
  if (task.status != DS_MAPPED_SHIFT_WRITING && task.status != DS_MAPPED_SHIFT_VERIFYING &&
      task.status != DS_MAPPED_SHIFT_WAITING) return false;
  task.status = DS_MAPPED_SHIFT_CANCELLING;
  return true;
}

// One call makes at most one bounded device operation. The caller must not
// reenter this task or change the current manifest while the task is active.
DsMappedShiftStatus dsMappedShiftService(DsMappedShift& task) {
  if (!task.metadata || !task.engine || !task.current) return task.status;
  DsSnapshot& store = *task.metadata;
  if (task.status == DS_MAPPED_SHIFT_CHECKING) {
    if (store.status != DS_SNAPSHOT_READY) { dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED); return task.status; }
    byte chunk[64];
    uint16_t count = sizeof(task.bytes) - task.cursor;
    if (count > sizeof(chunk)) count = sizeof(chunk);
    if (!dsSnapshotRead(store, task.cursor, chunk, count)) return task.status;
    if (memcmp(chunk, task.bytes + task.cursor, count)) { dsMappedShiftFinish(task, DS_MAPPED_SHIFT_CONFLICT); return task.status; }
    task.cursor += count;
    if (task.cursor == sizeof(task.bytes)) {
      if (!dsMappedManifestEncode(task.candidate, task.bytes, sizeof(task.bytes)) ||
          !dsSnapshotBeginWrite(store, sizeof(task.bytes), dsMappedShiftSource, &task))
        dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
      else task.status = DS_MAPPED_SHIFT_WRITING;
    }
  }
  else if (task.status == DS_MAPPED_SHIFT_WRITING) {
    if (store.status != DS_SNAPSHOT_WRITING) dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    else if (dsSnapshotWriteService(store) && store.status == DS_SNAPSHOT_DONE) {
      if (dsSnapshotBeginVerify(store)) task.status = DS_MAPPED_SHIFT_VERIFYING;
      else dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    }
  }
  else if (task.status == DS_MAPPED_SHIFT_VERIFYING) {
    if (store.status != DS_SNAPSHOT_VERIFYING) dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    else if (dsSnapshotVerifyService(store)) {
      if (store.status == DS_SNAPSHOT_VERIFIED) task.status = DS_MAPPED_SHIFT_WAITING;
      else if (store.status != DS_SNAPSHOT_VERIFYING) dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    }
  }
  else if (task.status == DS_MAPPED_SHIFT_WAITING) {
    if (store.status != DS_SNAPSHOT_VERIFIED) dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    else if (!dsMappedShiftSame(*task.current, task.original) ||
             memcmp(task.original.arranger, task.engine->arranger.raw, 64) ||
             !dsMappedManifestMatches(task.original, *task.backing.snapshot))
      task.status = DS_MAPPED_SHIFT_CONFLICT_CANCELLING;
    else if (!store.pins && !task.engine->runtime.lattice.pulsing && !dsSurfaceRuntimeBusy()) {
      DsArranger arranger = task.engine->arranger;
      memcpy(arranger.raw, task.candidate.arranger, 64);
      if (!dsArrangerRebuild(arranger, task.engine->chord.activePattern + 1))
        task.status = DS_MAPPED_SHIFT_CONFLICT_CANCELLING;
      else if (dsSnapshotPublish(store)) {
        *task.current = task.candidate;
        task.engine->arranger = arranger;
        dsMappedShiftFinish(task, DS_MAPPED_SHIFT_DONE);
      }
    }
  }
  else if (task.status == DS_MAPPED_SHIFT_CANCELLING || task.status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING) {
    if (store.status != DS_SNAPSHOT_WRITING && store.status != DS_SNAPSHOT_DONE &&
        store.status != DS_SNAPSHOT_VERIFYING && store.status != DS_SNAPSHOT_VERIFIED)
      dsMappedShiftFinish(task, DS_MAPPED_SHIFT_FAILED);
    else if (dsSnapshotAbort(store)) dsMappedShiftFinish(task,
      task.status == DS_MAPPED_SHIFT_CANCELLING ? DS_MAPPED_SHIFT_CANCELLED : DS_MAPPED_SHIFT_CONFLICT);
  }
  return task.status;
}
