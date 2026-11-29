/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The task is outside the arena so exit can cancel it before restoring mappings.
boolean dsModeAttachLiveShift(DsMode& mode, DsLiveArrangerShift& task) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.liveShift || mode.liveChord || mode.mappedShift || mode.liveShiftServicing ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || task.status != DS_LIVE_SHIFT_IDLE) return false;
  mode.liveShift = &task;
  mode.liveShiftLastService = micros() - 1000;
  return true;
}

boolean dsModeAttachLiveChord(DsMode& mode, DsLiveChordRotation& task) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.liveShift || mode.liveChord || mode.liveShiftServicing ||
      (mode.mappedShift && dsModeArrangerShiftBusy(mode)) ||
      (!dsWorkspaceOutsideArena(&task, sizeof(task)) && !dsWorkspaceEventObject(mode, &task, sizeof(task))) ||
      task.status != DS_LIVE_CHORD_IDLE) return false;
  mode.liveChord = &task;
  mode.liveShiftLastService = micros() - 1000;
  return true;
}

static boolean dsModeStoresOverlap(const DsSnapshot& a, const DsSnapshot& b) {
  if (&a == &b) return true;
  if (a.device.context != b.device.context || a.device.read != b.device.read || a.device.write != b.device.write)
    return false;
  return !(a.device.base + a.device.size <= b.device.base || b.device.base + b.device.size <= a.device.base);
}

static boolean dsModeChordBusy(const DsMode& mode) {
  return mode.liveChord && (mode.liveChord->status == DS_LIVE_CHORD_RUNNING ||
    mode.liveChord->status == DS_LIVE_CHORD_CANCELLING || mode.liveChord->status == DS_LIVE_CHORD_CONFLICT_CANCELLING);
}

static boolean dsModeMappedBusy(const DsMode& mode) {
  if (!mode.mappedShift) return false;
  DsMappedShiftStatus status = mode.mappedShift->status;
  return status == DS_MAPPED_SHIFT_CHECKING || status == DS_MAPPED_SHIFT_WRITING ||
    status == DS_MAPPED_SHIFT_VERIFYING || status == DS_MAPPED_SHIFT_WAITING ||
    status == DS_MAPPED_SHIFT_CANCELLING || status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING;
}

static boolean dsModeMappedEventBusy(const DsMode& mode) {
  if (!mode.mappedEvent) return false;
  DsMappedEventEditStatus status = mode.mappedEvent->status;
  return status >= DS_MAPPED_EVENT_CHECKING && status <= DS_MAPPED_EVENT_CANCELLING;
}

static boolean dsModeMaskBusy(const DsMode& mode) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return mode.maskTransfer && mode.maskTransfer->status >= DS_MASK_TRANSFER_READING &&
    mode.maskTransfer->status <= DS_MASK_TRANSFER_CANCELLING;
#else
  return false;
#endif
}

boolean dsModeMaskTransferBusy(const DsMode& mode) { return dsModeMaskBusy(mode); }

boolean dsModeStoragePending(const DsMode& mode) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!mode.storageBoot) return false;
  if (mode.storageBoot->status != DS_STORAGE_BOOT_READY) return true;
  for (byte i = 0; i < 3; ++i)
    if (mode.storageBoot->stores[i].latestBank != mode.storageBoot->stores[i].protectedBank) return true;
#endif
  return false;
}

// The caller owns all storage regions and uses this token until publication or recovery.
static boolean dsModeBeginFence(DsMode& mode, DsBlankFinishTask& task, boolean queued) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !dsSurfaceActive() || dsSurfaceMode != &mode ||
      mode.storageFence || (mode.deferredPanel && mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING) ||
      task.status != DS_BLANK_FINISH_IDLE || task.live || task.boot ||
      !dsWorkspaceOutsideArena(&task, sizeof(task)) || dsStoreOverlaps(&task, sizeof(task), &mode, sizeof(mode)) ||
      mode.liveShiftServicing || (!queued && (mode.copyQueueCount || mode.copySource)) || dsModeArrangerShiftBusy(mode) ||
      dsModeMaskBusy(mode) || mode.engine->randomOwner || mode.directGeneratorPending ||
      (mode.asyncEngine && (mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.active)) ||
      (mode.mappedPhase && (mode.mappedPhase->publishBarrier || mode.mappedPhase->owner)) ||
      (mode.mappedShift && mode.mappedShift->status != DS_MAPPED_SHIFT_IDLE && mode.mappedShift->status != DS_MAPPED_SHIFT_DONE) ||
      (mode.mappedEvent && mode.mappedEvent->status != DS_MAPPED_EVENT_IDLE && mode.mappedEvent->status != DS_MAPPED_EVENT_DONE) ||
      (mode.mappedEditor && mode.mappedEditor->status != DS_MAPPED_EDITOR_CLEAN && mode.mappedEditor->status != DS_MAPPED_EDITOR_DIRTY) ||
      (mode.mappedEventGrid && (mode.mappedEventGrid->status == DS_MAPPED_GRID_SCANNING || mode.mappedEventGrid->metadataPinned ||
       mode.mappedEventGrid->reader.backing.snapshot || (!queued && (mode.mappedEventGrid->copyHeld || mode.mappedEventGrid->copyCount)) ||
       mode.mappedEventGrid->copyRunning))) return false;
  mode.storageFence = &task;
  return true;
}

boolean dsModeBeginStorageFence(DsMode& mode, DsBlankFinishTask& task) { return dsModeBeginFence(mode, task, false); }
boolean dsModeBeginQueuedStorageFence(DsMode& mode, DsBlankFinishTask& task) {
  return dsModeStoragePending(mode) && dsModeBeginFence(mode, task, true);
}

boolean dsModeEndStorageFence(DsMode& mode, DsBlankFinishTask& task) {
  if (mode.storageFence != &task || task.live || task.status == DS_BLANK_FINISH_SAVING ||
      task.status == DS_BLANK_FINISH_ROOT || (task.boot && (task.boot->status != DS_STORAGE_BOOT_READY ||
      task.boot->liveReserved || task.boot->liveWriter))) return false;
  mode.storageFence = NULL;
  return true;
}

boolean dsModeMaskLoadBusy(const DsMode& mode) {
  return mode.maskTransfer && (mode.maskTransfer->status == DS_MASK_TRANSFER_READING ||
                               mode.maskTransfer->status == DS_MASK_TRANSFER_WAITING);
}

boolean dsModeAttachMaskStore(DsMode& mode, DsMaskBankTransfer& task, DsSnapshot& snapshot) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.maskTransfer || mode.maskStore || mode.liveShiftServicing ||
      task.status != DS_MASK_TRANSFER_IDLE || !dsWorkspaceOutsideArena(&task, sizeof(task)) ||
      !dsWorkspaceOutsideArena(&snapshot, sizeof(snapshot)) ||
      (snapshot.status != DS_SNAPSHOT_READY && snapshot.status != DS_SNAPSHOT_EMPTY) ||
      snapshot.bankSize < DS_MASK_BANK_BYTES + 24 ||
      (mode.chordStore && dsModeStoresOverlap(snapshot, *mode.chordStore)) ||
      (mode.shiftStore && dsModeStoresOverlap(snapshot, *mode.shiftStore)) ||
      (mode.mappedPhase && (dsModeStoresOverlap(snapshot, *mode.mappedPhase->metadata) ||
                            dsModeStoresOverlap(snapshot, *mode.mappedPhase->backing)))) return false;
  mode.maskTransfer = &task;
  mode.maskStore = &snapshot;
  mode.liveShiftLastService = micros() - 1000;
  return true;
}

DsPanelResult dsModeRequestMaskTransfer(DsMode& mode, boolean load) {
  if (mode.stockRecords) return dsStockFileSurfaceMasks(mode, load);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.maskTransfer || !mode.maskStore) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || dsModeMaskBusy(mode) || dsModeChordBusy(mode) || dsModeMappedBusy(mode) ||
      dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.enabled || mode.engine->runtime.lattice.pulsing ||
      (dsSurfaceActive() && dsSurfaceMode == &mode && dsSurfacePlayback != DS_SURFACE_STOPPED)) return DS_PANEL_BUSY;
  boolean ok = load ? dsMaskTransferBeginLoad(*mode.maskTransfer, *mode.maskStore, *mode.engine) :
                      dsMaskTransferBeginSave(*mode.maskTransfer, *mode.maskStore, *mode.engine);
  return ok ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

boolean dsModeAttachMappedShift(DsMode& mode, DsMappedShift& task, DsMappedEventPhase& phase) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.asyncEngine || mode.liveShift || dsModeChordBusy(mode) ||
      mode.mappedShift || mode.liveShiftServicing || task.status != DS_MAPPED_SHIFT_IDLE ||
      (!dsWorkspaceOutsideArena(&task, sizeof(task)) && !dsWorkspaceEventObject(mode, &task, sizeof(task))) || !dsWorkspaceOutsideArena(&phase, sizeof(phase)) ||
      !phase.metadata || !phase.backing || !phase.manifest ||
      !dsWorkspaceOutsideArena(phase.metadata, sizeof(*phase.metadata)) ||
      !dsWorkspaceOutsideArena(phase.backing, sizeof(*phase.backing)) ||
      !dsWorkspaceOutsideArena(phase.manifest, sizeof(*phase.manifest)) ||
      !dsMappedManifestMatches(*phase.manifest, *phase.backing) || phase.metadata->status != DS_SNAPSHOT_READY ||
      memcmp(phase.manifest->arranger, mode.engine->arranger.raw, 64) ||
      (mode.maskStore && (dsModeStoresOverlap(*mode.maskStore, *phase.metadata) ||
                          dsModeStoresOverlap(*mode.maskStore, *phase.backing))) ||
      (mode.chordStore && (dsModeStoresOverlap(*mode.chordStore, *phase.metadata) ||
                           dsModeStoresOverlap(*mode.chordStore, *phase.backing)))) return false;
  DsEventAsyncOps expected = dsMappedEventPhaseOperations(phase);
  DsEventAsyncOps& active = mode.asyncEngine->eventOps;
  if (mode.asyncEngine->engine != mode.engine || active.context != expected.context || active.read != expected.read ||
      active.draw != expected.draw || active.begin != expected.begin || active.poll != expected.poll ||
      active.cancel != expected.cancel || active.lease != expected.lease) return false;
  mode.mappedShift = &task;
  mode.mappedPhase = &phase;
  mode.liveShiftLastService = micros() - 1000;
  return true;
}

boolean dsModeAttachMappedEventEdit(DsMode& mode, DsMappedEventEdit& task) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.mappedShift || !mode.mappedPhase || mode.mappedEvent ||
      mode.liveShiftServicing || dsModeChordBusy(mode) || dsModeMappedBusy(mode) || mode.mappedPhase->publishBarrier ||
      task.status != DS_MAPPED_EVENT_IDLE ||
      (!dsWorkspaceOutsideArena(&task, sizeof(task)) && !dsWorkspaceEventObject(mode, &task, sizeof(task)))) return false;
  mode.mappedEvent = &task;
  return true;
}

// The caller validates target-specific event semantics before requesting storage.
DsPanelResult dsModeRequestMappedEventEdit(DsMode& mode, byte segment, byte step, byte lane, const DsEventRecord* event) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.mappedEvent || !mode.mappedPhase ||
      segment < 1 || segment > 64 || step < 1 || step > 16 || lane < 1 || lane > 15) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || dsModeChordBusy(mode) || dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) ||
      mode.engine->runtime.lattice.pulsing) return DS_PANEL_BUSY;
  if (!event && mode.mappedPhase->manifest->map.segment[segment - 1] == 255) return DS_PANEL_APPLIED;
  return dsMappedEventEditBegin(*mode.mappedEvent, *mode.mappedPhase, *mode.engine, segment, step, lane, event) ?
    DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

DsPanelResult dsModeRequestMappedSegmentCopy(DsMode& mode, byte source, byte destination, byte pattern) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.mappedEvent || !mode.mappedPhase ||
      !mode.mappedPhase->manifest || source < 1 || source > 64 || destination < 1 || destination > 64 || pattern > 4)
    return DS_PANEL_UNSUPPORTED;
  if (!pattern && source == destination) return DS_PANEL_IGNORED;
  if (!mode.liveShiftServicing && (dsModeMappedEventBusy(mode) || mode.mappedEvent->status == DS_MAPPED_EVENT_DONE) &&
      mode.mappedEvent->copySegment &&
      mode.copySource == source && mode.copyQueueCount < 128) {
    byte index = (mode.copyQueueHead + mode.copyQueueCount) & 127;
    mode.copyQueue[index] = (destination - 1) | ((uint16_t)pattern << 6);
    ++mode.copyQueueCount;
    return DS_PANEL_APPLIED;
  }
  if (mode.storageFence) return DS_PANEL_BUSY;
  if (dsModeStoragePending(mode)) return DS_PANEL_BUSY;
  if (mode.liveShiftServicing || dsModeChordBusy(mode) || dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) ||
      mode.engine->runtime.lattice.pulsing || mode.mappedEditor ||
      (mode.mappedEventGrid && mode.mappedEventGrid->active)) return DS_PANEL_BUSY;
  const DsEventSegmentMap& map = mode.mappedPhase->manifest->map;
  if (!pattern && map.segment[source - 1] == 255 && map.segment[destination - 1] == 255) return DS_PANEL_IGNORED;
  if (!dsMappedEventSegmentCopyBegin(*mode.mappedEvent, *mode.mappedPhase, *mode.engine, source, destination, pattern))
    return DS_PANEL_ERROR;
  mode.copySource = source;
  mode.copyQueueFailed = false;
  return DS_PANEL_APPLIED;
}

boolean dsModeArrangerShiftAvailable(const DsMode& mode) {
  if (mode.stockRecords) return true;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return (mode.liveShift && mode.shiftStore && !mode.mappedShift) ||
    (mode.mappedShift && mode.mappedPhase && !mode.liveShift);
#else
  return false;
#endif
}

boolean dsModeArrangerShiftBusy(const DsMode& mode) {
  if (mode.storageFence || mode.liveShiftServicing || !mode.engine || mode.engine->runtime.lattice.pulsing) return true;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (dsModeChordBusy(mode) || dsModeMappedEventBusy(mode)) return true;
  if (mode.mappedShift) return dsModeMappedBusy(mode);
  return mode.liveShift && (mode.liveShift->status == DS_LIVE_SHIFT_RUNNING ||
    mode.liveShift->status == DS_LIVE_SHIFT_CANCELLING || mode.liveShift->status == DS_LIVE_SHIFT_CONFLICT_CANCELLING);
#else
  return false;
#endif
}

boolean dsModeConfigureArrangerStorage(DsMode& mode, DsSnapshot& snapshot, uint32_t arrangerOffset, uint32_t eventOffset) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.liveShiftServicing ||
      mode.liveChord || mode.mappedShift || !mode.liveShift || mode.liveShift->status != DS_LIVE_SHIFT_IDLE ||
      !dsWorkspaceOutsideArena(&snapshot, sizeof(snapshot)) || snapshot.status != DS_SNAPSHOT_READY ||
      !dsSnapshotReadable(snapshot) || arrangerOffset > snapshot.latestLength ||
      (mode.maskStore && dsModeStoresOverlap(snapshot, *mode.maskStore)) ||
      64 > snapshot.latestLength - arrangerOffset || eventOffset > snapshot.latestLength ||
      DS_EVENT_STORE_BYTES > snapshot.latestLength - eventOffset ||
      !(arrangerOffset + 64 <= eventOffset || eventOffset + DS_EVENT_STORE_BYTES <= arrangerOffset)) return false;
  mode.shiftStore = &snapshot;
  mode.shiftArrangerOffset = arrangerOffset;
  mode.shiftEventOffset = eventOffset;
  return true;
}

DsPanelResult dsModeRequestArrangerShift(DsMode& mode, byte segment, int8_t amount) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.grid || !dsModeArrangerShiftAvailable(mode) ||
      segment < 1 || segment > 64 || !amount || amount < -64 || amount > 64) return DS_PANEL_UNSUPPORTED;
  if (mode.stockRecords) return dsStockShiftSegments(mode, segment, amount);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (dsModeStoragePending(mode) || dsModeArrangerShiftBusy(mode)) return DS_PANEL_BUSY;
  if (mode.mappedShift) {
    DsMappedEventPhase& phase = *mode.mappedPhase;
    return dsMappedShiftBegin(*mode.mappedShift, *mode.engine, *phase.metadata, *phase.backing,
                              *phase.manifest, segment, amount) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
  }
  if (!dsLiveArrangerShiftBegin(*mode.liveShift, *mode.engine, *mode.shiftStore,
                                 mode.shiftArrangerOffset, mode.shiftEventOffset, segment, amount)) return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

DsPanelResult dsModeRequestMappedArrangerPattern(DsMode& mode, byte segment, byte pattern) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.grid || !mode.mappedShift || !mode.mappedPhase ||
      segment < 1 || segment > 64 || pattern < 1 || pattern > 4) return DS_PANEL_UNSUPPORTED;
  if (dsModeStoragePending(mode) || dsModeArrangerShiftBusy(mode)) return DS_PANEL_BUSY;
  DsMappedEventPhase& phase = *mode.mappedPhase;
  return dsMappedAssignBegin(*mode.mappedShift, *mode.engine, *phase.metadata, *phase.backing,
                              *phase.manifest, segment, pattern) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

// The caller must validate the song layout and keep the snapshot alive.
boolean dsModeConfigureChordStorage(DsMode& mode, DsSnapshot& snapshot, uint32_t patternOffset, uint32_t chordOffset) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || mode.liveShiftServicing ||
      mode.liveShift || dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || !mode.liveChord || mode.liveChord->status != DS_LIVE_CHORD_IDLE ||
      !dsWorkspaceOutsideArena(&snapshot, sizeof(snapshot)) || snapshot.status != DS_SNAPSHOT_READY ||
      (mode.mappedPhase && (dsModeStoresOverlap(snapshot, *mode.mappedPhase->metadata) ||
                            dsModeStoresOverlap(snapshot, *mode.mappedPhase->backing))) ||
      (mode.maskStore && dsModeStoresOverlap(snapshot, *mode.maskStore)) ||
      !dsSnapshotReadable(snapshot) || patternOffset > snapshot.latestLength ||
      64 > snapshot.latestLength - patternOffset || chordOffset > snapshot.latestLength ||
      DS_CHORD_STORE_BYTES > snapshot.latestLength - chordOffset ||
      !(patternOffset + 64 <= chordOffset || chordOffset + DS_CHORD_STORE_BYTES <= patternOffset)) return false;
  mode.chordStore = &snapshot;
  mode.chordPatternOffset = patternOffset;
  mode.chordDataOffset = chordOffset;
  return true;
}

// The active song's chord bank is separate from the pattern snapshot used by
// the older rotation coordinator. The owner checkpoints a published bank.
DsPanelResult dsModeRequestCustomChord(DsMode& mode, byte scale, byte pattern, byte degree,
                                      byte step, byte name, uint32_t intervals) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.liveChord || !mode.storageBoot ||
      !mode.engine->chordLookupContext) return DS_PANEL_UNSUPPORTED;
  DsChordSnapshotReader* reader = NULL;
  if (mode.engine->chordLookup == dsChordSnapshotLookup)
    reader = (DsChordSnapshotReader*)mode.engine->chordLookupContext;
  else if (mode.engine->chordLookup == dsChordQuickLookup && mode.chordEditor && mode.chordEditor->quick &&
           mode.engine->chordLookupContext == mode.chordEditor)
    reader = &mode.chordEditor->reader;
  if (!reader || reader->snapshot != &mode.storageBoot->stores[1] || reader->chordOffset != 0) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || mode.liveShift ||
      dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.pulsing ||
      dsModeChordBusy(mode)) return DS_PANEL_BUSY;
  if (!dsLiveCustomChordBegin(*mode.liveChord, *mode.engine, *reader->snapshot, reader->chordOffset,
                              scale, pattern, degree, step, name, intervals)) return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsModeRequestChordPropagation(DsMode& mode, byte scale, byte pattern, byte degree, byte step) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.liveChord || !mode.storageBoot ||
      mode.engine->chordLookup != dsChordSnapshotLookup || !mode.engine->chordLookupContext)
    return DS_PANEL_UNSUPPORTED;
  DsChordSnapshotReader& reader = *(DsChordSnapshotReader*)mode.engine->chordLookupContext;
  if (reader.snapshot != &mode.storageBoot->stores[1] || reader.chordOffset != 0) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || mode.liveShift ||
      dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.pulsing ||
      dsModeChordBusy(mode)) return DS_PANEL_BUSY;
  if (!dsLiveChordPropagationBegin(*mode.liveChord, *mode.engine, *reader.snapshot, reader.chordOffset,
                                   scale, pattern, degree, step)) return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsModeRequestChordPropagationValue(DsMode& mode, byte scale, byte degree, byte name, uint32_t intervals) {
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.liveChord || !mode.storageBoot || !mode.chordEditor ||
      !mode.chordEditor->quick || mode.liveChord != &mode.chordEditor->task ||
      mode.engine->chordLookup != dsChordQuickLookup || mode.engine->chordLookupContext != mode.chordEditor)
    return DS_PANEL_UNSUPPORTED;
  DsChordSnapshotReader& reader = mode.chordEditor->reader;
  if (reader.snapshot != &mode.storageBoot->stores[1] || reader.chordOffset != 0 ||
      scale < 1 || scale > 9 || degree != mode.chordEditor->degree) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || mode.liveShift ||
      dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.pulsing ||
      dsModeChordBusy(mode)) return DS_PANEL_BUSY;
  if (!dsLiveChordPropagationValueBegin(*mode.liveChord, *mode.engine, *reader.snapshot, reader.chordOffset,
                                        scale, degree, name, intervals)) return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsModeRequestChordRotation(DsMode& mode, int8_t delta, boolean loop) {
  if (mode.stockRecords) return dsStockTransformChordPattern(mode, delta, loop, false);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.grid || !mode.liveChord || !mode.chordStore ||
      (delta != -1 && delta != 1)) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || mode.liveShift || dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.pulsing ||
      mode.liveChord->status == DS_LIVE_CHORD_RUNNING || mode.liveChord->status == DS_LIVE_CHORD_CANCELLING ||
      mode.liveChord->status == DS_LIVE_CHORD_CONFLICT_CANCELLING) return DS_PANEL_BUSY;
  byte pattern = mode.engine->chord.activePattern;
  if (pattern > 3 || mode.engine->chord.lengths[pattern] < 1 || mode.engine->chord.lengths[pattern] > 16)
    return DS_PANEL_ERROR;
  if (loop && mode.engine->chord.lengths[pattern] == 1) return DS_PANEL_APPLIED;
  if (!dsLiveChordRotationBegin(*mode.liveChord, *mode.engine, *mode.chordStore,
                                 mode.chordPatternOffset, mode.chordDataOffset, pattern, delta, loop))
    return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

DsPanelResult dsModeRequestChordTranspose(DsMode& mode, int8_t delta) {
  if (mode.stockRecords) return dsStockTransformChordPattern(mode, delta, false, true);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (mode.phase != DS_MODE_ACTIVE || !mode.engine || !mode.grid || !mode.liveChord || !mode.chordStore ||
      (delta != -1 && delta != 1)) return DS_PANEL_UNSUPPORTED;
  if (mode.storageFence || dsModeStoragePending(mode) || mode.liveShiftServicing || mode.liveShift || dsModeMappedBusy(mode) || dsModeMappedEventBusy(mode) || mode.engine->runtime.lattice.pulsing ||
      mode.liveChord->status == DS_LIVE_CHORD_RUNNING || mode.liveChord->status == DS_LIVE_CHORD_CANCELLING ||
      mode.liveChord->status == DS_LIVE_CHORD_CONFLICT_CANCELLING) return DS_PANEL_BUSY;
  if (!dsLiveChordTransposeBegin(*mode.liveChord, *mode.engine, *mode.chordStore,
                                  mode.chordPatternOffset, mode.chordDataOffset, mode.engine->chord.activePattern))
    return DS_PANEL_ERROR;
  return DS_PANEL_APPLIED;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

// One service per millisecond, with no re-entry through device callbacks.
boolean dsModeServiceLiveShift(DsMode& mode, uint32_t now) {
  if (dsIntegrationRunnerGenerationScratchActive(mode)) return false;
  if (mode.phase != DS_MODE_ACTIVE || (!mode.liveShift && !mode.liveChord && !mode.mappedShift && !mode.maskTransfer) ||
      (mode.liveShift && mode.liveChord) || (mode.mappedShift && mode.liveShift) ||
      (dsModeMappedBusy(mode) && dsModeChordBusy(mode)) ||
      (dsModeMappedEventBusy(mode) && (dsModeMappedBusy(mode) || dsModeChordBusy(mode) || mode.liveShift)) ||
      mode.liveShiftServicing || !mode.engine) return false;
  if (mode.liveShift && mode.liveShift->status != DS_LIVE_SHIFT_IDLE && mode.liveShift->engine != mode.engine) return false;
  if (mode.liveChord && mode.liveChord->status != DS_LIVE_CHORD_IDLE && mode.liveChord->engine != mode.engine) return false;
  if (mode.mappedShift && mode.mappedShift->status != DS_MAPPED_SHIFT_IDLE && mode.mappedShift->engine != mode.engine) return false;
  if (mode.mappedEvent && mode.mappedEvent->status != DS_MAPPED_EVENT_IDLE && mode.mappedEvent->engine != mode.engine) return false;
  if ((uint32_t)(now - mode.liveShiftLastService) < 1000) return true;
  mode.liveShiftLastService = now;
  mode.liveShiftServicing = true;
  if (mode.mappedEventGrid && mode.mappedEventGrid->status == DS_MAPPED_GRID_SCANNING) {
    dsMappedEventGridService(*mode.mappedEventGrid);
    if (mode.mappedEventGrid->status != DS_MAPPED_GRID_SCANNING) dsSurfaceDirty = true;
  }
  else if (mode.mappedEditor && mode.mappedEditor->status == DS_MAPPED_EDITOR_LOADING) {
    dsMappedEventEditorService(*mode.mappedEditor);
    dsSurfaceDirty = true;
  }
  else if (dsModeMappedEventBusy(mode)) {
    DsMappedEventEditStatus before = mode.mappedEvent->status;
    dsMappedEventEditService(*mode.mappedEvent);
    if (before != mode.mappedEvent->status) dsSurfaceDirty = true;
  }
  else if (dsModeMaskBusy(mode)) {
    DsMaskTransferStatus before = mode.maskTransfer->status;
    dsMaskTransferService(*mode.maskTransfer);
    if (before != DS_MASK_TRANSFER_DONE && mode.maskTransfer->status == DS_MASK_TRANSFER_DONE) {
      for (byte scale = 0; scale < 9; ++scale) for (byte mask = 0; mask < 8; ++mask) {
        uint16_t offset = 4 + (scale * 8 + mask) * 3;
        mode.maskBaseline[scale][mask] = mode.maskTransfer->bytes[offset] |
          ((uint16_t)mode.maskTransfer->bytes[offset + 1] << 8);
        mode.maskPresetBaseline[scale][mask] = mode.maskTransfer->bytes[offset + 2];
      }
    }
    if (before != mode.maskTransfer->status) dsSurfaceDirty = true;
  }
  else if (mode.liveShift) {
    DsLiveShiftStatus before = mode.liveShift->status;
    dsLiveArrangerShiftService(*mode.liveShift);
    if (before != mode.liveShift->status) dsSurfaceDirty = true;
  }
  else if (mode.liveChord && (!mode.mappedShift || dsModeChordBusy(mode))) {
    DsLiveChordStatus before = mode.liveChord->status;
    dsLiveChordRotationService(*mode.liveChord);
    if (before != mode.liveChord->status) dsSurfaceDirty = true;
  }
  else if (mode.mappedShift) {
    DsMappedShiftStatus before = mode.mappedShift->status;
    dsMappedShiftService(*mode.mappedShift);
    if (before != mode.mappedShift->status) dsSurfaceDirty = true;
  }
  if (mode.mappedEditor && mode.mappedEditor->status == DS_MAPPED_EDITOR_SAVING)
    dsMappedEventEditorService(*mode.mappedEditor);
  dsEventViewAfterService(mode);
  if (mode.copySource && mode.mappedEvent && !mode.storageFence && !dsModeStoragePending(mode) && !dsModeMappedEventBusy(mode)) {
    if (mode.mappedEvent->status != DS_MAPPED_EVENT_DONE) {
      mode.copyQueueCount = 0;
      mode.copyQueueFailed = true;
      mode.copySource = 0;
      dsSurfaceDirty = true;
    }
    else {
      while (mode.copyQueueCount) {
        uint16_t entry = mode.copyQueue[mode.copyQueueHead];
        byte destination = (entry & 63) + 1;
        byte pattern = (entry >> 6) & 7;
        mode.copyQueueHead = (mode.copyQueueHead + 1) & 127;
        --mode.copyQueueCount;
        const DsEventSegmentMap& map = mode.mappedPhase->manifest->map;
        if (!pattern && map.segment[mode.copySource - 1] == 255 && map.segment[destination - 1] == 255) continue;
        if (!dsMappedEventSegmentCopyBegin(*mode.mappedEvent, *mode.mappedPhase, *mode.engine,
                                           mode.copySource, destination, pattern)) {
          mode.copyQueueCount = 0;
          mode.copyQueueFailed = true;
          mode.mappedEvent->logicalSegment = destination;
        }
        break;
      }
      if (!dsModeMappedEventBusy(mode)) mode.copySource = 0;
      dsSurfaceDirty = true;
    }
  }
  mode.liveShiftServicing = false;
  if (mode.chordEditor) dsChordEditorService(mode);
  return true;
}

static boolean dsModeDrainMappedEvent(DsMode& mode) {
  mode.copyQueueCount = 0;
  mode.copySource = 0;
  if (!mode.mappedEvent) return true;
  if (mode.liveShiftServicing) return false;
  DsMappedEventEdit& task = *mode.mappedEvent;
  if (task.status != DS_MAPPED_EVENT_IDLE && task.engine != mode.engine) return false;
  if (task.status >= DS_MAPPED_EVENT_CHECKING && task.status <= DS_MAPPED_EVENT_BARRIER &&
      !dsMappedEventEditCancel(task)) return false;
  if (task.status == DS_MAPPED_EVENT_CANCELLING || task.status == DS_MAPPED_EVENT_BACKING_COMMIT ||
      task.status == DS_MAPPED_EVENT_METADATA_COMMIT) {
    mode.liveShiftServicing = true;
    dsMappedEventEditService(task);
    mode.liveShiftServicing = false;
    if (dsModeMappedEventBusy(mode)) return false;
  }
  if (task.status != DS_MAPPED_EVENT_IDLE && task.status != DS_MAPPED_EVENT_DONE &&
      task.status != DS_MAPPED_EVENT_CANCELLED && task.status != DS_MAPPED_EVENT_FAILED) return false;
  if (task.phase && (task.phase->publishBarrier ||
      (task.phase->metadata->status != DS_SNAPSHOT_READY && task.phase->metadata->status != DS_SNAPSHOT_EMPTY &&
       task.phase->metadata->status != DS_SNAPSHOT_CORRUPT) ||
      (task.phase->backing->status != DS_SNAPSHOT_READY && task.phase->backing->status != DS_SNAPSHOT_EMPTY &&
       task.phase->backing->status != DS_SNAPSHOT_CORRUPT))) return false;
  task.phase = NULL;
  task.engine = NULL;
  mode.mappedEvent = NULL;
  return true;
}

static boolean dsModeDrainLiveChord(DsMode& mode) {
  if (!mode.liveChord) return true;
  if (mode.liveShiftServicing) return false;
  DsLiveChordRotation& task = *mode.liveChord;
  if (task.status != DS_LIVE_CHORD_IDLE && task.engine != mode.engine) return false;
  if (task.status == DS_LIVE_CHORD_RUNNING && !dsLiveChordRotationCancel(task)) return false;
  if (task.status == DS_LIVE_CHORD_CANCELLING || task.status == DS_LIVE_CHORD_CONFLICT_CANCELLING) {
    mode.liveShiftServicing = true;
    dsLiveChordRotationService(task);
    mode.liveShiftServicing = false;
    if (task.status == DS_LIVE_CHORD_CANCELLING || task.status == DS_LIVE_CHORD_CONFLICT_CANCELLING) return false;
  }
  if (task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
      task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
      task.status != DS_LIVE_CHORD_FAILED) return false;
  if (task.edit.snapshot && task.edit.snapshot->status != DS_SNAPSHOT_READY &&
      task.edit.snapshot->status != DS_SNAPSHOT_EMPTY && task.edit.snapshot->status != DS_SNAPSHOT_CORRUPT) return false;
  dsChordQuickUnbind(mode);
  task.edit.snapshot = NULL;
  task.engine = NULL;
  mode.chordEditor = NULL;
  mode.liveChord = NULL;
  mode.chordStore = NULL;
  return true;
}

static boolean dsModeReleaseFinishedChord(DsMode& mode) {
  return mode.phase == DS_MODE_ACTIVE && !mode.liveShiftServicing && !mode.liveShift &&
    mode.liveChord && !dsModeChordBusy(mode) && dsModeDrainLiveChord(mode);
}

// Do not let the arena change ownership until candidate invalidation finishes.
boolean dsModeDrainLiveShift(DsMode& mode) {
  if (mode.maskTransfer) {
    if (mode.liveShiftServicing) return false;
    DsMaskBankTransfer& masks = *mode.maskTransfer;
    if (dsModeMaskBusy(mode) && !masks.commitAttempted && masks.status != DS_MASK_TRANSFER_CANCELLING)
      if (!dsMaskTransferCancel(masks)) return false;
    if (dsModeMaskBusy(mode)) {
      mode.liveShiftServicing = true;
      dsMaskTransferService(masks);
      mode.liveShiftServicing = false;
      if (dsModeMaskBusy(mode)) return false;
    }
    masks.snapshot = NULL;
    masks.engine = NULL;
    mode.maskTransfer = NULL;
    mode.maskStore = NULL;
  }
  if (mode.mappedEditor && !dsMappedEventEditorClose(*mode.mappedEditor, true)) return false;
  if (mode.mappedEventGrid && !dsMappedEventGridClose(*mode.mappedEventGrid)) return false;
  if (!dsModeDrainMappedEvent(mode)) return false;
  if (!dsModeDrainLiveChord(mode)) return false;
  if (mode.mappedShift) {
    if (mode.liveShiftServicing) return false;
    DsMappedShift& task = *mode.mappedShift;
    if (task.status != DS_MAPPED_SHIFT_IDLE && task.engine != mode.engine) return false;
    if (task.status == DS_MAPPED_SHIFT_CHECKING || task.status == DS_MAPPED_SHIFT_WRITING ||
        task.status == DS_MAPPED_SHIFT_VERIFYING || task.status == DS_MAPPED_SHIFT_WAITING)
      if (!dsMappedShiftCancel(task)) return false;
    if (task.status == DS_MAPPED_SHIFT_CANCELLING || task.status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING) {
      mode.liveShiftServicing = true;
      dsMappedShiftService(task);
      mode.liveShiftServicing = false;
      if (task.status == DS_MAPPED_SHIFT_CANCELLING || task.status == DS_MAPPED_SHIFT_CONFLICT_CANCELLING) return false;
    }
    if (task.status != DS_MAPPED_SHIFT_IDLE && task.status != DS_MAPPED_SHIFT_DONE &&
        task.status != DS_MAPPED_SHIFT_CANCELLED && task.status != DS_MAPPED_SHIFT_CONFLICT &&
        task.status != DS_MAPPED_SHIFT_FAILED) return false;
    if (task.metadata && task.metadata->status != DS_SNAPSHOT_READY && task.metadata->status != DS_SNAPSHOT_EMPTY &&
        task.metadata->status != DS_SNAPSHOT_CORRUPT) return false;
    task.metadata = NULL;
    task.engine = NULL;
    task.current = NULL;
    mode.mappedShift = NULL;
    mode.mappedPhase = NULL;
  }
  if (!mode.liveShift) return true;
  if (mode.liveShiftServicing) return false;
  DsLiveArrangerShift& task = *mode.liveShift;
  if (task.status != DS_LIVE_SHIFT_IDLE && task.engine != mode.engine) return false;
  if (task.status == DS_LIVE_SHIFT_RUNNING && !dsLiveArrangerShiftCancel(task)) return false;
  if (task.status == DS_LIVE_SHIFT_CANCELLING || task.status == DS_LIVE_SHIFT_CONFLICT_CANCELLING) {
    mode.liveShiftServicing = true;
    dsLiveArrangerShiftService(task);
    mode.liveShiftServicing = false;
    if (task.status == DS_LIVE_SHIFT_CANCELLING || task.status == DS_LIVE_SHIFT_CONFLICT_CANCELLING) return false;
  }
  if (task.status != DS_LIVE_SHIFT_IDLE && task.status != DS_LIVE_SHIFT_DONE &&
      task.status != DS_LIVE_SHIFT_CANCELLED && task.status != DS_LIVE_SHIFT_CONFLICT &&
      task.status != DS_LIVE_SHIFT_FAILED) return false;
  if (task.edit.snapshot && task.edit.snapshot->status != DS_SNAPSHOT_READY &&
      task.edit.snapshot->status != DS_SNAPSHOT_EMPTY && task.edit.snapshot->status != DS_SNAPSHOT_CORRUPT) return false;
  task.edit.snapshot = NULL;
  task.engine = NULL;
  mode.liveShift = NULL;
  mode.shiftStore = NULL;
  return true;
}

boolean dsModeReleaseFinishedEdit(DsMode& mode) {
  if (mode.phase != DS_MODE_ACTIVE || mode.liveShiftServicing ||
      (!mode.liveShift && !mode.liveChord && !mode.mappedShift) || (mode.liveShift && mode.liveChord) ||
      (mode.mappedShift && mode.liveShift)) return false;
  // The mapped playback adapter must not outlive the mode's mapped editor.
  if (mode.mappedShift && !mode.liveChord) return false;
  if (mode.liveShift && (mode.liveShift->status == DS_LIVE_SHIFT_RUNNING ||
      mode.liveShift->status == DS_LIVE_SHIFT_CANCELLING ||
      mode.liveShift->status == DS_LIVE_SHIFT_CONFLICT_CANCELLING)) return false;
  if (mode.liveChord && (mode.liveChord->status == DS_LIVE_CHORD_RUNNING ||
      mode.liveChord->status == DS_LIVE_CHORD_CANCELLING ||
      mode.liveChord->status == DS_LIVE_CHORD_CONFLICT_CANCELLING)) return false;
  if (mode.mappedShift) return dsModeDrainLiveChord(mode);
  return dsModeDrainLiveShift(mode);
}
