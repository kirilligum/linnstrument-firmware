/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongEventLeaseInit(DsSongEventLease& lease) { memset(&lease, 0, sizeof(lease)); }

// Both snapshots and the phase must outlive the
// lease and must not be reinitialized. This lease does not freeze other song
// settings; the song owner must capture those under its own edit exclusion.
boolean dsSongEventLeaseBegin(DsSongEventLease& lease, const DsMappedEventPhase& phase) {
  if (lease.active || !phase.metadata || !phase.backing || !phase.manifest ||
      phase.metadata == phase.backing || phase.publishBarrier ||
      phase.metadata->status != DS_SNAPSHOT_READY || !dsSnapshotReadable(*phase.metadata) || phase.metadata->pins == 255 ||
      phase.metadata->latestLength != DS_MAPPED_MANIFEST_BYTES ||
      !dsMappedManifestMatches(*phase.manifest, *phase.backing) ||
      dsStoreOverlaps(&lease, sizeof(lease), &phase, sizeof(phase)) ||
      dsStoreOverlaps(&lease, sizeof(lease), phase.metadata, sizeof(*phase.metadata)) ||
      dsStoreOverlaps(&lease, sizeof(lease), phase.backing, sizeof(*phase.backing)) ||
      dsStoreOverlaps(&lease, sizeof(lease), phase.manifest, sizeof(*phase.manifest))) return false;
  ++phase.metadata->pins;
  // The map used to save must be the map in the committed metadata, not a
  // newer in-memory edit. Read in bounded chunks while publication is pinned.
  byte manifestBytes[DS_MAPPED_MANIFEST_BYTES];
  byte chunk[64];
  if (!dsMappedManifestEncode(*phase.manifest, manifestBytes, sizeof(manifestBytes))) {
    --phase.metadata->pins;
    return false;
  }
  for (uint16_t offset = 0; offset < sizeof(manifestBytes); offset += sizeof(chunk)) {
    uint16_t count = sizeof(manifestBytes) - offset;
    if (count > sizeof(chunk)) count = sizeof(chunk);
    if (!dsSnapshotRead(*phase.metadata, offset, chunk, count) || memcmp(chunk, manifestBytes + offset, count)) {
      --phase.metadata->pins;
      return false;
    }
  }
  dsMappedEventReaderInit(lease.reader);
  if (!dsMappedEventReaderBind(lease.reader, *phase.backing, phase.manifest->eventOffset, phase.manifest->map)) {
    --phase.metadata->pins;
    return false;
  }
  lease.metadata = phase.metadata;
  lease.deviceContext = phase.metadata->device.context;
  lease.deviceRead = phase.metadata->device.read;
  lease.deviceBase = phase.metadata->device.base;
  lease.deviceSize = phase.metadata->device.size;
  lease.generation = phase.metadata->latestGeneration;
  lease.crc = phase.metadata->latestCrc;
  lease.bank = phase.metadata->latestBank;
  memcpy(lease.arranger, phase.manifest->arranger, sizeof(lease.arranger));
  lease.source.read = dsMappedEventReaderRead;
  lease.source.context = &lease.reader;
  lease.source.status = DS_CANONICAL_READY;
  lease.active = true;
  return true;
}

boolean dsSongEventLeaseRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsSongEventLease& lease = *(DsSongEventLease*)raw;
  if (length && output && dsStoreOverlaps(&lease, sizeof(lease), output, length)) return false;
  if (!lease.active || !lease.metadata) { lease.source.status = DS_CANONICAL_CORRUPT; return false; }
  DsSnapshot& metadata = *lease.metadata;
  if (metadata.status == DS_SNAPSHOT_SCANNING || metadata.status == DS_SNAPSHOT_SELECTING ||
      metadata.status == DS_SNAPSHOT_COMMITTING) { lease.source.status = DS_CANONICAL_WAIT; return false; }
  if (!metadata.pins || !dsSnapshotReadable(metadata) || metadata.latestBank != lease.bank ||
      metadata.latestGeneration != lease.generation || metadata.latestCrc != lease.crc ||
      metadata.latestLength != DS_MAPPED_MANIFEST_BYTES || metadata.device.context != lease.deviceContext ||
      metadata.device.read != lease.deviceRead || metadata.device.base != lease.deviceBase ||
      metadata.device.size != lease.deviceSize) { lease.source.status = DS_CANONICAL_CORRUPT; return false; }
  return dsCanonicalEventSourceRead(&lease.source, offset, output, length);
}

// Release only after every consumer has reached its terminal state.
boolean dsSongEventLeaseRelease(DsSongEventLease& lease) {
  if (!lease.active || lease.inUse || !lease.metadata || !lease.metadata->pins || !lease.reader.backing.snapshot ||
      !lease.reader.backing.snapshot->pins) return false;
  if (!dsMappedEventReaderUnbind(lease.reader)) return false;
  --lease.metadata->pins;
  lease.active = false;
  lease.metadata = NULL;
  return true;
}
