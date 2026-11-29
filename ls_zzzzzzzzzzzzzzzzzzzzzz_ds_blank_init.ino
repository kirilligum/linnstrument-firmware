/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsBlankInitInit(DsBlankInitTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsBlankInitRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsBlankInitTask& task = *(DsBlankInitTask*)raw;
  if (!output || length > 64 || offset > task.length || length > task.length - offset ||
      dsStoreOverlaps(output, length, &task, sizeof(task))) return false;
  memset(output, 0, length);
  return true;
}

// Only a fresh, entirely empty boot scan grants permission to prepare banks.
// The owner reserves the device and task exclusively, and must finish the
// staged song and root before exposing the result. An interrupted write may
// leave committed banks without a root, which must not be reset.
boolean dsBlankInitBegin(DsBlankInitTask& task, DsStorageBootTask& boot, const byte* arranger) {
  if ((task.status >= DS_BLANK_EVENTS && task.status <= DS_BLANK_MANIFEST) || !arranger ||
      boot.status != DS_STORAGE_BOOT_EMPTY || dsStoreOverlaps(&task, sizeof(task), &boot, sizeof(boot)) ||
      dsStoreOverlaps(arranger, 64, &task, sizeof(task)) ||
      dsStoreOverlaps(arranger, 64, &boot, sizeof(boot))) return false;
  for (byte i = 0; i < 64; ++i) if (arranger[i] > 4) return false;
  for (byte i = 0; i < 5; ++i)
    if (boot.stores[i].status != DS_SNAPSHOT_EMPTY || boot.stores[i].pins || boot.stores[i].found) return false;
  memset(&task, 0, sizeof(task));
  task.boot = &boot;
  memcpy(task.arranger, arranger, sizeof(task.arranger));
  task.status = DS_BLANK_EVENTS;
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  return true;
}

boolean dsBlankInitCancel(DsBlankInitTask& task) {
  if ((task.status < DS_BLANK_EVENTS || task.status > DS_BLANK_MANIFEST) || task.cancelling) return false;
  if (task.started && !dsSnapshotStreamCancel(task.stream, false)) return false;
  task.cancelling = true;
  if (!task.started) task.status = DS_BLANK_CANCELLED;
  return true;
}

// The generated manifest names the just-verified event bank and identity map.
static boolean dsBlankInitManifest(DsBlankInitTask& task) {
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  dsEventSegmentMapIdentity(reader.map);
  if (!dsMappedEventReaderBind(reader, task.boot->stores[0], 0, reader.map)) return false;
  DsMappedManifest manifest;
  boolean ok = dsMappedManifestCreate(manifest, reader, task.arranger) &&
               dsMappedManifestEncode(manifest, task.manifest, sizeof(task.manifest));
  if (!dsMappedEventReaderUnbind(reader)) return false;
  return ok;
}

DsBlankInitStatus dsBlankInitService(DsBlankInitTask& task) {
  if (task.status < DS_BLANK_EVENTS || task.status > DS_BLANK_MANIFEST) return task.status;
  if (!task.started) {
    dsSnapshotStreamInit(task.stream);
    byte index = task.status == DS_BLANK_EVENTS ? 0 : task.status == DS_BLANK_CHORDS ? 1 : 2;
    DsStoreRead read = dsBlankInitRead;
    void* source = &task;
    if (task.status == DS_BLANK_MANIFEST) {
      if (!dsBlankInitManifest(task)) { task.status = DS_BLANK_FAILED; return task.status; }
      task.manifestSource.bytes = task.manifest;
      task.manifestSource.length = sizeof(task.manifest);
      task.length = task.manifestSource.length;
      read = dsMemorySourceRead;
      source = &task.manifestSource;
    }
    else task.length = task.status == DS_BLANK_EVENTS ? DS_EVENT_STORE_BYTES : DS_CHORD_STORE_BYTES;
    if (!dsSnapshotStreamBeginSource(task.stream, task.boot->stores[index], read, source, task.length))
      task.status = DS_BLANK_FAILED;
    else task.started = true;
    return task.status;
  }
  DsSnapshotStreamStatus status = dsSnapshotStreamService(task.stream);
  if (status == DS_STREAM_FAILED) task.status = DS_BLANK_FAILED;
  else if (status == DS_STREAM_CANCELLED) task.status = DS_BLANK_CANCELLED;
  else if (status == DS_STREAM_DONE) {
    if (task.cancelling) task.status = DS_BLANK_CANCELLED;
    else if (task.status < DS_BLANK_MANIFEST) { task.status = (DsBlankInitStatus)(task.status + 1); task.started = false; }
    else task.status = DS_BLANK_DONE;
  }
  return task.status;
}
