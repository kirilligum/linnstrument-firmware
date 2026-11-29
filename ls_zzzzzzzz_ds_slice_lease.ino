/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSnapshotSliceLeaseInit(DsSnapshotSliceLease& lease) { memset(&lease, 0, sizeof(lease)); }

// The snapshot and device outlive the lease and must not be reinitialized.
boolean dsSnapshotSliceLeaseBegin(DsSnapshotSliceLease& lease, DsSnapshot& snapshot,
                                   uint32_t offset, uint32_t length) {
  if (lease.active || dsStoreOverlaps(&lease, sizeof(lease), &snapshot, sizeof(snapshot)) ||
      snapshot.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(snapshot) || snapshot.pins == 255 ||
      !length || offset > snapshot.latestLength || length > snapshot.latestLength - offset) return false;
  ++snapshot.pins;
  lease.snapshot = &snapshot;
  lease.deviceContext = snapshot.device.context;
  lease.deviceRead = snapshot.device.read;
  lease.deviceBase = snapshot.device.base;
  lease.deviceSize = snapshot.device.size;
  lease.generation = snapshot.latestGeneration;
  lease.crc = snapshot.latestCrc;
  lease.snapshotLength = snapshot.latestLength;
  lease.bank = snapshot.latestBank;
  lease.offset = offset;
  lease.length = length;
  lease.status = DS_CANONICAL_READY;
  lease.active = true;
  return true;
}

boolean dsSnapshotSliceLeaseRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsSnapshotSliceLease& lease = *(DsSnapshotSliceLease*)raw;
  if (length && output && (dsStoreOverlaps(&lease, sizeof(lease), output, length) ||
      (lease.snapshot && dsStoreOverlaps(lease.snapshot, sizeof(*lease.snapshot), output, length)))) return false;
  if (!lease.active || !lease.snapshot) { lease.status = DS_CANONICAL_CORRUPT; return false; }
  if (length > 64 || offset > lease.length || length > lease.length - offset || (length && !output)) {
    lease.status = DS_CANONICAL_INVALID;
    return false;
  }
  DsSnapshot& snapshot = *lease.snapshot;
  if (snapshot.status == DS_SNAPSHOT_SCANNING || snapshot.status == DS_SNAPSHOT_SELECTING ||
      snapshot.status == DS_SNAPSHOT_COMMITTING) { lease.status = DS_CANONICAL_WAIT; return false; }
  if (!snapshot.pins || !dsSnapshotReadable(snapshot) || snapshot.latestBank != lease.bank ||
      snapshot.latestGeneration != lease.generation || snapshot.latestCrc != lease.crc ||
      snapshot.latestLength != lease.snapshotLength || snapshot.device.context != lease.deviceContext ||
      snapshot.device.read != lease.deviceRead || snapshot.device.base != lease.deviceBase ||
      snapshot.device.size != lease.deviceSize) { lease.status = DS_CANONICAL_CORRUPT; return false; }
  byte candidate[64];
  if (length && !dsSnapshotRead(snapshot, lease.offset + offset, candidate, length)) {
    lease.status = DS_CANONICAL_WAIT;
    return false;
  }
  if (length) memcpy(output, candidate, length);
  lease.status = DS_CANONICAL_READY;
  return true;
}

boolean dsSnapshotSliceLeaseRelease(DsSnapshotSliceLease& lease) {
  if (!lease.active || lease.inUse || !lease.snapshot || !lease.snapshot->pins) return false;
  --lease.snapshot->pins;
  lease.snapshot = NULL;
  lease.active = false;
  return true;
}
