/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Materialize the current logical event order, including any mapped segment
// shifts, as ordinary fixed-size records. The caller holds the reader's pin and
// excludes edits for the complete save. A failed read leaves output untouched.
boolean dsCanonicalEventSourceRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsCanonicalEventSource& source = *(DsCanonicalEventSource*)raw;
  if (length && output) {
    if (dsStoreOverlaps(&source, sizeof(source), output, length)) return false;
  }
  source.status = DS_CANONICAL_INVALID;
  if (!source.read || length > 64 || offset > DS_EVENT_STORE_BYTES || length > DS_EVENT_STORE_BYTES - offset ||
      (length && !output)) return false;
  byte candidate[64];
  uint16_t written = 0;
  while (written < length) {
    uint32_t position = offset + written;
    uint32_t index = position / DS_EVENT_STORE_RECORD_SIZE;
    byte within = position % DS_EVENT_STORE_RECORD_SIZE;
    byte segment = index / (16u * 15u) + 1;
    byte step = (index / 15u) % 16u + 1;
    byte lane = index % 15u + 1;
    DsEventRecord event = {};
    DsEventRead result = source.read(source.context, segment, step, lane, event);
    if (result != DS_EVENT_READY && result != DS_EVENT_ABSENT) {
      source.status = result == DS_EVENT_BUSY ? DS_CANONICAL_WAIT : DS_CANONICAL_CORRUPT;
      return false;
    }
    byte encoded[DS_EVENT_STORE_RECORD_SIZE];
    if (!dsEventStoreEncode(result == DS_EVENT_READY ? &event : NULL, encoded, sizeof(encoded))) {
      source.status = DS_CANONICAL_CORRUPT;
      return false;
    }
    byte count = DS_EVENT_STORE_RECORD_SIZE - within;
    if (count > length - written) count = length - written;
    memcpy(candidate + written, encoded + within, count);
    written += count;
  }
  if (length) memcpy(output, candidate, length);
  source.status = DS_CANONICAL_READY;
  return true;
}

// Compose immutable, independently pinned sources without allocating a
// whole-song buffer. Parts are copied into the descriptor, not owned by it.
boolean dsJoinedSourceInit(DsJoinedSource& joined, const DsJoinedSourcePart* parts, byte count) {
  if (!parts || !count || count > DS_JOINED_SOURCE_MAX_PARTS) return false;
  DsJoinedSource next = {};
  for (byte i = 0; i < count; ++i) {
    if (!parts[i].read || !parts[i].length || parts[i].length > UINT32_MAX - next.length) return false;
    next.parts[i] = parts[i];
    next.length += parts[i].length;
  }
  next.count = count;
  next.failedPart = 255;
  joined = next;
  return true;
}

boolean dsJoinedSourceRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw || length > 64 || (length && !output)) return false;
  DsJoinedSource& joined = *(DsJoinedSource*)raw;
  if (!joined.count || joined.count > DS_JOINED_SOURCE_MAX_PARTS || offset > joined.length ||
      length > joined.length - offset) return false;
  if (length) {
    if (dsStoreOverlaps(&joined, sizeof(joined), output, length)) return false;
  }
  joined.failedPart = 255;
  byte candidate[64];
  uint32_t start = 0;
  uint16_t written = 0;
  for (byte i = 0; i < joined.count && written < length; ++i) {
    const DsJoinedSourcePart& part = joined.parts[i];
    if (!part.read || !part.length || part.length > UINT32_MAX - start) return false;
    uint32_t end = start + part.length;
    uint32_t position = offset + written;
    if (position < end) {
      if (position < start) return false;
      uint32_t available = end - position;
      uint16_t count = length - written;
      if (count > available) count = available;
      if (!part.read(part.context, position - start, candidate + written, count)) {
        joined.failedPart = i;
        return false;
      }
      written += count;
    }
    start = end;
  }
  if (written != length) return false;
  if (length) memcpy(output, candidate, length);
  return true;
}

boolean dsMemorySourceRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsMemorySource& source = *(DsMemorySource*)raw;
  if (offset > source.length || length > source.length - offset || (length && (!source.bytes || !output))) return false;
  if (length) memmove(output, source.bytes + offset, length);
  return true;
}
