/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>

void dsBlankFinishInit(DsBlankFinishTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsBlankFinishRelease(DsBlankFinishTask& task) {
  boolean ok = true;
  if (task.job.capture.source.active && !dsSongSourceEnd(task.job.capture.source)) ok = false;
  if (task.job.capture.events.active && !dsSongEventLeaseRelease(task.job.capture.events)) ok = false;
  if (task.job.capture.chords.active && !dsSnapshotSliceLeaseRelease(task.job.capture.chords)) ok = false;
  return ok;
}

static boolean dsCommitCaptureStart(DsBlankFinishTask& task, DsSongSettingsImage& image,
                                    DsSongSettingsScratch& scratch) {
  DsStorageBootTask& boot = *task.boot;
  DsEngine& engine = *task.engine;
  task.job.capture.phase.metadata = &boot.stores[2];
  task.job.capture.phase.backing = &boot.stores[0];
  task.job.capture.phase.manifest = &task.job.capture.manifest;
  if (!dsSongEventLeaseBegin(task.job.capture.events, task.job.capture.phase) ||
      !dsSnapshotSliceLeaseBegin(task.job.capture.chords, boot.stores[1], 0, DS_CHORD_STORE_BYTES) ||
      !dsSongSettingsCapture(engine, task.job.capture.events, image, scratch) ||
      !dsSongSourceBegin(task.job.capture.source, image, task.job.capture.events, task.job.capture.chords) ||
      !dsSongSaveBegin(task.job.capture.save, task.job.capture.source, boot.stores[3])) {
    dsBlankFinishRelease(task);
    task.status = DS_BLANK_FINISH_FAILED;
    return false;
  }
  for (byte i = 0; i < 4; ++i) task.candidates[i] = &boot.stores[i];
  task.status = DS_BLANK_FINISH_SAVING;
  task.started = true;
  return true;
}

// The stopped engine, all task objects and the five storage regions remain
// exclusively owned until completion. DONE requires a fresh storage boot scan
// before use; failure leaves unrooted banks and must not trigger a reset.
boolean dsBlankFinishBegin(DsBlankFinishTask& task, DsBlankInitTask& blank, DsEngine& engine,
                           DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if ((task.status == DS_BLANK_FINISH_SAVING || task.status == DS_BLANK_FINISH_ROOT) ||
      blank.status != DS_BLANK_DONE || !blank.boot || blank.boot->status != DS_STORAGE_BOOT_INCOMPLETE ||
      !dsSongCandidateIdle(engine) || image.inUse || memcmp(engine.arranger.raw, blank.arranger, 64)) return false;
  DsStorageBootTask& boot = *blank.boot;
  const void* objects[] = {&task, &blank, &boot, &engine, &image, &scratch, engine.generator,
    engine.generator ? engine.generator->song : NULL, engine.virtualCv, engine.virtualNotes, engine.asyncEngine};
  const size_t sizes[] = {sizeof(task), sizeof(blank), sizeof(boot), sizeof(engine), sizeof(image), sizeof(scratch),
    sizeof(*engine.generator), sizeof(*engine.generator->song), sizeof(*engine.virtualCv),
    sizeof(*engine.virtualNotes), sizeof(*engine.asyncEngine)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (objects[i]) for (byte j = 0; j < i; ++j)
      if (objects[j] && dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 5; ++i) {
    DsSnapshot& store = boot.stores[i];
    if (store.pins || (i < 3 ? store.status != DS_SNAPSHOT_READY : store.status != DS_SNAPSHOT_EMPTY)) return false;
  }
  memset(&task, 0, sizeof(task));
  task.boot = &boot;
  task.engine = &engine;
  new (&task.job.capture) DsBlankCaptureJob();
  if (!dsMappedManifestDecode(task.job.capture.manifest, blank.manifest, sizeof(blank.manifest), boot.stores[0])) {
    task.status = DS_BLANK_FINISH_FAILED;
    return false;
  }
  return dsCommitCaptureStart(task, image, scratch);
}

static boolean dsLiveCommitPublished(const DsBlankFinishTask& task) {
  const DsStorageBootTask& boot = *task.boot;
  const DsRootPublishTask& root = task.job.root;
  const DsSnapshot& rootStore = boot.stores[4];
  if (boot.status != DS_STORAGE_BOOT_INCOMPLETE || !boot.liveReserved || !boot.liveWriter ||
      root.stream.status != DS_STREAM_DONE || root.stream.destination != &rootStore ||
      rootStore.status != DS_SNAPSHOT_READY || !rootStore.found || rootStore.pins ||
      rootStore.latestLength != DS_ROOT_RECORD_BYTES ||
      rootStore.latestCrc != ~dsStoreCrc(0xffffffffu, root.bytes, sizeof(root.bytes))) return false;
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot& store = boot.stores[i];
    const DsRootReference& ref = root.record.references[i];
    const DsStoreDevice& device = root.devices[i];
    if (store.status != DS_SNAPSHOT_READY || !store.found || (!task.background && store.pins) ||
        store.protectedBank != store.latestBank || store.latestBank != ref.bank ||
        store.latestGeneration != ref.generation || store.latestLength != ref.length || store.latestCrc != ref.crc ||
        store.device.base != ref.base || store.device.size != ref.size || store.device.context != device.context ||
        store.device.read != device.read || store.device.write != device.write) return false;
  }
  return true;
}

static void dsBlankFinishLiveTerminal(DsBlankFinishTask& task) {
  if (task.live && (task.status == DS_BLANK_FINISH_DONE || task.status == DS_BLANK_FINISH_CANCELLED ||
                    task.status == DS_BLANK_FINISH_FAILED)) {
    if (task.status == DS_BLANK_FINISH_DONE) {
      if (dsLiveCommitPublished(task)) {
        task.boot->recovery.record = task.job.root.record;
        task.boot->status = DS_STORAGE_BOOT_READY;
      }
      else task.status = DS_BLANK_FINISH_FAILED;
    }
    task.boot->liveWriter = false;
    if (task.status == DS_BLANK_FINISH_DONE || task.liveRootAttempted) task.boot->liveReserved = false;
    task.live = false;
  }
}

boolean dsBlankFinishCancel(DsBlankFinishTask& task) {
  if ((task.status != DS_BLANK_FINISH_SAVING && task.status != DS_BLANK_FINISH_ROOT) || task.cancelling) return false;
  if (task.started) {
    if (task.status == DS_BLANK_FINISH_SAVING && !dsSongSaveCancel(task.job.capture.save)) return false;
    if (task.status == DS_BLANK_FINISH_ROOT && !dsRootPublishCancel(task.job.root)) return false;
  }
  task.cancelling = true;
  if (!task.started) task.status = DS_BLANK_FINISH_CANCELLED;
  dsBlankFinishLiveTerminal(task);
  return true;
}

DsBlankFinishStatus dsBlankFinishService(DsBlankFinishTask& task) {
  if (task.status == DS_BLANK_FINISH_SAVING) {
    DsSnapshotStreamStatus status = dsSongSaveService(task.job.capture.save);
    if (status == DS_STREAM_DONE || status == DS_STREAM_CANCELLED || status == DS_STREAM_FAILED) {
      boolean released = dsBlankFinishRelease(task);
      if (!released || status == DS_STREAM_FAILED) task.status = DS_BLANK_FINISH_FAILED;
      else if (status == DS_STREAM_CANCELLED || task.cancelling) task.status = DS_BLANK_FINISH_CANCELLED;
      else { task.status = DS_BLANK_FINISH_ROOT; task.started = false; }
    }
  }
  else if (task.status == DS_BLANK_FINISH_ROOT) {
    if (!task.started) {
      if (!(task.live ? (task.background || dsSongCaptureIdle(*task.engine)) : dsSongCandidateIdle(*task.engine))) task.status = DS_BLANK_FINISH_FAILED;
      else {
        new (&task.job.root) DsRootPublishTask();
        if (!(task.live ? dsRootPublishBeginCarry(task.job.root, task.boot->stores[4], task.candidates,
                                                  task.boot->recovery.record) :
                          dsRootPublishBegin(task.job.root, task.boot->stores[4], task.candidates)))
          task.status = DS_BLANK_FINISH_FAILED;
        else task.started = true;
      }
    }
    else {
      DsSnapshotStreamStatus status = dsRootPublishService(task.job.root);
      if (task.live && task.job.root.stream.commitAttempted) task.liveRootAttempted = true;
      if (status == DS_STREAM_DONE) task.status = DS_BLANK_FINISH_DONE;
      else if (status == DS_STREAM_CANCELLED) task.status = DS_BLANK_FINISH_CANCELLED;
      else if (status == DS_STREAM_FAILED) task.status = DS_BLANK_FINISH_FAILED;
    }
  }
  dsBlankFinishLiveTerminal(task);
  return task.status;
}
