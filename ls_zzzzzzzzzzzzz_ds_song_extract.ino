/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongExtractInit(DsSongExtractTask& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSongExtractRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsSongExtractTask& task = *(DsSongExtractTask*)raw;
  if (!task.active || !task.lease || offset > task.length || length > task.length - offset) return false;
  return dsSnapshotSliceLeaseRead(task.lease, task.offset + offset, output, length);
}

// Extract one inspected section into a separate snapshot. The caller retains
// and excludes mutation of the inspector, image, source, destination and their
// devices. A successful extraction does not update the song root or live engine.
boolean dsSongExtractBegin(DsSongExtractTask& task, DsSongInspectTask& inspection,
                           DsSnapshotSliceLease& lease, DsSnapshot& destination, boolean chords) {
  if (task.active || inspection.lease != &lease || !dsSongProofMatches(inspection)) return false;
  const void* objects[] = {&task, &inspection, &lease, &destination, lease.snapshot, inspection.image};
  const size_t sizes[] = {sizeof(task), sizeof(inspection), sizeof(lease), sizeof(destination),
    sizeof(*lease.snapshot), sizeof(*inspection.image)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = i + 1; j < sizeof(objects) / sizeof(objects[0]); ++j)
      if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  if (lease.deviceContext == destination.device.context &&
      (uint64_t)lease.deviceBase < (uint64_t)destination.device.base + destination.device.size &&
      (uint64_t)destination.device.base < (uint64_t)lease.deviceBase + lease.deviceSize) return false;
  if (!dsSnapshotSliceLeaseRead(&lease, 0, NULL, 0)) return false;
  task.offset = DS_SONG_SOURCE_HEADER_BYTES + (chords ? DS_EVENT_STORE_BYTES : 0);
  task.length = chords ? DS_CHORD_STORE_BYTES : DS_EVENT_STORE_BYTES;
  task.expectedCrc = ~(chords ? inspection.chordCrc : inspection.eventCrc);
  task.inspection = &inspection;
  task.lease = &lease;
  task.active = true;
  if (!dsSnapshotStreamBeginSource(task.stream, destination, dsSongExtractRead, &task, task.length)) {
    task.active = false;
    task.inspection = NULL;
    task.lease = NULL;
    return false;
  }
  lease.inUse = true;
  inspection.image->inUse = true;
  return true;
}

boolean dsSongExtractCancel(DsSongExtractTask& task) {
  return task.active && dsSnapshotStreamCancel(task.stream, false);
}

DsSnapshotStreamStatus dsSongExtractService(DsSongExtractTask& task) {
  if (!task.active) return task.stream.status;
  DsSnapshotStreamStatus status = dsSnapshotStreamService(task.stream);
  if (status == DS_STREAM_WRITING &&
      (task.lease->status == DS_CANONICAL_CORRUPT || task.lease->status == DS_CANONICAL_INVALID)) {
    dsSnapshotStreamCancel(task.stream, true);
    status = task.stream.status;
  }
  if (status == DS_STREAM_PUBLISHING && task.stream.destination->expectedCrc != task.expectedCrc) {
    dsSnapshotStreamCancel(task.stream, true);
    status = task.stream.status;
  }
  if (status == DS_STREAM_DONE || status == DS_STREAM_CANCELLED || status == DS_STREAM_FAILED) {
    task.lease->inUse = false;
    task.inspection->image->inUse = false;
    task.active = false;
    task.lease = NULL;
    task.inspection = NULL;
  }
  return status;
}
