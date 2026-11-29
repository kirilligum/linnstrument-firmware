/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsFileStorageInit(DsFileStorage& task) { memset(&task, 0, sizeof(task)); }
// The caller reserves both objects through removal or an explicit unbind.
boolean dsFileStorageBindOrdered(DsFileStorage& task, DsOrderedCheckpoint& checkpoint, DsSurfaceOrderedOwner& owner) {
  if (!task.installed || !task.integration || !task.save || !task.remove || !task.load || !task.upload ||
      !task.handoff || !task.workflow || !task.device.context || !task.io.context) return false;
  void* objects[] = { task.integration, task.save, task.remove, task.load, task.upload, task.handoff, task.workflow };
  size_t sizes[] = { sizeof(*task.integration), sizeof(*task.save), sizeof(*task.remove), sizeof(*task.load),
                     sizeof(*task.upload), sizeof(*task.handoff), sizeof(*task.workflow) };
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(&checkpoint, sizeof(checkpoint), objects[i], sizes[i]) ||
        dsStoreOverlaps(&owner, sizeof(owner), objects[i], sizes[i])) return false;
  if (dsStoreOverlaps(&checkpoint, sizeof(checkpoint), task.device.context, 1) ||
      dsStoreOverlaps(&owner, sizeof(owner), task.device.context, 1) ||
      dsStoreOverlaps(&checkpoint, sizeof(checkpoint), task.io.context, 1) ||
      dsStoreOverlaps(&owner, sizeof(owner), task.io.context, 1)) return false;
  if (!task.installed || task.servicing || task.orderedFault || task.orderedCheckpoint || task.orderedOwner ||
      (task.status != DS_FILE_STORAGE_IDLE && task.status != DS_FILE_STORAGE_DONE &&
       !(task.status == DS_FILE_STORAGE_PENDING && task.action == 0)) || checkpoint.status != DS_ORDERED_CHECKPOINT_IDLE || checkpoint.servicing ||
      !owner.active || owner.fault || owner.servicing || !task.integration || owner.mode != &task.integration->mode ||
      !dsWorkspaceOutsideArena(&checkpoint, sizeof(checkpoint)) || !dsWorkspaceOutsideArena(&owner, sizeof(owner)) ||
      dsStoreOverlaps(&task, sizeof(task), &checkpoint, sizeof(checkpoint)) ||
      dsStoreOverlaps(&task, sizeof(task), &owner, sizeof(owner)) ||
      dsStoreOverlaps(&checkpoint, sizeof(checkpoint), &owner, sizeof(owner))) return false;
  task.orderedCheckpoint = &checkpoint; task.orderedOwner = &owner; return true;
}

boolean dsFileStorageUnbindOrdered(DsFileStorage& task) {
  if (!task.installed || task.servicing || !task.orderedCheckpoint || !task.orderedOwner ||
      (task.status != DS_FILE_STORAGE_IDLE && task.status != DS_FILE_STORAGE_DONE &&
       task.status != DS_FILE_STORAGE_CANCELLED && task.status != DS_FILE_STORAGE_FAILED) ||
      task.orderedCheckpoint->servicing || task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_WAIT) return false;
  task.orderedCheckpoint = NULL; task.orderedOwner = NULL; return true;
}

static DsFileProgress dsFileStorageProgress(void* raw);
static boolean dsFileStorageCancelHook(void* raw);

static boolean dsFileStorageAvailable(void* raw, byte action) {
  DsFileStorage& task = *(DsFileStorage*)raw;
  return task.installed && task.integration && action < 3 && dsFileRunnerCanStart(task);
}

static DsPanelResult dsFileStorageStart(void* raw, byte action, byte slot) {
  DsFileStorage& task = *(DsFileStorage*)raw;
  if (!task.installed || !task.integration || action > 2 || slot >= DS_NOR_SONG_SLOT_COUNT ||
      !dsFileRunnerCanStart(task)) return DS_PANEL_UNSUPPORTED;
  if (task.servicing || (task.status != DS_FILE_STORAGE_IDLE && task.status != DS_FILE_STORAGE_DONE &&
      task.status != DS_FILE_STORAGE_CANCELLED && task.status != DS_FILE_STORAGE_FAILED)) return DS_PANEL_BUSY;
  if (task.orderedFault || task.integration->owner.status != DS_OWNER_ACTIVE) return DS_PANEL_BUSY;
  if (action == 1) {
    dsSlotLoadInit(*task.load);
    dsSongUploadInit(*task.upload);
    dsSongHandoffInit(*task.handoff);
    dsSlotWorkflowInit(*task.workflow);
    if (!dsSlotWorkflowBegin(*task.workflow, *task.integration, *task.load, *task.upload, *task.handoff,
                             task.device, slot)) return DS_PANEL_BUSY;
    task.status = DS_FILE_STORAGE_LOADING;
  }
  else task.status = DS_FILE_STORAGE_PENDING;
  task.action = action;
  task.slot = slot;
  return DS_PANEL_APPLIED;
}

// The caller retains all objects, reserves both identified physical devices,
// services the integration, and fences conflicting producers and MIDI routes.
// Task buffers must be initialized and idle or terminal, and may not overlap
// one another or the integration.
boolean dsFileStorageInstall(DsFileStorage& task, DsIntegration& integration, DsSlotCheckpointTask& save,
                             DsSlotDeleteTask& remove, DsSlotLoadTask& load, DsSongUpload& upload,
                             DsSongHandoff& handoff, DsSlotWorkflow& workflow,
                             const DsStoreDevice& device, const DsNorIo& io) {
  if (task.installed || task.status != DS_FILE_STORAGE_IDLE || integration.status != DS_INTEGRATION_READY ||
      save.status > DS_SLOT_CHECKPOINT_FAILED || save.status == DS_SLOT_CHECKPOINT_SAVING ||
      save.status == DS_SLOT_CHECKPOINT_ARCHIVING || save.save.source.active || save.save.archive.lease ||
      save.save.archive.write.commandPending ||
      remove.status > DS_SLOT_DELETE_FAILED || remove.status == DS_SLOT_DELETE_SCANNING ||
      remove.status == DS_SLOT_DELETE_WRITING || remove.write.commandPending ||
      load.status > DS_SLOT_LOAD_RECOVERY_FAILED || load.status == DS_SLOT_LOAD_SCANNING ||
      load.status == DS_SLOT_LOAD_STAGING || load.status == DS_SLOT_LOAD_RECOVERING ||
      load.status == DS_SLOT_LOAD_STAGED || load.status == DS_SLOT_LOAD_RECOVERY_FAILED ||
      load.source.active || load.scan.pins ||
      (upload.status != DS_SONG_UPLOAD_IDLE && upload.status != DS_SONG_UPLOAD_DISCARDED &&
       upload.status != DS_SONG_UPLOAD_FAILED && upload.status != DS_SONG_UPLOAD_COMMITTED) ||
      (handoff.status != DS_SONG_HANDOFF_IDLE && handoff.status != DS_SONG_HANDOFF_DONE &&
       handoff.status != DS_SONG_HANDOFF_CANCELLED && handoff.status != DS_SONG_HANDOFF_FAILED) ||
      (workflow.status != DS_SLOT_WORKFLOW_IDLE && workflow.status != DS_SLOT_WORKFLOW_DONE &&
       workflow.status != DS_SLOT_WORKFLOW_CANCELLED && workflow.status != DS_SLOT_WORKFLOW_FAILED) ||
      io.context != device.context || io.read != device.read || !io.eraseStart || !io.programStart || !io.poll)
    return false;
  const void* objects[] = {&task, &integration, &save, &remove, &load, &upload, &handoff, &workflow, &device, &io};
  const size_t sizes[] = {sizeof(task), sizeof(integration), sizeof(save), sizeof(remove), sizeof(load),
                          sizeof(upload), sizeof(handoff), sizeof(workflow), sizeof(device), sizeof(io)};
  for (byte i = 0; i < 8; ++i) {
    if (!dsWorkspaceOutsideArena(objects[i], sizes[i]) ||
        dsStoreOverlaps(objects[i], sizes[i], device.context, 1) ||
        dsStoreOverlaps(objects[i], sizes[i], integration.boot.layout.root.context, 1)) return false;
    for (byte j = i + 1; j < 10; ++j)
      if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  }
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, 0, selected)) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsStoreDevice& live = integration.boot.stores[i].device;
    if (device.context == live.context && (uint64_t)device.base < (uint64_t)live.base + live.size &&
        (uint64_t)live.base < (uint64_t)device.base + device.size) return false;
  }
  task.integration = &integration;
  task.save = &save;
  task.remove = &remove;
  task.load = &load;
  task.upload = &upload;
  task.handoff = &handoff;
  task.workflow = &workflow;
  task.device = device;
  task.io = io;
  task.installed = true;
  if (!dsFileActionsInstall(integration.mode, &task, dsFileStorageAvailable, dsFileStorageStart,
                            dsFileStorageProgress, dsFileStorageCancelHook)) {
    task.installed = false;
    return false;
  }
  return true;
}

boolean dsFileStorageCancel(DsFileStorage& task) {
  if (!task.installed || task.servicing) return false;
  if (task.status == DS_FILE_STORAGE_PENDING) { task.status = DS_FILE_STORAGE_CANCELLED; return true; }
  if (task.status == DS_FILE_STORAGE_SAVING) return dsSlotCheckpointCancel(*task.save);
  if (task.status == DS_FILE_STORAGE_DELETING) return dsSlotDeleteCancel(*task.remove);
  if (task.status == DS_FILE_STORAGE_LOADING) return dsSlotWorkflowCancel(*task.workflow);
  return false;
}

static DsFileProgress dsFileStorageProgress(void* raw) {
  DsFileStorageStatus status = ((DsFileStorage*)raw)->status;
  if (status == DS_FILE_STORAGE_PENDING) return DS_FILE_PENDING;
  if (status >= DS_FILE_STORAGE_SAVING && status <= DS_FILE_STORAGE_DELETING) return DS_FILE_WORKING;
  if (status == DS_FILE_STORAGE_DONE) return DS_FILE_DONE;
  if (status == DS_FILE_STORAGE_CANCELLED) return DS_FILE_CANCELLED;
  if (status == DS_FILE_STORAGE_FAILED) return DS_FILE_FAILED;
  if (status == DS_FILE_STORAGE_RECOVERY_FAILED) return DS_FILE_RECOVERY;
  return DS_FILE_READY;
}

static boolean dsFileStorageCancelHook(void* raw) { return dsFileStorageCancel(*(DsFileStorage*)raw); }

boolean dsFileStorageRemove(DsFileStorage& task) {
  if (!task.installed || task.servicing || !task.integration || dsFileRunnerOwnsStorage(task) ||
      (task.status >= DS_FILE_STORAGE_PENDING && task.status <= DS_FILE_STORAGE_DELETING) ||
      task.status == DS_FILE_STORAGE_RECOVERY_FAILED || !dsFileActionsRemove(task.integration->mode, &task)) return false;
  memset(&task, 0, sizeof(task));
  return true;
}

boolean dsFileStorageAcknowledgeRecovery(DsFileStorage& task) {
  if (!task.installed || task.servicing || task.status != DS_FILE_STORAGE_RECOVERY_FAILED || !task.integration ||
      dsIntegrationRunnerBlocksExternal() ||
      task.integration->status != DS_INTEGRATION_READY || task.integration->boot.status != DS_STORAGE_BOOT_READY ||
      task.integration->boot.liveReserved || task.integration->boot.liveWriter ||
      (task.integration->owner.status != DS_OWNER_IDLE && task.integration->owner.status != DS_OWNER_ACTIVE)) return false;
  if (task.action == 0 && (task.save->save.source.active || task.save->save.archive.lease ||
                           task.save->save.archive.write.commandPending)) return false;
  if (task.action == 1 && (task.load->source.active || task.load->scan.pins || task.upload->status == DS_SONG_UPLOAD_RECEIVING ||
                           task.upload->status == DS_SONG_UPLOAD_STAGED || task.upload->status == DS_SONG_UPLOAD_DISCARDING ||
                           task.upload->status == DS_SONG_UPLOAD_RECOVERING || task.upload->status == DS_SONG_UPLOAD_APPLYING ||
                           task.upload->status == DS_SONG_UPLOAD_RECOVERY_FAILED)) return false;
  if (task.action == 2 && task.remove->write.commandPending) return false;
  task.status = DS_FILE_STORAGE_FAILED;
  return true;
}

static boolean dsFileStorageSurfaceIdle(const DsFileStorage& task) {
  const DsMode& mode = task.integration->mode;
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.panel || !mode.grid) return false;
  for (byte i = 0; i < 4; ++i) if (mode.panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (mode.grid->owner[i]) return false;
  return true;
}

DsFileStorageStatus dsFileStorageService(DsFileStorage& task, uint32_t now, uint16_t budget,
                                         boolean outputDelivered, boolean producersStopped) {
  if (!task.installed || task.servicing || !task.integration || !budget || budget > 512) return task.status;
  task.servicing = true;
  if (task.status == DS_FILE_STORAGE_PENDING &&
      (task.integration->status != DS_INTEGRATION_READY || !task.integration->owner.installed ||
       task.integration->owner.status != DS_OWNER_ACTIVE || Device.serialMode ||
       !dsSurfaceActive() || dsSurfaceMode != &task.integration->mode)) task.status = DS_FILE_STORAGE_CANCELLED;
  else if (task.status == DS_FILE_STORAGE_PENDING && dsSurfacePlayback == DS_SURFACE_STOPPED && producersStopped &&
      dsFileStorageSurfaceIdle(task) && !task.integration->owner.backgroundSaving &&
      !task.integration->mode.storageFence && !task.integration->boot.liveReserved &&
      !task.integration->boot.liveWriter) {
    if (task.action == 0) {
      dsSlotCheckpointInit(*task.save);
      boolean began = false;
      if (task.orderedCheckpoint && task.orderedOwner) {
        if (!task.orderedCheckpoint->servicing &&
            (task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_IDLE || task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_DONE)) {
          memset(task.orderedCheckpoint, 0, sizeof(*task.orderedCheckpoint));
          began = dsSlotCheckpointBeginOrdered(*task.save, *task.integration, task.device, task.io, task.slot,
                                               *task.orderedCheckpoint, *task.orderedOwner);
        }
      } else if (!task.orderedCheckpoint && !task.orderedOwner)
        began = dsSlotCheckpointBegin(*task.save, *task.integration, task.device, task.io, task.slot);
      if (began) task.status = DS_FILE_STORAGE_SAVING;
      else task.status = DS_FILE_STORAGE_FAILED;
    }
    else if (task.action == 2) {
      dsSlotDeleteInit(*task.remove);
      if (dsSlotDeleteBegin(*task.remove, *task.integration, task.device, task.io, task.slot))
        task.status = DS_FILE_STORAGE_DELETING;
      else task.status = DS_FILE_STORAGE_FAILED;
    }
    else task.status = DS_FILE_STORAGE_FAILED;
  }
  else if (task.status == DS_FILE_STORAGE_SAVING) {
    DsSlotCheckpointStatus status = dsSlotCheckpointService(*task.save);
    if (status == DS_SLOT_CHECKPOINT_DONE) task.status = task.orderedFault ? DS_FILE_STORAGE_FAILED : DS_FILE_STORAGE_DONE;
    else if (status == DS_SLOT_CHECKPOINT_CANCELLED) task.status = task.orderedFault ? DS_FILE_STORAGE_FAILED : DS_FILE_STORAGE_CANCELLED;
    else if (status == DS_SLOT_CHECKPOINT_FAILED)
      task.status = task.integration->owner.status == DS_OWNER_SAVE_FAILED ?
        DS_FILE_STORAGE_RECOVERY_FAILED : DS_FILE_STORAGE_FAILED;
  }
  else if (task.status == DS_FILE_STORAGE_DELETING) {
    DsSlotDeleteStatus status = dsSlotDeleteService(*task.remove);
    if (status == DS_SLOT_DELETE_DONE) task.status = DS_FILE_STORAGE_DONE;
    else if (status == DS_SLOT_DELETE_CANCELLED) task.status = DS_FILE_STORAGE_CANCELLED;
    else if (status == DS_SLOT_DELETE_FAILED) task.status = DS_FILE_STORAGE_FAILED;
  }
  else if (task.status == DS_FILE_STORAGE_LOADING) {
    DsSlotWorkflowStatus status = dsSlotWorkflowService(*task.workflow, now, budget, outputDelivered, producersStopped);
    if (status == DS_SLOT_WORKFLOW_DONE) task.status = DS_FILE_STORAGE_DONE;
    else if (status == DS_SLOT_WORKFLOW_CANCELLED) task.status = DS_FILE_STORAGE_CANCELLED;
    else if (status == DS_SLOT_WORKFLOW_FAILED) task.status = DS_FILE_STORAGE_FAILED;
    else if (status == DS_SLOT_WORKFLOW_RECOVERY_FAILED) {
      if (task.orderedOwner && task.orderedOwner->fault) task.orderedFault = true;
      task.status = DS_FILE_STORAGE_RECOVERY_FAILED;
    }
  }
  task.servicing = false;
  return task.status;
}
