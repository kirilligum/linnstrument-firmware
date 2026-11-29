/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsNorStageInit(DsNorStageTask& task) { memset(&task, 0, sizeof(task)); }

// The owner retains all objects and ensures distinct device contexts do not
// alias physical storage. The destination is a staging snapshot, not live song.
boolean dsNorStageBegin(DsNorStageTask& task, DsNorReadLease& lease, DsSnapshot& destination) {
  if (task.lease || !lease.active || lease.inUse || !lease.scan || !lease.header.length ||
      dsStoreOverlaps(&task, sizeof(task), &lease, sizeof(lease)) ||
      dsStoreOverlaps(&task, sizeof(task), &destination, sizeof(destination)) ||
      dsStoreOverlaps(&task, sizeof(task), lease.scan, sizeof(*lease.scan)) ||
      dsStoreOverlaps(&lease, sizeof(lease), &destination, sizeof(destination)) ||
      dsStoreOverlaps(lease.scan, sizeof(*lease.scan), &destination, sizeof(destination)) ||
      (lease.device.context == destination.device.context &&
       (uint64_t)lease.device.base < (uint64_t)destination.device.base + destination.device.size &&
       (uint64_t)destination.device.base < (uint64_t)lease.device.base + lease.device.size) ||
      !dsNorReadLeaseRead(&lease, 0, NULL, 0)) return false;
  if (!dsSnapshotStreamBeginSource(task.stream, destination, dsNorReadLeaseRead, &lease, lease.header.length)) return false;
  task.lease = &lease;
  lease.inUse = true;
  return true;
}

boolean dsNorStageCancel(DsNorStageTask& task) {
  return task.lease && dsSnapshotStreamCancel(task.stream, false);
}

DsSnapshotStreamStatus dsNorStageService(DsNorStageTask& task) {
  if (!task.lease) return task.stream.status;
  DsSnapshotStreamStatus status = dsSnapshotStreamService(task.stream);
  if (status == DS_STREAM_WRITING &&
      (task.lease->status == DS_CANONICAL_CORRUPT || task.lease->status == DS_CANONICAL_INVALID)) {
    dsSnapshotStreamCancel(task.stream, true);
    status = task.stream.status;
  }
  // The snapshot readback check proves the copy matches what was read. This
  // additional check rejects source corruption since the NOR scan.
  if (status == DS_STREAM_PUBLISHING && task.stream.destination->expectedCrc != task.lease->header.payloadCrc) {
    dsSnapshotStreamCancel(task.stream, true);
    status = task.stream.status;
  }
  if (status == DS_STREAM_DONE || status == DS_STREAM_CANCELLED || status == DS_STREAM_FAILED) {
    task.lease->inUse = false;
    task.lease = NULL;
  }
  return status;
}
