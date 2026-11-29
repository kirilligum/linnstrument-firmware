/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The owner keeps both banks immutable and exclusively reserves their device
// region until scanning completes. One service call performs at most one read.
boolean dsNorScanInit(DsNorScan& scan, const DsStoreDevice& device) {
  if (!device.read || device.size < 2 * DS_NOR_HEADER_BYTES || (device.size & 1u) ||
      device.base > UINT32_MAX - device.size) return false;
  DsStoreDevice checked = device;
  memset(&scan, 0, sizeof(scan));
  scan.device = checked;
  scan.bankSize = checked.size / 2;
  scan.latestBank = 255;
  scan.status = DS_NOR_SCAN_IDLE;
  return true;
}

boolean dsNorScanBegin(DsNorScan& scan) {
  if (scan.pins || scan.status == DS_NOR_SCAN_SCANNING || scan.status == DS_NOR_SCAN_WRITING) return false;
  scan.bank = scan.phase = 0;
  scan.latestBank = 255;
  scan.found = scan.degraded = false;
  scan.status = DS_NOR_SCAN_SCANNING;
  return true;
}

boolean dsNorScanService(DsNorScan& scan) {
  if (scan.status != DS_NOR_SCAN_SCANNING) return false;
  uint32_t address = scan.device.base + scan.bank * scan.bankSize;
  if (!scan.phase) {
    if (!scan.device.read(scan.device.context, address, scan.buffer, DS_NOR_HEADER_BYTES)) return false;
    DsNorHeaderStatus status = dsNorHeaderInspect(scan.buffer, DS_NOR_HEADER_BYTES, scan.bankSize, scan.candidate);
    if (status == DS_NOR_HEADER_CORRUPT) { scan.degraded = true; scan.phase = 2; }
    else if (status != DS_NOR_HEADER_COMMITTED) scan.phase = 2;
    else { scan.cursor = 0; scan.crc = 0xffffffffu; scan.phase = 1; }
  }
  else if (scan.phase == 1 && scan.cursor < scan.candidate.length) {
    uint32_t remaining = scan.candidate.length - scan.cursor;
    uint16_t count = remaining < sizeof(scan.buffer) ? remaining : sizeof(scan.buffer);
    if (!scan.device.read(scan.device.context, address + DS_NOR_HEADER_BYTES + scan.cursor, scan.buffer, count)) return false;
    scan.crc = dsStoreCrc(scan.crc, scan.buffer, count);
    scan.cursor += count;
  }
  if (scan.phase == 1 && scan.cursor == scan.candidate.length) {
    if (~scan.crc != scan.candidate.payloadCrc) scan.degraded = true;
    else if (!scan.found) {
      scan.found = true;
      scan.latestBank = scan.bank;
      scan.latest = scan.candidate;
    }
    else {
      uint32_t difference = scan.candidate.generation - scan.latest.generation;
      if (!difference || difference == 0x80000000u) {
        scan.status = DS_NOR_SCAN_CORRUPT;
        return true;
      }
      if (difference < 0x80000000u) {
        scan.latestBank = scan.bank;
        scan.latest = scan.candidate;
      }
    }
    scan.phase = 2;
  }
  if (scan.phase == 2 && ++scan.bank == 2)
    scan.status = scan.found ? DS_NOR_SCAN_READY : scan.degraded ? DS_NOR_SCAN_CORRUPT : DS_NOR_SCAN_EMPTY;
  else if (scan.phase == 2) scan.phase = 0;
  return true;
}
