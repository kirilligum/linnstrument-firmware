/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSlotLoadInit(DsSlotLoadTask& task) { memset(&task, 0, sizeof(task)); }

// The caller reserves the physical devices and retains task, upload, and
// integration through staging or recovery. Distinct contexts must not alias.
boolean dsSlotLoadBegin(DsSlotLoadTask& task, DsSongUpload& upload, DsIntegration& integration,
                        const DsStoreDevice& device, byte slot) {
  if (task.status != DS_SLOT_LOAD_IDLE || upload.status != DS_SONG_UPLOAD_IDLE ||
      dsStoreOverlaps(&task, sizeof(task), &upload, sizeof(upload)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device)) ||
      dsStoreOverlaps(&upload, sizeof(upload), &integration, sizeof(integration))) return false;
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, slot, selected)) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsStoreDevice& live = integration.boot.stores[i].device;
    if (selected.context == live.context &&
        (uint64_t)selected.base < (uint64_t)live.base + live.size &&
        (uint64_t)live.base < (uint64_t)selected.base + selected.size) return false;
  }
  if (!dsNorScanInit(task.scan, selected) || !dsNorScanBegin(task.scan)) return false;
  dsNorReadLeaseInit(task.source);
  task.upload = &upload;
  task.integration = &integration;
  task.failed = false;
  task.status = DS_SLOT_LOAD_SCANNING;
  return true;
}

static void dsSlotLoadFinish(DsSlotLoadTask& task, DsSlotLoadStatus status) {
  if (task.source.active) {
    task.source.inUse = false;
    if (!dsNorReadLeaseRelease(task.source)) status = DS_SLOT_LOAD_RECOVERY_FAILED;
  }
  task.status = status;
}

boolean dsSlotLoadCancel(DsSlotLoadTask& task) {
  if (task.status == DS_SLOT_LOAD_SCANNING) {
    dsSlotLoadFinish(task, DS_SLOT_LOAD_CANCELLED);
    return true;
  }
  if ((task.status != DS_SLOT_LOAD_STAGING && task.status != DS_SLOT_LOAD_STAGED) ||
      !task.upload || !dsSongUploadDiscard(*task.upload)) return false;
  task.status = DS_SLOT_LOAD_RECOVERING;
  return true;
}

DsSlotLoadStatus dsSlotLoadService(DsSlotLoadTask& task) {
  if (task.status == DS_SLOT_LOAD_SCANNING) {
    dsNorScanService(task.scan);
    if (task.scan.status == DS_NOR_SCAN_READY) {
      if (task.scan.degraded || task.scan.latest.length != DS_SONG_SOURCE_BYTES || !dsNorReadLeaseBegin(task.source, task.scan))
        dsSlotLoadFinish(task, DS_SLOT_LOAD_FAILED);
      else if (!dsSongUploadBegin(*task.upload, *task.integration, task.source.header.length, task.source.header.payloadCrc))
        dsSlotLoadFinish(task, DS_SLOT_LOAD_FAILED);
      else { task.source.inUse = true; task.status = DS_SLOT_LOAD_STAGING; }
    }
    else if (task.scan.status == DS_NOR_SCAN_EMPTY || task.scan.status == DS_NOR_SCAN_CORRUPT)
      dsSlotLoadFinish(task, DS_SLOT_LOAD_FAILED);
  }
  else if (task.status == DS_SLOT_LOAD_STAGING || task.status == DS_SLOT_LOAD_RECOVERING) {
    DsSongUpload& upload = *task.upload;
    if (task.status == DS_SLOT_LOAD_STAGING && upload.status == DS_SONG_UPLOAD_RECEIVING &&
        upload.upload.status == DS_UPLOAD_RECEIVING && !upload.upload.pending &&
        upload.upload.cursor < upload.upload.length) {
      uint32_t offset = upload.upload.cursor;
      uint32_t remaining = upload.upload.length - offset;
      uint16_t count = remaining < sizeof(task.chunk) ? remaining : sizeof(task.chunk);
      if (dsNorReadLeaseRead(&task.source, offset, task.chunk, count)) {
        if (!dsSongUploadOffer(upload, offset, task.chunk, count)) {
          task.failed = true;
          if (!dsSongUploadDiscard(upload)) { dsSlotLoadFinish(task, DS_SLOT_LOAD_RECOVERY_FAILED); return task.status; }
          task.status = DS_SLOT_LOAD_RECOVERING;
        }
      }
      else if (task.source.status != DS_CANONICAL_WAIT) {
        task.failed = true;
        if (!dsSongUploadDiscard(upload)) { dsSlotLoadFinish(task, DS_SLOT_LOAD_RECOVERY_FAILED); return task.status; }
        task.status = DS_SLOT_LOAD_RECOVERING;
      }
      return task.status;
    }
    DsSongUploadStatus status = dsSongUploadService(upload);
    if (status == DS_SONG_UPLOAD_STAGED && task.status == DS_SLOT_LOAD_STAGING)
      dsSlotLoadFinish(task, DS_SLOT_LOAD_STAGED);
    else if (status == DS_SONG_UPLOAD_DISCARDED)
      dsSlotLoadFinish(task, task.failed ? DS_SLOT_LOAD_FAILED : DS_SLOT_LOAD_CANCELLED);
    else if (status == DS_SONG_UPLOAD_FAILED) dsSlotLoadFinish(task, DS_SLOT_LOAD_FAILED);
    else if (status == DS_SONG_UPLOAD_RECOVERY_FAILED) dsSlotLoadFinish(task, DS_SLOT_LOAD_RECOVERY_FAILED);
  }
  return task.status;
}
