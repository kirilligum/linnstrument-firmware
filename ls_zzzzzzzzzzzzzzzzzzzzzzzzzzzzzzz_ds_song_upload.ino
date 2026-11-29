/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The caller retains exclusive ownership of this task and the integration,
// and continues servicing it through recovery after cancellation or failure.
void dsSongUploadInit(DsSongUpload& task) { memset(&task, 0, sizeof(task)); }

boolean dsSongUploadBegin(DsSongUpload& task, DsIntegration& integration, uint32_t length, uint32_t crc) {
  if (task.status != DS_SONG_UPLOAD_IDLE || length != DS_SONG_SOURCE_BYTES ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), integration.boot.layout.root.context, 1)) return false;
  // Export performs the same strict root and inactive-owner checks needed here.
  DsSongExport proof = {};
  if (!dsSongExportBegin(proof, integration)) return false;
  if (!dsSongExportClose(proof)) return false;
  DsStorageBootTask& boot = integration.boot;
  if (!dsLiveEditReserve(boot)) return false;
  dsSnapshotUploadInit(task.upload);
  if (!dsSnapshotUploadBegin(task.upload, boot.stores[3], length, crc)) {
    boot.liveReserved = false;
    boot.status = DS_STORAGE_BOOT_READY;
    return false;
  }
  task.integration = &integration;
  task.failed = false;
  task.status = DS_SONG_UPLOAD_RECEIVING;
  boot.liveWriter = true;
  return true;
}

boolean dsSongUploadOffer(DsSongUpload& task, uint32_t offset, const byte* data, uint16_t count) {
  return task.status == DS_SONG_UPLOAD_RECEIVING && task.integration &&
    !dsStoreOverlaps(task.integration, sizeof(*task.integration), data, count) &&
    dsSnapshotUploadOffer(task.upload, offset, data, count);
}

// Even an ambiguous candidate marker can be discarded: finish publishing it,
// then reselect every bank referenced by the unchanged root.
boolean dsSongUploadDiscard(DsSongUpload& task) {
  if (task.status != DS_SONG_UPLOAD_RECEIVING && task.status != DS_SONG_UPLOAD_STAGED) return false;
  task.status = DS_SONG_UPLOAD_DISCARDING;
  return true;
}

DsSongUploadStatus dsSongUploadService(DsSongUpload& task) {
  if (!task.integration) return task.status;
  DsStorageBootTask& boot = task.integration->boot;
  if (task.status == DS_SONG_UPLOAD_RECEIVING || task.status == DS_SONG_UPLOAD_DISCARDING) {
    if (task.status == DS_SONG_UPLOAD_DISCARDING && !task.upload.commitAttempted &&
        (task.upload.status == DS_UPLOAD_RECEIVING || task.upload.status == DS_UPLOAD_VERIFYING ||
         task.upload.status == DS_UPLOAD_PUBLISHING)) dsSnapshotUploadCancel(task.upload);
    DsUploadStatus status = dsSnapshotUploadService(task.upload);
    if (status == DS_UPLOAD_FAILED) { task.failed = true; task.status = DS_SONG_UPLOAD_DISCARDING; }
    if (status == DS_UPLOAD_DONE && task.status == DS_SONG_UPLOAD_RECEIVING)
      task.status = DS_SONG_UPLOAD_STAGED;
    else if (task.status == DS_SONG_UPLOAD_DISCARDING &&
             (status == DS_UPLOAD_DONE || status == DS_UPLOAD_FAILED || status == DS_UPLOAD_CANCELLED)) {
      boot.liveWriter = false;
      dsRootRecoveryInit(task.recovery);
      if (dsLiveEditRollbackBegin(task.recovery, boot)) task.status = DS_SONG_UPLOAD_RECOVERING;
      else task.status = DS_SONG_UPLOAD_RECOVERY_FAILED;
    }
  }
  else if (task.status == DS_SONG_UPLOAD_RECOVERING) {
    DsRootRecoveryStatus status = dsRootRecoveryService(task.recovery);
    if (status == DS_ROOT_RECOVERY_DONE) {
      boot.recovery.record = task.recovery.record;
      boot.status = DS_STORAGE_BOOT_READY;
      task.status = task.failed ? DS_SONG_UPLOAD_FAILED : DS_SONG_UPLOAD_DISCARDED;
    }
    else if (status == DS_ROOT_RECOVERY_FAILED || status == DS_ROOT_RECOVERY_CANCELLED)
      task.status = DS_SONG_UPLOAD_RECOVERY_FAILED;
  }
  return task.status;
}
