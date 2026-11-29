/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongSaveInit(DsSongSaveTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSongSaveDeviceOverlap(const DsStoreDevice& a, const DsStoreDevice& b) {
  if (a.context != b.context) return false;
  return (uint64_t)a.base < (uint64_t)b.base + b.size && (uint64_t)b.base < (uint64_t)a.base + a.size;
}

// The caller guarantees distinct device contexts do not alias the same physical
// storage and retains task, source, snapshots and the captured image until the
// task is terminal. The source owns the two leases and image while active.
boolean dsSongSaveBegin(DsSongSaveTask& task, DsSongSource& source, DsSnapshot& destination) {
  if (!source.active || source.consumer || !source.events || !source.events->metadata ||
      !source.events->reader.backing.snapshot || !source.chords || !source.chords->snapshot ||
      !source.image || dsStoreOverlaps(&task, sizeof(task), &source, sizeof(source)) ||
      dsStoreOverlaps(&task, sizeof(task), &destination, sizeof(destination)) ||
      dsStoreOverlaps(&task, sizeof(task), source.image, sizeof(*source.image)) ||
      dsStoreOverlaps(&task, sizeof(task), source.events, sizeof(*source.events)) ||
      dsStoreOverlaps(&task, sizeof(task), source.chords, sizeof(*source.chords)) ||
      dsStoreOverlaps(&task, sizeof(task), source.events->metadata, sizeof(*source.events->metadata)) ||
      dsStoreOverlaps(&task, sizeof(task), source.events->reader.backing.snapshot, sizeof(*source.events->reader.backing.snapshot)) ||
      dsStoreOverlaps(&task, sizeof(task), source.chords->snapshot, sizeof(*source.chords->snapshot)) ||
      dsStoreOverlaps(&destination, sizeof(destination), &source, sizeof(source)) ||
      dsStoreOverlaps(&destination, sizeof(destination), source.image, sizeof(*source.image)) ||
      dsStoreOverlaps(&destination, sizeof(destination), source.events, sizeof(*source.events)) ||
      dsStoreOverlaps(&destination, sizeof(destination), source.chords, sizeof(*source.chords)) ||
      &destination == source.events->metadata || &destination == source.events->reader.backing.snapshot ||
      &destination == source.chords->snapshot ||
      dsSongSaveDeviceOverlap(destination.device, source.events->metadata->device) ||
      dsSongSaveDeviceOverlap(destination.device, source.events->reader.backing.snapshot->device) ||
      dsSongSaveDeviceOverlap(destination.device, source.chords->snapshot->device) ||
      !dsSongSourceRead(&source, 0, NULL, 0)) return false;
  if (!dsSnapshotStreamBeginSource(task.stream, destination, dsSongSourceRead, &source, DS_SONG_SOURCE_BYTES)) return false;
  task.source = &source;
  source.consumer = true;
  return true;
}

boolean dsSongSaveCancel(DsSongSaveTask& task) {
  return task.source && dsSnapshotStreamCancel(task.stream, false);
}

DsSnapshotStreamStatus dsSongSaveService(DsSongSaveTask& task) {
  if (!task.source) return task.stream.status;
  DsSnapshotStreamStatus status = dsSnapshotStreamService(task.stream);
  if (status == DS_STREAM_WRITING &&
      (task.source->status == DS_CANONICAL_CORRUPT || task.source->status == DS_CANONICAL_INVALID)) {
    dsSnapshotStreamCancel(task.stream, true);
    status = task.stream.status;
  }
  if (status == DS_STREAM_DONE || status == DS_STREAM_CANCELLED || status == DS_STREAM_FAILED) {
    task.source->consumer = false;
    task.source = NULL;
  }
  return status;
}
