/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSlotSaveInit(DsSlotSaveTask& task) { memset(&task, 0, sizeof(task)); }

// The caller reserves the snapshot, both NOR banks, and physical devices until
// terminal status. Different device contexts must not alias physical storage.
boolean dsSlotSaveBegin(DsSlotSaveTask& task, DsSnapshot& song,
                        const DsStoreDevice& device, const DsNorIo& io, byte slot) {
  if (task.status != DS_SLOT_SAVE_IDLE || task.source.active ||
      song.latestLength != DS_SONG_SOURCE_BYTES ||
      dsStoreOverlaps(&task, sizeof(task), &song, sizeof(song)) ||
      dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device)) ||
      dsStoreOverlaps(&task, sizeof(task), &io, sizeof(io)) ||
      io.context != device.context || io.read != device.read ||
      !io.eraseStart || !io.programStart || !io.poll) return false;
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, slot, selected) ||
      (song.device.context == selected.context &&
       (uint64_t)song.device.base < (uint64_t)selected.base + selected.size &&
       (uint64_t)selected.base < (uint64_t)song.device.base + song.device.size) ||
      !dsNorScanInit(task.scan, selected)) return false;
  dsSnapshotSliceLeaseInit(task.source);
  if (!dsSnapshotSliceLeaseBegin(task.source, song, 0, DS_SONG_SOURCE_BYTES)) return false;
  if (!dsNorScanBegin(task.scan)) {
    dsSnapshotSliceLeaseRelease(task.source);
    return false;
  }
  dsNorArchiveInit(task.archive);
  task.io = io;
  task.status = DS_SLOT_SAVE_SCANNING;
  return true;
}

static void dsSlotSaveFinish(DsSlotSaveTask& task, DsSlotSaveStatus status) {
  if (task.source.active && !dsSnapshotSliceLeaseRelease(task.source)) status = DS_SLOT_SAVE_FAILED;
  task.status = status;
}

boolean dsSlotSaveCancel(DsSlotSaveTask& task) {
  if (task.status == DS_SLOT_SAVE_SCANNING) {
    dsSlotSaveFinish(task, DS_SLOT_SAVE_CANCELLED);
    return true;
  }
  return task.status == DS_SLOT_SAVE_WRITING && dsNorArchiveCancel(task.archive);
}

DsSlotSaveStatus dsSlotSaveService(DsSlotSaveTask& task) {
  if (task.status == DS_SLOT_SAVE_SCANNING) {
    dsNorScanService(task.scan);
    if (task.scan.status == DS_NOR_SCAN_READY || task.scan.status == DS_NOR_SCAN_EMPTY) {
      if (dsNorArchiveBegin(task.archive, task.source, task.scan, task.io)) task.status = DS_SLOT_SAVE_WRITING;
      else dsSlotSaveFinish(task, DS_SLOT_SAVE_FAILED);
    }
    else if (task.scan.status == DS_NOR_SCAN_CORRUPT) dsSlotSaveFinish(task, DS_SLOT_SAVE_FAILED);
  }
  else if (task.status == DS_SLOT_SAVE_WRITING) {
    DsNorWriteStatus status = dsNorArchiveService(task.archive);
    if (status == DS_NOR_WRITE_DONE) dsSlotSaveFinish(task, DS_SLOT_SAVE_DONE);
    else if (status == DS_NOR_WRITE_CANCELLED) dsSlotSaveFinish(task, DS_SLOT_SAVE_CANCELLED);
    else if (status == DS_NOR_WRITE_FAILED) dsSlotSaveFinish(task, DS_SLOT_SAVE_FAILED);
  }
  return task.status;
}
