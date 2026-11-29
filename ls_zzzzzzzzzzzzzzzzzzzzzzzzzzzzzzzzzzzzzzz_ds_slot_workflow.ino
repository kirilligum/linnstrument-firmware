/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSlotWorkflowInit(DsSlotWorkflow& task) { memset(&task, 0, sizeof(task)); }

// The caller fences inputs and MIDI route changes, owns every object and both
// physical devices, and continues the normal integration service throughout.
boolean dsSlotWorkflowBegin(DsSlotWorkflow& task, DsIntegration& integration, DsSlotLoadTask& load,
                            DsSongUpload& upload, DsSongHandoff& handoff,
                            const DsStoreDevice& device, byte slot) {
  if (task.status != DS_SLOT_WORKFLOW_IDLE || load.status != DS_SLOT_LOAD_IDLE || load.source.active ||
      upload.status != DS_SONG_UPLOAD_IDLE || handoff.status != DS_SONG_HANDOFF_IDLE ||
      integration.status != DS_INTEGRATION_READY ||
      !integration.owner.installed || integration.owner.status != DS_OWNER_ACTIVE || Device.serialMode ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || !dsWorkspaceOutsideArena(&load, sizeof(load)) ||
      !dsWorkspaceOutsideArena(&upload, sizeof(upload)) || !dsWorkspaceOutsideArena(&handoff, sizeof(handoff)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &load, sizeof(load)) ||
      dsStoreOverlaps(&task, sizeof(task), &upload, sizeof(upload)) ||
      dsStoreOverlaps(&task, sizeof(task), &handoff, sizeof(handoff)) ||
      dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device)) ||
      dsStoreOverlaps(&load, sizeof(load), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&handoff, sizeof(handoff), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&load, sizeof(load), &upload, sizeof(upload)) ||
      dsStoreOverlaps(&load, sizeof(load), &handoff, sizeof(handoff)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &handoff, sizeof(handoff))) return false;
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, slot, selected)) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsStoreDevice& live = integration.boot.stores[i].device;
    if (selected.context == live.context &&
        (uint64_t)selected.base < (uint64_t)live.base + live.size &&
        (uint64_t)live.base < (uint64_t)selected.base + selected.size) return false;
  }
  boolean requested = dsIntegrationRunnerHasOrderedExit(integration.owner) ?
    dsIntegrationRunnerRequestOrderedExit(integration.owner) : dsModeOwnerRequestExit(integration.owner);
  if (!requested || integration.owner.status != DS_OWNER_STOPPING) return false;
  dsSlotLoadInit(load);
  dsSongUploadInit(upload);
  dsSongHandoffInit(handoff);
  task.integration = &integration;
  task.load = &load;
  task.upload = &upload;
  task.handoff = &handoff;
  task.device = device;
  task.slot = slot;
  task.result = DS_SLOT_WORKFLOW_FAILED;
  task.cancelRequested = task.entryRequested = false;
  task.status = DS_SLOT_WORKFLOW_LEAVING;
  return true;
}

boolean dsSlotWorkflowCancel(DsSlotWorkflow& task) {
  if (task.status == DS_SLOT_WORKFLOW_LEAVING) { task.cancelRequested = true; return true; }
  if (task.status == DS_SLOT_WORKFLOW_STAGING) {
    if (!dsSlotLoadCancel(*task.load)) return false;
    task.cancelRequested = true;
    return true;
  }
  if (task.status == DS_SLOT_WORKFLOW_HANDOFF) return dsSongHandoffCancel(*task.handoff);
  return false;
}

DsSlotWorkflowStatus dsSlotWorkflowService(DsSlotWorkflow& task, uint32_t now, uint16_t budget,
                                           boolean outputDelivered, boolean producersStopped) {
  if (!task.integration || !task.load || !task.upload || !task.handoff || !budget || budget > 512) return task.status;
  DsModeOwner& owner = task.integration->owner;
  if (task.status == DS_SLOT_WORKFLOW_LEAVING) {
    if (owner.status == DS_OWNER_IDLE) {
      if (task.cancelRequested) { task.result = DS_SLOT_WORKFLOW_CANCELLED; task.status = DS_SLOT_WORKFLOW_RETURNING; }
      else if (!dsSlotLoadBegin(*task.load, *task.upload, *task.integration, task.device, task.slot)) {
        task.result = DS_SLOT_WORKFLOW_FAILED; task.status = DS_SLOT_WORKFLOW_RETURNING;
      }
      else task.status = DS_SLOT_WORKFLOW_STAGING;
    }
    else if (owner.status == DS_OWNER_SAVE_FAILED || owner.status == DS_OWNER_FAULTED || owner.status == DS_OWNER_FAILED ||
             !owner.installed || task.integration->status != DS_INTEGRATION_READY)
      task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
  }
  else if (task.status == DS_SLOT_WORKFLOW_STAGING) {
    DsSlotLoadStatus status = dsSlotLoadService(*task.load);
    if (status == DS_SLOT_LOAD_STAGED && producersStopped) {
      if (dsSongHandoffBegin(*task.handoff, *task.upload, true)) task.status = DS_SLOT_WORKFLOW_HANDOFF;
      else if (dsSlotLoadCancel(*task.load)) task.cancelRequested = false;
      else task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
    }
    else if (status == DS_SLOT_LOAD_CANCELLED || status == DS_SLOT_LOAD_FAILED) {
      task.result = status == DS_SLOT_LOAD_CANCELLED && task.cancelRequested ? DS_SLOT_WORKFLOW_CANCELLED : DS_SLOT_WORKFLOW_FAILED;
      task.status = DS_SLOT_WORKFLOW_RETURNING;
    }
    else if (status == DS_SLOT_LOAD_RECOVERY_FAILED) task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
  }
  else if (task.status == DS_SLOT_WORKFLOW_HANDOFF) {
    DsSongHandoffStatus status = dsSongHandoffService(*task.handoff, now, budget, outputDelivered, producersStopped);
    if (status == DS_SONG_HANDOFF_RECOVERY_FAILED) task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
    else if (status == DS_SONG_HANDOFF_DONE || status == DS_SONG_HANDOFF_CANCELLED || status == DS_SONG_HANDOFF_FAILED) {
      task.result = status == DS_SONG_HANDOFF_DONE ? DS_SLOT_WORKFLOW_DONE :
        status == DS_SONG_HANDOFF_CANCELLED ? DS_SLOT_WORKFLOW_CANCELLED : DS_SLOT_WORKFLOW_FAILED;
      task.status = DS_SLOT_WORKFLOW_RETURNING;
    }
  }
  else if (task.status == DS_SLOT_WORKFLOW_RETURNING) {
    if (!task.entryRequested && owner.status == DS_OWNER_IDLE && dsModeSelectorAvailable())
      task.entryRequested = dsModeSelectorRequest();
    else if (task.entryRequested && owner.status == DS_OWNER_ACTIVE) {
      if (dsIntegrationRunnerHasOrderedExit(owner) && !dsIntegrationRunnerReattachOrderedAfterLoad(*task.integration)) {
        dsIntegrationRunnerQuarantineOrderedLoad(*task.integration);
        task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
      }
      else task.status = task.result;
    }
    else if (owner.status == DS_OWNER_FAILED || owner.status == DS_OWNER_FAULTED || owner.status == DS_OWNER_SAVE_FAILED || !owner.installed)
      task.status = DS_SLOT_WORKFLOW_RECOVERY_FAILED;
  }
  return task.status;
}
