/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongSourceInit(DsSongSource& source) { memset(&source, 0, sizeof(source)); }

static boolean dsSongSourceHealthy(DsSongSource& source) {
  if (!source.image || !source.events || !source.chords || !source.image->valid ||
      source.image->eventLease != source.events || !source.events->active || !source.chords->active ||
      (source.active && (!source.image->inUse || !source.events->inUse || !source.chords->inUse)) ||
      source.chords->length != DS_CHORD_STORE_BYTES ||
      source.image->eventGeneration != source.events->generation || source.image->eventCrc != source.events->crc ||
      source.image->eventBank != source.events->bank ||
      source.image->backingGeneration != source.events->reader.backing.generation ||
      source.image->backingBank != source.events->reader.backing.bank ||
      !source.events->reader.backing.snapshot ||
      source.image->backingCrc != source.events->reader.backing.snapshot->latestCrc) {
    source.status = DS_CANONICAL_CORRUPT;
    return false;
  }
  if (!dsSongEventLeaseRead(source.events, 0, NULL, 0)) {
    source.status = source.events->source.status;
    return false;
  }
  DsEventRead events = dsEventSnapshotReaderStatus(source.events->reader.backing);
  if (events != DS_EVENT_READY) {
    source.status = events == DS_EVENT_BUSY ? DS_CANONICAL_WAIT : DS_CANONICAL_CORRUPT;
    return false;
  }
  if (!dsSnapshotSliceLeaseRead(source.chords, 0, NULL, 0)) {
    source.status = source.chords->status;
    return false;
  }
  return true;
}

// DST5 is provisional and not a complete Dreamsequence song schema. The
// caller keeps the image immutable, both leases pinned and all destinations
// physically disjoint for the complete read or snapshot transaction.
boolean dsSongSourceBegin(DsSongSource& source, DsSongSettingsImage& image,
                          DsSongEventLease& events, DsSnapshotSliceLease& chords) {
  if (source.active || image.inUse || events.inUse || chords.inUse ||
      dsStoreOverlaps(&source, sizeof(source), &image, sizeof(image)) ||
      dsStoreOverlaps(&source, sizeof(source), &events, sizeof(events)) ||
      dsStoreOverlaps(&source, sizeof(source), &chords, sizeof(chords)) ||
      dsStoreOverlaps(&image, sizeof(image), &events, sizeof(events)) ||
      dsStoreOverlaps(&image, sizeof(image), &chords, sizeof(chords)) ||
      dsStoreOverlaps(&events, sizeof(events), &chords, sizeof(chords)) ||
      (events.metadata && dsStoreOverlaps(&source, sizeof(source), events.metadata, sizeof(*events.metadata))) ||
      (events.reader.backing.snapshot && dsStoreOverlaps(&source, sizeof(source), events.reader.backing.snapshot, sizeof(*events.reader.backing.snapshot))) ||
      (chords.snapshot && (dsStoreOverlaps(&source, sizeof(source), chords.snapshot, sizeof(*chords.snapshot)) ||
                           dsStoreOverlaps(&image, sizeof(image), chords.snapshot, sizeof(*chords.snapshot))))) return false;
  source.image = &image;
  source.events = &events;
  source.chords = &chords;
  source.chordSource.lease = &chords;
  if (!dsSongSourceHealthy(source)) return false;
  memcpy(source.header, "DST5", 4);
  dsStorePut32(source.header + 4, DS_SONG_SOURCE_BYTES);
  dsStorePut32(source.header + 8, DS_EVENT_STORE_BYTES);
  dsStorePut32(source.header + 12, DS_CHORD_STORE_BYTES);
  dsStorePut32(source.header + 16, DS_SONG_SOURCE_BYTES - DS_SONG_SOURCE_HEADER_BYTES - DS_EVENT_STORE_BYTES - DS_CHORD_STORE_BYTES);
  dsStorePut32(source.header + 20, 0);
  source.memory[0] = {source.header, sizeof(source.header)};
  source.memory[1] = {image.pattern, sizeof(image.pattern)};
  source.memory[2] = {image.masks, sizeof(image.masks)};
  source.memory[3] = {image.core, sizeof(image.core)};
  source.memory[4] = {image.midi, sizeof(image.midi)};
  source.memory[5] = {image.cv, sizeof(image.cv)};
  source.memory[6] = {image.generator, sizeof(image.generator)};
  source.memory[7] = {image.lfo, sizeof(image.lfo)};
  source.memory[8] = {image.virtualCv, sizeof(image.virtualCv)};
  source.memory[9] = {image.native, sizeof(image.native)};
  DsJoinedSourcePart parts[12];
  parts[0] = {dsMemorySourceRead, &source.memory[0], source.memory[0].length};
  parts[1] = {dsSongEventLeaseRead, &events, DS_EVENT_STORE_BYTES};
  parts[2] = {dsChordSourceRead, &source.chordSource, DS_CHORD_STORE_BYTES};
  for (byte i = 1; i < 10; ++i) parts[i + 2] = {dsMemorySourceRead, &source.memory[i], source.memory[i].length};
  if (!dsJoinedSourceInit(source.joined, parts, 12) || source.joined.length != DS_SONG_SOURCE_BYTES) {
    source.status = DS_CANONICAL_INVALID;
    return false;
  }
  source.status = DS_CANONICAL_READY;
  image.inUse = events.inUse = chords.inUse = true;
  source.active = true;
  return true;
}

boolean dsSongSourceRead(void* raw, uint32_t offset, byte* output, uint16_t length) {
  if (!raw) return false;
  DsSongSource& source = *(DsSongSource*)raw;
  if (length && output && (dsStoreOverlaps(&source, sizeof(source), output, length) ||
      (source.image && dsStoreOverlaps(source.image, sizeof(*source.image), output, length)) ||
      (source.events && dsStoreOverlaps(source.events, sizeof(*source.events), output, length)) ||
      (source.chords && dsStoreOverlaps(source.chords, sizeof(*source.chords), output, length)) ||
      (source.events && source.events->metadata && dsStoreOverlaps(source.events->metadata, sizeof(*source.events->metadata), output, length)) ||
      (source.events && source.events->reader.backing.snapshot &&
        dsStoreOverlaps(source.events->reader.backing.snapshot, sizeof(*source.events->reader.backing.snapshot), output, length)) ||
      (source.chords && source.chords->snapshot && dsStoreOverlaps(source.chords->snapshot, sizeof(*source.chords->snapshot), output, length)))) return false;
  if (!source.active) { source.status = DS_CANONICAL_CORRUPT; return false; }
  if (length > 64 || offset > DS_SONG_SOURCE_BYTES || length > DS_SONG_SOURCE_BYTES - offset ||
      (length && !output)) { source.status = DS_CANONICAL_INVALID; return false; }
  if (!dsSongSourceHealthy(source)) return false;
  if (!dsJoinedSourceRead(&source.joined, offset, output, length)) {
    source.status = source.joined.failedPart == 1 ? source.events->source.status :
      source.joined.failedPart == 2 ? source.chordSource.status : DS_CANONICAL_CORRUPT;
    return false;
  }
  source.status = DS_CANONICAL_READY;
  return true;
}

// The caller releases the leases only after all stream consumers terminate.
boolean dsSongSourceEnd(DsSongSource& source) {
  if (!source.active || source.consumer || !source.image || !source.events || !source.chords) return false;
  source.image->inUse = source.events->inUse = source.chords->inUse = false;
  source.active = false;
  return true;
}
