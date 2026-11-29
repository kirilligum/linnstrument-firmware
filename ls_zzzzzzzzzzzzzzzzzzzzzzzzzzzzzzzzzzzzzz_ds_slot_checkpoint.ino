/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSlotCheckpointInit(DsSlotCheckpointTask& task) { memset(&task, 0, sizeof(task)); }

// The caller owns the NOR device and prevents other mode or storage requests
// until terminal status. The normal owner service must continue to run.
static boolean dsSlotCheckpointBeginImpl(DsSlotCheckpointTask& task, DsIntegration& integration,
                              const DsStoreDevice& device, const DsNorIo& io, byte slot,
                              DsOrderedCheckpoint* orderedCheckpoint, DsSurfaceOrderedOwner* ordered) {
  if (task.status != DS_SLOT_CHECKPOINT_IDLE ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device)) ||
      dsStoreOverlaps(&task, sizeof(task), &io, sizeof(io)) ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || io.context != device.context ||
      io.read != device.read || !io.eraseStart || !io.programStart || !io.poll ||
      integration.status != DS_INTEGRATION_READY || dsSurfacePlayback != DS_SURFACE_STOPPED ||
      integration.owner.boot != &integration.boot ||
      integration.owner.mode != &integration.mode || integration.owner.transfer != &integration.transfer) return false;
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, slot, selected)) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsStoreDevice& live = integration.boot.stores[i].device;
    if (selected.context == live.context &&
        (uint64_t)selected.base < (uint64_t)live.base + live.size &&
        (uint64_t)live.base < (uint64_t)selected.base + selected.size) return false;
  }
  if (!!orderedCheckpoint != !!ordered || (orderedCheckpoint &&
      (dsStoreOverlaps(&task, sizeof(task), orderedCheckpoint, sizeof(*orderedCheckpoint)) ||
       dsStoreOverlaps(&task, sizeof(task), ordered, sizeof(*ordered))))) return false;
  if (orderedCheckpoint) {
    if (!dsOrderedCheckpointBegin(*orderedCheckpoint, integration.owner, *ordered)) return false;
  } else {
    if (integration.mode.asyncEngine && integration.mode.asyncEngine->runtime.timelineOwned) return false;
    if (!dsModeOwnerRequestCheckpoint(integration.owner)) return false;
  }
  task.orderedCheckpoint = orderedCheckpoint;
  dsSlotSaveInit(task.save);
  task.integration = &integration;
  task.device = device;
  task.io = io;
  task.slot = slot;
  task.cancelRequested = false;
  task.status = DS_SLOT_CHECKPOINT_SAVING;
  return true;
}

boolean dsSlotCheckpointBegin(DsSlotCheckpointTask& task, DsIntegration& integration,
                              const DsStoreDevice& device, const DsNorIo& io, byte slot) {
  return dsSlotCheckpointBeginImpl(task, integration, device, io, slot, NULL, NULL);
}

// The caller exclusively services orderedCheckpoint until it terminates, while
// keeping its owner, buffers and the slot task alive.
boolean dsSlotCheckpointBeginOrdered(DsSlotCheckpointTask& task, DsIntegration& integration,
                              const DsStoreDevice& device, const DsNorIo& io, byte slot,
                              DsOrderedCheckpoint& orderedCheckpoint, DsSurfaceOrderedOwner& ordered) {
  return dsSlotCheckpointBeginImpl(task, integration, device, io, slot, &orderedCheckpoint, &ordered);
}

// Check that the song snapshot is the one selected by the authoritative root.
static boolean dsSlotCheckpointRootValid(DsIntegration& integration) {
  DsStorageBootTask& boot = integration.boot;
  DsSnapshot& root = boot.stores[4];
  byte encoded[DS_ROOT_RECORD_BYTES];
  if (boot.status != DS_STORAGE_BOOT_READY || boot.liveReserved || boot.liveWriter ||
      root.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(root) ||
      root.latestLength != sizeof(encoded) ||
      !dsRootRecordEncode(boot.recovery.record, encoded, sizeof(encoded)) ||
      ~dsStoreCrc(0xffffffffu, encoded, sizeof(encoded)) != root.latestCrc) return false;
  for (byte i = 0; i < 4; ++i) {
    DsSnapshot& store = boot.stores[i];
    const DsRootReference& ref = boot.recovery.record.references[i];
    if (store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
        store.protectedBank != store.latestBank || store.latestBank != ref.bank ||
        store.latestGeneration != ref.generation || store.latestLength != ref.length || store.latestCrc != ref.crc ||
        store.device.base != ref.base || store.device.size != ref.size ||
        store.device.context != root.device.context || store.device.read != root.device.read ||
        store.device.write != root.device.write) return false;
  }
  return boot.stores[3].latestLength == DS_SONG_SOURCE_BYTES;
}

boolean dsSlotCheckpointCancel(DsSlotCheckpointTask& task) {
  if (task.status == DS_SLOT_CHECKPOINT_SAVING) { task.cancelRequested = true; return true; }
  return task.status == DS_SLOT_CHECKPOINT_ARCHIVING && dsSlotSaveCancel(task.save);
}

DsSlotCheckpointStatus dsSlotCheckpointService(DsSlotCheckpointTask& task) {
  if (task.status == DS_SLOT_CHECKPOINT_SAVING) {
    if (!task.integration || task.integration->status != DS_INTEGRATION_READY ||
        !task.integration->owner.installed) { task.status = DS_SLOT_CHECKPOINT_FAILED; return task.status; }
    DsModeOwner& owner = task.integration->owner;
    if (task.orderedCheckpoint && task.orderedCheckpoint->status != DS_ORDERED_CHECKPOINT_DONE) {
      if (task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_FAILED)
        task.status = DS_SLOT_CHECKPOINT_FAILED;
      return task.status;
    }
    if (owner.status == DS_OWNER_ACTIVE && !owner.checkpoint) {
      if (task.cancelRequested) task.status = DS_SLOT_CHECKPOINT_CANCELLED;
      else if (!dsSlotCheckpointRootValid(*task.integration) ||
               !dsSlotSaveBegin(task.save, task.integration->boot.stores[3], task.device, task.io, task.slot))
        task.status = DS_SLOT_CHECKPOINT_FAILED;
      else task.status = DS_SLOT_CHECKPOINT_ARCHIVING;
    }
    else if (!owner.checkpoint || (owner.status != DS_OWNER_STOPPING && owner.status != DS_OWNER_SAVING))
      task.status = DS_SLOT_CHECKPOINT_FAILED;
  }
  else if (task.status == DS_SLOT_CHECKPOINT_ARCHIVING) {
    DsSlotSaveStatus status = dsSlotSaveService(task.save);
    if (status == DS_SLOT_SAVE_DONE) task.status = DS_SLOT_CHECKPOINT_DONE;
    else if (status == DS_SLOT_SAVE_CANCELLED) task.status = DS_SLOT_CHECKPOINT_CANCELLED;
    else if (status == DS_SLOT_SAVE_FAILED) task.status = DS_SLOT_CHECKPOINT_FAILED;
  }
  return task.status;
}
