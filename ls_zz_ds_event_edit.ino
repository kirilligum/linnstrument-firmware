/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The transaction owns its snapshot and source until completion. The caller
// must keep this object alive and must not start another write or scan.
void dsEventEditInit(DsEventEdit& edit) { memset(&edit, 0, sizeof(edit)); }

// Returns the old zero-based segment, -1 for an inserted blank, -2 for invalid input.
int16_t dsArrangerShiftSource(byte destination, byte position, int8_t amount) {
  if (destination >= 64 || position < 1 || position > 64 || !amount || amount < -64 || amount > 64) return -2;
  int pivot = position - 1;
  if (amount > 0) {
    if (destination < pivot) return destination;
    return destination < pivot + amount ? -1 : destination - amount;
  }
  int count = -amount;
  int start = pivot > count ? pivot - count : 0;
  if (destination < start) return destination;
  return destination + count < 64 ? destination + count : -1;
}

void dsEventSegmentMapIdentity(DsEventSegmentMap& map) {
  for (byte i = 0; i < 64; ++i) map.segment[i] = i;
}

boolean dsEventSegmentMapValid(const DsEventSegmentMap& map) {
  byte used[8] = {};
  for (byte i = 0; i < 64; ++i) {
    byte segment = map.segment[i];
    if (segment == 255) continue;
    if (segment >= 64 || (used[segment / 8] & (1u << (segment % 8)))) return false;
    used[segment / 8] |= 1u << (segment % 8);
  }
  return true;
}

// Supports in-place shifts. Failure leaves the destination unchanged.
boolean dsEventSegmentMapShift(const DsEventSegmentMap& source, DsEventSegmentMap& destination,
                               byte position, int8_t amount) {
  if (!dsEventSegmentMapValid(source) || dsArrangerShiftSource(0, position, amount) == -2) return false;
  DsEventSegmentMap next;
  for (byte i = 0; i < 64; ++i) {
    int16_t from = dsArrangerShiftSource(i, position, amount);
    next.segment[i] = from < 0 ? 255 : source.segment[from];
  }
  destination = next;
  return true;
}

void dsMappedEventReaderInit(DsMappedEventReader& reader) { memset(&reader, 0, sizeof(reader)); }

boolean dsMappedEventReaderBind(DsMappedEventReader& reader, DsSnapshot& snapshot,
                                uint32_t eventOffset, const DsEventSegmentMap& map) {
  if (!dsEventSegmentMapValid(map) || !dsEventSnapshotBind(reader.backing, snapshot, eventOffset)) return false;
  reader.map = map;
  return true;
}

boolean dsMappedEventReaderUnbind(DsMappedEventReader& reader) {
  return dsEventSnapshotUnbind(reader.backing);
}

DsEventRead dsMappedEventReaderRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  if (!raw || segment < 1 || segment > 64 || step < 1 || step > 16 || lane < 1 || lane > 15)
    return DS_EVENT_CORRUPT;
  DsMappedEventReader& reader = *(DsMappedEventReader*)raw;
  DsEventRead status = dsEventSnapshotReaderStatus(reader.backing);
  if (status != DS_EVENT_READY) return status;
  byte physical = reader.map.segment[segment - 1];
  if (physical == 255) return DS_EVENT_ABSENT;
  if (physical >= 64) return DS_EVENT_CORRUPT;
  return dsEventSnapshotRead(&reader.backing, physical + 1, step, lane, event);
}

static boolean dsArrangerShiftRegion(DsEventEdit& edit, uint32_t offset, byte* output, uint16_t length,
                                     uint32_t base, uint32_t size, uint32_t segmentSize) {
  uint32_t end = offset + length;
  uint32_t regionEnd = base + size;
  if (offset >= regionEnd || base >= end) return true;
  uint32_t cursor = offset > base ? offset : base;
  uint32_t stop = end < regionEnd ? end : regionEnd;
  while (cursor < stop) {
    uint32_t relative = cursor - base;
    int16_t segment = dsArrangerShiftSource(relative / segmentSize, edit.shiftPosition, edit.shiftAmount);
    if (segment == -2) return false;
    uint32_t source = segment < 0 ? 0 : base + (uint32_t)segment * segmentSize + relative % segmentSize;
    uint16_t count = 1;
    while (cursor + count < stop) {
      uint32_t next = relative + count;
      int16_t nextSegment = dsArrangerShiftSource(next / segmentSize, edit.shiftPosition, edit.shiftAmount);
      if (nextSegment == -2 || ((segment < 0) != (nextSegment < 0))) break;
      if (segment >= 0 && base + (uint32_t)nextSegment * segmentSize + next % segmentSize != source + count) break;
      ++count;
    }
    if (segment < 0) memset(output + cursor - offset, 0, count);
    else if (!dsSnapshotRead(*edit.snapshot, source, output + cursor - offset, count)) return false;
    cursor += count;
  }
  return true;
}

static uint32_t dsChordRotationMappedByte(const DsEventEdit& edit, uint32_t relative, boolean custom) {
  uint32_t record = custom ? relative / DS_CHORD_STORE_RECORD_SIZE : relative;
  byte pattern = custom ? (record / (14u * 16u)) % 4 : record / 16;
  if (edit.mode == 5 && custom && pattern == edit.chordPattern) {
    byte degree = (record / 16) % 14;
    return degree < 7 ? relative + 7u * 16u * DS_CHORD_STORE_RECORD_SIZE :
                        relative - 7u * 16u * DS_CHORD_STORE_RECORD_SIZE;
  }
  byte step = record % 16;
  if (pattern != edit.chordPattern || step >= edit.chordLength) return relative;
  byte from = (step + edit.chordLength - edit.chordRotation) % edit.chordLength;
  return custom ? relative - (uint32_t)step * DS_CHORD_STORE_RECORD_SIZE +
                  (uint32_t)from * DS_CHORD_STORE_RECORD_SIZE : relative - step + from;
}

static boolean dsChordRotationRegion(DsEventEdit& edit, uint32_t offset, byte* output, uint16_t length,
                                      uint32_t base, uint32_t size, boolean custom) {
  uint32_t end = offset + length;
  uint32_t regionEnd = base + size;
  if (offset >= regionEnd || base >= end) return true;
  uint32_t cursor = offset > base ? offset : base;
  uint32_t stop = end < regionEnd ? end : regionEnd;
  while (cursor < stop) {
    uint32_t relative = cursor - base;
    uint32_t mapped = dsChordRotationMappedByte(edit, relative, custom);
    uint16_t count = 1;
    while (cursor + count < stop &&
           dsChordRotationMappedByte(edit, relative + count, custom) == mapped + count) ++count;
    if (mapped != relative && !dsSnapshotRead(*edit.snapshot, base + mapped, output + cursor - offset, count))
      return false;
    cursor += count;
  }
  return true;
}

static boolean dsEventEditSource(void* raw, uint32_t offset, byte* output, uint16_t length) {
  DsEventEdit& edit = *(DsEventEdit*)raw;
  if (!edit.snapshot || !dsSnapshotRead(*edit.snapshot, offset, output, length)) return false;
  if (edit.mode == 3) {
    const uint32_t segmentBytes = 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
    return dsArrangerShiftRegion(edit, offset, output, length, edit.arrangerOffset, 64, 1) &&
           dsArrangerShiftRegion(edit, offset, output, length, edit.eventOffset, DS_EVENT_STORE_BYTES, segmentBytes);
  }
  if (edit.mode == 4) {
    return dsChordRotationRegion(edit, offset, output, length, edit.chordPatternOffset, 64, false) &&
           dsChordRotationRegion(edit, offset, output, length, edit.chordOffset, DS_CHORD_STORE_BYTES, true);
  }
  if (edit.mode == 5) {
    uint32_t base = edit.chordPatternOffset + edit.chordPattern * 16u;
    uint32_t end = offset + length;
    uint32_t first = offset > base ? offset : base;
    uint32_t last = end < base + 16 ? end : base + 16;
    for (uint32_t i = first; i < last; ++i) {
      byte& degree = output[i - offset];
      if (degree) degree = degree <= 7 ? degree + 7 : degree - 7;
    }
    return dsChordRotationRegion(edit, offset, output, length, edit.chordOffset, DS_CHORD_STORE_BYTES, true);
  }
  uint32_t end = offset + length;
  if (edit.mode == 8) {
    uint32_t first = offset > edit.chordOffset ? offset : edit.chordOffset;
    uint32_t limit = edit.chordOffset + DS_CHORD_STORE_BYTES;
    uint32_t stop = end < limit ? end : limit;
    for (uint32_t cursor = first; cursor < stop; ++cursor) {
      uint32_t relative = cursor - edit.chordOffset;
      uint32_t slot = relative / DS_CHORD_STORE_RECORD_SIZE;
      byte scale = slot / (4u * 14u * 16u) + 1;
      byte degree = (slot / 16u) % 14u + 1;
      if (scale == edit.chordPattern && degree == edit.chordLength)
        output[cursor - offset] = edit.patch[relative % DS_CHORD_STORE_RECORD_SIZE];
    }
    return true;
  }
  if (edit.mode == 7) {
    uint32_t base = edit.copyOffset, last = base + 240u * DS_EVENT_STORE_RECORD_SIZE;
    uint32_t first = offset > base ? offset : base;
    uint32_t stop = end < last ? end : last;
    for (uint32_t cursor = first; cursor < stop; ++cursor) {
      uint32_t relative = cursor - base;
      uint16_t slot = relative / DS_EVENT_STORE_RECORD_SIZE;
      if (edit.batchMask[slot / 8] & (1u << (slot % 8)))
        output[cursor - offset] = edit.patch[relative % DS_EVENT_STORE_RECORD_SIZE];
      else if (edit.batchClear) output[cursor - offset] = 0;
    }
    return true;
  }
  if (edit.mode == 6) {
    uint32_t clearEnd = edit.copyOffset + 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
    uint32_t first = offset > edit.copyOffset ? offset : edit.copyOffset;
    uint32_t last = end < clearEnd ? end : clearEnd;
    if (first < last) memset(output + first - offset, 0, last - first);
  }
  uint32_t patchEnd = edit.patchOffset + edit.patchLength;
  if (offset < patchEnd && edit.patchOffset < end) {
    uint32_t start = offset > edit.patchOffset ? offset : edit.patchOffset;
    uint32_t stop = end < patchEnd ? end : patchEnd;
    if (edit.mode == 0 || edit.mode == 6) memcpy(output + start - offset, edit.patch + start - edit.patchOffset, stop - start);
    else if (edit.mode == 1) {
      if (!dsSnapshotRead(*edit.snapshot, edit.copyOffset + start - edit.patchOffset,
                          output + start - offset, stop - start)) return false;
    }
    else if (edit.mode == 2) memset(output + start - offset, 0, stop - start);
    else return false;
  }
  return true;
}

// A null event deletes the slot. Unknown target semantics require separate
// registry validation before the caller begins this structural transaction.
boolean dsEventEditBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t eventOffset,
                         byte segment, byte step, byte lane, const DsEventRecord* event) {
  uint16_t key;
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      !dsEventStoreIndex(segment, step, lane, key) ||
      eventOffset > store.latestLength || DS_EVENT_STORE_BYTES > store.latestLength - eventOffset) return false;
  byte encoded[DS_EVENT_STORE_RECORD_SIZE];
  if (!dsEventStoreEncode(event, encoded, sizeof(encoded))) return false;
  edit.snapshot = &store;
  edit.patchOffset = eventOffset + (uint32_t)key * DS_EVENT_STORE_RECORD_SIZE;
  edit.patchLength = DS_EVENT_STORE_RECORD_SIZE;
  edit.mode = 0;
  edit.publishOwned = false;
  memcpy(edit.patch, encoded, sizeof(encoded));
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

// A newly allocated physical segment may contain dropped events from an older
// map. Clear all 240 slots in the candidate before applying the new record.
boolean dsEventEditMappedBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t eventOffset,
                               byte physical, byte step, byte lane, const DsEventRecord* event, boolean clearSegment) {
  if (physical >= 64 || !dsEventEditBegin(edit, store, eventOffset, physical + 1, step, lane, event)) return false;
  if (clearSegment) {
    edit.mode = 6;
    edit.copyOffset = eventOffset + (uint32_t)physical * 16u * 15u * DS_EVENT_STORE_RECORD_SIZE;
  }
  return true;
}

boolean dsEventEditMappedBatchBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t eventOffset,
                                    byte physical, const byte* mask, const DsEventRecord* event, boolean clearSegment) {
  if (!mask) return false;
  uint16_t first = 0;
  while (first < 240 && !(mask[first / 8] & (1u << (first % 8)))) ++first;
  if (first == 240 || !dsEventEditMappedBegin(edit, store, eventOffset, physical,
                                              first / 15 + 1, first % 15 + 1, event, clearSegment)) return false;
  memcpy(edit.batchMask, mask, sizeof(edit.batchMask));
  edit.copyOffset = eventOffset + (uint32_t)physical * 240u * DS_EVENT_STORE_RECORD_SIZE;
  edit.batchClear = clearSegment;
  edit.mode = 7;
  return true;
}

boolean dsChordEditBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t chordOffset,
                         byte scale, byte pattern, byte degree, byte step, byte name, uint32_t intervals) {
  uint32_t index;
  byte encoded[DS_CHORD_STORE_RECORD_SIZE];
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      !dsChordStoreIndex(scale, pattern, degree, step, index) ||
      !dsChordStoreEncode(name, intervals, encoded, sizeof(encoded)) ||
      chordOffset > store.latestLength || DS_CHORD_STORE_BYTES > store.latestLength - chordOffset) return false;
  edit.snapshot = &store;
  edit.patchOffset = chordOffset + index * DS_CHORD_STORE_RECORD_SIZE;
  edit.patchLength = DS_CHORD_STORE_RECORD_SIZE;
  edit.mode = 0;
  edit.publishOwned = false;
  memcpy(edit.patch, encoded, sizeof(encoded));
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

static boolean dsChordPropagationEncodedBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t chordOffset,
                                              byte scale, byte degree, const byte* encoded) {
  uint32_t index, intervals;
  byte name;
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      !dsChordStoreIndex(scale, 0, degree, 0, index) ||
      chordOffset > store.latestLength || DS_CHORD_STORE_BYTES > store.latestLength - chordOffset ||
      dsChordStoreDecode(encoded, DS_CHORD_STORE_RECORD_SIZE, name, intervals) == DS_CUSTOM_CORRUPT) return false;
  edit.snapshot = &store;
  edit.chordOffset = chordOffset;
  edit.chordPattern = scale;
  edit.chordLength = degree;
  memcpy(edit.patch, encoded, DS_CHORD_STORE_RECORD_SIZE);
  edit.mode = 8;
  edit.publishOwned = false;
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

boolean dsChordPropagationBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t chordOffset,
                                byte scale, byte pattern, byte degree, byte step) {
  uint32_t index;
  byte encoded[DS_CHORD_STORE_RECORD_SIZE];
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      !dsChordStoreIndex(scale, pattern, degree, step, index) ||
      chordOffset > store.latestLength || DS_CHORD_STORE_BYTES > store.latestLength - chordOffset ||
      !dsSnapshotRead(store, chordOffset + index * DS_CHORD_STORE_RECORD_SIZE, encoded, sizeof(encoded))) return false;
  return dsChordPropagationEncodedBegin(edit, store, chordOffset, scale, degree, encoded);
}

boolean dsChordPropagationValueBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t chordOffset,
                                     byte scale, byte degree, byte name, uint32_t intervals) {
  byte encoded[DS_CHORD_STORE_RECORD_SIZE];
  if (!dsChordStoreEncode(name, intervals, encoded, sizeof(encoded))) return false;
  return dsChordPropagationEncodedBegin(edit, store, chordOffset, scale, degree, encoded);
}

boolean dsChordSnapshotRotationBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t patternOffset,
                                      uint32_t chordOffset, byte pattern, byte length, int32_t offset) {
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) || pattern > 3 ||
      length < 1 || length > 16 || patternOffset > store.latestLength ||
      64 > store.latestLength - patternOffset || chordOffset > store.latestLength ||
      DS_CHORD_STORE_BYTES > store.latestLength - chordOffset ||
      !(patternOffset + 64 <= chordOffset || chordOffset + DS_CHORD_STORE_BYTES <= patternOffset)) return false;
  byte rotation = dsTransformWrap(offset, length);
  if (!rotation) return false;
  byte patterns[64];
  if (!dsSnapshotRead(store, patternOffset, patterns, sizeof(patterns))) return false;
  for (byte i = 0; i < sizeof(patterns); ++i) if (patterns[i] > 14) return false;
  edit.snapshot = &store;
  edit.chordPatternOffset = patternOffset;
  edit.chordOffset = chordOffset;
  edit.chordPattern = pattern;
  edit.chordLength = length;
  edit.chordRotation = rotation;
  edit.mode = 4;
  edit.publishOwned = false;
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

boolean dsChordSnapshotTransposeBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t patternOffset,
                                       uint32_t chordOffset, byte pattern) {
  if (!dsChordSnapshotRotationBegin(edit, store, patternOffset, chordOffset, pattern, 16, 1)) return false;
  edit.mode = 5;
  return true;
}

// Indices are zero-based slot addresses. A copy always reads the original
// snapshot, so overlapping ranges have the same result as a temporary copy.
boolean dsEventRangeBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t eventOffset,
                          uint32_t sourceIndex, uint32_t destinationIndex, uint32_t count, boolean clear) {
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) || !count ||
      destinationIndex >= DS_EVENT_STORE_SLOTS || count > DS_EVENT_STORE_SLOTS - destinationIndex ||
      (!clear && (sourceIndex >= DS_EVENT_STORE_SLOTS || count > DS_EVENT_STORE_SLOTS - sourceIndex)) ||
      eventOffset > store.latestLength || DS_EVENT_STORE_BYTES > store.latestLength - eventOffset) return false;
  edit.snapshot = &store;
  edit.patchOffset = eventOffset + destinationIndex * DS_EVENT_STORE_RECORD_SIZE;
  edit.patchLength = count * DS_EVENT_STORE_RECORD_SIZE;
  edit.copyOffset = clear ? 0 : eventOffset + sourceIndex * DS_EVENT_STORE_RECORD_SIZE;
  edit.mode = clear ? 2 : 1;
  edit.publishOwned = false;
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

// Pattern bytes and all event segments are copied in one snapshot transaction.
boolean dsArrangerShiftBegin(DsEventEdit& edit, DsSnapshot& store, uint32_t arrangerOffset,
                             uint32_t eventOffset, byte position, int8_t amount) {
  if ((edit.status != DS_EVENT_EDIT_IDLE && edit.status != DS_EVENT_EDIT_DONE &&
       edit.status != DS_EVENT_EDIT_CANCELLED && edit.status != DS_EVENT_EDIT_FAILED) ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      dsArrangerShiftSource(0, position, amount) == -2 || arrangerOffset > store.latestLength ||
      64 > store.latestLength - arrangerOffset || eventOffset > store.latestLength ||
      DS_EVENT_STORE_BYTES > store.latestLength - eventOffset ||
      !(arrangerOffset + 64 <= eventOffset || eventOffset + DS_EVENT_STORE_BYTES <= arrangerOffset)) return false;
  byte patterns[64];
  if (!dsSnapshotRead(store, arrangerOffset, patterns, sizeof(patterns))) return false;
  for (byte i = 0; i < 64; ++i) if (patterns[i] > 4) return false;
  edit.snapshot = &store;
  edit.arrangerOffset = arrangerOffset;
  edit.eventOffset = eventOffset;
  edit.shiftPosition = position;
  edit.shiftAmount = amount;
  edit.mode = 3;
  edit.publishOwned = false;
  if (!dsSnapshotBeginWrite(store, store.latestLength, dsEventEditSource, &edit)) {
    edit.snapshot = NULL;
    return false;
  }
  edit.status = DS_EVENT_EDIT_COPYING;
  return true;
}

boolean dsEventEditCancel(DsEventEdit& edit) {
  if (!edit.snapshot || (edit.status != DS_EVENT_EDIT_COPYING && edit.status != DS_EVENT_EDIT_VERIFYING &&
                         edit.status != DS_EVENT_EDIT_WAITING)) return false;
  edit.status = DS_EVENT_EDIT_CANCELLING;
  return true;
}

// Each step processes a bounded chunk. Publication waits for event phases to
// release the previous snapshot.
DsEventEditStatus dsEventEditService(DsEventEdit& edit) {
  if (!edit.snapshot) return edit.status;
  DsSnapshot& store = *edit.snapshot;
  if (edit.status == DS_EVENT_EDIT_COPYING) {
    if (store.status != DS_SNAPSHOT_WRITING) edit.status = DS_EVENT_EDIT_FAILED;
    else if (dsSnapshotWriteService(store) && store.status == DS_SNAPSHOT_DONE) {
      if (dsSnapshotBeginVerify(store)) edit.status = DS_EVENT_EDIT_VERIFYING;
      else edit.status = DS_EVENT_EDIT_FAILED;
    }
  }
  else if (edit.status == DS_EVENT_EDIT_VERIFYING) {
    if (store.status != DS_SNAPSHOT_VERIFYING) edit.status = DS_EVENT_EDIT_FAILED;
    else if (dsSnapshotVerifyService(store)) {
      if (store.status == DS_SNAPSHOT_VERIFIED) edit.status = DS_EVENT_EDIT_WAITING;
      else if (store.status != DS_SNAPSHOT_VERIFYING) edit.status = DS_EVENT_EDIT_FAILED;
    }
  }
  else if (edit.status == DS_EVENT_EDIT_WAITING) {
    if (store.status != DS_SNAPSHOT_VERIFIED) edit.status = DS_EVENT_EDIT_FAILED;
    else if (!store.pins && !edit.publishOwned) {
      if (dsSnapshotPublish(store)) edit.status = DS_EVENT_EDIT_DONE;
    }
  }
  else if (edit.status == DS_EVENT_EDIT_CANCELLING) {
    if (store.status != DS_SNAPSHOT_WRITING && store.status != DS_SNAPSHOT_DONE &&
        store.status != DS_SNAPSHOT_VERIFYING && store.status != DS_SNAPSHOT_VERIFIED) edit.status = DS_EVENT_EDIT_FAILED;
    else if (dsSnapshotAbort(store)) edit.status = DS_EVENT_EDIT_CANCELLED;
  }
  return edit.status;
}
