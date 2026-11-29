/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsWorkspaceSeedCandidate(DsEventReader read, void* readContext, uint32_t now, uint16_t tempo,
    const uint16_t* divisions, const byte* swings, uint32_t seed, uint16_t watchdog, uint16_t maxBacklog) {
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (workspace.engine.randomDraw || !dsGeneratorRandomInit(workspace.random, seed) ||
      !dsEngineInit(workspace.engine, now, tempo, divisions, swings, dsGeneratorRandomDraw, &workspace.random)) return false;
  workspace.engine.runtime.lattice.enabled = false;
  dsMidiNotesInit(workspace.virtualNotes);
  workspace.song.chordAlgorithm = workspace.song.sequenceAlgorithm = 1;
  if (!dsVirtualCvBankInit(workspace.virtualCv, now) || !dsEngineAttachVirtualCv(workspace.engine, workspace.virtualCv) ||
      !dsEngineAttachVirtualNotes(workspace.engine, workspace.virtualNotes) ||
      !dsEngineEventAdapterInit(workspace.eventAdapter, workspace.engine, read, readContext) ||
      !dsEngineEventBindGenerator(workspace.eventAdapter, workspace.generatorEvent, workspace.song, workspace.session,
                                  watchdog, maxBacklog)) return false;
  return true;
}

// Restore candidates are never published for playback. Their generator data
// must be available to the codecs, but they need no event adapter or random
// source. The missing random source also prevents accidental activation.
static byte dsWorkspaceRestoreNoDraw(void*, byte) { return 0; }

static boolean dsWorkspaceSeedRestoreCandidate(uint32_t now, uint16_t tempo, const uint16_t* divisions,
                                                const byte* swings) {
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (workspace.engine.randomDraw || workspace.generatorEvent.bound ||
      !dsEngineInit(workspace.engine, now, tempo, divisions, swings,
                    dsWorkspaceRestoreNoDraw, NULL)) return false;
  workspace.engine.runtime.lattice.enabled = false;
  dsMidiNotesInit(workspace.virtualNotes);
  workspace.song.chordAlgorithm = workspace.song.sequenceAlgorithm = 1;
  if (!dsVirtualCvBankInit(workspace.virtualCv, now) ||
      !dsEngineAttachVirtualCv(workspace.engine, workspace.virtualCv) ||
      !dsEngineAttachVirtualNotes(workspace.engine, workspace.virtualNotes)) return false;
  workspace.generatorEvent.song = &workspace.song;
  workspace.generatorEvent.bound = true;
  workspace.engine.generator = &workspace.generatorEvent;
  workspace.engine.randomDraw = NULL;
  return true;
}

// Staged restore runs only after the ordinary MIDI route has been drained and
// the existing takeover has quarantined the shared arena. No song is active.
boolean dsWorkspacePrepareRestoreCandidate(DsSongUpload& upload, uint32_t now) {
  if (upload.status != DS_SONG_UPLOAD_STAGED || !upload.integration || Device.serialMode) return false;
  DsIntegration& integration = *upload.integration;
  DsStorageBootTask& boot = integration.boot;
  DsModeOwner& owner = integration.owner;
  DsWorkspaceTransfer& transfer = integration.transfer;
  DsMappedEventPhase& phase = integration.phase;
  if (integration.status != DS_INTEGRATION_READY || !owner.installed || owner.status != DS_OWNER_IDLE ||
      owner.boot != &boot || owner.mode != &integration.mode || owner.transfer != &transfer ||
      integration.mode.phase != DS_MODE_ENTERING || transfer.phase != DS_TRANSFER_READY ||
      transfer.mode != &integration.mode || dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      integration.mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE ||
      integration.mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE ||
      boot.status != DS_STORAGE_BOOT_INCOMPLETE || !boot.liveReserved || !boot.liveWriter ||
      upload.upload.status != DS_UPLOAD_DONE || upload.upload.destination != &boot.stores[3] ||
      phase.metadata || phase.backing || phase.manifest || phase.owner || phase.reader.backing.snapshot ||
      integration.chords.snapshot || !owner.seed || !owner.watchdog || !owner.maxBacklog) return false;
  return dsWorkspaceSeedRestoreCandidate(now, owner.tempo, owner.divisions, owner.swings);
}

// The caller exclusively owns the ready boot stores and external readers. A
// failed preparation may leave partial workspace state; cancel the takeover.
boolean dsWorkspacePrepareBootCandidate(DsWorkspaceTransfer& transfer, DsMode& mode,
    DsStorageBootTask& boot, DsMappedEventPhase& phase, DsChordSnapshotReader& chords,
    uint32_t now, uint16_t tempo, const uint16_t* divisions, const byte* swings,
    uint32_t seed, uint16_t watchdog, uint16_t maxBacklog) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) || !dsWorkspaceOutsideArena(&mode, sizeof(mode)) ||
      !dsWorkspaceOutsideArena(&boot, sizeof(boot)) || !dsWorkspaceOutsideArena(&phase, sizeof(phase)) ||
      !dsWorkspaceOutsideArena(&chords, sizeof(chords)) || !dsWorkspaceOutsideArena(divisions, DS_LATTICE_PARTS * sizeof(*divisions)) ||
      !dsWorkspaceOutsideArena(swings, DS_LATTICE_PARTS * sizeof(*swings)) ||
      transfer.phase != DS_TRANSFER_READY || transfer.mode != &mode || mode.phase != DS_MODE_ENTERING ||
      dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING || boot.status != DS_STORAGE_BOOT_READY ||
      boot.liveReserved || boot.liveWriter || !seed || !watchdog || !maxBacklog ||
      phase.metadata || phase.backing || phase.manifest || phase.owner || phase.reader.backing.snapshot || chords.snapshot) return false;
  const void* objects[] = {&transfer, &mode, &boot, &phase, &chords, divisions, swings};
  const size_t sizes[] = {sizeof(transfer), sizeof(mode), sizeof(boot), sizeof(phase), sizeof(chords),
    DS_LATTICE_PARTS * sizeof(*divisions), DS_LATTICE_PARTS * sizeof(*swings)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = 0; j < i; ++j)
      if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 5; ++i)
    if (boot.stores[i].status != DS_SNAPSHOT_READY || !boot.stores[i].found || boot.stores[i].pins ||
        (i < 4 && boot.stores[i].protectedBank != boot.stores[i].latestBank)) return false;
  if (boot.stores[1].latestLength != DS_CHORD_STORE_BYTES || boot.stores[2].latestLength != DS_MAPPED_MANIFEST_BYTES ||
      boot.stores[3].latestLength != DS_SONG_SOURCE_BYTES) return false;
  if (!dsWorkspaceSeedCandidate(dsMappedEventReaderRead, &phase.reader, now, tempo, divisions, swings, seed, watchdog, maxBacklog) ||
      !dsChordSnapshotInit(chords, boot.stores[1], 0)) return false;
  dsWorkspaceArena.dreamsequence.engine.chordLookup = dsChordSnapshotLookup;
  dsWorkspaceArena.dreamsequence.engine.chordLookupContext = &chords;
  return true;
}

// This candidate is quarantined until an empty store has been initialized,
// rescanned and semantically loaded. It has no chord reader yet.
boolean dsWorkspacePrepareBlankCandidate(DsWorkspaceTransfer& transfer, DsMode& mode,
    DsStorageBootTask& boot, DsMappedEventPhase& phase, DsChordSnapshotReader& chords,
    uint32_t now, uint16_t tempo, const uint16_t* divisions, const byte* swings,
    uint32_t seed, uint16_t watchdog, uint16_t maxBacklog) {
  if (!divisions || !swings || !seed || !watchdog || !maxBacklog ||
      transfer.phase != DS_TRANSFER_READY || transfer.mode != &mode || mode.phase != DS_MODE_ENTERING ||
      dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING || boot.status != DS_STORAGE_BOOT_EMPTY ||
      boot.liveReserved || boot.liveWriter || phase.metadata || phase.backing || phase.manifest ||
      phase.owner || phase.reader.backing.snapshot || chords.snapshot) return false;
  const void* objects[] = {&transfer, &mode, &boot, &phase, &chords, divisions, swings};
  const size_t sizes[] = {sizeof(transfer), sizeof(mode), sizeof(boot), sizeof(phase), sizeof(chords),
    DS_LATTICE_PARTS * sizeof(*divisions), DS_LATTICE_PARTS * sizeof(*swings)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i) {
    if (!dsWorkspaceOutsideArena(objects[i], sizes[i])) return false;
    for (byte j = 0; j < i; ++j) if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  }
  for (byte i = 0; i < 5; ++i)
    if (boot.stores[i].status != DS_SNAPSHOT_EMPTY || boot.stores[i].found || boot.stores[i].pins) return false;
  return dsWorkspaceSeedCandidate(dsMappedEventReaderRead, &phase.reader, now, tempo, divisions, swings, seed, watchdog, maxBacklog);
}

// Bind only after the new root and its referenced banks have been rescanned.
boolean dsWorkspaceBindFreshBoot(DsWorkspaceTransfer& transfer, DsMode& mode, DsStorageBootTask& boot,
                                 DsMappedEventPhase& phase, DsChordSnapshotReader& chords) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) || !dsWorkspaceOutsideArena(&mode, sizeof(mode)) ||
      !dsWorkspaceOutsideArena(&boot, sizeof(boot)) || !dsWorkspaceOutsideArena(&phase, sizeof(phase)) ||
      !dsWorkspaceOutsideArena(&chords, sizeof(chords)) || transfer.phase != DS_TRANSFER_READY ||
      transfer.mode != &mode || mode.phase != DS_MODE_ENTERING || dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      boot.status != DS_STORAGE_BOOT_READY || boot.recovery.status != DS_ROOT_RECOVERY_DONE ||
      boot.liveReserved || boot.liveWriter || phase.metadata || phase.backing || phase.manifest ||
      phase.owner || phase.reader.backing.snapshot || chords.snapshot) return false;
  const void* objects[] = {&transfer, &mode, &boot, &phase, &chords};
  const size_t sizes[] = {sizeof(transfer), sizeof(mode), sizeof(boot), sizeof(phase), sizeof(chords)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = 0; j < i; ++j) if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsSnapshot& store = boot.stores[i];
    if (store.status != DS_SNAPSHOT_READY || !store.found || store.pins) return false;
    if (i < 4) {
      const DsRootReference& ref = boot.recovery.record.references[i];
      if (store.protectedBank != store.latestBank || store.latestBank != ref.bank ||
          store.latestGeneration != ref.generation || store.latestLength != ref.length || store.latestCrc != ref.crc ||
          store.device.base != ref.base || store.device.size != ref.size) return false;
    }
  }
  if (boot.stores[1].latestLength != DS_CHORD_STORE_BYTES || boot.stores[2].latestLength != DS_MAPPED_MANIFEST_BYTES ||
      boot.stores[3].latestLength != DS_SONG_SOURCE_BYTES) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (!dsSongCandidateIdle(workspace.engine) || workspace.engine.chordLookup || workspace.engine.chordLookupContext ||
      workspace.engine.virtualCv != &workspace.virtualCv || workspace.engine.virtualNotes != &workspace.virtualNotes ||
      workspace.engine.generator != &workspace.generatorEvent || !workspace.generatorEvent.bound ||
      workspace.generatorEvent.song != &workspace.song || workspace.eventAdapter.engine != &workspace.engine ||
      workspace.eventAdapter.read != dsMappedEventReaderRead || workspace.eventAdapter.readContext != &phase.reader ||
      !dsChordSnapshotInit(chords, boot.stores[1], 0)) return false;
  workspace.engine.chordLookup = dsChordSnapshotLookup;
  workspace.engine.chordLookupContext = &chords;
  return true;
}

static boolean dsWorkspaceActivateEngine(DsWorkspaceTransfer& transfer, DsMode& mode, const DsEventAsyncOps& events,
                                          byte eventBudget) {
  if (!dsWorkspaceActivate(transfer, mode)) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (!dsAsyncEngineInit(workspace.asyncEngine, workspace.engine, events, eventBudget)) {
    dsModeRequestExit(mode);
    return false;
  }
  if (!dsModeAttachAsyncEngine(mode, workspace.asyncEngine)) {
    if (dsAsyncEngineRelease(workspace.asyncEngine)) dsModeRequestExit(mode);
    return false;
  }
  if (!dsSurfaceBind(mode)) {
    dsModeRequestExit(mode);
    return false;
  }
  return true;
}

// The verified load and phase must outlive the active workspace. If attachment
// fails after activation, the mode enters its normal drain/restore path.
boolean dsWorkspaceActivateBootSong(DsWorkspaceTransfer& transfer, DsMode& mode, DsBootLoadTask& load,
                                     DsMappedEventPhase& phase, DsChordSnapshotReader& chords, byte eventBudget) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) || !dsWorkspaceOutsideArena(&mode, sizeof(mode)) ||
      !dsWorkspaceOutsideArena(&load, sizeof(load)) || !dsWorkspaceOutsideArena(&phase, sizeof(phase)) ||
      !dsWorkspaceOutsideArena(&chords, sizeof(chords)) ||
      transfer.phase != DS_TRANSFER_READY || transfer.mode != &mode || mode.phase != DS_MODE_ENTERING ||
      dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING || load.status != DS_BOOT_LOAD_DONE || !load.boot ||
      !dsWorkspaceOutsideArena(load.boot, sizeof(*load.boot)) || !load.scratch ||
      !dsWorkspaceOutsideArena(load.scratch, sizeof(*load.scratch)) || load.boot->status != DS_STORAGE_BOOT_READY ||
      load.boot->liveReserved || load.boot->liveWriter || load.candidate != &dsWorkspaceArena.dreamsequence.engine ||
      !eventBudget || phase.metadata || phase.backing || phase.manifest || phase.owner || phase.reader.backing.snapshot) return false;
  const void* objects[] = {&transfer, &mode, &load, &phase, &chords, load.boot, load.scratch};
  const size_t sizes[] = {sizeof(transfer), sizeof(mode), sizeof(load), sizeof(phase), sizeof(chords), sizeof(*load.boot), sizeof(*load.scratch)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = 0; j < i; ++j)
      if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot& store = load.boot->stores[i];
    const DsRootReference& ref = load.boot->recovery.record.references[i];
    if (store.status != DS_SNAPSHOT_READY || !store.found || store.pins || store.protectedBank != store.latestBank ||
        store.latestBank != ref.bank || store.latestGeneration != ref.generation || store.latestLength != ref.length ||
        store.device.base != ref.base || store.device.size != ref.size) return false;
    if (store.latestCrc != ref.crc) return false;
  }
  if (load.inspection.proofSnapshot != &load.boot->stores[3] ||
      load.inspection.proofBank != load.boot->stores[3].latestBank ||
      load.inspection.proofGeneration != load.boot->stores[3].latestGeneration ||
      load.inspection.proofCrc != load.boot->stores[3].latestCrc ||
      load.metadata.bank != load.boot->stores[2].latestBank ||
      load.metadata.generation != load.boot->stores[2].latestGeneration ||
      load.metadata.crc != load.boot->stores[2].latestCrc ||
      ~load.inspection.chordCrc != load.boot->stores[1].latestCrc || !dsSongCandidateIdle(*load.candidate)) return false;
  byte* manifestBytes = (byte*)load.scratch;
  const DsSnapshot& root = load.boot->stores[4];
  if (root.status != DS_SNAPSHOT_READY || !root.found || root.pins || root.latestLength != DS_ROOT_RECORD_BYTES ||
      !dsRootRecordEncode(load.boot->recovery.record, manifestBytes, DS_ROOT_RECORD_BYTES) ||
      ~dsStoreCrc(0xffffffffu, manifestBytes, DS_ROOT_RECORD_BYTES) != root.latestCrc) return false;
  if (!dsMappedManifestEncode(load.manifest, manifestBytes, DS_MAPPED_MANIFEST_BYTES) ||
      ~dsStoreCrc(0xffffffffu, manifestBytes, DS_MAPPED_MANIFEST_BYTES) != load.metadata.crc) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (workspace.engine.chordLookup != dsChordSnapshotLookup || workspace.engine.chordLookupContext != &chords ||
      chords.snapshot != &load.boot->stores[1] || chords.chordOffset != 0 ||
      workspace.eventAdapter.engine != &workspace.engine || workspace.eventAdapter.read != dsMappedEventReaderRead ||
      workspace.eventAdapter.readContext != &phase.reader || workspace.engine.generator != &workspace.generatorEvent ||
      !workspace.generatorEvent.bound || workspace.generatorEvent.song != &workspace.song ||
      workspace.engine.virtualCv != &workspace.virtualCv || workspace.engine.virtualNotes != &workspace.virtualNotes ||
      !dsMappedManifestMatches(load.manifest, load.boot->stores[0])) return false;
  DsEventAsyncOps delegate = dsEngineEventOperations(workspace.eventAdapter);
  if (!dsMappedEventPhaseInit(phase, load.boot->stores[2], load.boot->stores[0], load.manifest, delegate)) return false;
  const boolean active = dsWorkspaceActivateEngine(transfer, mode, dsMappedEventPhaseOperations(phase), eventBudget);
  if (!active && mode.phase == DS_MODE_ENTERING) memset(&phase, 0, sizeof(phase));
  return active;
}
