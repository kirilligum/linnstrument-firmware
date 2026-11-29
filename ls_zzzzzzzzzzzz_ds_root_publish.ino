/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsRootPublishInit(DsRootPublishTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsRootPublishStable(const DsRootPublishTask& task) {
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot* snapshot = task.snapshots[i];
    const DsRootReference& reference = task.record.references[i];
    const DsStoreDevice& device = task.devices[i];
    if (!snapshot || snapshot->status != DS_SNAPSHOT_READY || !snapshot->pins || !snapshot->found ||
        snapshot->device.context != device.context || snapshot->device.read != device.read ||
        snapshot->device.write != device.write || snapshot->device.base != reference.base ||
        snapshot->device.size != reference.size || snapshot->latestBank != reference.bank ||
        snapshot->latestGeneration != reference.generation || snapshot->latestLength != reference.length ||
        snapshot->latestCrc != reference.crc) return false;
  }
  return true;
}

// Candidates must already be verified and committed. The caller exclusively
// reserves all five device regions, forbids unrelated writers and pins the old
// root's banks against reuse until this task reaches a terminal state. A root
// publish by itself does not commit the data stores or update the live engine.
static boolean dsRootPublishStart(DsRootPublishTask& task, DsSnapshot& root, DsSnapshot* const* snapshots,
                                  uint32_t low, uint32_t high, bool historical, uint32_t requestCrc) {
  if (task.active || !snapshots || dsStoreOverlaps(&task, sizeof(task), &root, sizeof(root)) ||
      dsStoreOverlaps(&task, sizeof(task), snapshots, 4 * sizeof(*snapshots)) ||
      dsStoreOverlaps(&root, sizeof(root), snapshots, 4 * sizeof(*snapshots))) return false;
  const DsSnapshot* candidates[4];
  for (byte i = 0; i < 4; ++i) {
    DsSnapshot* snapshot = snapshots[i];
    if (!snapshot || snapshot == &root || snapshot->status != DS_SNAPSHOT_READY || snapshot->pins == 255 ||
        dsStoreOverlaps(&task, sizeof(task), snapshot, sizeof(*snapshot)) ||
        dsStoreOverlaps(&root, sizeof(root), snapshot, sizeof(*snapshot)) ||
        dsStoreOverlaps(snapshot, sizeof(*snapshot), snapshots, 4 * sizeof(*snapshots)) ||
        snapshot->device.context != root.device.context || snapshot->device.read != root.device.read ||
        snapshot->device.write != root.device.write ||
        ((uint64_t)snapshot->device.base < (uint64_t)root.device.base + root.device.size &&
         (uint64_t)root.device.base < (uint64_t)snapshot->device.base + snapshot->device.size)) return false;
    for (byte j = 0; j < i; ++j)
      if (dsStoreOverlaps(snapshot, sizeof(*snapshot), snapshots[j], sizeof(*snapshots[j]))) return false;
    candidates[i] = snapshot;
  }
  DsRootRecord record;
  if (!dsRootRecordCapture(record, candidates)) return false;
  record.requestLow = low;
  record.requestHigh = high;
  record.receiptHistorical = historical;
  record.requestCrc = historical ? requestCrc : record.references[3].crc;
  if (!dsRootRecordEncode(record, task.bytes, sizeof(task.bytes))) return false;
  task.record = record;
  task.source.bytes = task.bytes;
  task.source.length = sizeof(task.bytes);
  if (!dsSnapshotStreamBeginSource(task.stream, root, dsMemorySourceRead, &task.source, task.source.length)) return false;
  for (byte i = 0; i < 4; ++i) {
    task.snapshots[i] = snapshots[i];
    task.devices[i] = snapshots[i]->device;
    ++snapshots[i]->pins;
  }
  task.active = true;
  return true;
}

boolean dsRootPublishBegin(DsRootPublishTask& task, DsSnapshot& root, DsSnapshot* const* snapshots) {
  return dsRootPublishStart(task, root, snapshots, 0, 0, false, 0);
}

boolean dsRootPublishBeginReceipt(DsRootPublishTask& task, DsSnapshot& root, DsSnapshot* const* snapshots,
                                  uint32_t low, uint32_t high) {
  if (!low && !high) return false;
  return dsRootPublishStart(task, root, snapshots, low, high, false, 0);
}

// Only carry provenance from the currently verified root, never from an
// unchecked record supplied by a caller.
boolean dsRootPublishBeginCarry(DsRootPublishTask& task, DsSnapshot& root, DsSnapshot* const* snapshots,
                                const DsRootRecord& previous) {
  byte encoded[DS_ROOT_RECORD_BYTES];
  if (!dsSnapshotReadable(root) || !root.found || root.latestLength != sizeof(encoded) ||
      !dsRootRecordEncode(previous, encoded, sizeof(encoded)) ||
      root.latestCrc != ~dsStoreCrc(0xffffffffu, encoded, sizeof(encoded))) return false;
  if (!previous.requestLow && !previous.requestHigh) return dsRootPublishBegin(task, root, snapshots);
  uint32_t crc = previous.receiptHistorical ? previous.requestCrc : previous.references[3].crc;
  return dsRootPublishStart(task, root, snapshots, previous.requestLow, previous.requestHigh, true, crc);
}

boolean dsRootPublishCancel(DsRootPublishTask& task) {
  return task.active && dsSnapshotStreamCancel(task.stream, false);
}

DsSnapshotStreamStatus dsRootPublishService(DsRootPublishTask& task) {
  if (!task.active) return task.stream.status;
  if (!task.stream.commitAttempted && !dsRootPublishStable(task)) dsSnapshotStreamCancel(task.stream, true);
  DsSnapshotStreamStatus status = dsSnapshotStreamService(task.stream);
  if (status == DS_STREAM_DONE || status == DS_STREAM_CANCELLED || status == DS_STREAM_FAILED) {
    for (byte i = 0; i < 4; ++i) {
      if (status == DS_STREAM_DONE && task.snapshots[i])
        task.snapshots[i]->protectedBank = task.record.references[i].bank;
      if (task.snapshots[i] && task.snapshots[i]->pins) --task.snapshots[i]->pins;
      task.snapshots[i] = NULL;
    }
    task.active = false;
  }
  return status;
}
