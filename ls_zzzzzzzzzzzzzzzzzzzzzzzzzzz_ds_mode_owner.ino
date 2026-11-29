/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>

void dsModeOwnerInit(DsModeOwner& owner) { memset(&owner, 0, sizeof(owner)); }

static boolean dsModeOwnerStorageSelectable(const DsModeOwner& owner) {
  return owner.boot && (owner.boot->status == DS_STORAGE_BOOT_READY ||
    (owner.boot->status == DS_STORAGE_BOOT_EMPTY && owner.fresh));
}

static DsStoreDevice dsModeOwnerDevice(const DsModeOwner& owner) {
  DsStoreDevice device = owner.boot->layout.events;
  device.size = DS_LAYOUT_BYTES + (owner.boot->layout.panelScratch.size ? DS_PANEL_SCRATCH_BYTES : 0);
  return device;
}

static boolean dsModeOwnerUnpinned(const DsModeOwner& owner) {
  if (!owner.boot) return false;
  for (byte i = 0; i < 5; ++i) if (owner.boot->stores[i].pins) return false;
  return true;
}

static boolean dsModeOwnerAvailable(void* raw) {
  if (!raw) return false;
  DsModeOwner& owner = *(DsModeOwner*)raw;
  if (!dsIntegrationRunnerAllows(owner)) return false;
  if (owner.installed && owner.status == DS_OWNER_ACTIVE && owner.mode && dsSurfaceActive() &&
      dsSurfaceMode == owner.mode && !Device.serialMode && !userFirmwareActive && !controlModeActive) return true;
  if (!dsModeOwnerUnpinned(owner)) return false;
  return owner.installed && owner.status == DS_OWNER_IDLE && owner.boot && owner.mode && owner.transfer &&
    dsModeOwnerStorageSelectable(owner) && !owner.boot->liveReserved && !owner.boot->liveWriter &&
    owner.mode->phase == DS_MODE_INACTIVE && owner.transfer->phase == DS_TRANSFER_IDLE &&
    dsOrdinaryMappingsAvailable() && !Device.serialMode && !userFirmwareActive && !controlModeActive;
}

static boolean dsModeOwnerRequest(void* raw) {
  if (!dsModeOwnerAvailable(raw)) return false;
  DsModeOwner& owner = *(DsModeOwner*)raw;
  if (owner.status == DS_OWNER_ACTIVE) {
    if (dsIntegrationRunnerHasOrderedExit(owner)) return dsIntegrationRunnerRequestOrderedExit(owner);
    return dsModeOwnerRequestExit(owner);
  }
  owner.cancelRequested = owner.failed = false;
  owner.status = DS_OWNER_REQUESTED;
  return true;
}

// All objects and the physical device remain exclusively owned while installed.
// The caller supplies a verified boot result and drives service outside sensor
// acquisition. No MIDI queue-empty check is treated as physical delivery.
boolean dsModeOwnerInstall(DsModeOwner& owner, DsMode& mode, DsWorkspaceTransfer& transfer,
    DsStorageBootTask& boot, DsOwnerTaskWorkspace& tasks, DsOwnerImageWorkspace& images,
    DsSongSettingsScratch& scratch, DsMappedEventPhase& phase, DsChordSnapshotReader& chords,
    uint16_t tempo, const uint16_t* divisions, const byte* swings, uint32_t seed,
    uint16_t watchdog, uint16_t maxBacklog, byte eventBudget) {
  if (!divisions || !swings || !seed || !watchdog || !maxBacklog || !eventBudget || tempo < 1 || tempo > 300) return false;
  const void* objects[] = {&owner, &mode, &transfer, &boot, &tasks, &images, &scratch, &phase, &chords, divisions, swings};
  const size_t sizes[] = {sizeof(owner), sizeof(mode), sizeof(transfer), sizeof(boot), sizeof(tasks), sizeof(images),
    sizeof(scratch), sizeof(phase), sizeof(chords), DS_LATTICE_PARTS * sizeof(*divisions), DS_LATTICE_PARTS * sizeof(*swings)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i) {
    if (!dsWorkspaceOutsideArena(objects[i], sizes[i])) return false;
    for (byte j = 0; j < i; ++j) if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  }
  if (!dsOrdinaryMappingsAvailable() || Device.serialMode ||
      (boot.status != DS_STORAGE_BOOT_READY && boot.status != DS_STORAGE_BOOT_EMPTY) || boot.panelScratchOwner ||
      boot.liveReserved || boot.liveWriter || mode.phase != DS_MODE_INACTIVE || transfer.phase != DS_TRANSFER_IDLE ||
      (tasks.load.status >= DS_BOOT_LOAD_INSPECT && tasks.load.status <= DS_BOOT_LOAD_APPLY) || images.image.inUse ||
      phase.metadata || phase.backing || phase.manifest || phase.owner || phase.reader.backing.snapshot || chords.snapshot) return false;
  for (byte i = 0; i < DS_LATTICE_PARTS; ++i)
    if (!divisions[i] || divisions[i] > 19008 || swings[i] > 100) return false;
  if (owner.installed) return false;
  memset(&owner, 0, sizeof(owner));
  owner.mode = &mode; owner.transfer = &transfer; owner.boot = &boot; owner.tasks = &tasks;
  owner.load = &tasks.load; owner.save = &tasks.save;
  owner.imageWorkspace = &images; owner.image = &images.image; owner.scratch = &scratch; owner.phase = &phase; owner.chords = &chords;
  memcpy(owner.divisions, divisions, sizeof(owner.divisions));
  memcpy(owner.swings, swings, sizeof(owner.swings));
  owner.tempo = tempo; owner.seed = seed; owner.watchdog = watchdog; owner.maxBacklog = maxBacklog;
  owner.eventBudget = eventBudget;
  if (!dsModeSelectorInstall(&owner, dsModeOwnerAvailable, dsModeOwnerRequest)) return false;
  owner.installed = true;
  return true;
}

// Configuring this workspace explicitly permits first-use initialization of
// the exclusively reserved device after an empty scan.
boolean dsModeOwnerConfigureFresh(DsModeOwner& owner, DsOwnerFreshWorkspace& fresh) {
  if (!owner.installed || owner.status != DS_OWNER_IDLE || !owner.boot || !owner.mode || !owner.transfer ||
      owner.fresh || owner.boot->status != DS_STORAGE_BOOT_EMPTY || owner.boot->panelScratchOwner ||
      owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.mode->phase != DS_MODE_INACTIVE || owner.transfer->phase != DS_TRANSFER_IDLE ||
      !dsOrdinaryMappingsAvailable() || !dsWorkspaceOutsideArena(&fresh, sizeof(fresh))) return false;
  const void* objects[] = {&owner, owner.mode, owner.transfer, owner.boot, owner.tasks, owner.imageWorkspace,
    owner.scratch, owner.phase, owner.chords, owner.configuredPanelScratch, owner.configuredPanelSession,
    owner.configuredMappedShift, owner.configuredMappedEvent, owner.configuredEventGrid, owner.boot->layout.events.context};
  const size_t sizes[] = {sizeof(owner), sizeof(*owner.mode), sizeof(*owner.transfer), sizeof(*owner.boot), sizeof(*owner.tasks),
    sizeof(*owner.imageWorkspace), sizeof(*owner.scratch), sizeof(*owner.phase), sizeof(*owner.chords),
    sizeof(DsPanelScratch), sizeof(DsPanelDeferredSession), sizeof(DsMappedShift), sizeof(DsMappedEventEdit),
    sizeof(DsMappedEventGrid), 1};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (objects[i] && dsStoreOverlaps(&fresh, sizeof(fresh), objects[i], sizes[i])) return false;
  for (byte i = 0; i < 5; ++i)
    if (owner.boot->stores[i].status != DS_SNAPSHOT_EMPTY || owner.boot->stores[i].found || owner.boot->stores[i].pins) return false;
  dsStorageStartupInit(fresh.startup);
  dsBlankInitInit(fresh.blank);
  owner.fresh = &fresh;
  return true;
}

static boolean dsModeOwnerPanelRegionValid(const DsStorageBootTask& boot) {
  const DsStoreDevice& region = boot.layout.panelScratch;
  const DsStoreDevice& root = boot.layout.root;
  return region.read && region.write && region.size == DS_PANEL_SCRATCH_BYTES &&
    root.base <= UINT32_MAX - root.size && region.base == root.base + root.size &&
    region.context == root.context && region.read == root.read && region.write == root.write;
}

static boolean dsModeOwnerDeferredResourcesValid(DsModeOwner& owner, DsPanelScratch& scratch, DsPanelDeferredSession& session) {
  if (!owner.mode || !owner.boot ||
      !owner.transfer || !owner.tasks || !owner.imageWorkspace || !owner.scratch || !owner.phase || !owner.chords ||
      (!dsWorkspaceOutsideArena(&scratch, sizeof(scratch)) && !dsWorkspacePanelObject(*owner.mode, &scratch, sizeof(scratch))) ||
      (!dsWorkspaceOutsideArena(&session, sizeof(session)) && !dsWorkspacePanelObject(*owner.mode, &session, sizeof(session))) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), &session, sizeof(session))) return false;
  const void* objects[] = {&owner, owner.mode, owner.transfer, owner.boot, owner.tasks, owner.imageWorkspace, owner.fresh,
    owner.scratch, owner.phase, owner.chords, owner.configuredMappedShift, owner.configuredMappedEvent, owner.configuredEventGrid};
  const size_t sizes[] = {sizeof(owner), sizeof(*owner.mode), sizeof(*owner.transfer), sizeof(*owner.boot), sizeof(*owner.tasks),
    sizeof(*owner.imageWorkspace), sizeof(DsOwnerFreshWorkspace), sizeof(*owner.scratch), sizeof(*owner.phase), sizeof(*owner.chords),
    sizeof(DsMappedShift), sizeof(DsMappedEventEdit), sizeof(DsMappedEventGrid)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (objects[i] && (dsStoreOverlaps(&scratch, sizeof(scratch), objects[i], sizes[i]) ||
        dsStoreOverlaps(&session, sizeof(session), objects[i], sizes[i]))) return false;
  const DsStoreDevice& region = owner.boot->layout.panelScratch;
  if (!dsModeOwnerPanelRegionValid(*owner.boot) ||
      dsStoreOverlaps(&scratch, sizeof(scratch), region.context, 1) ||
      dsStoreOverlaps(&session, sizeof(session), region.context, 1)) return false;
  return true;
}

// The caller reserves these three distinct objects until owner removal.
boolean dsModeOwnerConfigureEventEditor(DsModeOwner& owner, DsMappedShift& shift,
                                        DsMappedEventEdit& edit, DsMappedEventGrid& grid) {
  if (!owner.installed || owner.status != DS_OWNER_IDLE || !owner.mode || !owner.boot || !owner.transfer ||
      owner.mode->phase != DS_MODE_INACTIVE || owner.transfer->phase != DS_TRANSFER_IDLE ||
      !dsModeOwnerStorageSelectable(owner) || owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.configuredMappedShift || owner.configuredMappedEvent || owner.configuredEventGrid || owner.arenaEventEditor) return false;
  const void* proposed[] = {&shift, &edit, &grid};
  const size_t proposedSizes[] = {sizeof(shift), sizeof(edit), sizeof(grid)};
  const void* reserved[] = {&owner, owner.mode, owner.transfer, owner.boot, owner.tasks, owner.imageWorkspace, owner.fresh,
    owner.scratch, owner.phase, owner.chords, owner.configuredPanelScratch, owner.configuredPanelSession};
  const size_t reservedSizes[] = {sizeof(owner), sizeof(*owner.mode), sizeof(*owner.transfer), sizeof(*owner.boot),
    sizeof(*owner.tasks), sizeof(*owner.imageWorkspace), sizeof(DsOwnerFreshWorkspace), sizeof(*owner.scratch), sizeof(*owner.phase), sizeof(*owner.chords),
    sizeof(DsPanelScratch), sizeof(DsPanelDeferredSession)};
  for (byte i = 0; i < 3; ++i) {
    if (!dsWorkspaceOutsideArena(proposed[i], proposedSizes[i]) ||
        dsStoreOverlaps(proposed[i], proposedSizes[i], owner.boot->layout.root.context, 1)) return false;
    for (byte j = 0; j < i; ++j)
      if (dsStoreOverlaps(proposed[i], proposedSizes[i], proposed[j], proposedSizes[j])) return false;
    for (byte j = 0; j < sizeof(reserved) / sizeof(reserved[0]); ++j)
      if (reserved[j] && dsStoreOverlaps(proposed[i], proposedSizes[i], reserved[j], reservedSizes[j])) return false;
  }
  owner.configuredMappedShift = &shift;
  owner.configuredMappedEvent = &edit;
  owner.configuredEventGrid = &grid;
  return true;
}

boolean dsModeOwnerConfigureArenaEventEditor(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_IDLE || !owner.mode || !owner.boot || !owner.transfer ||
      owner.mode->phase != DS_MODE_INACTIVE || owner.transfer->phase != DS_TRANSFER_IDLE ||
      !dsModeOwnerStorageSelectable(owner) || owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.configuredMappedShift || owner.configuredMappedEvent || owner.configuredEventGrid || owner.arenaEventEditor) return false;
  owner.arenaEventEditor = true;
  return true;
}

static boolean dsModeOwnerAttachEventEditor(DsModeOwner& owner) {
  if (!owner.mode || !owner.phase || dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE) return false;
  DsMappedShift* shift = owner.configuredMappedShift;
  DsMappedEventEdit* edit = owner.configuredMappedEvent;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (owner.arenaEventEditor) {
    shift = &dsWorkspaceArena.dreamsequence.mappedShift;
    edit = &dsWorkspaceArena.dreamsequence.mappedEvent;
  }
#endif
  DsMappedEventGrid* grid = owner.arenaEventEditor ? &dsWorkspaceArena.dreamsequence.mappedEventGrid : owner.configuredEventGrid;
  if (!shift || !edit || !grid) return false;
  dsMappedShiftInit(*shift);
  dsMappedEventEditInit(*edit);
  dsMappedEventGridInit(*grid);
  return dsModeAttachMappedShift(*owner.mode, *shift, *owner.phase) &&
    dsModeAttachMappedEventEdit(*owner.mode, *edit) && dsMappedEventGridAttach(*grid, *owner.mode);
}

// Configure persistent RAM before entry. The caller keeps both objects alive
// and exclusively reserved until the owner is removed.
boolean dsModeOwnerConfigureDeferredScratch(DsModeOwner& owner, DsPanelScratch& scratch, DsPanelDeferredSession& session) {
  if (!owner.installed || owner.status != DS_OWNER_IDLE || !owner.mode || !owner.boot || !owner.transfer ||
      owner.mode->phase != DS_MODE_INACTIVE || owner.transfer->phase != DS_TRANSFER_IDLE ||
      !dsModeOwnerStorageSelectable(owner) || owner.boot->liveReserved || owner.boot->liveWriter || owner.boot->panelScratchOwner ||
      owner.panelSession || owner.panelScratch || owner.configuredPanelSession || owner.configuredPanelScratch || owner.arenaPanelScratch ||
      !dsModeOwnerDeferredResourcesValid(owner, scratch, session)) return false;
  owner.configuredPanelScratch = &scratch;
  owner.configuredPanelSession = &session;
  return true;
}

boolean dsModeOwnerConfigureArenaDeferredScratch(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_IDLE || !owner.mode || !owner.boot || !owner.transfer ||
      owner.mode->phase != DS_MODE_INACTIVE || owner.transfer->phase != DS_TRANSFER_IDLE ||
      !dsModeOwnerStorageSelectable(owner) || owner.boot->liveReserved || owner.boot->liveWriter || owner.boot->panelScratchOwner ||
      owner.panelSession || owner.panelScratch || owner.configuredPanelSession || owner.configuredPanelScratch ||
      owner.arenaPanelScratch || !dsModeOwnerPanelRegionValid(*owner.boot)) return false;
  owner.arenaPanelScratch = true;
  return true;
}

// The installed owner retains the entire storage device, including scratch.
boolean dsModeOwnerAttachDeferredScratch(DsModeOwner& owner, DsPanelScratch& scratch, DsPanelDeferredSession& session) {
  if (!owner.installed || owner.status != DS_OWNER_ACTIVE || !owner.mode || !owner.boot ||
      !dsSurfaceActive() || dsSurfaceMode != owner.mode || owner.mode->deferredPanel || owner.panelSession || owner.panelScratch ||
      owner.boot->status != DS_STORAGE_BOOT_READY || owner.boot->liveWriter || owner.boot->panelScratchOwner ||
      (owner.configuredPanelScratch && (owner.configuredPanelScratch != &scratch || owner.configuredPanelSession != &session)) ||
      !dsModeOwnerDeferredResourcesValid(owner, scratch, session)) return false;
  const DsStoreDevice& region = owner.boot->layout.panelScratch;
  if (!dsPanelScratchInit(scratch, region) || !dsPanelDeferredSessionInitScratch(session, scratch) ||
      !dsModeAttachDeferredPanel(*owner.mode, session)) return false;
  owner.boot->panelScratchOwner = &owner;
  owner.panelScratch = &scratch;
  owner.panelSession = &session;
  return true;
}

boolean dsModeOwnerReleaseDeferredScratch(DsModeOwner& owner) {
  if (!owner.installed || !owner.mode || !owner.boot || !owner.panelScratch || !owner.panelSession ||
      owner.boot->panelScratchOwner != &owner) return false;
  DsPanelScratch& scratch = *owner.panelScratch;
  DsPanelDeferredSession& session = *owner.panelSession;
  if (scratch.busy || scratch.count || session.pending.scratch != &scratch || session.pending.count ||
      session.pending.owner || session.commit.servicing || session.state == DS_DEFER_SESSION_EDITING ||
      session.state == DS_DEFER_SESSION_COMMITTING) return false;
  if (owner.mode->deferredPanel == &session) {
    if (!dsModeDetachDeferredPanel(*owner.mode, session)) return false;
  }
  else if (owner.mode->deferredPanel || session.boundEngine) return false;
  session.pending.scratch = NULL;
  session.engine = NULL;
  session.commit.pending = NULL;
  session.commit.engine = NULL;
  memset(&scratch, 0, sizeof(scratch));
  owner.boot->panelScratchOwner = NULL;
  owner.panelScratch = NULL;
  owner.panelSession = NULL;
  return true;
}

boolean dsModeOwnerRemove(DsModeOwner& owner) {
  if (!owner.installed || owner.generationScratchActive || (owner.status != DS_OWNER_IDLE && owner.status != DS_OWNER_FAILED) ||
      owner.panelSession || owner.panelScratch || owner.boot->panelScratchOwner ||
      !dsOrdinaryMappingsAvailable() || !dsModeOwnerUnpinned(owner) ||
      dsIntegrationRunnerOwnsOwner(owner) ||
      dsFileActionsOwnsMode(*owner.mode) || owner.mode->phase != DS_MODE_INACTIVE ||
      owner.transfer->phase != DS_TRANSFER_IDLE || !dsModeSelectorRemove(&owner)) return false;
  owner.installed = false;
  owner.configuredPanelScratch = NULL;
  owner.configuredPanelSession = NULL;
  owner.configuredMappedShift = NULL;
  owner.configuredMappedEvent = NULL;
  owner.configuredEventGrid = NULL;
  owner.fresh = NULL;
  owner.arenaEventEditor = false;
  owner.arenaPanelScratch = false;
  return true;
}

boolean dsModeOwnerResumeAfterSaveFailure(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_SAVE_FAILED || owner.boot->status != DS_STORAGE_BOOT_READY ||
      owner.boot->liveReserved || owner.boot->liveWriter || owner.recoveryScan || owner.mode->phase != DS_MODE_ACTIVE ||
      owner.save->status == DS_BLANK_FINISH_SAVING || owner.save->status == DS_BLANK_FINISH_ROOT ||
      !dsSurfaceBind(*owner.mode)) return false;
  owner.checkpoint = false;
  owner.status = DS_OWNER_ACTIVE;
  return true;
}

static void dsModeOwnerFinishSave(DsModeOwner& owner) {
  if (owner.checkpoint) {
    if (owner.backgroundFailed) {
      if (!dsModeEndStorageFence(*owner.mode, *owner.save)) { owner.status = DS_OWNER_SAVE_FAILED; return; }
      owner.backgroundFailed = false;
    }
    if (!dsSurfaceBind(*owner.mode)) { owner.status = DS_OWNER_SAVE_FAILED; return; }
    owner.checkpoint = false;
    owner.status = DS_OWNER_ACTIVE;
  }
  else owner.status = dsModeRequestExit(*owner.mode) ? DS_OWNER_LEAVING : DS_OWNER_SAVE_FAILED;
}

// A root publication attempt needs recovery, not a replay of the save.
boolean dsModeOwnerRetrySave(DsModeOwner& owner, boolean producersStopped) {
  if (!owner.installed || owner.status != DS_OWNER_SAVE_FAILED || !producersStopped || dsSurfaceMode ||
      owner.mode->phase != DS_MODE_ACTIVE || owner.recoveryScan || owner.boot->status != DS_STORAGE_BOOT_INCOMPLETE ||
      !owner.boot->liveReserved || owner.boot->liveWriter || owner.save->liveRootAttempted ||
      !dsLiveCommitBegin(*owner.save, *owner.boot, *owner.mode->engine, owner.manifest,
                         *owner.image, *owner.scratch)) return false;
  owner.status = DS_OWNER_SAVING;
  return true;
}

static void dsModeOwnerReleaseRecovery(DsModeOwner& owner) {
  owner.recoveryScan = NULL;
  owner.recoveryVerified = false;
  new (&owner.imageWorkspace->image) DsSongSettingsImage;
  owner.image = &owner.imageWorkspace->image;
  dsSongSettingsImageInit(owner.imageWorkspace->image);
}

boolean dsModeOwnerBeginRecovery(DsModeOwner& owner, boolean producersStopped) {
  if (!owner.installed || owner.status != DS_OWNER_SAVE_FAILED || !producersStopped || dsSurfaceMode ||
      owner.mode->phase != DS_MODE_ACTIVE || owner.recoveryScan || owner.boot->status != DS_STORAGE_BOOT_INCOMPLETE ||
      owner.boot->liveReserved || owner.boot->liveWriter || !owner.save->liveRootAttempted || owner.save->live ||
      owner.image->inUse || owner.phase->owner || owner.phase->reader.backing.snapshot) return false;
  for (byte i = 0; i < 5; ++i) if (owner.boot->stores[i].pins) return false;
  DsStoreDevice device = owner.boot->layout.events;
  device.size = DS_LAYOUT_BYTES;
  DsStorageBootTask& scan = *new (&owner.imageWorkspace->scan) DsStorageBootTask;
  if (!dsStorageBootInit(scan, device) || !dsStorageBootBegin(scan)) {
    dsModeOwnerReleaseRecovery(owner);
    return false;
  }
  owner.recoveryScan = &scan;
  owner.recoveryVerified = false;
  owner.status = DS_OWNER_RECOVERING;
  return true;
}

boolean dsModeOwnerCancelRecovery(DsModeOwner& owner) {
  if (!owner.installed || !owner.recoveryScan) return false;
  if (owner.status == DS_OWNER_RECOVERING) {
    if (!dsStorageBootCancel(*owner.recoveryScan)) return false;
  }
  else if (owner.status != DS_OWNER_SAVE_FAILED || !owner.recoveryVerified ||
           owner.recoveryScan->status != DS_STORAGE_BOOT_READY) return false;
  if (owner.recoveryScan->recovery.lease.active) return false;
  for (byte i = 0; i < 5; ++i) if (owner.recoveryScan->stores[i].pins) return false;
  dsModeOwnerReleaseRecovery(owner);
  owner.status = DS_OWNER_SAVE_FAILED;
  return true;
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
static boolean dsModeOwnerVerifiedRecovery(DsModeOwner& owner, const DsStorageBootTask& verified,
                                           boolean producersStopped) {
  if (!owner.installed || owner.status != DS_OWNER_SAVE_FAILED || !producersStopped || dsSurfaceMode ||
      owner.mode->phase != DS_MODE_ACTIVE || !owner.mode->engine || owner.boot->status != DS_STORAGE_BOOT_INCOMPLETE ||
      owner.boot->liveReserved || owner.boot->liveWriter || !owner.save->liveRootAttempted || owner.save->live ||
      owner.recoveryScan != &verified || &owner.imageWorkspace->scan != &verified || !owner.recoveryVerified || verified.status != DS_STORAGE_BOOT_READY ||
      verified.recovery.status != DS_ROOT_RECOVERY_DONE ||
      verified.liveReserved || verified.liveWriter || owner.phase->owner || owner.phase->reader.backing.snapshot ||
      !dsWorkspaceOutsideArena(&verified, sizeof(verified))) return false;
  const void* objects[] = {&owner, owner.mode, owner.transfer, owner.boot, owner.tasks,
    owner.scratch, owner.phase, owner.chords};
  const size_t sizes[] = {sizeof(owner), sizeof(*owner.mode), sizeof(*owner.transfer), sizeof(*owner.boot),
    sizeof(*owner.tasks), sizeof(*owner.scratch), sizeof(*owner.phase), sizeof(*owner.chords)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(&verified, sizeof(verified), objects[i], sizes[i])) return false;
  byte rootBytes[DS_ROOT_RECORD_BYTES];
  if (!dsRootRecordEncode(verified.recovery.record, rootBytes, sizeof(rootBytes)) ||
      verified.stores[4].latestLength != DS_ROOT_RECORD_BYTES ||
      verified.stores[4].latestCrc != ~dsStoreCrc(0xffffffffu, rootBytes, sizeof(rootBytes))) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsSnapshot& current = owner.boot->stores[i];
    const DsSnapshot& found = verified.stores[i];
    if (current.pins || found.pins || found.status != DS_SNAPSHOT_READY || !found.found || found.source || found.sourceContext ||
        current.device.context != found.device.context || current.device.read != found.device.read ||
        current.device.write != found.device.write || current.device.base != found.device.base || current.device.size != found.device.size)
      return false;
  }
  return true;
}

boolean dsModeOwnerAdoptVerifiedSave(DsModeOwner& owner, const DsStorageBootTask& verified,
                                     boolean producersStopped) {
  if (!dsModeOwnerVerifiedRecovery(owner, verified, producersStopped)) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot& found = verified.stores[i];
    const DsRootReference& a = verified.recovery.record.references[i];
    const DsRootReference& b = owner.save->job.root.record.references[i];
    if (a.base != b.base || a.size != b.size || a.generation != b.generation || a.length != b.length ||
        a.crc != b.crc || a.bank != b.bank || found.device.base != a.base || found.device.size != a.size ||
        found.latestGeneration != a.generation || found.latestLength != a.length || found.latestCrc != a.crc ||
        found.latestBank != a.bank || found.protectedBank != a.bank) return false;
  }
  for (byte i = 0; i < 5; ++i) owner.boot->stores[i] = verified.stores[i];
  dsRootRecoveryInit(owner.boot->recovery);
  owner.boot->recovery.record = verified.recovery.record;
  owner.boot->status = DS_STORAGE_BOOT_READY;
  dsModeOwnerReleaseRecovery(owner);
  dsModeOwnerFinishSave(owner);
  return true;
}

boolean dsModeOwnerRestorePreviousRoot(DsModeOwner& owner, const DsStorageBootTask& verified,
                                       boolean producersStopped) {
  if (!dsModeOwnerVerifiedRecovery(owner, verified, producersStopped)) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot& current = owner.boot->stores[i];
    const DsSnapshot& found = verified.stores[i];
    const DsRootReference& old = owner.boot->recovery.record.references[i];
    const DsRootReference& actual = verified.recovery.record.references[i];
    const DsRootReference& pending = owner.save->job.root.record.references[i];
    if (old.base != actual.base || old.size != actual.size || old.generation != actual.generation ||
        old.length != actual.length || old.crc != actual.crc || old.bank != actual.bank ||
        found.device.base != actual.base || found.device.size != actual.size || found.latestGeneration != actual.generation ||
        found.latestLength != actual.length || found.latestCrc != actual.crc || found.latestBank != actual.bank ||
        found.protectedBank != actual.bank || current.status != DS_SNAPSHOT_READY || !current.found ||
        current.source || current.sourceContext || current.protectedBank != actual.bank ||
        current.device.base != pending.base || current.device.size != pending.size || current.latestGeneration != pending.generation ||
        current.latestLength != pending.length || current.latestCrc != pending.crc || current.latestBank != pending.bank) return false;
  }
  owner.boot->stores[3] = verified.stores[3];
  owner.boot->stores[4] = verified.stores[4];
  dsRootRecoveryInit(owner.boot->recovery);
  owner.boot->recovery.record = verified.recovery.record;
  owner.boot->liveReserved = true;
  owner.save->liveRootAttempted = false;
  dsModeOwnerReleaseRecovery(owner);
  return true;
}

boolean dsModeOwnerRequestExit(DsModeOwner& owner) {
  if (!owner.installed || owner.generationScratchActive) return false;
  if (owner.status == DS_OWNER_REQUESTED) { owner.status = DS_OWNER_IDLE; return true; }
  if (owner.status >= DS_OWNER_CLEANUP && owner.status <= DS_OWNER_LOADING) {
    owner.cancelRequested = true;
    return true;
  }
  if (owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive() || dsSurfaceMode != owner.mode || owner.mode->storageFence) return false;
  if (owner.mode->chordEditor) return false;
  if (owner.mode->copySource || owner.mode->copyQueueCount ||
      (owner.mode->mappedEventGrid && (owner.mode->mappedEventGrid->copyCount ||
       owner.mode->mappedEventGrid->copyRunning))) return false;
  if (dsModeMasksDirty(*owner.mode)) return dsModeRequestExit(*owner.mode);
  if (owner.mode->deferredPanel) {
    DsPanelDeferredSession& session = *owner.mode->deferredPanel;
    if (session.state == DS_DEFER_SESSION_COMMITTING) return false;
  }
  if (!dsSurfaceRequestStop()) return false;
  if (owner.mode->deferredPanel && owner.mode->deferredPanel->state == DS_DEFER_SESSION_EDITING &&
      !dsPanelDeferredSessionCancel(*owner.mode->deferredPanel)) return false;
  owner.status = DS_OWNER_STOPPING;
  return true;
}

// The image is transient owner scratch; no save, load, or recovery may use it
// while the ordered generation transaction holds this lease.
void* dsModeOwnerBorrowGenerationScratch(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_ACTIVE || owner.generationScratchActive ||
      !owner.mode || !owner.boot || !owner.scratch || !owner.imageWorkspace || owner.image != &owner.imageWorkspace->image ||
      !dsSurfaceActive() || dsSurfaceMode != owner.mode || owner.mode->storageFence ||
      owner.backgroundSaving || owner.backgroundFailed || owner.recoveryScan ||
      owner.boot->status != DS_STORAGE_BOOT_READY || owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.mode->liveShiftServicing || dsModeArrangerShiftBusy(*owner.mode) || dsModeMaskTransferBusy(*owner.mode) ||
      owner.mode->copySource || owner.mode->copyQueueCount ||
      (owner.mode->deferredPanel && (owner.mode->deferredPanel->state == DS_DEFER_SESSION_EDITING ||
       owner.mode->deferredPanel->state == DS_DEFER_SESSION_COMMITTING)) ||
      (owner.mode->mappedEventGrid && (owner.mode->mappedEventGrid->copyCount ||
       owner.mode->mappedEventGrid->copyRunning || owner.mode->mappedEventGrid->status == DS_MAPPED_GRID_SCANNING)) ||
      owner.image->inUse || dsFileRunnerBlocksExternal() || dsFileRunnerHasPending()) return NULL;
  owner.generationImageBacking = owner.imageWorkspace;
  owner.generationScratchBacking = owner.scratch;
  owner.generationScratchActive = true;
  new (&owner.imageWorkspace->generation) DsOwnerGenerationScratch;
  new (&owner.scratch->generationHarmony) DsGenerationHarmonyScratch;
  return owner.imageWorkspace->generation.bytes;
}

boolean dsModeOwnerGenerationScratchHeld(const DsModeOwner& owner, const void* scratch) {
  return owner.installed && owner.status == DS_OWNER_ACTIVE && owner.generationScratchActive &&
    owner.mode && owner.scratch && owner.scratch == owner.generationScratchBacking &&
    owner.imageWorkspace && owner.imageWorkspace == owner.generationImageBacking &&
    owner.image == &owner.imageWorkspace->image && scratch == owner.imageWorkspace->generation.bytes;
}

boolean dsModeOwnerReleaseGenerationScratch(DsModeOwner& owner, void* scratch) {
  if (!owner.installed || !owner.generationScratchActive || owner.generationScratchExecuting || !owner.scratch ||
      owner.scratch != owner.generationScratchBacking || !owner.imageWorkspace ||
      owner.imageWorkspace != owner.generationImageBacking || owner.image != &owner.imageWorkspace->image ||
      scratch != owner.imageWorkspace->generation.bytes) return false;
  DsSongSettingsImage& image = *new (&owner.imageWorkspace->image) DsSongSettingsImage;
  new (owner.scratch) DsSongSettingsScratch;
  image.valid = false;
  image.inUse = false;
  owner.generationScratchActive = false;
  owner.generationScratchBacking = NULL;
  owner.generationImageBacking = NULL;
  return true;
}

// The player has explicitly chosen to leave without saving volatile edits.
boolean dsModeOwnerDiscardFault(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_FAULTED || !owner.mode || !owner.boot ||
      owner.backgroundSaving || owner.backgroundFailed || owner.boot->status != DS_STORAGE_BOOT_READY ||
      owner.boot->liveReserved || owner.boot->liveWriter || !dsModeOwnerUnpinned(owner) ||
      dsFileRunnerBlocksExternal() || dsFileRunnerHasPending()) return false;
  DsMode& mode = *owner.mode;
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || dsSurfacePlayback != DS_SURFACE_FAULT ||
      !mode.engine || mode.storageFence || mode.chordEditor || mode.directGeneratorPending ||
      mode.copySource || mode.copyQueueCount || mode.liveShiftServicing || dsSurfaceRuntimeBusy() ||
      dsModeMaskTransferBusy(mode) || dsModeArrangerShiftBusy(mode) ||
      (mode.mappedEventGrid && (mode.mappedEventGrid->copyCount || mode.mappedEventGrid->copyRunning)) ||
      (mode.asyncEngine && (mode.asyncEngine->runtime.timelineOwned || mode.asyncEngine->runtime.servicing)) ||
      (mode.deferredPanel && mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING)) return false;
  if (dsModeMasksDirty(mode) && dsModeDiscardMaskEdits(mode) != DS_PANEL_APPLIED) return false;
  if (!dsModeRequestExit(mode)) return false;
  owner.checkpoint = false;
  owner.rescanAfterCancel = true;
  owner.status = DS_OWNER_LEAVING;
  return true;
}

// A checkpoint saves the current song and returns to the stopped surface.
boolean dsModeOwnerRequestCheckpoint(DsModeOwner& owner) {
  if (!owner.installed || owner.status != DS_OWNER_ACTIVE || owner.checkpoint ||
      !dsModeOwnerRequestExit(owner) || owner.status != DS_OWNER_STOPPING) return false;
  owner.checkpoint = true;
  return true;
}

static boolean dsModeOwnerCancelTakeover(DsModeOwner& owner) {
  if (owner.status == DS_OWNER_LOADING && owner.load->status >= DS_BOOT_LOAD_INSPECT &&
      owner.load->status <= DS_BOOT_LOAD_APPLY && !dsBootLoadCancel(*owner.load)) return false;
  if (!dsWorkspaceCancelTakeover(*owner.transfer, *owner.mode)) return false;
  owner.status = DS_OWNER_RESTORE_ENTRY;
  return true;
}

static boolean dsModeOwnerBeginLoad(DsModeOwner& owner) {
  owner.load = new (&owner.tasks->load) DsBootLoadTask;
  dsBootLoadInit(*owner.load);
  dsSongSettingsImageInit(*owner.image);
  if (!dsBootLoadBegin(*owner.load, *owner.boot, dsWorkspaceArena.dreamsequence.engine,
                       *owner.image, *owner.scratch, true)) return false;
  owner.status = DS_OWNER_LOADING;
  return true;
}

static boolean dsModeOwnerPendingStorage(const DsModeOwner& owner) {
  if (!owner.boot || owner.boot->status != DS_STORAGE_BOOT_READY) return false;
  for (byte i = 0; i < 3; ++i)
    if (owner.boot->stores[i].latestBank != owner.boot->stores[i].protectedBank) return true;
  return false;
}

static boolean dsModeOwnerStartBackground(DsModeOwner& owner) {
  if (owner.status != DS_OWNER_ACTIVE || owner.backgroundSaving || owner.backgroundFailed ||
      !owner.mode || !owner.save || !owner.image || !owner.scratch || !owner.boot || owner.mode->storageFence ||
      !dsModeOwnerPendingStorage(owner)) return false;
  dsBlankFinishInit(*owner.save);
  if (!dsModeBeginQueuedStorageFence(*owner.mode, *owner.save)) return false;
  if (!dsLiveEditReserve(*owner.boot)) {
    dsModeEndStorageFence(*owner.mode, *owner.save);
    return false;
  }
  if (!dsLiveBackgroundCommitBegin(*owner.save, *owner.boot, *owner.mode->engine, owner.manifest,
                                   *owner.image, *owner.scratch, true)) {
    owner.save->boot = owner.boot;
    owner.backgroundFailed = true;
    return false;
  }
  owner.backgroundSaving = true;
  return true;
}

// A root marker attempt is ambiguous and needs a fresh storage recovery.
boolean dsModeOwnerRetryBackground(DsModeOwner& owner, boolean producersStopped) {
  if (!owner.installed || owner.status != DS_OWNER_ACTIVE || !producersStopped || owner.backgroundSaving ||
      !owner.backgroundFailed || !owner.mode || !owner.save || !owner.boot || !owner.image || !owner.scratch ||
      !dsSurfaceActive() || dsSurfaceMode != owner.mode || owner.mode->storageFence != owner.save ||
      owner.boot->status != DS_STORAGE_BOOT_INCOMPLETE || !owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.save->live || owner.save->liveRootAttempted) return false;
  dsBlankFinishInit(*owner.save);
  if (!dsLiveBackgroundCommitBegin(*owner.save, *owner.boot, *owner.mode->engine, owner.manifest,
                                   *owner.image, *owner.scratch, true)) {
    owner.save->boot = owner.boot;
    return false;
  }
  owner.backgroundFailed = false;
  owner.backgroundSaving = true;
  return true;
}

// Playback must already be stopped; queued edit state remains in the workspace.
boolean dsModeOwnerPrepareBackgroundRecovery(DsModeOwner& owner, boolean producersStopped) {
  if (!owner.installed || owner.status != DS_OWNER_ACTIVE || !producersStopped || owner.backgroundSaving ||
      !owner.backgroundFailed || !owner.mode || !owner.save || !owner.boot || !owner.phase || !owner.mode->engine ||
      !owner.mode->grid || !owner.mode->panel || !dsSurfaceActive() || dsSurfaceMode != owner.mode ||
      dsSurfacePlayback != DS_SURFACE_STOPPED || owner.mode->storageFence != owner.save ||
      owner.boot->status != DS_STORAGE_BOOT_INCOMPLETE || owner.boot->liveReserved || owner.boot->liveWriter ||
      owner.save->live || !owner.save->liveRootAttempted || dsSurfaceRuntimeBusy() ||
      (owner.mode->asyncEngine && owner.mode->asyncEngine->runtime.timelineOwned) || owner.mode->liveShiftServicing ||
      owner.mode->directGeneratorPending || owner.mode->midiStopPending || owner.mode->midiTransportActive ||
      owner.mode->midiResumePending || !dsSongStateQuiescent(*owner.mode->engine, false, true) ||
      (owner.mode->deferredPanel && (owner.mode->deferredPanel->state == DS_DEFER_SESSION_EDITING ||
       owner.mode->deferredPanel->state == DS_DEFER_SESSION_COMMITTING || owner.mode->deferredPanel->pending.owner)) ||
      owner.phase->owner || owner.phase->reader.backing.snapshot) return false;
  for (byte i = 0; i < 5; ++i) if (owner.boot->stores[i].pins) return false;
  for (byte i = 0; i < 4; ++i) if (owner.mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (owner.mode->grid->owner[i]) return false;
  dsSurfaceUnbind(*owner.mode);
  owner.checkpoint = true;
  owner.status = DS_OWNER_SAVE_FAILED;
  return true;
}

// outputDelivered means the unchanged physical MIDI route has transmitted all
// pending output. producersStopped covers every non-mode producer and callback.
DsModeOwnerStatus dsModeOwnerService(DsModeOwner& owner, uint32_t now, uint16_t budget,
                                     boolean outputDelivered, boolean producersStopped) {
  if (!owner.installed || owner.generationScratchActive || !budget || budget > 512 || !producersStopped) return owner.status;
  DsMode& mode = *owner.mode;
  DsWorkspaceTransfer& transfer = *owner.transfer;
  if (owner.backgroundSaving) {
    DsBlankFinishStatus status = dsBlankFinishService(*owner.save);
    if (status == DS_BLANK_FINISH_DONE) {
      owner.backgroundSaving = false;
      if (!dsModeEndStorageFence(mode, *owner.save)) owner.backgroundFailed = true;
    }
    else if (status == DS_BLANK_FINISH_FAILED || status == DS_BLANK_FINISH_CANCELLED) {
      owner.backgroundSaving = false;
      owner.backgroundFailed = true;
    }
    return owner.status;
  }
  if (owner.status == DS_OWNER_ACTIVE && dsSurfaceActive() && dsSurfaceMode == &mode &&
      dsSurfacePlayback == DS_SURFACE_FAULT) {
    owner.status = DS_OWNER_FAULTED;
    return owner.status;
  }
  if ((owner.status == DS_OWNER_ACTIVE || owner.status == DS_OWNER_STOPPING) && mode.phase == DS_MODE_FAULT) {
    if (!dsModeRequestExit(mode)) return owner.status;
    owner.failed = true;
    owner.status = DS_OWNER_LEAVING;
  }
  if ((owner.status == DS_OWNER_ACTIVE || owner.status == DS_OWNER_STOPPING) && mode.phase == DS_MODE_LEAVING) {
    owner.failed = true;
    owner.status = DS_OWNER_LEAVING;
  }
  if (owner.status == DS_OWNER_ACTIVE) {
    if (!owner.backgroundFailed) dsModeOwnerStartBackground(owner);
  }
  else if (owner.status == DS_OWNER_REQUESTED) {
    if (!dsModeOwnerStorageSelectable(owner) || !dsModeRequestEnter(mode, LINNMODEL, true))
      owner.status = DS_OWNER_FAILED;
    else if (!dsModeBeginOrdinaryCleanup(mode, true)) {
      dsModeRequestExit(mode);
      owner.status = DS_OWNER_FAILED;
    }
    else owner.status = DS_OWNER_CLEANUP;
  }
  else if (owner.status == DS_OWNER_CLEANUP) {
    dsModeServiceOrdinaryCleanup(mode, budget);
    if (mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_DONE &&
        mode.sequencerCleanup.phase == DS_SEQ_CLEANUP_DONE) owner.status = DS_OWNER_WAIT_OUTPUT;
  }
  else if (owner.status == DS_OWNER_WAIT_OUTPUT) {
    if (!outputDelivered) return owner.status;
    if (owner.cancelRequested) {
      if (!dsModeRequestExit(mode)) return owner.status;
      owner.status = DS_OWNER_IDLE;
    }
    else if (dsWorkspaceBeginTakeover(transfer, mode, true)) owner.status = DS_OWNER_TAKEOVER;
  }
  else if (owner.status == DS_OWNER_TAKEOVER) {
    if (owner.cancelRequested) dsModeOwnerCancelTakeover(owner);
    else if (dsWorkspaceServiceTakeover(transfer, budget) && transfer.phase == DS_TRANSFER_READY)
      owner.status = DS_OWNER_PREPARE;
  }
  else if (owner.status == DS_OWNER_PREPARE) {
    if (owner.cancelRequested) dsModeOwnerCancelTakeover(owner);
    else if (owner.boot->status == DS_STORAGE_BOOT_EMPTY && owner.fresh) {
      if (!dsWorkspacePrepareBlankCandidate(transfer, mode, *owner.boot, *owner.phase, *owner.chords,
            now, owner.tempo, owner.divisions, owner.swings, owner.seed, owner.watchdog, owner.maxBacklog)) {
        owner.failed = true;
        dsModeOwnerCancelTakeover(owner);
      }
      else {
        DsStoreDevice device = dsModeOwnerDevice(owner);
        owner.save = new (&owner.tasks->save) DsBlankFinishTask;
        dsSongSettingsImageInit(*owner.image);
        if (!dsStorageStartupBegin(owner.fresh->startup, *owner.boot, owner.fresh->blank, *owner.save,
              dsWorkspaceArena.dreamsequence.engine, *owner.image, *owner.scratch, device, true)) {
          owner.failed = true;
          dsModeOwnerCancelTakeover(owner);
        }
        else owner.status = DS_OWNER_BOOTSTRAPPING;
      }
    }
    else if (!dsWorkspacePrepareBootCandidate(transfer, mode, *owner.boot, *owner.phase, *owner.chords,
               now, owner.tempo, owner.divisions, owner.swings, owner.seed, owner.watchdog, owner.maxBacklog) ||
             !dsModeOwnerBeginLoad(owner)) {
      owner.failed = true;
      dsModeOwnerCancelTakeover(owner);
    }
  }
  else if (owner.status == DS_OWNER_BOOTSTRAPPING) {
    if (owner.cancelRequested) dsStorageStartupCancel(owner.fresh->startup);
    DsStorageStartupStatus status = dsStorageStartupService(owner.fresh->startup);
    if (status == DS_STARTUP_READY) {
      owner.fresh = NULL;
      if (owner.cancelRequested) dsModeOwnerCancelTakeover(owner);
      else if (!dsWorkspaceBindFreshBoot(transfer, mode, *owner.boot, *owner.phase, *owner.chords) ||
               !dsModeOwnerBeginLoad(owner)) {
        owner.failed = true;
        dsModeOwnerCancelTakeover(owner);
      }
    }
    else if (status == DS_STARTUP_FAILED || status == DS_STARTUP_INCOMPLETE ||
             status == DS_STARTUP_EMPTY || status == DS_STARTUP_CANCELLED) {
      owner.fresh = NULL;
      if (status != DS_STARTUP_CANCELLED) owner.failed = true;
      else owner.rescanAfterCancel = true;
      dsModeOwnerCancelTakeover(owner);
    }
  }
  else if (owner.status == DS_OWNER_LOADING) {
    if (owner.cancelRequested) dsModeOwnerCancelTakeover(owner);
    else {
      DsBootLoadStatus status = dsBootLoadService(*owner.load);
      if (status == DS_BOOT_LOAD_DONE) {
        if (dsWorkspaceActivateBootSong(transfer, mode, *owner.load, *owner.phase, *owner.chords, owner.eventBudget)) {
          owner.manifest = owner.load->manifest;
          owner.phase->manifest = &owner.manifest;
          mode.storageBoot = owner.boot;
          owner.save = new (&owner.tasks->save) DsBlankFinishTask;
          dsBlankFinishInit(*owner.save);
          owner.status = DS_OWNER_ACTIVE;
          if ((!!owner.configuredPanelScratch != !!owner.configuredPanelSession) ||
              (owner.configuredPanelScratch &&
               !dsModeOwnerAttachDeferredScratch(owner, *owner.configuredPanelScratch, *owner.configuredPanelSession)) ||
              (owner.arenaPanelScratch && !dsModeOwnerAttachDeferredScratch(owner,
                dsWorkspaceArena.dreamsequence.panelScratch, dsWorkspaceArena.dreamsequence.deferredPanel)) ||
              (!!owner.configuredMappedShift != !!owner.configuredMappedEvent) ||
              (!!owner.configuredMappedShift != !!owner.configuredEventGrid) ||
              ((owner.configuredMappedShift || owner.arenaEventEditor) && !dsModeOwnerAttachEventEditor(owner))) {
            owner.failed = true;
            owner.status = dsModeRequestExit(mode) ? DS_OWNER_LEAVING : DS_OWNER_FAILED;
          }
        }
        else {
          owner.failed = true;
          if (mode.phase == DS_MODE_LEAVING) owner.status = DS_OWNER_LEAVING;
          else if (mode.phase == DS_MODE_ACTIVE)
            owner.status = dsModeRequestExit(mode) ? DS_OWNER_LEAVING : DS_OWNER_FAILED;
          else dsModeOwnerCancelTakeover(owner);
        }
      }
      else if (status == DS_BOOT_LOAD_FAILED || status == DS_BOOT_LOAD_UNSUPPORTED || status == DS_BOOT_LOAD_CANCELLED) {
        owner.failed = true;
        if (dsWorkspaceCancelTakeover(transfer, mode)) owner.status = DS_OWNER_RESTORE_ENTRY;
      }
    }
  }
  else if (owner.status == DS_OWNER_STOPPING) {
    if (dsSurfacePlayback == DS_SURFACE_FAULT) {
      owner.status = DS_OWNER_FAULTED;
      return owner.status;
    }
    if (dsSurfacePlayback != DS_SURFACE_STOPPED) {
      dsSurfaceRequestStop();
      return owner.status;
    }
    if (!(owner.checkpoint ? dsModeFreezeForCheckpoint(mode) : dsModeFreezeForSave(mode))) return owner.status;
    if (!dsLiveEditReserve(*owner.boot)) { owner.status = DS_OWNER_SAVE_FAILED; return owner.status; }
    dsBlankFinishInit(*owner.save);
    if (!dsLiveCommitBegin(*owner.save, *owner.boot, *mode.engine, owner.manifest, *owner.image, *owner.scratch)) {
      owner.status = DS_OWNER_SAVE_FAILED;
      return owner.status;
    }
    owner.status = DS_OWNER_SAVING;
  }
  else if (owner.status == DS_OWNER_SAVING) {
    DsBlankFinishStatus status = dsBlankFinishService(*owner.save);
    if (status == DS_BLANK_FINISH_DONE) dsModeOwnerFinishSave(owner);
    else if (status == DS_BLANK_FINISH_FAILED || status == DS_BLANK_FINISH_CANCELLED)
      owner.status = DS_OWNER_SAVE_FAILED;
  }
  else if (owner.status == DS_OWNER_RECOVERING) {
    DsStorageBootStatus status = dsStorageBootService(*owner.recoveryScan);
    if (status == DS_STORAGE_BOOT_READY) { owner.recoveryVerified = true; owner.status = DS_OWNER_SAVE_FAILED; }
    else if (status == DS_STORAGE_BOOT_FAILED || status == DS_STORAGE_BOOT_CANCELLED ||
             status == DS_STORAGE_BOOT_EMPTY || status == DS_STORAGE_BOOT_INCOMPLETE) {
      dsModeOwnerReleaseRecovery(owner);
      owner.status = DS_OWNER_SAVE_FAILED;
    }
  }
  else if (owner.status == DS_OWNER_LEAVING) {
    if (owner.panelSession && !dsModeOwnerReleaseDeferredScratch(owner)) return owner.status;
    if (dsModeServiceExit(mode, 2048) && mode.phase == DS_MODE_RESTORE_READY) owner.status = DS_OWNER_WAIT_EXIT;
  }
  else if (owner.status == DS_OWNER_WAIT_EXIT) {
    if (outputDelivered && producersStopped && !owner.phase->owner && !owner.phase->reader.backing.snapshot &&
        dsWorkspaceBeginRestore(transfer, mode, true, true)) owner.status = DS_OWNER_RESTORE_EXIT;
  }
  else if (owner.status == DS_OWNER_RESTORE_ENTRY || owner.status == DS_OWNER_RESTORE_EXIT) {
    if (!dsWorkspaceServiceRestore(transfer, budget) || transfer.phase != DS_TRANSFER_RESTORED) return owner.status;
    boolean finished = owner.status == DS_OWNER_RESTORE_EXIT ? dsWorkspaceFinishExit(transfer, mode) : dsModeRequestExit(mode);
    if (!finished || !dsWorkspaceTransferInit(transfer)) { owner.status = DS_OWNER_FAILED; return owner.status; }
    memset(owner.phase, 0, sizeof(*owner.phase));
    memset(owner.chords, 0, sizeof(*owner.chords));
    if (owner.rescanAfterCancel && !owner.failed) {
      owner.rescanAfterCancel = false;
      DsStoreDevice device = dsModeOwnerDevice(owner);
      owner.status = dsStorageBootInit(*owner.boot, device) && dsStorageBootBegin(*owner.boot) ?
        DS_OWNER_RESCANNING : DS_OWNER_FAILED;
    }
    else owner.status = owner.failed ? DS_OWNER_FAILED : DS_OWNER_IDLE;
  }
  else if (owner.status == DS_OWNER_RESCANNING) {
    DsStorageBootStatus status = dsStorageBootService(*owner.boot);
    if (status == DS_STORAGE_BOOT_READY || status == DS_STORAGE_BOOT_EMPTY || status == DS_STORAGE_BOOT_INCOMPLETE)
      owner.status = DS_OWNER_IDLE;
    else if (status == DS_STORAGE_BOOT_FAILED || status == DS_STORAGE_BOOT_CANCELLED) owner.status = DS_OWNER_FAILED;
  }
  return owner.status;
}

// The caller must keep all producers stopped and the configured DIN route
// applied until the owner completes the transition.
DsModeOwnerStatus dsModeOwnerServiceDin(DsModeOwner& owner, uint32_t now, uint16_t budget,
                                        boolean producersStopped) {
  boolean delivered = producersStopped && dsMidiDinOutputDrained();
  return dsModeOwnerService(owner, now, budget, delivered, producersStopped);
}
