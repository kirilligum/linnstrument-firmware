/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsRootRecoveryInit(DsRootRecoveryTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsRootRecoveryActive(DsRootRecoveryStatus status) {
  return status == DS_ROOT_RECOVERY_READING || status == DS_ROOT_RECOVERY_SELECTING;
}

static DsRootRecoveryStatus dsRootRecoveryFinish(DsRootRecoveryTask& task, DsRootRecoveryStatus status) {
  if (task.selecting && task.index < 4 && task.snapshots[task.index] &&
      task.snapshots[task.index]->status == DS_SNAPSHOT_SELECTING)
    dsSnapshotCancelSelect(*task.snapshots[task.index]);
  task.selecting = false;
  task.lease.inUse = false;
  dsSnapshotSliceLeaseRelease(task.lease);
  task.status = status;
  return status;
}

// Caller holds exclusive access to all five regions and the task until terminal
// status. On cancellation or failure some selected identities may have changed:
// discard them and rescan before using any data. Successful selection alone
// does not semantically validate or apply the song.
boolean dsRootRecoveryBegin(DsRootRecoveryTask& task, DsSnapshot& root, DsSnapshot* const* snapshots) {
  if (dsRootRecoveryActive(task.status) || task.lease.active || !snapshots ||
      root.status != DS_SNAPSHOT_READY || !root.found || root.latestLength != DS_ROOT_RECORD_BYTES ||
      dsStoreOverlaps(&task, sizeof(task), &root, sizeof(root)) ||
      dsStoreOverlaps(&task, sizeof(task), snapshots, 4 * sizeof(*snapshots)) ||
      dsStoreOverlaps(&root, sizeof(root), snapshots, 4 * sizeof(*snapshots))) return false;
  for (byte i = 0; i < 4; ++i) {
    DsSnapshot* snapshot = snapshots[i];
    if (!snapshot || snapshot == &root ||
        !((snapshot->status == DS_SNAPSHOT_READY && snapshot->found) ||
          (snapshot->status == DS_SNAPSHOT_IDLE && !snapshot->found)) || snapshot->pins ||
        dsStoreOverlaps(&task, sizeof(task), snapshot, sizeof(*snapshot)) ||
        dsStoreOverlaps(&root, sizeof(root), snapshot, sizeof(*snapshot)) ||
        dsStoreOverlaps(snapshot, sizeof(*snapshot), snapshots, 4 * sizeof(*snapshots)) ||
        snapshot->device.context != root.device.context || snapshot->device.read != root.device.read ||
        snapshot->device.write != root.device.write ||
        ((uint64_t)snapshot->device.base < (uint64_t)root.device.base + root.device.size &&
         (uint64_t)root.device.base < (uint64_t)snapshot->device.base + snapshot->device.size)) return false;
    for (byte j = 0; j < i; ++j)
      if (dsStoreOverlaps(snapshot, sizeof(*snapshot), snapshots[j], sizeof(*snapshots[j]))) return false;
  }
  if (!dsSnapshotSliceLeaseBegin(task.lease, root, 0, DS_ROOT_RECORD_BYTES)) return false;
  for (byte i = 0; i < 4; ++i) task.snapshots[i] = snapshots[i];
  task.lease.inUse = true;
  task.cursor = task.index = 0;
  task.crc = 0xffffffffu;
  task.selecting = false;
  task.status = DS_ROOT_RECOVERY_READING;
  return true;
}

boolean dsRootRecoveryCancel(DsRootRecoveryTask& task) {
  if (!dsRootRecoveryActive(task.status)) return false;
  dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_CANCELLED);
  return true;
}

DsRootRecoveryStatus dsRootRecoveryService(DsRootRecoveryTask& task) {
  if (!dsRootRecoveryActive(task.status)) return task.status;
  if (!dsSnapshotSliceLeaseRead(&task.lease, 0, NULL, 0)) {
    if (task.lease.status == DS_CANONICAL_WAIT) return task.status;
    return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
  }
  if (task.status == DS_ROOT_RECOVERY_READING) {
    if (!dsSnapshotSliceLeaseRead(&task.lease, task.cursor, task.bytes + task.cursor, 64)) {
      if (task.lease.status == DS_CANONICAL_WAIT) return task.status;
      return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
    }
    task.crc = dsStoreCrc(task.crc, task.bytes + task.cursor, 64);
    task.cursor += 64;
    if (task.cursor == DS_ROOT_RECORD_BYTES) {
      if (~task.crc != task.lease.crc || !dsRootRecordDecode(task.record, task.bytes, sizeof(task.bytes)))
        return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
      for (byte i = 0; i < 4; ++i)
        if (task.snapshots[i]->device.base != task.record.references[i].base ||
            task.snapshots[i]->device.size != task.record.references[i].size)
          return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
      task.status = DS_ROOT_RECOVERY_SELECTING;
    }
  }
  else if (!task.selecting) {
    if (!dsRootRecordBeginSelect(task.record, task.index, *task.snapshots[task.index]))
      return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
    task.selecting = true;
  }
  else {
    DsSnapshotSelectResult result = dsSnapshotSelectService(*task.snapshots[task.index]);
    if (result == DS_SNAPSHOT_SELECT_INVALID || result == DS_SNAPSHOT_SELECT_MISMATCH)
      return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_FAILED);
    if (result == DS_SNAPSHOT_SELECT_DONE) {
      task.selecting = false;
      if (++task.index == 4) {
        for (byte i = 0; i < 4; ++i)
          task.snapshots[i]->protectedBank = task.record.references[i].bank;
        return dsRootRecoveryFinish(task, DS_ROOT_RECOVERY_DONE);
      }
    }
  }
  return task.status;
}
