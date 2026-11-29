/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongRestoreInit(DsSongRestoreTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSongRestoreSameRoot(const DsRootRecord& a, const DsRootRecord& b) {
  if (a.requestLow != b.requestLow || a.requestHigh != b.requestHigh ||
      a.receiptHistorical != b.receiptHistorical ||
      (a.receiptHistorical && a.requestCrc != b.requestCrc)) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsRootReference& x = a.references[i];
    const DsRootReference& y = b.references[i];
    if (x.base != y.base || x.size != y.size || x.generation != y.generation ||
        x.length != y.length || x.crc != y.crc || x.bank != y.bank) return false;
  }
  return true;
}

// All objects and regions remain exclusively owned until terminal status. The
// candidate is stopped and quarantined, and is discarded after any failure.
static boolean dsSongRestoreStart(DsSongRestoreTask& task, DsSongUpload& upload, DsEngine& candidate,
                                  DsSongSettingsImage& image, DsSongSettingsScratch& scratch,
                                  boolean quarantined, boolean workspace) {
  if (task.status != DS_SONG_RESTORE_IDLE || !quarantined || upload.status != DS_SONG_UPLOAD_STAGED ||
      !upload.integration || !dsWorkspaceOutsideArena(&task, sizeof(task)) ||
      dsStoreOverlaps(&task, sizeof(task), &upload, sizeof(upload)) ||
      dsStoreOverlaps(&task, sizeof(task), upload.integration, sizeof(*upload.integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &candidate, sizeof(candidate)) ||
      dsStoreOverlaps(&task, sizeof(task), &image, sizeof(image)) ||
      dsStoreOverlaps(&task, sizeof(task), &scratch, sizeof(scratch)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &candidate, sizeof(candidate)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &image, sizeof(image)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &scratch, sizeof(scratch))) return false;
  DsIntegration& integration = *upload.integration;
  DsStorageBootTask& boot = integration.boot;
  DsSnapshot& stage = boot.stores[3];
  if (integration.status != DS_INTEGRATION_READY ||
      !integration.owner.installed || integration.owner.status != DS_OWNER_IDLE ||
      integration.owner.boot != &boot || boot.status != DS_STORAGE_BOOT_INCOMPLETE ||
      !boot.liveReserved || !boot.liveWriter || upload.upload.status != DS_UPLOAD_DONE ||
      upload.upload.destination != &stage || stage.status != DS_SNAPSHOT_READY || stage.pins ||
      stage.latestBank == stage.protectedBank || stage.latestLength != DS_SONG_SOURCE_BYTES ||
      stage.latestCrc != upload.upload.expectedCrc ||
      dsStoreOverlaps(&task, sizeof(task), boot.layout.root.context, 1) ||
      dsStoreOverlaps(&candidate, sizeof(candidate), &integration, sizeof(integration))) return false;
  if (workspace) {
    if (Device.serialMode || integration.mode.phase != DS_MODE_ENTERING ||
        integration.transfer.phase != DS_TRANSFER_READY || integration.transfer.mode != &integration.mode ||
        dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING || &candidate != &dsWorkspaceArena.dreamsequence.engine ||
        &image != &integration.images.image || &scratch != &integration.scratch ||
        integration.owner.image != &image || integration.owner.imageWorkspace != &integration.images ||
        integration.owner.recoveryScan || image.inUse ||
        integration.mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE ||
        integration.mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE) return false;
  }
  else if (integration.mode.phase != DS_MODE_INACTIVE || integration.transfer.phase != DS_TRANSFER_IDLE ||
           dsStoreOverlaps(&image, sizeof(image), &integration, sizeof(integration)) ||
           dsStoreOverlaps(&scratch, sizeof(scratch), &integration, sizeof(integration))) return false;
  dsSnapshotSliceLeaseInit(task.lease);
  if (!dsSnapshotSliceLeaseBegin(task.lease, stage, 0, DS_SONG_SOURCE_BYTES)) return false;
  dsSongInspectInit(task.inspection);
  if (!dsSongInspectBegin(task.inspection, task.lease, candidate, image, scratch)) {
    dsSnapshotSliceLeaseRelease(task.lease);
    return false;
  }
  task.upload = &upload;
  task.candidate = &candidate;
  task.cancelled = task.rejected = task.transactionRollback = false;
  task.status = DS_SONG_RESTORE_INSPECTING;
  upload.status = DS_SONG_UPLOAD_APPLYING;
  return true;
}

boolean dsSongRestoreBegin(DsSongRestoreTask& task, DsSongUpload& upload, DsEngine& candidate,
                           DsSongSettingsImage& image, DsSongSettingsScratch& scratch, boolean quarantined) {
  return dsSongRestoreStart(task, upload, candidate, image, scratch, quarantined, false);
}

boolean dsSongRestoreBeginWorkspace(DsSongRestoreTask& task, DsSongUpload& upload) {
  if (!upload.integration || dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      upload.integration->transfer.phase != DS_TRANSFER_READY ||
      upload.integration->mode.phase != DS_MODE_ENTERING || upload.integration->owner.recoveryScan) return false;
  return dsSongRestoreStart(task, upload, dsWorkspaceArena.dreamsequence.engine,
    upload.integration->images.image, upload.integration->scratch, true, true);
}

boolean dsSongRestoreCancel(DsSongRestoreTask& task) {
  if (task.status == DS_SONG_RESTORE_INSPECTING) {
    if (!dsSongInspectCancel(task.inspection)) return false;
  }
  else if (task.status == DS_SONG_RESTORE_TRANSACTION) {
    // After an attempted root marker the result is ambiguous. Finish and
    // verify the transaction instead of claiming cancellation succeeded.
    if (!dsSongTransactionCancel(task.transaction)) return false;
  }
  else return false;
  task.cancelled = true;
  return true;
}

DsSongRestoreStatus dsSongRestoreService(DsSongRestoreTask& task) {
  if (!task.upload || !task.upload->integration) return task.status;
  DsSongUpload& upload = *task.upload;
  DsStorageBootTask& boot = upload.integration->boot;
  if (task.status == DS_SONG_RESTORE_INSPECTING) {
    boolean transactionStartFailed = false;
    DsSongInspectStatus status = dsSongInspectService(task.inspection);
    if (status == DS_INSPECT_DONE) {
      DsSnapshot* stores[] = {&boot.stores[0], &boot.stores[1], &boot.stores[2], &boot.stores[3], &boot.stores[4]};
      dsSongTransactionInit(task.transaction);
      if (dsSongTransactionBegin(task.transaction, task.inspection, *task.candidate, stores, true)) {
        task.transaction.requestLow = upload.requestLow;
        task.transaction.requestHigh = upload.requestHigh;
        task.status = DS_SONG_RESTORE_TRANSACTION;
      }
      else { transactionStartFailed = true; status = DS_INSPECT_CORRUPT; }
    }
    if (status == DS_INSPECT_CANCELLED || status == DS_INSPECT_CORRUPT || status == DS_INSPECT_UNSUPPORTED) {
      task.rejected = !task.cancelled && !transactionStartFailed;
      if (!dsSnapshotSliceLeaseRelease(task.lease)) { task.status = DS_SONG_RESTORE_RECOVERY_FAILED; return task.status; }
      upload.status = DS_SONG_UPLOAD_STAGED;
      upload.failed = !task.cancelled;
      if (dsSongUploadDiscard(upload)) task.status = DS_SONG_RESTORE_ROLLING_BACK;
      else task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
    }
  }
  else if (task.status == DS_SONG_RESTORE_TRANSACTION) {
    DsSongTransactionStatus status = dsSongTransactionService(task.transaction);
    if (status == DS_SONG_TX_DONE) {
      if (!dsSnapshotSliceLeaseRelease(task.lease)) { task.status = DS_SONG_RESTORE_RECOVERY_FAILED; return task.status; }
      boot.liveWriter = false;
      dsRootRecoveryInit(upload.recovery);
      if (dsLiveEditRollbackBegin(upload.recovery, boot)) task.status = DS_SONG_RESTORE_VERIFYING;
      else task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
    }
    else if (status == DS_SONG_TX_FAILED || status == DS_SONG_TX_CANCELLED) {
      if (dsSongTransactionRollbackBegin(task.transaction)) {
        boot.liveWriter = false;
        boot.liveReserved = false;
        task.transactionRollback = true;
        task.status = DS_SONG_RESTORE_ROLLING_BACK;
      }
      else task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
    }
  }
  else if (task.status == DS_SONG_RESTORE_VERIFYING) {
    DsRootRecoveryStatus status = dsRootRecoveryService(upload.recovery);
    if (status == DS_ROOT_RECOVERY_DONE &&
        dsSongRestoreSameRoot(upload.recovery.record, task.transaction.job.root.record)) {
      boot.recovery.record = upload.recovery.record;
      boot.status = DS_STORAGE_BOOT_READY;
      upload.status = DS_SONG_UPLOAD_COMMITTED;
      task.status = DS_SONG_RESTORE_DONE;
    }
    else if (status == DS_ROOT_RECOVERY_DONE || status == DS_ROOT_RECOVERY_FAILED || status == DS_ROOT_RECOVERY_CANCELLED)
      task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
  }
  else if (task.status == DS_SONG_RESTORE_ROLLING_BACK) {
    if (task.transactionRollback) {
      DsSongTransactionStatus status = dsSongTransactionRollbackService(task.transaction);
      if (status == DS_SONG_TX_RECOVERED && dsSongRestoreSameRoot(task.transaction.job.recovery.record, boot.recovery.record)) {
        boot.recovery.record = task.transaction.job.recovery.record;
        boot.status = DS_STORAGE_BOOT_READY;
        upload.status = task.cancelled ? DS_SONG_UPLOAD_DISCARDED : DS_SONG_UPLOAD_FAILED;
        task.status = task.cancelled ? DS_SONG_RESTORE_CANCELLED : DS_SONG_RESTORE_FAILED;
      }
      else if (status == DS_SONG_TX_RECOVERED || status == DS_SONG_TX_RECOVERY_FAILED)
        task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
    }
    else {
      DsSongUploadStatus status = dsSongUploadService(upload);
      if (status == DS_SONG_UPLOAD_DISCARDED || status == DS_SONG_UPLOAD_FAILED)
        task.status = task.cancelled ? DS_SONG_RESTORE_CANCELLED :
          task.rejected ? DS_SONG_RESTORE_REJECTED : DS_SONG_RESTORE_FAILED;
      else if (status == DS_SONG_UPLOAD_RECOVERY_FAILED) task.status = DS_SONG_RESTORE_RECOVERY_FAILED;
    }
  }
  return task.status;
}
