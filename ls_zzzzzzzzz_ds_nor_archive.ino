/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsNorArchiveInit(DsNorArchiveTask& task) { memset(&task, 0, sizeof(task)); }

// The owner keeps all objects and device regions reserved until terminal state.
// Distinct device contexts must not alias the same physical storage.
boolean dsNorArchiveBegin(DsNorArchiveTask& task, DsSnapshotSliceLease& lease,
                           DsNorScan& scan, const DsNorIo& io) {
  if (task.lease || !lease.active || lease.inUse || !lease.snapshot || lease.offset ||
      !lease.length || lease.length != lease.snapshotLength ||
      dsStoreOverlaps(&task, sizeof(task), &lease, sizeof(lease)) ||
      dsStoreOverlaps(&task, sizeof(task), lease.snapshot, sizeof(*lease.snapshot)) ||
      dsStoreOverlaps(&task, sizeof(task), &scan, sizeof(scan)) ||
      dsStoreOverlaps(&task, sizeof(task), &io, sizeof(io)) ||
      dsStoreOverlaps(&lease, sizeof(lease), &scan, sizeof(scan)) ||
      dsStoreOverlaps(lease.snapshot, sizeof(*lease.snapshot), &scan, sizeof(scan)) ||
      (lease.deviceContext == scan.device.context &&
       (uint64_t)lease.deviceBase < (uint64_t)scan.device.base + scan.device.size &&
       (uint64_t)scan.device.base < (uint64_t)lease.deviceBase + lease.deviceSize) ||
      !dsSnapshotSliceLeaseRead(&lease, 0, NULL, 0)) return false;
  if (!dsNorWriteBegin(task.write, scan, io, lease.length, lease.crc, dsSnapshotSliceLeaseRead, &lease)) return false;
  task.lease = &lease;
  task.failed = false;
  lease.inUse = true;
  return true;
}

boolean dsNorArchiveCancel(DsNorArchiveTask& task) {
  return task.lease && dsNorWriteCancel(task.write);
}

DsNorWriteStatus dsNorArchiveService(DsNorArchiveTask& task) {
  if (!task.lease) return task.write.status;
  DsNorWriteStatus status = dsNorWriteService(task.write);
  if (status == DS_NOR_WRITE_WRITING &&
      (task.lease->status == DS_CANONICAL_CORRUPT || task.lease->status == DS_CANONICAL_INVALID)) {
    if (dsNorWriteCancel(task.write)) task.failed = true;
    status = task.write.status;
  }
  if (status == DS_NOR_WRITE_DONE || status == DS_NOR_WRITE_CANCELLED || status == DS_NOR_WRITE_FAILED) {
    task.lease->inUse = false;
    task.lease = NULL;
    if (task.failed && status == DS_NOR_WRITE_CANCELLED) task.write.status = status = DS_NOR_WRITE_FAILED;
  }
  return status;
}
