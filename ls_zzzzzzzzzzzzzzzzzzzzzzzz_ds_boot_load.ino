/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
static_assert(sizeof(DsSongSettingsScratch) >= DS_MAPPED_MANIFEST_BYTES, "manifest scratch too small");

void dsBootLoadInit(DsBootLoadTask& task) { memset(&task, 0, sizeof(task)); }

static DsBootLoadStatus dsBootLoadFinish(DsBootLoadTask& task, DsBootLoadStatus status) {
  if (dsSongInspectActive(task.inspection.status) && !dsSongInspectCancel(task.inspection)) status = DS_BOOT_LOAD_FAILED;
  if (task.apply.status >= DS_SONG_APPLY_CORE && task.apply.status <= DS_SONG_APPLY_MODULATION &&
      !dsSongApplyCancel(task.apply)) status = DS_BOOT_LOAD_FAILED;
  if (task.reader.backing.snapshot && !dsMappedEventReaderUnbind(task.reader)) status = DS_BOOT_LOAD_FAILED;
  if (task.metadata.active && !dsSnapshotSliceLeaseRelease(task.metadata)) status = DS_BOOT_LOAD_FAILED;
  if (task.stage.active && !dsSnapshotSliceLeaseRelease(task.stage)) status = DS_BOOT_LOAD_FAILED;
  task.status = status;
  return status;
}

// The owner exclusively reserves the verified boot stores, candidate and
// scratch objects. Failure or cancellation can partially change the candidate,
// which must be discarded. This does not activate the mode or emit MIDI.
boolean dsBootLoadBegin(DsBootLoadTask& task, DsStorageBootTask& boot, DsEngine& candidate,
                         DsSongSettingsImage& image, DsSongSettingsScratch& scratch, boolean quarantined) {
  if ((task.status >= DS_BOOT_LOAD_INSPECT && task.status <= DS_BOOT_LOAD_APPLY) || !quarantined ||
      boot.status != DS_STORAGE_BOOT_READY || !dsSongCandidateIdle(candidate) || image.inUse) return false;
  const void* objects[] = {&task, &boot, &candidate, &image, &scratch, candidate.generator,
    candidate.generator ? candidate.generator->song : NULL, candidate.virtualCv, candidate.virtualNotes, candidate.asyncEngine};
  const size_t sizes[] = {sizeof(task), sizeof(boot), sizeof(candidate), sizeof(image), sizeof(scratch),
    sizeof(DsGeneratorEvent), sizeof(DsGeneratorSong), sizeof(DsVirtualCvBank), sizeof(DsMidiNotes), sizeof(DsAsyncEngine)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (objects[i]) for (byte j = 0; j < i; ++j)
      if (objects[j] && dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  for (byte i = 0; i < 5; ++i)
    if (boot.stores[i].status != DS_SNAPSHOT_READY || !boot.stores[i].found || boot.stores[i].pins) return false;
  if (boot.stores[1].latestLength != DS_CHORD_STORE_BYTES ||
      boot.stores[2].latestLength != DS_MAPPED_MANIFEST_BYTES ||
      boot.stores[3].latestLength != DS_SONG_SOURCE_BYTES) return false;
  memset(&task, 0, sizeof(task));
  task.boot = &boot;
  task.candidate = &candidate;
  task.image = &image;
  task.scratch = &scratch;
  if (!dsSnapshotSliceLeaseBegin(task.stage, boot.stores[3], 0, DS_SONG_SOURCE_BYTES) ||
      !dsSnapshotSliceLeaseBegin(task.metadata, boot.stores[2], 0, DS_MAPPED_MANIFEST_BYTES) ||
      !dsSongInspectBegin(task.inspection, task.stage, candidate, image, scratch)) {
    dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
    return false;
  }
  task.status = DS_BOOT_LOAD_INSPECT;
  return true;
}

boolean dsBootLoadCancel(DsBootLoadTask& task) {
  if (task.status < DS_BOOT_LOAD_INSPECT || task.status > DS_BOOT_LOAD_APPLY) return false;
  if (task.status == DS_BOOT_LOAD_INSPECT && !dsSongInspectCancel(task.inspection)) return false;
  if (task.status == DS_BOOT_LOAD_APPLY && !dsSongApplyCancel(task.apply)) return false;
  dsBootLoadFinish(task, DS_BOOT_LOAD_CANCELLED);
  return true;
}

DsBootLoadStatus dsBootLoadService(DsBootLoadTask& task) {
  if (task.status < DS_BOOT_LOAD_INSPECT || task.status > DS_BOOT_LOAD_APPLY) return task.status;
  if (!dsSnapshotSliceLeaseRead(&task.metadata, 0, NULL, 0)) {
    if (task.metadata.status == DS_CANONICAL_WAIT) return task.status;
    return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
  }
  if (task.status == DS_BOOT_LOAD_INSPECT) {
    DsSongInspectStatus status = dsSongInspectService(task.inspection);
    if (status == DS_INSPECT_DONE) {
      if (~task.inspection.chordCrc != task.boot->stores[1].latestCrc)
        return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
      task.cursor = 0;
      task.crc = 0xffffffffu;
      task.status = DS_BOOT_LOAD_MANIFEST;
    }
    else if (status == DS_INSPECT_UNSUPPORTED) return dsBootLoadFinish(task, DS_BOOT_LOAD_UNSUPPORTED);
    else if (!dsSongInspectActive(status)) return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
  }
  else if (task.status == DS_BOOT_LOAD_MANIFEST) {
    uint16_t count = DS_MAPPED_MANIFEST_BYTES - task.cursor;
    if (count > 64) count = 64;
    // Inspection has finished; rebuild the pattern after using its scratch bytes.
    byte* manifestBytes = (byte*)task.scratch;
    if (!dsSnapshotSliceLeaseRead(&task.metadata, task.cursor, manifestBytes + task.cursor, count)) {
      if (task.metadata.status == DS_CANONICAL_WAIT) return task.status;
      return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
    }
    task.crc = dsStoreCrc(task.crc, manifestBytes + task.cursor, count);
    task.cursor += count;
    if (task.cursor == DS_MAPPED_MANIFEST_BYTES) {
      if (~task.crc != task.metadata.crc ||
          !dsMappedManifestDecode(task.manifest, manifestBytes, DS_MAPPED_MANIFEST_BYTES, task.boot->stores[0]) ||
          !dsPatternBankDecode(task.scratch->pattern, task.image->pattern, sizeof(task.image->pattern)) ||
          memcmp(task.manifest.arranger, task.scratch->pattern.arranger, 64) ||
          !dsMappedEventReaderBind(task.reader, task.boot->stores[0], task.manifest.eventOffset, task.manifest.map))
        return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
      task.events.read = dsMappedEventReaderRead;
      task.events.context = &task.reader;
      task.cursor = 0;
      task.crc = 0xffffffffu;
      task.status = DS_BOOT_LOAD_EVENTS;
    }
  }
  else if (task.status == DS_BOOT_LOAD_EVENTS) {
    uint16_t count = DS_EVENT_STORE_BYTES - task.cursor < sizeof(task.buffer) ?
      DS_EVENT_STORE_BYTES - task.cursor : sizeof(task.buffer);
    if (!dsCanonicalEventSourceRead(&task.events, task.cursor, task.buffer, count)) {
      if (task.events.status == DS_CANONICAL_WAIT) return task.status;
      return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
    }
    task.crc = dsStoreCrc(task.crc, task.buffer, count);
    task.cursor += count;
    if (task.cursor == DS_EVENT_STORE_BYTES) {
      if (task.crc != task.inspection.eventCrc || !dsMappedEventReaderUnbind(task.reader) ||
          !dsSongApplyBegin(task.apply, task.inspection, *task.candidate, true))
        return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
      task.status = DS_BOOT_LOAD_APPLY;
    }
  }
  else {
    DsSongApplyStatus status = dsSongApplyService(task.apply);
    if (status == DS_SONG_APPLY_DONE) return dsBootLoadFinish(task, DS_BOOT_LOAD_DONE);
    if (status == DS_SONG_APPLY_FAILED || status == DS_SONG_APPLY_CANCELLED)
      return dsBootLoadFinish(task, DS_BOOT_LOAD_FAILED);
  }
  return task.status;
}
