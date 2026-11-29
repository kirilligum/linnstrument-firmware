/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>

// The caller exclusively owns the stores from the verified boot onward. Any
// existing candidate must have been written without changing protected banks.
// A failed publication needs root recovery before reuse.
boolean dsLiveEditReserve(DsStorageBootTask& boot) {
  if (boot.status != DS_STORAGE_BOOT_READY) return false;
  byte encoded[DS_ROOT_RECORD_BYTES];
  DsSnapshot& root = boot.stores[4];
  if (root.latestLength != DS_ROOT_RECORD_BYTES ||
      !dsRootRecordEncode(boot.recovery.record, encoded, sizeof(encoded)) ||
      ~dsStoreCrc(0xffffffffu, encoded, sizeof(encoded)) != root.latestCrc) return false;
  for (byte i = 0; i < 5; ++i) {
    DsSnapshot& store = boot.stores[i];
    if (store.status != DS_SNAPSHOT_READY || !store.found || store.pins || store.latestBank > 1) return false;
    if (i < 4) {
      const DsRootReference& reference = boot.recovery.record.references[i];
      if (store.device.context != root.device.context || store.device.read != root.device.read ||
          store.device.write != root.device.write || store.device.base != reference.base ||
          store.device.size != reference.size || store.protectedBank != reference.bank) return false;
      if (store.latestBank == reference.bank && (store.latestGeneration != reference.generation ||
          store.latestLength != reference.length || store.latestCrc != reference.crc)) return false;
    }
  }
  boot.liveReserved = true;
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  return true;
}

// The caller owns the previously reserved regions, the stopped engine and
// manifest until terminal status. Changes must already be committed to the
// non-root banks. The old root remains authoritative until publication.
static boolean dsLiveCommitStart(DsBlankFinishTask& task, DsStorageBootTask& boot, DsEngine& engine,
                                 const DsMappedManifest& manifest, DsSongSettingsImage& image,
                                 DsSongSettingsScratch& scratch, boolean background, boolean writersFenced) {
  if ((task.status == DS_BLANK_FINISH_SAVING || task.status == DS_BLANK_FINISH_ROOT) ||
      boot.status != DS_STORAGE_BOOT_INCOMPLETE || !boot.liveReserved || boot.liveWriter ||
      (!background && !dsSongCaptureIdle(engine)) ||
      (background && (!writersFenced || engine.runtime.lattice.pulsing || engine.runtime.fault ||
        engine.runtime.notes.panic || engine.randomOwner || (engine.generator && engine.generator->pending) ||
        (engine.asyncEngine && (engine.asyncEngine->runtime.servicing || engine.asyncEngine->runtime.continuation.active)))) || image.inUse ||
      memcmp(engine.arranger.raw, manifest.arranger, sizeof(manifest.arranger))) return false;
  const void* objects[] = {&task, &boot, &engine, &manifest, &image, &scratch, engine.generator,
    engine.generator ? engine.generator->song : NULL, engine.virtualCv, engine.virtualNotes, engine.asyncEngine};
  const size_t sizes[] = {sizeof(task), sizeof(boot), sizeof(engine), sizeof(manifest), sizeof(image), sizeof(scratch),
    sizeof(DsGeneratorEvent), sizeof(DsGeneratorSong), sizeof(DsVirtualCvBank), sizeof(DsMidiNotes), sizeof(DsAsyncEngine)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (objects[i]) for (byte j = 0; j < i; ++j)
      if (objects[j] && dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 5; ++i) {
    DsSnapshot& store = boot.stores[i];
    if (store.status != DS_SNAPSHOT_READY || !store.found || store.pins ||
        (i < 4 && store.protectedBank > 1)) return false;
  }
  if (boot.stores[4].latestLength != DS_ROOT_RECORD_BYTES ||
      boot.stores[3].latestBank != boot.stores[3].protectedBank ||
      !dsMappedManifestMatches(manifest, boot.stores[0])) return false;
  memset(&task, 0, sizeof(task));
  task.boot = &boot;
  task.engine = &engine;
  new (&task.job.capture) DsBlankCaptureJob();
  task.job.capture.manifest = manifest;
  if (!dsCommitCaptureStart(task, image, scratch)) return false;
  task.background = background;
  task.live = true;
  boot.liveWriter = true;
  return true;
}

boolean dsLiveCommitBegin(DsBlankFinishTask& task, DsStorageBootTask& boot, DsEngine& engine,
                          const DsMappedManifest& manifest, DsSongSettingsImage& image,
                          DsSongSettingsScratch& scratch) {
  return dsLiveCommitStart(task, boot, engine, manifest, image, scratch, false, false);
}

// The caller fences all writers to the five stores until completion and
// excludes engine mutation until this call returns. Playback may then resume.
boolean dsLiveBackgroundCommitBegin(DsBlankFinishTask& task, DsStorageBootTask& boot, DsEngine& engine,
                                    const DsMappedManifest& manifest, DsSongSettingsImage& image,
                                    DsSongSettingsScratch& scratch, boolean writersFenced) {
  return dsLiveCommitStart(task, boot, engine, manifest, image, scratch, true, writersFenced);
}

// A caller aborting an unpublished edit can select the root's old banks.
// Candidate engine state remains discarded and the boot result stays reserved.
boolean dsLiveEditRollbackBegin(DsRootRecoveryTask& recovery, DsStorageBootTask& boot) {
  if (boot.status != DS_STORAGE_BOOT_INCOMPLETE || !boot.liveReserved || boot.liveWriter ||
      dsStoreOverlaps(&recovery, sizeof(recovery), &boot, sizeof(boot))) return false;
  DsSnapshot* stores[] = {&boot.stores[0], &boot.stores[1], &boot.stores[2], &boot.stores[3]};
  if (!dsRootRecoveryBegin(recovery, boot.stores[4], stores)) return false;
  boot.liveReserved = false;
  return true;
}
