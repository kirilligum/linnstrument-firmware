/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Structural validation covers each entire chord record, even when the caller
// asks for only part of one. At most two bounded snapshot reads are required.
boolean dsChordSourceRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsChordSource& source = *(DsChordSource*)raw;
  if (length && output && (dsStoreOverlaps(&source, sizeof(source), output, length) ||
      (source.lease && dsStoreOverlaps(source.lease, sizeof(*source.lease), output, length)) ||
      (source.lease && source.lease->snapshot && dsStoreOverlaps(source.lease->snapshot, sizeof(*source.lease->snapshot), output, length)))) return false;
  if (!source.lease || !source.lease->active || source.lease->length != DS_CHORD_STORE_BYTES) {
    source.status = DS_CANONICAL_CORRUPT;
    return false;
  }
  if (length > 64 || offset > DS_CHORD_STORE_BYTES || length > DS_CHORD_STORE_BYTES - offset ||
      (length && !output)) { source.status = DS_CANONICAL_INVALID; return false; }
  if (!length) {
    if (!dsSnapshotSliceLeaseRead(source.lease, offset, NULL, 0)) {
      source.status = source.lease->status;
      return false;
    }
    source.status = DS_CANONICAL_READY;
    return true;
  }
  uint32_t first = offset - offset % DS_CHORD_STORE_RECORD_SIZE;
  uint32_t last = (offset + length + DS_CHORD_STORE_RECORD_SIZE - 1) / DS_CHORD_STORE_RECORD_SIZE * DS_CHORD_STORE_RECORD_SIZE;
  uint16_t total = last - first;
  byte candidate[68];
  uint16_t count = total > 64 ? 64 : total;
  if (!dsSnapshotSliceLeaseRead(source.lease, first, candidate, count) ||
      (total > count && !dsSnapshotSliceLeaseRead(source.lease, first + count, candidate + count, total - count))) {
    source.status = source.lease->status;
    return false;
  }
  for (uint16_t pos = 0; pos < total; pos += DS_CHORD_STORE_RECORD_SIZE) {
    byte name;
    uint32_t intervals;
    if (dsChordStoreDecode(candidate + pos, DS_CHORD_STORE_RECORD_SIZE, name, intervals) == DS_CUSTOM_CORRUPT) {
      source.status = DS_CANONICAL_CORRUPT;
      return false;
    }
  }
  memcpy(output, candidate + offset - first, length);
  source.status = DS_CANONICAL_READY;
  return true;
}
