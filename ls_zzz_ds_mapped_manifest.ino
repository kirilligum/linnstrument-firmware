/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The owner must reserve the backing snapshot while any durable manifest
// references it, including after reboot, before permitting any writer. It must
// also bind the same physical device; the stored coordinates and CRC are not
// a unique device identity or a substitute for that ownership guarantee.
boolean dsMappedManifestCreate(DsMappedManifest& manifest, DsMappedEventReader& reader,
                               const byte* arranger) {
  if (!arranger || dsEventSnapshotReaderStatus(reader.backing) != DS_EVENT_READY ||
      !dsEventSegmentMapValid(reader.map)) return false;
  for (byte i = 0; i < 64; ++i) if (arranger[i] > 4) return false;
  DsSnapshot& backing = *reader.backing.snapshot;
  DsMappedManifest next;
  next.backingBase = backing.device.base;
  next.backingSize = backing.device.size;
  next.generation = backing.latestGeneration;
  next.length = backing.latestLength;
  next.crc = backing.latestCrc;
  next.eventOffset = reader.backing.eventOffset;
  next.bank = backing.latestBank;
  memcpy(next.arranger, arranger, 64);
  next.map = reader.map;
  manifest = next;
  return true;
}

boolean dsMappedManifestMatches(const DsMappedManifest& manifest, const DsSnapshot& backing) {
  if (!dsSnapshotReadable(backing) || manifest.backingBase != backing.device.base ||
      manifest.backingSize != backing.device.size || manifest.generation != backing.latestGeneration ||
      manifest.length != backing.latestLength || manifest.crc != backing.latestCrc ||
      manifest.bank != backing.latestBank || manifest.eventOffset > manifest.length ||
      DS_EVENT_STORE_BYTES > manifest.length - manifest.eventOffset || !dsEventSegmentMapValid(manifest.map)) return false;
  for (byte i = 0; i < 64; ++i) if (manifest.arranger[i] > 4) return false;
  return true;
}

boolean dsMappedManifestEncode(const DsMappedManifest& manifest, byte* output, uint16_t size) {
  if (!output || size != DS_MAPPED_MANIFEST_BYTES || manifest.bank > 1 ||
      manifest.eventOffset > manifest.length || DS_EVENT_STORE_BYTES > manifest.length - manifest.eventOffset ||
      !dsEventSegmentMapValid(manifest.map)) return false;
  for (byte i = 0; i < 64; ++i) if (manifest.arranger[i] > 4) return false;
  memcpy(output, "DSM1", 4);
  dsStorePut32(output + 4, manifest.backingBase);
  dsStorePut32(output + 8, manifest.backingSize);
  dsStorePut32(output + 12, manifest.generation);
  dsStorePut32(output + 16, manifest.length);
  dsStorePut32(output + 20, manifest.crc);
  dsStorePut32(output + 24, manifest.eventOffset);
  output[28] = manifest.bank;
  output[29] = output[30] = output[31] = 0;
  memcpy(output + 32, manifest.arranger, 64);
  memcpy(output + 96, manifest.map.segment, 64);
  return true;
}

boolean dsMappedManifestInspect(DsMappedManifest& manifest, const byte* input, uint16_t size) {
  if (!input || size != DS_MAPPED_MANIFEST_BYTES || memcmp(input, "DSM1", 4) ||
      input[29] || input[30] || input[31]) return false;
  DsMappedManifest next;
  next.backingBase = dsStoreGet32(input + 4);
  next.backingSize = dsStoreGet32(input + 8);
  next.generation = dsStoreGet32(input + 12);
  next.length = dsStoreGet32(input + 16);
  next.crc = dsStoreGet32(input + 20);
  next.eventOffset = dsStoreGet32(input + 24);
  next.bank = input[28];
  memcpy(next.arranger, input + 32, 64);
  memcpy(next.map.segment, input + 96, 64);
  if (next.bank > 1 || next.eventOffset > next.length || DS_EVENT_STORE_BYTES > next.length - next.eventOffset ||
      !dsEventSegmentMapValid(next.map)) return false;
  for (byte i = 0; i < 64; ++i) if (next.arranger[i] > 4) return false;
  manifest = next;
  return true;
}

boolean dsMappedManifestDecode(DsMappedManifest& manifest, const byte* input, uint16_t size,
                               const DsSnapshot& backing) {
  DsMappedManifest next;
  if (!dsMappedManifestInspect(next, input, size) || !dsMappedManifestMatches(next, backing)) return false;
  manifest = next;
  return true;
}

// Inspection is not authentication. The caller must obtain the bytes from a
// verified metadata snapshot and bind the same physical backing device.
boolean dsMappedManifestBeginSelect(const DsMappedManifest& manifest, DsSnapshot& backing) {
  if (manifest.backingBase != backing.device.base || manifest.backingSize != backing.device.size ||
      manifest.eventOffset > manifest.length || DS_EVENT_STORE_BYTES > manifest.length - manifest.eventOffset ||
      !dsEventSegmentMapValid(manifest.map)) return false;
  for (byte i = 0; i < 64; ++i) if (manifest.arranger[i] > 4) return false;
  return dsSnapshotBeginSelect(backing, manifest.bank, manifest.generation, manifest.length, manifest.crc);
}
