/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// DSR1 names four committed snapshot identities. DSR2 also names the import
// request committed with them. DSR3 preserves an earlier request and its
// original candidate checksum across later saves. The enclosing snapshot supplies its checksum
// and atomic commit marker. Device and transaction ownership remain external.
static boolean dsRootReferenceValid(const DsRootReference& reference) {
  return reference.size >= 48 && !(reference.size & 1u) &&
    reference.base <= UINT32_MAX - reference.size && reference.bank <= 1 &&
    reference.length && reference.length <= reference.size / 2 - 24;
}

static boolean dsRootRecordValid(const DsRootRecord& record) {
  if (record.receiptHistorical && !record.requestLow && !record.requestHigh) return false;
  for (byte i = 0; i < 4; ++i) {
    if (!dsRootReferenceValid(record.references[i])) return false;
    for (byte j = 0; j < i; ++j) {
      const DsRootReference& a = record.references[i];
      const DsRootReference& b = record.references[j];
      if ((uint64_t)a.base < (uint64_t)b.base + b.size &&
          (uint64_t)b.base < (uint64_t)a.base + a.size) return false;
    }
  }
  return true;
}

boolean dsRootRecordCapture(DsRootRecord& record, const DsSnapshot* const* snapshots) {
  if (!snapshots || dsStoreOverlaps(&record, sizeof(record), snapshots, 4 * sizeof(*snapshots))) return false;
  DsRootRecord next = {};
  for (byte i = 0; i < 4; ++i) {
    const DsSnapshot* snapshot = snapshots[i];
    if (!snapshot || dsStoreOverlaps(&record, sizeof(record), snapshot, sizeof(*snapshot)) ||
        !dsSnapshotReadable(*snapshot) || !snapshot->found ||
        (i && (snapshot->device.context != snapshots[0]->device.context ||
               snapshot->device.read != snapshots[0]->device.read || snapshot->device.write != snapshots[0]->device.write))) return false;
    DsRootReference reference = {snapshot->device.base, snapshot->device.size, snapshot->latestGeneration,
      snapshot->latestLength, snapshot->latestCrc, snapshot->latestBank};
    next.references[i] = reference;
  }
  if (!dsRootRecordValid(next)) return false;
  record = next;
  return true;
}

boolean dsRootRecordEncode(const DsRootRecord& record, byte* output, uint16_t size) {
  if (!output || size != DS_ROOT_RECORD_BYTES || dsStoreOverlaps(&record, sizeof(record), output, size) ||
      !dsRootRecordValid(record)) return false;
  memset(output, 0, size);
  boolean receipt = record.requestLow || record.requestHigh;
  memcpy(output, receipt ? (record.receiptHistorical ? "DSR3" : "DSR2") : "DSR1", 4);
  for (byte i = 0; i < 4; ++i) {
    const DsRootReference& reference = record.references[i];
    byte* p = output + 4 + 21 * i;
    dsStorePut32(p, reference.base);
    dsStorePut32(p + 4, reference.size);
    dsStorePut32(p + 8, reference.generation);
    dsStorePut32(p + 12, reference.length);
    dsStorePut32(p + 16, reference.crc);
    p[20] = reference.bank;
  }
  if (receipt) {
    dsStorePut32(output + 88, record.requestLow);
    dsStorePut32(output + 92, record.requestHigh);
    if (record.receiptHistorical) dsStorePut32(output + 96, record.requestCrc);
  }
  return true;
}

boolean dsRootRecordDecode(DsRootRecord& record, const byte* input, uint16_t size) {
  if (!input || size != DS_ROOT_RECORD_BYTES ||
      dsStoreOverlaps(&record, sizeof(record), input, size)) return false;
  boolean historical = !memcmp(input, "DSR3", 4);
  boolean receipt = historical || !memcmp(input, "DSR2", 4);
  if (!receipt && memcmp(input, "DSR1", 4)) return false;
  for (byte i = historical ? 100 : (receipt ? 96 : 88); i < DS_ROOT_RECORD_BYTES; ++i) if (input[i]) return false;
  DsRootRecord next = {};
  for (byte i = 0; i < 4; ++i) {
    const byte* p = input + 4 + 21 * i;
    DsRootReference reference = {dsStoreGet32(p), dsStoreGet32(p + 4), dsStoreGet32(p + 8),
      dsStoreGet32(p + 12), dsStoreGet32(p + 16), p[20]};
    next.references[i] = reference;
  }
  if (receipt) {
    next.requestLow = dsStoreGet32(input + 88);
    next.requestHigh = dsStoreGet32(input + 92);
    if (!next.requestLow && !next.requestHigh) return false;
    next.receiptHistorical = historical;
    next.requestCrc = historical ? dsStoreGet32(input + 96) : next.references[3].crc;
  }
  if (!dsRootRecordValid(next)) return false;
  record = next;
  return true;
}

// The caller obtains the root from a verified root snapshot, reserves every
// named region and ensures the backing devices are the same physical chip.
boolean dsRootRecordBeginSelect(const DsRootRecord& record, byte index, DsSnapshot& snapshot) {
  if (index > 3 || !dsRootRecordValid(record)) return false;
  const DsRootReference& reference = record.references[index];
  if (snapshot.device.base != reference.base || snapshot.device.size != reference.size) return false;
  return snapshot.status == DS_SNAPSHOT_IDLE ?
    dsSnapshotBeginRecover(snapshot, reference.bank, reference.generation, reference.length, reference.crc) :
    dsSnapshotBeginSelect(snapshot, reference.bank, reference.generation, reference.length, reference.crc);
}
