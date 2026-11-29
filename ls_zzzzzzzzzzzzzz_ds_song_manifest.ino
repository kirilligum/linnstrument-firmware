/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Prepares metadata for an inspected song whose canonical event section was
// copied and verified. The caller reserves all objects and devices. This does
// not write the metadata, publish a song root, or change the live engine.
boolean dsSongManifestPrepare(DsSongInspectTask& inspection, DsSnapshot& events,
                              byte* output, uint16_t size) {
  if (!output || size != DS_MAPPED_MANIFEST_BYTES || !dsSongProofMatches(inspection) ||
      events.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(events) ||
      events.latestLength != DS_EVENT_STORE_BYTES || events.latestCrc != ~inspection.eventCrc ||
      dsStoreOverlaps(output, size, &inspection, sizeof(inspection)) ||
      dsStoreOverlaps(output, size, inspection.image, sizeof(*inspection.image)) ||
      dsStoreOverlaps(output, size, inspection.scratch, sizeof(*inspection.scratch)) ||
      dsStoreOverlaps(output, size, inspection.lease, sizeof(*inspection.lease)) ||
      dsStoreOverlaps(output, size, &events, sizeof(events)) ||
      dsStoreOverlaps(output, size, inspection.lease->snapshot, sizeof(*inspection.lease->snapshot)) ||
      !dsSnapshotSliceLeaseRead(inspection.lease, 0, NULL, 0)) return false;
  if (!dsPatternBankDecode(inspection.scratch->pattern, inspection.image->pattern, sizeof(inspection.image->pattern))) return false;
  DsMappedEventReader reader;
  dsMappedEventReaderInit(reader);
  dsEventSegmentMapIdentity(reader.map);
  if (!dsMappedEventReaderBind(reader, events, 0, reader.map)) return false;
  DsMappedManifest manifest;
  boolean ok = dsMappedManifestCreate(manifest, reader, inspection.scratch->pattern.arranger);
  if (!dsMappedEventReaderUnbind(reader)) return false;
  return ok && dsMappedManifestEncode(manifest, output, size);
}
