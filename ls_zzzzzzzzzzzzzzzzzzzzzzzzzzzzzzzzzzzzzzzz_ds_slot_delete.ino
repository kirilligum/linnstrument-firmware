/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSlotDeleteInit(DsSlotDeleteTask& task) { memset(&task, 0, sizeof(task)); }

// A zero-length committed record is a tombstone. It has CRC zero and a newer
// generation, so publication leaves the previous bank valid until commit.
static boolean dsSlotDeleteEmptySource(void*, uint32_t offset, byte*, uint16_t length) {
  return !offset && !length;
}

// The caller obtains explicit delete confirmation, exclusively reserves both
// physical devices, and ensures different contexts do not alias in hardware.
boolean dsSlotDeleteBegin(DsSlotDeleteTask& task, const DsIntegration& integration,
                          const DsStoreDevice& device, const DsNorIo& io, byte slot) {
  if (task.status != DS_SLOT_DELETE_IDLE || !dsWorkspaceOutsideArena(&task, sizeof(task)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &device, sizeof(device)) ||
      dsStoreOverlaps(&task, sizeof(task), &io, sizeof(io)) ||
      integration.status != DS_INTEGRATION_READY ||
      (dsSurfaceActive() && dsSurfaceMode == &integration.mode && dsSurfacePlayback != DS_SURFACE_STOPPED) ||
      io.context != device.context || io.read != device.read ||
      !io.eraseStart || !io.programStart || !io.poll) return false;
  DsStoreDevice selected;
  if (!dsNorSongSlot(device, slot, selected)) return false;
  for (byte i = 0; i < 5; ++i) {
    const DsStoreDevice& live = integration.boot.stores[i].device;
    if (selected.context == live.context &&
        (uint64_t)selected.base < (uint64_t)live.base + live.size &&
        (uint64_t)live.base < (uint64_t)selected.base + selected.size) return false;
  }
  if (!dsNorScanInit(task.scan, selected) || !dsNorScanBegin(task.scan)) return false;
  dsNorWriteInit(task.write);
  task.io = io;
  task.status = DS_SLOT_DELETE_SCANNING;
  return true;
}

boolean dsSlotDeleteCancel(DsSlotDeleteTask& task) {
  if (task.status == DS_SLOT_DELETE_SCANNING) { task.status = DS_SLOT_DELETE_CANCELLED; return true; }
  return task.status == DS_SLOT_DELETE_WRITING && dsNorWriteCancel(task.write);
}

DsSlotDeleteStatus dsSlotDeleteService(DsSlotDeleteTask& task) {
  if (task.status == DS_SLOT_DELETE_SCANNING) {
    dsNorScanService(task.scan);
    if (task.scan.status == DS_NOR_SCAN_EMPTY ||
        (task.scan.status == DS_NOR_SCAN_READY && !task.scan.latest.length)) task.status = DS_SLOT_DELETE_DONE;
    else if (task.scan.status == DS_NOR_SCAN_READY) {
      if (task.scan.latest.length != DS_SONG_SOURCE_BYTES ||
          !dsNorWriteBegin(task.write, task.scan, task.io, 0, 0, dsSlotDeleteEmptySource, NULL))
        task.status = DS_SLOT_DELETE_FAILED;
      else task.status = DS_SLOT_DELETE_WRITING;
    }
    else if (task.scan.status == DS_NOR_SCAN_CORRUPT) task.status = DS_SLOT_DELETE_FAILED;
  }
  else if (task.status == DS_SLOT_DELETE_WRITING) {
    DsNorWriteStatus status = dsNorWriteService(task.write);
    if (status == DS_NOR_WRITE_DONE) task.status = DS_SLOT_DELETE_DONE;
    else if (status == DS_NOR_WRITE_CANCELLED) task.status = DS_SLOT_DELETE_CANCELLED;
    else if (status == DS_NOR_WRITE_FAILED) task.status = DS_SLOT_DELETE_FAILED;
  }
  return task.status;
}
