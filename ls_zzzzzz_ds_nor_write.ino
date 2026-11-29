/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsNorWriteInit(DsNorWrite& job) { memset(&job, 0, sizeof(job)); }

// The owner reserves both banks, the bus and immutable source until terminal
// status. The source checksum must describe exactly length bytes. The program
// callback completes its SPI frame before returning; only chip execution is
// asynchronous. No callback may reenter this owner or operate on these banks.
boolean dsNorWriteBegin(DsNorWrite& job, DsNorScan& scan, const DsNorIo& io,
                        uint32_t length, uint32_t crc, DsStoreRead source, void* context) {
  if (job.status != DS_NOR_WRITE_IDLE && job.status != DS_NOR_WRITE_DONE &&
      job.status != DS_NOR_WRITE_CANCELLED && job.status != DS_NOR_WRITE_FAILED) return false;
  if (scan.pins || (scan.status != DS_NOR_SCAN_READY && scan.status != DS_NOR_SCAN_EMPTY) || !source ||
      !io.read || !io.eraseStart || !io.programStart || !io.poll ||
      io.context != scan.device.context || io.read != scan.device.read ||
      (scan.device.base & 4095u) || (scan.bankSize & 4095u) || scan.bankSize < 4096 ||
      length > scan.bankSize - DS_NOR_HEADER_BYTES || (scan.found && scan.latestBank > 1)) return false;
  job.scan = &scan;
  job.io = io;
  job.source = source;
  job.sourceContext = context;
  job.length = length;
  job.expectedCrc = crc;
  job.generation = scan.found ? scan.latest.generation + 1 : 0;
  job.bank = scan.found ? 1 - scan.latestBank : 0;
  job.cursor = job.sector = 0;
  job.crc = 0xffffffffu;
  job.phase = job.count = 0;
  job.commandPending = job.commitAttempted = false;
  job.status = DS_NOR_WRITE_ERASING;
  scan.status = DS_NOR_SCAN_WRITING;
  return true;
}

static void dsNorWriteTerminal(DsNorWrite& job, DsNorWriteStatus status) {
  job.source = NULL;
  job.sourceContext = NULL;
  if (job.scan) job.scan->status = DS_NOR_SCAN_IDLE;
  job.status = status;
}

boolean dsNorWriteCancel(DsNorWrite& job) {
  if (job.commitAttempted || (job.status != DS_NOR_WRITE_ERASING && job.status != DS_NOR_WRITE_WRITING &&
      job.status != DS_NOR_WRITE_HEADER && job.status != DS_NOR_WRITE_VERIFYING &&
      job.status != DS_NOR_WRITE_COMMITTING)) return false;
  job.status = DS_NOR_WRITE_CANCELLING;
  return true;
}

static boolean dsNorWriteReady(DsNorWrite& job) {
  bool ready = false;
  if (!job.io.poll(job.io.context, ready) || !ready) return false;
  job.commandPending = false;
  return true;
}

// One call issues at most one device operation. Failed command starts may
// still have started work, so poll and readback decide the result.
DsNorWriteStatus dsNorWriteService(DsNorWrite& job) {
  if (!job.scan || job.scan->status != DS_NOR_SCAN_WRITING) return job.status;
  DsNorScan& scan = *job.scan;
  uint32_t bankAddress = scan.device.base + job.bank * scan.bankSize;
  if (job.status == DS_NOR_WRITE_CANCELLING) {
    if (!job.commandPending || dsNorWriteReady(job)) dsNorWriteTerminal(job, DS_NOR_WRITE_CANCELLED);
  }
  else if (job.status == DS_NOR_WRITE_ERASING) {
    if (!job.phase) {
      job.commandPending = true;
      job.io.eraseStart(job.io.context, bankAddress + job.sector);
      job.phase = 1;
    }
    else if (job.phase == 1) {
      if (dsNorWriteReady(job)) { job.cursor = 0; job.phase = 2; }
    }
    else if (job.io.read(job.io.context, bankAddress + job.sector + job.cursor, job.verify, sizeof(job.verify))) {
      for (byte i = 0; i < sizeof(job.verify); ++i) {
        if (job.verify[i] != 0xff) { dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED); return job.status; }
      }
      job.cursor += sizeof(job.verify);
      if (job.cursor == 4096) {
        job.sector += 4096;
        job.cursor = 0;
        job.phase = 0;
        if (job.sector == scan.bankSize) job.status = DS_NOR_WRITE_WRITING;
      }
    }
  }
  else if (job.status == DS_NOR_WRITE_WRITING) {
    if (!job.phase) {
      if (job.cursor == job.length) {
        if (~job.crc != job.expectedCrc) dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
        else { job.status = DS_NOR_WRITE_HEADER; job.phase = 0; }
      }
      else {
        uint32_t remaining = job.length - job.cursor;
        uint16_t pageRemaining = 256 - ((DS_NOR_HEADER_BYTES + job.cursor) & 255u);
        job.count = remaining < sizeof(job.buffer) ? remaining : sizeof(job.buffer);
        if (job.count > pageRemaining) job.count = pageRemaining;
        if (job.source(job.sourceContext, job.cursor, job.buffer, job.count)) job.phase = 1;
      }
    }
    else if (job.phase == 1) {
      job.commandPending = true;
      job.io.programStart(job.io.context, bankAddress + DS_NOR_HEADER_BYTES + job.cursor, job.buffer, job.count);
      job.phase = 2;
    }
    else if (job.phase == 2) { if (dsNorWriteReady(job)) job.phase = 3; }
    else if (job.io.read(job.io.context, bankAddress + DS_NOR_HEADER_BYTES + job.cursor, job.verify, job.count)) {
      if (memcmp(job.buffer, job.verify, job.count)) dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
      else { job.crc = dsStoreCrc(job.crc, job.verify, job.count); job.cursor += job.count; job.phase = 0; }
    }
  }
  else if (job.status == DS_NOR_WRITE_HEADER) {
    if (!job.phase) {
      DsNorHeader header = {job.generation, job.length, job.expectedCrc};
      if (!dsNorHeaderEncode(header, scan.bankSize, job.buffer, DS_NOR_HEADER_BYTES))
        dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
      else {
        job.commandPending = true;
        job.io.programStart(job.io.context, bankAddress + 1, job.buffer + 1, DS_NOR_HEADER_BYTES - 1);
        job.phase = 1;
      }
    }
    else if (job.phase == 1) { if (dsNorWriteReady(job)) job.phase = 2; }
    else if (job.io.read(job.io.context, bankAddress, job.verify, DS_NOR_HEADER_BYTES)) {
      if (memcmp(job.buffer, job.verify, DS_NOR_HEADER_BYTES)) dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
      else { job.cursor = 0; job.crc = 0xffffffffu; job.status = DS_NOR_WRITE_VERIFYING; }
    }
  }
  else if (job.status == DS_NOR_WRITE_VERIFYING) {
    if (job.cursor == job.length) {
      if (~job.crc != job.expectedCrc) dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
      else { job.status = DS_NOR_WRITE_COMMITTING; job.phase = 0; }
    }
    else {
      uint32_t remaining = job.length - job.cursor;
      uint16_t count = remaining < sizeof(job.verify) ? remaining : sizeof(job.verify);
      if (job.io.read(job.io.context, bankAddress + DS_NOR_HEADER_BYTES + job.cursor, job.verify, count)) {
        job.crc = dsStoreCrc(job.crc, job.verify, count);
        job.cursor += count;
      }
    }
  }
  else if (job.status == DS_NOR_WRITE_COMMITTING) {
    if (!job.phase) {
      job.buffer[0] = 0xa5;
      job.commitAttempted = job.commandPending = true;
      job.io.programStart(job.io.context, bankAddress, job.buffer, 1);
      job.phase = 1;
    }
    else if (job.phase == 1) { if (dsNorWriteReady(job)) job.phase = 2; }
    else if (job.io.read(job.io.context, bankAddress, job.verify, 1)) {
      if (job.verify[0] != 0xa5) dsNorWriteTerminal(job, DS_NOR_WRITE_FAILED);
      else {
        scan.latest.generation = job.generation;
        scan.latest.length = job.length;
        scan.latest.payloadCrc = job.expectedCrc;
        scan.latestBank = job.bank;
        scan.found = true;
        scan.status = DS_NOR_SCAN_READY;
        job.source = NULL;
        job.sourceContext = NULL;
        job.status = DS_NOR_WRITE_DONE;
      }
    }
  }
  return job.status;
}
