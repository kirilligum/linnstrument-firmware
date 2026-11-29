/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Export only a committed, inactive provisional song. The caller keeps the
// integration and physical device exclusively owned until the lease is closed.
boolean dsSongExportBegin(DsSongExport& task, DsIntegration& integration) {
  if (!dsWorkspaceOutsideArena(&task, sizeof(task)) || !dsWorkspaceOutsideArena(&integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration))) return false;
  DsModeOwner& owner = integration.owner;
  DsStorageBootTask& boot = integration.boot;
  if (task.status != DS_SONG_EXPORT_IDLE || task.lease.active ||
      dsStoreOverlaps(&task, sizeof(task), boot.layout.root.context, 1) ||
      integration.status != DS_INTEGRATION_READY || !owner.installed || owner.status != DS_OWNER_IDLE ||
      owner.boot != &boot || owner.mode != &integration.mode || owner.transfer != &integration.transfer ||
      integration.mode.phase != DS_MODE_INACTIVE || integration.transfer.phase != DS_TRANSFER_IDLE ||
      !dsOrdinaryMappingsAvailable() || boot.status != DS_STORAGE_BOOT_READY || boot.liveReserved || boot.liveWriter)
    return false;
  DsSnapshot& root = boot.stores[4];
  byte encoded[DS_ROOT_RECORD_BYTES];
  if (root.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(root) || root.pins ||
      root.latestLength != DS_ROOT_RECORD_BYTES ||
      !dsRootRecordEncode(boot.recovery.record, encoded, sizeof(encoded)) ||
      ~dsStoreCrc(0xffffffffu, encoded, sizeof(encoded)) != root.latestCrc) return false;
  for (byte i = 0; i < 4; ++i) {
    DsSnapshot& store = boot.stores[i];
    const DsRootReference& ref = boot.recovery.record.references[i];
    if (store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) || store.pins ||
        store.protectedBank != store.latestBank || store.latestBank != ref.bank ||
        store.latestGeneration != ref.generation || store.latestLength != ref.length || store.latestCrc != ref.crc ||
        store.device.base != ref.base || store.device.size != ref.size ||
        store.device.context != root.device.context || store.device.read != root.device.read ||
        store.device.write != root.device.write) return false;
  }
  DsSnapshot& song = boot.stores[3];
  if (song.latestLength != DS_SONG_SOURCE_BYTES) return false;
  dsSnapshotSliceLeaseInit(task.lease);
  if (!dsSnapshotSliceLeaseBegin(task.lease, song, 0, DS_SONG_SOURCE_BYTES)) return false;
  task.lease.inUse = true;
  task.integration = &integration;
  task.cursor = 0;
  task.crc = 0xffffffffu;
  task.count = 0;
  task.status = DS_SONG_EXPORT_READING;
  return true;
}

static boolean dsSongExportLeaseValid(DsSongExport& task) {
  if (!task.integration || task.integration->status != DS_INTEGRATION_READY ||
      !task.integration->owner.installed || task.integration->owner.status != DS_OWNER_IDLE ||
      task.integration->boot.status != DS_STORAGE_BOOT_READY || task.integration->boot.liveReserved ||
      task.integration->boot.liveWriter || task.lease.snapshot != &task.integration->boot.stores[3]) {
    task.status = DS_SONG_EXPORT_CORRUPT;
    return false;
  }
  if (dsSnapshotSliceLeaseRead(&task.lease, 0, NULL, 0)) return true;
  if (task.lease.status != DS_CANONICAL_WAIT) task.status = DS_SONG_EXPORT_CORRUPT;
  return false;
}

// Repeating a read before its acknowledgment returns exactly the same bytes.
// No caller output is changed on an invalid request or a retryable read failure.
boolean dsSongExportRead(DsSongExport& task, uint32_t offset, byte* output, uint16_t capacity, uint16_t& written) {
  if ((task.status != DS_SONG_EXPORT_READING && task.status != DS_SONG_EXPORT_CHUNK) ||
      !task.integration || offset != task.cursor || !output || !capacity || capacity > sizeof(task.chunk) ||
      dsStoreOverlaps(&task, sizeof(task), output, capacity) ||
      dsStoreOverlaps(&task, sizeof(task), &written, sizeof(written)) ||
      dsStoreOverlaps(task.integration, sizeof(*task.integration), output, capacity) ||
      dsStoreOverlaps(task.integration, sizeof(*task.integration), &written, sizeof(written)) ||
      dsStoreOverlaps(output, capacity, &written, sizeof(written)) ||
      !dsSongExportLeaseValid(task)) return false;
  if (task.status == DS_SONG_EXPORT_READING) {
    uint32_t remaining = task.lease.length - task.cursor;
    uint16_t count = remaining < capacity ? remaining : capacity;
    if (!count) { task.status = DS_SONG_EXPORT_CORRUPT; return false; }
    if (!dsSnapshotSliceLeaseRead(&task.lease, task.cursor, task.chunk, count)) {
      if (task.lease.status != DS_CANONICAL_WAIT) task.status = DS_SONG_EXPORT_CORRUPT;
      return false;
    }
    task.count = count;
    task.status = DS_SONG_EXPORT_CHUNK;
  }
  if (capacity < task.count) return false;
  memcpy(output, task.chunk, task.count);
  written = task.count;
  return true;
}

// The receiver must not commit the export until DONE confirms the full CRC.
boolean dsSongExportAck(DsSongExport& task, uint32_t offset, uint16_t count) {
  if (task.status != DS_SONG_EXPORT_CHUNK || offset != task.cursor || count != task.count ||
      !dsSongExportLeaseValid(task)) return false;
  task.crc = dsStoreCrc(task.crc, task.chunk, task.count);
  task.cursor += task.count;
  task.count = 0;
  if (task.cursor == task.lease.length) {
    task.status = ~task.crc == task.lease.crc ? DS_SONG_EXPORT_DONE : DS_SONG_EXPORT_CORRUPT;
    return task.status == DS_SONG_EXPORT_DONE;
  }
  task.status = DS_SONG_EXPORT_READING;
  return true;
}

boolean dsSongExportClose(DsSongExport& task) {
  if (!task.lease.active || !task.lease.inUse) return false;
  task.lease.inUse = false;
  if (!dsSnapshotSliceLeaseRelease(task.lease)) { task.lease.inUse = true; return false; }
  memset(&task, 0, sizeof(task));
  return true;
}
