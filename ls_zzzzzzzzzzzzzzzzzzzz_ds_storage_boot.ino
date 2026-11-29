/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The caller identifies and reserves the physical device before initialization.
// Boot is read-only; EMPTY never formats data. On any failure or cancellation,
// discard this task and rescan before exposing any of its selected snapshots.
boolean dsStorageBootInit(DsStorageBootTask& task, const DsStoreDevice& device) {
  if (dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device))) return false;
  DsStorageLayout layout;
  if (!dsStorageLayoutInit(layout, device)) return false;
  memset(&task, 0, sizeof(task));
  task.layout = layout;
  DsStoreDevice* regions[] = {&task.layout.events, &task.layout.chords, &task.layout.manifest,
    &task.layout.staging, &task.layout.root};
  for (byte i = 0; i < 5; ++i) if (!dsSnapshotInit(task.stores[i], *regions[i])) return false;
  dsRootRecoveryInit(task.recovery);
  task.status = DS_STORAGE_BOOT_IDLE;
  return true;
}

boolean dsStorageBootBegin(DsStorageBootTask& task) {
  if (task.status != DS_STORAGE_BOOT_IDLE) return false;
  task.index = 4; // Scan the root first; referenced banks are verified directly.
  task.started = false;
  task.status = DS_STORAGE_BOOT_SCANNING;
  return true;
}

boolean dsStorageBootCancel(DsStorageBootTask& task) {
  if (task.status != DS_STORAGE_BOOT_SCANNING && task.status != DS_STORAGE_BOOT_RECOVERING) return false;
  if (task.status == DS_STORAGE_BOOT_RECOVERING && !dsRootRecoveryCancel(task.recovery)) return false;
  task.status = DS_STORAGE_BOOT_CANCELLED;
  return true;
}

// Each call starts a bounded operation or performs at most one storage read.
DsStorageBootStatus dsStorageBootService(DsStorageBootTask& task) {
  if (task.status == DS_STORAGE_BOOT_SCANNING) {
    DsSnapshot& store = task.stores[task.index];
    if (!task.started) {
      if (!dsSnapshotBeginScan(store)) task.status = DS_STORAGE_BOOT_FAILED;
      else task.started = true;
      return task.status;
    }
    if (!dsSnapshotScanService(store)) return task.status;
    if (store.status == DS_SNAPSHOT_SCANNING) return task.status;
    if (store.status != DS_SNAPSHOT_READY && store.status != DS_SNAPSHOT_EMPTY) {
      task.status = DS_STORAGE_BOOT_FAILED;
      return task.status;
    }
    task.started = false;
    if (task.index == 4 && store.status == DS_SNAPSHOT_READY) {
      DsSnapshot* sources[] = {&task.stores[0], &task.stores[1], &task.stores[2], &task.stores[3]};
      if (!dsRootRecoveryBegin(task.recovery, task.stores[4], sources)) task.status = DS_STORAGE_BOOT_FAILED;
      else task.status = DS_STORAGE_BOOT_RECOVERING;
      return task.status;
    }
    if (task.index == 4) { task.index = 0; return task.status; }
    if (++task.index != 4) return task.status;
    bool any = false;
    for (byte i = 0; i < 4; ++i) any = any || task.stores[i].status == DS_SNAPSHOT_READY;
    task.status = any ? DS_STORAGE_BOOT_INCOMPLETE : DS_STORAGE_BOOT_EMPTY;
  }
  else if (task.status == DS_STORAGE_BOOT_RECOVERING) {
    DsRootRecoveryStatus status = dsRootRecoveryService(task.recovery);
    if (status == DS_ROOT_RECOVERY_DONE) task.status = DS_STORAGE_BOOT_READY;
    else if (status == DS_ROOT_RECOVERY_FAILED || status == DS_ROOT_RECOVERY_CANCELLED) task.status = DS_STORAGE_BOOT_FAILED;
  }
  return task.status;
}
