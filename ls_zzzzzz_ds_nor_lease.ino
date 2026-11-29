/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsNorReadLeaseInit(DsNorReadLease& lease) { memset(&lease, 0, sizeof(lease)); }

// The owner keeps the device and scan alive, excludes other device users, and
// must not reinitialize either object until all leases are released.
boolean dsNorReadLeaseBegin(DsNorReadLease& lease, DsNorScan& scan) {
  if (lease.active || dsStoreOverlaps(&lease, sizeof(lease), &scan, sizeof(scan)) ||
      scan.status != DS_NOR_SCAN_READY || !scan.found || scan.latestBank > 1 ||
      !scan.device.read || scan.pins == 255 || scan.bankSize < DS_NOR_HEADER_BYTES ||
      scan.latest.length > scan.bankSize - DS_NOR_HEADER_BYTES) return false;
  ++scan.pins;
  lease.scan = &scan;
  lease.device = scan.device;
  lease.header = scan.latest;
  lease.bankSize = scan.bankSize;
  lease.bank = scan.latestBank;
  lease.status = DS_CANONICAL_READY;
  lease.active = true;
  return true;
}

boolean dsNorReadLeaseRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsNorReadLease& lease = *(DsNorReadLease*)raw;
  if (length && output && (dsStoreOverlaps(&lease, sizeof(lease), output, length) ||
      (lease.scan && dsStoreOverlaps(lease.scan, sizeof(*lease.scan), output, length)))) return false;
  if (!lease.active || !lease.scan) { lease.status = DS_CANONICAL_CORRUPT; return false; }
  if (length > 64 || offset > lease.header.length || length > lease.header.length - offset ||
      (length && !output)) { lease.status = DS_CANONICAL_INVALID; return false; }
  DsNorScan& scan = *lease.scan;
  if (!scan.pins || scan.status != DS_NOR_SCAN_READY || !scan.found ||
      scan.latestBank != lease.bank || scan.bankSize != lease.bankSize ||
      scan.latest.generation != lease.header.generation || scan.latest.length != lease.header.length ||
      scan.latest.payloadCrc != lease.header.payloadCrc || scan.device.context != lease.device.context ||
      scan.device.read != lease.device.read || scan.device.base != lease.device.base ||
      scan.device.size != lease.device.size) { lease.status = DS_CANONICAL_CORRUPT; return false; }
  byte candidate[64];
  uint32_t address = lease.device.base + lease.bank * lease.bankSize + DS_NOR_HEADER_BYTES + offset;
  if (length && !lease.device.read(lease.device.context, address, candidate, length)) {
    lease.status = DS_CANONICAL_WAIT;
    return false;
  }
  if (length) memcpy(output, candidate, length);
  lease.status = DS_CANONICAL_READY;
  return true;
}

boolean dsNorReadLeaseRelease(DsNorReadLease& lease) {
  if (!lease.active || lease.inUse || !lease.scan || !lease.scan->pins) return false;
  --lease.scan->pins;
  lease.scan = NULL;
  lease.active = false;
  return true;
}
