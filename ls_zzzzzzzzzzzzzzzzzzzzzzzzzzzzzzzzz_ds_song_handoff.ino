/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongHandoffInit(DsSongHandoff& task) { memset(&task, 0, sizeof(task)); }

// The caller owns the upload and integration, fences all ordinary producers,
// keeps the MIDI route unchanged, and services until a terminal status.
boolean dsSongHandoffBegin(DsSongHandoff& task, DsSongUpload& upload, boolean producersStopped) {
  if (task.status != DS_SONG_HANDOFF_IDLE || !producersStopped || Device.serialMode ||
      upload.status != DS_SONG_UPLOAD_STAGED || !upload.integration ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) ||
      dsStoreOverlaps(&task, sizeof(task), &upload, sizeof(upload)) ||
      dsStoreOverlaps(&task, sizeof(task), upload.integration, sizeof(*upload.integration)) ||
      dsStoreOverlaps(&task, sizeof(task), upload.integration->boot.layout.root.context, 1)) return false;
  DsIntegration& integration = *upload.integration;
  if (integration.status != DS_INTEGRATION_READY ||
      !integration.owner.installed || integration.owner.status != DS_OWNER_IDLE ||
      integration.owner.boot != &integration.boot || integration.owner.mode != &integration.mode ||
      integration.owner.transfer != &integration.transfer ||
      integration.boot.status != DS_STORAGE_BOOT_INCOMPLETE || !integration.boot.liveReserved ||
      !integration.boot.liveWriter || integration.transfer.phase != DS_TRANSFER_IDLE ||
      !dsModeRequestEnter(integration.mode, LINNMODEL, true)) return false;
  if (!dsModeBeginOrdinaryCleanup(integration.mode, true)) {
    dsModeCancelEntry(integration.mode);
    return false;
  }
  task.upload = &upload;
  dsSongRestoreInit(task.restore);
  task.status = DS_SONG_HANDOFF_CLEANUP;
  return true;
}

// A request after the root marker was attempted may complete successfully;
// the eventual status, not this request's return value, is authoritative.
boolean dsSongHandoffCancel(DsSongHandoff& task) {
  if (task.status < DS_SONG_HANDOFF_CLEANUP || task.status > DS_SONG_HANDOFF_RESTORE) return false;
  task.cancelRequested = true;
  return true;
}

DsSongHandoffStatus dsSongHandoffService(DsSongHandoff& task, uint32_t now, uint16_t budget,
                                         boolean outputDelivered, boolean producersStopped) {
  if (!task.upload || !task.upload->integration || !budget || budget > 512 ||
      Device.serialMode || !producersStopped) return task.status;
  DsSongUpload& upload = *task.upload;
  DsIntegration& integration = *upload.integration;
  DsMode& mode = integration.mode;
  DsWorkspaceTransfer& transfer = integration.transfer;
  if (task.status == DS_SONG_HANDOFF_CLEANUP) {
    dsModeServiceOrdinaryCleanup(mode, budget);
    if (mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_DONE &&
        mode.sequencerCleanup.phase == DS_SEQ_CLEANUP_DONE) task.status = DS_SONG_HANDOFF_WAIT_OUTPUT;
  }
  else if (task.status == DS_SONG_HANDOFF_WAIT_OUTPUT) {
    if (!outputDelivered) return task.status;
    if (task.cancelRequested) {
      if (!dsModeCancelEntry(mode) || !dsSongUploadDiscard(upload)) task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
      else task.status = DS_SONG_HANDOFF_DISCARD;
    }
    else if (dsWorkspaceBeginTakeover(transfer, mode, true)) task.status = DS_SONG_HANDOFF_TAKEOVER;
    else {
      task.failed = true;
      if (dsModeCancelEntry(mode) && dsSongUploadDiscard(upload)) task.status = DS_SONG_HANDOFF_DISCARD;
      else task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
    }
  }
  else if (task.status == DS_SONG_HANDOFF_TAKEOVER) {
    if (task.cancelRequested) task.status = DS_SONG_HANDOFF_RELEASE;
    else if (dsWorkspaceServiceTakeover(transfer, budget) && transfer.phase == DS_TRANSFER_READY) {
      if (!dsWorkspacePrepareRestoreCandidate(upload, now)) { task.failed = true; task.status = DS_SONG_HANDOFF_RELEASE; }
      else {
        dsSongSettingsImageInit(integration.images.image);
        if (dsSongRestoreBeginWorkspace(task.restore, upload)) task.status = DS_SONG_HANDOFF_RESTORE;
        else { task.failed = true; task.status = DS_SONG_HANDOFF_RELEASE; }
      }
    }
  }
  else if (task.status == DS_SONG_HANDOFF_RESTORE) {
    if (task.cancelRequested && !task.cancelAttempted) {
      dsSongRestoreCancel(task.restore);
      task.cancelAttempted = true;
    }
    DsSongRestoreStatus status = dsSongRestoreService(task.restore);
    if (status >= DS_SONG_RESTORE_DONE) task.status = DS_SONG_HANDOFF_RELEASE;
  }
  else if (task.status == DS_SONG_HANDOFF_RELEASE) {
    if (transfer.phase == DS_TRANSFER_INITIALIZING || transfer.phase == DS_TRANSFER_READY) {
      if (!dsWorkspaceCancelTakeover(transfer, mode)) task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
    }
    else if (transfer.phase == DS_TRANSFER_RESTORING) dsWorkspaceServiceRestore(transfer, budget);
    else if (transfer.phase == DS_TRANSFER_RESTORED) {
      if (!dsModeCancelEntry(mode) || !dsWorkspaceTransferInit(transfer)) task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
      else {
        memset(&integration.phase, 0, sizeof(integration.phase));
        memset(&integration.chords, 0, sizeof(integration.chords));
        if (task.restore.status == DS_SONG_RESTORE_DONE) task.status = DS_SONG_HANDOFF_DONE;
        else if (task.restore.status == DS_SONG_RESTORE_RECOVERY_FAILED) task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
        else if (task.restore.status == DS_SONG_RESTORE_CANCELLED) task.status = DS_SONG_HANDOFF_CANCELLED;
        else if (task.restore.status == DS_SONG_RESTORE_REJECTED || task.restore.status == DS_SONG_RESTORE_FAILED)
          task.status = DS_SONG_HANDOFF_FAILED;
        else if (dsSongUploadDiscard(upload)) task.status = DS_SONG_HANDOFF_DISCARD;
        else task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
      }
    }
    else task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
  }
  else if (task.status == DS_SONG_HANDOFF_DISCARD) {
    DsSongUploadStatus status = dsSongUploadService(upload);
    if (status == DS_SONG_UPLOAD_DISCARDED || status == DS_SONG_UPLOAD_FAILED)
      task.status = task.failed ? DS_SONG_HANDOFF_FAILED : DS_SONG_HANDOFF_CANCELLED;
    else if (status == DS_SONG_UPLOAD_RECOVERY_FAILED) task.status = DS_SONG_HANDOFF_RECOVERY_FAILED;
  }
  return task.status;
}
