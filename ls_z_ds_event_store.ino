/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <float.h>

static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
              "event storage requires IEEE binary64 doubles");

static void dsEventStorePutDouble(byte* output, const double& value) {
  uint64_t bits;
  memcpy(&bits, &value, sizeof(bits));
  for (byte i = 0; i < 8; ++i) output[i] = (byte)(bits >> (8 * i));
}

static void dsEventStoreGetDouble(const byte* input, double& value) {
  uint64_t bits = 0;
  for (byte i = 0; i < 8; ++i) bits |= (uint64_t)input[i] << (8 * i);
  memcpy(&value, &bits, sizeof(value));
}

// Record v1: tag, little-endian target, operation, order, probability, flags,
// and three little-endian binary64 fields. Tag zero requires all-zero bytes.
// Target-specific semantics and unknown target IDs are validated by the
// parameter registry, not by this structural codec.
boolean dsEventStoreEncode(const DsEventRecord* event, byte* output, uint16_t length) {
  if (!output || length != DS_EVENT_STORE_RECORD_SIZE) return false;
  if (event && (event->operation > DS_EVENT_INVOKE || event->order < 1 || event->order > 2 ||
                event->probability > 100)) return false;
  byte encoded[DS_EVENT_STORE_RECORD_SIZE] = {};
  if (event) {
    encoded[0] = 1;
    encoded[1] = event->target;
    encoded[2] = event->target >> 8;
    encoded[3] = event->operation;
    encoded[4] = event->order;
    encoded[5] = event->probability;
    encoded[6] = event->flags;
    dsEventStorePutDouble(encoded + 7, event->value);
    dsEventStorePutDouble(encoded + 15, event->minimum);
    dsEventStorePutDouble(encoded + 23, event->maximum);
  }
  memcpy(output, encoded, sizeof(encoded));
  return true;
}

DsEventRead dsEventStoreDecode(const byte* input, uint16_t length, DsEventRecord& event) {
  if (!input || length != DS_EVENT_STORE_RECORD_SIZE) return DS_EVENT_CORRUPT;
  if (!input[0]) {
    for (byte i = 1; i < DS_EVENT_STORE_RECORD_SIZE; ++i) if (input[i]) return DS_EVENT_CORRUPT;
    return DS_EVENT_ABSENT;
  }
  if (input[0] != 1 || input[3] > DS_EVENT_INVOKE || input[4] < 1 || input[4] > 2 || input[5] > 100)
    return DS_EVENT_CORRUPT;
  DsEventRecord decoded;
  decoded.target = (uint16_t)input[1] | ((uint16_t)input[2] << 8);
  decoded.operation = input[3];
  decoded.order = input[4];
  decoded.probability = input[5];
  decoded.flags = input[6];
  dsEventStoreGetDouble(input + 7, decoded.value);
  dsEventStoreGetDouble(input + 15, decoded.minimum);
  dsEventStoreGetDouble(input + 23, decoded.maximum);
  event = decoded;
  return DS_EVENT_READY;
}

// Initialize before binding. Keep the reader pinned until its event phase ends.
void dsEventSnapshotReaderInit(DsEventSnapshotReader& reader) { memset(&reader, 0, sizeof(reader)); }

// A pin keeps rescans from changing a phase's source snapshot. A write may
// proceed concurrently because it only modifies the other bank.
boolean dsEventSnapshotBind(DsEventSnapshotReader& reader, DsSnapshot& snapshot, uint32_t eventOffset) {
  if (reader.snapshot || snapshot.pins == 255 || !dsSnapshotReadable(snapshot) ||
      eventOffset > snapshot.latestLength || DS_EVENT_STORE_BYTES > snapshot.latestLength - eventOffset) return false;
  reader.snapshot = &snapshot;
  reader.deviceContext = snapshot.device.context;
  reader.deviceRead = snapshot.device.read;
  reader.deviceBase = snapshot.device.base;
  reader.deviceSize = snapshot.device.size;
  reader.eventOffset = eventOffset;
  reader.generation = snapshot.latestGeneration;
  reader.bank = snapshot.latestBank;
  ++snapshot.pins;
  return true;
}

boolean dsEventSnapshotUnbind(DsEventSnapshotReader& reader) {
  if (!reader.snapshot || !reader.snapshot->pins) return false;
  --reader.snapshot->pins;
  reader.snapshot = NULL;
  return true;
}

DsEventRead dsEventSnapshotReaderStatus(DsEventSnapshotReader& reader) {
  if (!reader.snapshot) return DS_EVENT_CORRUPT;
  DsSnapshot& store = *reader.snapshot;
  if (store.status == DS_SNAPSHOT_SCANNING || store.status == DS_SNAPSHOT_SELECTING)
    return DS_EVENT_BUSY;
  if (!dsSnapshotReadable(store) || !store.pins || store.latestBank != reader.bank ||
      store.latestGeneration != reader.generation || store.device.context != reader.deviceContext ||
      store.device.read != reader.deviceRead || store.device.base != reader.deviceBase ||
      store.device.size != reader.deviceSize) return DS_EVENT_CORRUPT;
  return DS_EVENT_READY;
}

boolean dsEventStoreIndex(byte segment, byte step, byte lane, uint16_t& key) {
  if (segment < 1 || segment > 64 || step < 1 || step > 16 || lane < 1 || lane > 15) return false;
  key = ((uint16_t)(segment - 1) * 16 + step - 1) * 15 + lane - 1;
  return true;
}

DsEventRead dsEventSnapshotRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  uint16_t key;
  if (!raw || !dsEventStoreIndex(segment, step, lane, key)) return DS_EVENT_CORRUPT;
  DsEventSnapshotReader& reader = *(DsEventSnapshotReader*)raw;
  DsEventRead status = dsEventSnapshotReaderStatus(reader);
  if (status != DS_EVENT_READY) return status;
  DsSnapshot& store = *reader.snapshot;
  byte encoded[DS_EVENT_STORE_RECORD_SIZE];
  if (!dsSnapshotRead(store, reader.eventOffset + (uint32_t)key * DS_EVENT_STORE_RECORD_SIZE, encoded, sizeof(encoded)))
    return DS_EVENT_BUSY;
  return dsEventStoreDecode(encoded, sizeof(encoded), event);
}
