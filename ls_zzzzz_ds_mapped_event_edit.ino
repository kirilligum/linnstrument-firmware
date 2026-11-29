/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsMappedEventEditSource(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsMappedEventEdit& task = *(DsMappedEventEdit*)raw;
  if (offset > sizeof(task.bytes) || length > sizeof(task.bytes) - offset) return false;
  memcpy(output, task.bytes + offset, length);
  return true;
}

void dsMappedEventEditInit(DsMappedEventEdit& task) { memset(&task, 0, sizeof(task)); }

// The owner exclusively coordinates both stores and the phase, keeps the same
// physical device bound, and prevents other edits until completion. A NULL
// event deletes a slot; deleting an already blank segment is a caller no-op.
boolean dsMappedEventEditBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                               byte segment, byte step, byte lane, const DsEventRecord* event) {
  if (task.status != DS_MAPPED_EVENT_IDLE && task.status != DS_MAPPED_EVENT_DONE &&
      task.status != DS_MAPPED_EVENT_CANCELLED && task.status != DS_MAPPED_EVENT_FAILED) return false;
  if (!phase.metadata || !phase.backing || !phase.manifest || phase.publishBarrier ||
      phase.metadata == phase.backing || phase.metadata->status != DS_SNAPSHOT_READY ||
      phase.backing->status != DS_SNAPSHOT_READY || phase.metadata->latestLength != DS_MAPPED_MANIFEST_BYTES ||
      !dsMappedManifestMatches(*phase.manifest, *phase.backing) ||
      memcmp(phase.manifest->arranger, engine.arranger.raw, 64) ||
      segment < 1 || segment > 64 || step < 1 || step > 16 || lane < 1 || lane > 15) return false;
  if (phase.metadata->device.context == phase.backing->device.context &&
      phase.metadata->device.read == phase.backing->device.read && phase.metadata->device.write == phase.backing->device.write &&
      !(phase.metadata->device.base + phase.metadata->device.size <= phase.backing->device.base ||
        phase.backing->device.base + phase.backing->device.size <= phase.metadata->device.base)) return false;
  byte encoded[DS_EVENT_STORE_RECORD_SIZE];
  if (!dsEventStoreEncode(event, encoded, sizeof(encoded))) return false;
  DsMappedManifest candidate = *phase.manifest;
  byte physical = candidate.map.segment[segment - 1];
  boolean clear = physical == 255;
  if (clear) {
    if (!event) return false;
    byte used[8] = {};
    for (byte i = 0; i < 64; ++i) {
      byte slot = candidate.map.segment[i];
      if (slot != 255) used[slot / 8] |= 1u << (slot % 8);
    }
    physical = 0;
    while (physical < 64 && (used[physical / 8] & (1u << (physical % 8)))) ++physical;
    if (physical == 64) return false;
    candidate.map.segment[segment - 1] = physical;
  }
  if (!dsMappedManifestEncode(*phase.manifest, task.bytes, sizeof(task.bytes))) return false;
  task.phase = &phase;
  task.engine = &engine;
  task.original = *phase.manifest;
  task.candidate = candidate;
  if (event) task.record = *event;
  task.present = event != NULL;
  task.physical = physical;
  task.logicalSegment = segment;
  task.step = step;
  task.lane = lane;
  task.clearSegment = clear;
  task.copySegment = false;
  task.batch = false;
  task.copyPattern = 0;
  task.metadataStarted = task.failed = false;
  task.cursor = 0;
  dsEventEditInit(task.backingEdit);
  task.status = DS_MAPPED_EVENT_CHECKING;
  return true;
}

boolean dsMappedEventBatchBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                                 byte segment, const byte* mask, const DsEventRecord* event) {
  if (!mask) return false;
  uint16_t first = 0;
  while (first < 240 && !(mask[first / 8] & (1u << (first % 8)))) ++first;
  if (first == 240 || !dsMappedEventEditBegin(task, phase, engine, segment, first / 15 + 1, first % 15 + 1, event))
    return false;
  memcpy(task.batchMask, mask, sizeof(task.batchMask));
  task.batch = true;
  return true;
}

// Copy all saved events in one segment, including empty slots. The source map
// is captured before the candidate allocates a destination physical segment.
boolean dsMappedEventSegmentCopyBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                                      byte source, byte destination, byte pattern) {
  if (!phase.manifest || source < 1 || source > 64 || destination < 1 || destination > 64 || pattern > 4 ||
      (!pattern && source == destination))
    return false;
  byte sourcePhysical = phase.manifest->map.segment[source - 1];
  if (!pattern && sourcePhysical == 255 && phase.manifest->map.segment[destination - 1] == 255) return false;
  DsArranger arranger = engine.arranger;
  if (pattern && !dsArrangerTogglePattern(arranger, engine.chord.activePattern + 1, destination, pattern)) return false;
  DsEventRecord placeholder = {};
  placeholder.target = 1;
  placeholder.order = 1;
  placeholder.probability = 100;
  if (!dsMappedEventEditBegin(task, phase, engine, destination, 1, 1, &placeholder)) return false;
  task.copySegment = true;
  task.sourcePhysical = sourcePhysical;
  task.copyPattern = pattern;
  if (pattern) memcpy(task.candidate.arranger, arranger.raw, 64);
  return true;
}

// Cancellation is accepted until the first backing commit attempt. Afterwards
// both commit markers must be retried to completion; a reboot can recover the
// last committed manifest and its referenced bank.
boolean dsMappedEventEditCancel(DsMappedEventEdit& task) {
  if (task.status == DS_MAPPED_EVENT_CHECKING) { task.status = DS_MAPPED_EVENT_CANCELLED; return true; }
  if (task.status != DS_MAPPED_EVENT_BACKING && task.status != DS_MAPPED_EVENT_METADATA_WRITE &&
      task.status != DS_MAPPED_EVENT_METADATA_VERIFY && task.status != DS_MAPPED_EVENT_BARRIER) return false;
  task.status = DS_MAPPED_EVENT_CANCELLING;
  return true;
}

DsMappedEventEditStatus dsMappedEventEditService(DsMappedEventEdit& task) {
  if (!task.phase || !task.engine || !task.phase->metadata || !task.phase->backing || !task.phase->manifest)
    return task.status;
  DsMappedEventPhase& phase = *task.phase;
  DsSnapshot& metadata = *phase.metadata;
  DsSnapshot& backing = *phase.backing;
  if (task.status == DS_MAPPED_EVENT_CHECKING) {
    if (metadata.status != DS_SNAPSHOT_READY || backing.status != DS_SNAPSHOT_READY) {
      task.status = DS_MAPPED_EVENT_FAILED;
      return task.status;
    }
    byte chunk[64];
    uint16_t count = sizeof(task.bytes) - task.cursor;
    if (count > sizeof(chunk)) count = sizeof(chunk);
    if (!dsSnapshotRead(metadata, task.cursor, chunk, count)) return task.status;
    if (memcmp(chunk, task.bytes + task.cursor, count)) { task.status = DS_MAPPED_EVENT_FAILED; return task.status; }
    task.cursor += count;
    if (task.cursor == sizeof(task.bytes)) {
      boolean started = task.copySegment ?
        dsEventRangeBegin(task.backingEdit, backing, task.original.eventOffset,
                          (uint32_t)task.sourcePhysical * 240, (uint32_t)task.physical * 240, 240,
                          task.sourcePhysical == 255) :
        task.batch ? dsEventEditMappedBatchBegin(task.backingEdit, backing, task.original.eventOffset, task.physical,
                                                task.batchMask, task.present ? &task.record : NULL, task.clearSegment) :
        dsEventEditMappedBegin(task.backingEdit, backing, task.original.eventOffset, task.physical,
                               task.step, task.lane, task.present ? &task.record : NULL, task.clearSegment);
      if (!started)
        task.status = DS_MAPPED_EVENT_FAILED;
      else {
        task.backingEdit.publishOwned = true;
        task.status = DS_MAPPED_EVENT_BACKING;
      }
    }
  }
  else if (task.status == DS_MAPPED_EVENT_BACKING) {
    DsEventEditStatus result = dsEventEditService(task.backingEdit);
    if (result == DS_EVENT_EDIT_FAILED) task.status = DS_MAPPED_EVENT_FAILED;
    else if (result == DS_EVENT_EDIT_WAITING) {
      task.candidate.bank = backing.bank;
      task.candidate.generation = backing.generation;
      task.candidate.length = backing.length;
      task.candidate.crc = backing.expectedCrc;
      if (!dsMappedManifestEncode(task.candidate, task.bytes, sizeof(task.bytes)) ||
          !dsSnapshotBeginWrite(metadata, sizeof(task.bytes), dsMappedEventEditSource, &task)) {
        task.failed = true;
        task.status = DS_MAPPED_EVENT_CANCELLING;
      }
      else { task.metadataStarted = true; task.status = DS_MAPPED_EVENT_METADATA_WRITE; }
    }
  }
  else if (task.status == DS_MAPPED_EVENT_METADATA_WRITE) {
    if (metadata.status != DS_SNAPSHOT_WRITING) { task.failed = true; task.status = DS_MAPPED_EVENT_CANCELLING; }
    else if (dsSnapshotWriteService(metadata) && metadata.status == DS_SNAPSHOT_DONE) {
      if (dsSnapshotBeginVerify(metadata)) task.status = DS_MAPPED_EVENT_METADATA_VERIFY;
      else { task.failed = true; task.status = DS_MAPPED_EVENT_CANCELLING; }
    }
  }
  else if (task.status == DS_MAPPED_EVENT_METADATA_VERIFY) {
    if (metadata.status != DS_SNAPSHOT_VERIFYING) { task.failed = true; task.status = DS_MAPPED_EVENT_CANCELLING; }
    else if (dsSnapshotVerifyService(metadata)) {
      if (metadata.status == DS_SNAPSHOT_VERIFIED) task.status = DS_MAPPED_EVENT_BARRIER;
      else if (metadata.status != DS_SNAPSHOT_VERIFYING) { task.failed = true; task.status = DS_MAPPED_EVENT_CANCELLING; }
    }
  }
  else if (task.status == DS_MAPPED_EVENT_BARRIER) {
    if (!dsMappedShiftSame(*phase.manifest, task.original) ||
        memcmp(task.original.arranger, task.engine->arranger.raw, 64) || !dsMappedManifestMatches(task.original, backing)) {
      task.failed = true;
      task.status = DS_MAPPED_EVENT_CANCELLING;
    }
    else if (!metadata.pins && !backing.pins && !task.engine->runtime.lattice.pulsing && !dsSurfaceRuntimeBusy()) {
      DsArranger arranger = task.engine->arranger;
      memcpy(arranger.raw, task.candidate.arranger, 64);
      if (task.copyPattern && !dsArrangerRebuild(arranger, task.engine->chord.activePattern + 1)) {
        task.failed = true;
        task.status = DS_MAPPED_EVENT_CANCELLING;
      }
      else {
        phase.publishBarrier = true;
        task.status = DS_MAPPED_EVENT_BACKING_COMMIT;
      }
    }
  }
  else if (task.status == DS_MAPPED_EVENT_BACKING_COMMIT) {
    if (dsSnapshotPublish(backing)) task.status = DS_MAPPED_EVENT_METADATA_COMMIT;
  }
  else if (task.status == DS_MAPPED_EVENT_METADATA_COMMIT) {
    DsArranger arranger = task.engine->arranger;
    memcpy(arranger.raw, task.candidate.arranger, 64);
    if ((!task.copyPattern || dsArrangerRebuild(arranger, task.engine->chord.activePattern + 1)) && dsSnapshotPublish(metadata)) {
      *phase.manifest = task.candidate;
      if (task.copyPattern) task.engine->arranger = arranger;
      phase.publishBarrier = false;
      task.backingEdit.status = DS_EVENT_EDIT_DONE;
      task.status = DS_MAPPED_EVENT_DONE;
    }
  }
  else if (task.status == DS_MAPPED_EVENT_CANCELLING) {
    if (task.metadataStarted && metadata.status != DS_SNAPSHOT_READY && metadata.status != DS_SNAPSHOT_EMPTY &&
        metadata.status != DS_SNAPSHOT_CORRUPT) {
      if (!dsSnapshotAbort(metadata)) return task.status;
      task.metadataStarted = false;
      return task.status;
    }
    if (task.backingEdit.status == DS_EVENT_EDIT_COPYING || task.backingEdit.status == DS_EVENT_EDIT_VERIFYING ||
        task.backingEdit.status == DS_EVENT_EDIT_WAITING) dsEventEditCancel(task.backingEdit);
    if (task.backingEdit.status == DS_EVENT_EDIT_CANCELLING) {
      if (dsEventEditService(task.backingEdit) == DS_EVENT_EDIT_CANCELLING) return task.status;
      return task.status;
    }
    task.status = task.failed || task.backingEdit.status == DS_EVENT_EDIT_FAILED ? DS_MAPPED_EVENT_FAILED : DS_MAPPED_EVENT_CANCELLED;
  }
  return task.status;
}
