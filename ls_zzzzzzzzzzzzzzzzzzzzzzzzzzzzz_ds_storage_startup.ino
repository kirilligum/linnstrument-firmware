/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsStorageStartupInit(DsStorageStartupTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsStorageStartupCandidateReady(DsStorageStartupTask& task) {
  return dsSongCandidateIdle(*task.engine) && !task.image->inUse &&
    dsSongSettingsEncodeBlocks(*task.engine, *task.image, *task.scratch);
}

// The caller reserves the device and all objects until a terminal status.
// initializeBlank permits preparation only after a scan reports EMPTY. EMPTY
// describes snapshot headers, not every byte of an arbitrary physical device.
boolean dsStorageStartupBegin(DsStorageStartupTask& task, DsStorageBootTask& boot,
    DsBlankInitTask& blank, DsBlankFinishTask& finish, DsEngine& engine,
    DsSongSettingsImage& image, DsSongSettingsScratch& scratch,
    const DsStoreDevice& device, boolean initializeBlank) {
  if (task.status >= DS_STARTUP_SCANNING && task.status <= DS_STARTUP_RESCANNING) return false;
  const void* objects[] = {&task, &boot, &blank, &finish, &engine, &image, &scratch, &device,
    engine.generator, engine.generator ? engine.generator->song : NULL, engine.virtualCv,
    engine.virtualNotes, engine.asyncEngine};
  const size_t sizes[] = {sizeof(task), sizeof(boot), sizeof(blank), sizeof(finish), sizeof(engine),
    sizeof(image), sizeof(scratch), sizeof(device), sizeof(*engine.generator),
    sizeof(*engine.generator->song), sizeof(*engine.virtualCv), sizeof(*engine.virtualNotes), sizeof(*engine.asyncEngine)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i) {
    if (!objects[i]) continue;
    if (device.context && dsStoreOverlaps(objects[i], sizes[i], device.context, 1)) return false;
    for (byte j = 0; j < i; ++j)
      if (objects[j] && dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  }
  if (!dsStorageBootInit(boot, device) || !dsStorageBootBegin(boot)) return false;
  dsBlankInitInit(blank);
  dsBlankFinishInit(finish);
  task.boot = &boot; task.blank = &blank; task.finish = &finish; task.engine = &engine;
  task.image = &image; task.scratch = &scratch; task.device = device;
  task.initializeBlank = initializeBlank;
  task.status = DS_STARTUP_SCANNING;
  return true;
}

boolean dsStorageStartupCancel(DsStorageStartupTask& task) {
  if (task.status == DS_STARTUP_SCANNING || task.status == DS_STARTUP_RESCANNING) {
    if (!dsStorageBootCancel(*task.boot)) return false;
    task.status = DS_STARTUP_CANCELLED;
    return true;
  }
  if (task.status == DS_STARTUP_PREPARING) return dsBlankInitCancel(*task.blank);
  if (task.status == DS_STARTUP_PUBLISHING) return dsBlankFinishCancel(*task.finish);
  return false;
}

// Service advances one startup phase at a time.
DsStorageStartupStatus dsStorageStartupService(DsStorageStartupTask& task) {
  if (task.status == DS_STARTUP_SCANNING || task.status == DS_STARTUP_RESCANNING) {
    boolean rescan = task.status == DS_STARTUP_RESCANNING;
    DsStorageBootStatus result = dsStorageBootService(*task.boot);
    if (result == DS_STORAGE_BOOT_READY) task.status = DS_STARTUP_READY;
    else if (result == DS_STORAGE_BOOT_EMPTY) {
      if (rescan) task.status = DS_STARTUP_FAILED;
      else if (!task.initializeBlank) task.status = DS_STARTUP_EMPTY;
      else if (!dsStorageStartupCandidateReady(task) ||
               !dsBlankInitBegin(*task.blank, *task.boot, task.engine->arranger.raw)) task.status = DS_STARTUP_FAILED;
      else task.status = DS_STARTUP_PREPARING;
    }
    else if (result == DS_STORAGE_BOOT_INCOMPLETE) task.status = DS_STARTUP_INCOMPLETE;
    else if (result == DS_STORAGE_BOOT_FAILED || result == DS_STORAGE_BOOT_CANCELLED) task.status = DS_STARTUP_FAILED;
  }
  else if (task.status == DS_STARTUP_PREPARING) {
    DsBlankInitStatus result = dsBlankInitService(*task.blank);
    if (result == DS_BLANK_DONE) {
      if (!dsBlankFinishBegin(*task.finish, *task.blank, *task.engine, *task.image, *task.scratch))
        task.status = DS_STARTUP_FAILED;
      else task.status = DS_STARTUP_PUBLISHING;
    }
    else if (result == DS_BLANK_CANCELLED) task.status = DS_STARTUP_CANCELLED;
    else if (result == DS_BLANK_FAILED) task.status = DS_STARTUP_FAILED;
  }
  else if (task.status == DS_STARTUP_PUBLISHING) {
    DsBlankFinishStatus result = dsBlankFinishService(*task.finish);
    if (result == DS_BLANK_FINISH_DONE) {
      if (!dsStorageBootInit(*task.boot, task.device) || !dsStorageBootBegin(*task.boot)) task.status = DS_STARTUP_FAILED;
      else task.status = DS_STARTUP_RESCANNING;
    }
    else if (result == DS_BLANK_FINISH_CANCELLED) task.status = DS_STARTUP_CANCELLED;
    else if (result == DS_BLANK_FINISH_FAILED) task.status = DS_STARTUP_FAILED;
  }
  return task.status;
}
