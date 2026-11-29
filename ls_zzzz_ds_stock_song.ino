/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static uint16_t dsStockSongGet16(const byte* input) {
  return (uint16_t)input[0] | ((uint16_t)input[1] << 8);
}

static void dsStockSongPut16(byte* output, uint16_t value) {
  output[0] = value;
  output[1] = value >> 8;
}

static const uint32_t DS_STOCK_EVENTS_START = DS_STOCK_HEADER_BYTES + DS_SONG_SETTINGS_BYTES;

static uint32_t dsStockSongChordStart(const DsStockSongCounts& counts) {
  return DS_STOCK_EVENTS_START + (uint32_t)counts.events * DS_STOCK_EVENT_BYTES;
}

uint32_t dsStockSongLength(const DsStockSongCounts& counts) {
  return DS_STOCK_FIXED_BYTES + (uint32_t)counts.events * DS_STOCK_EVENT_BYTES +
    (uint32_t)counts.chords * DS_STOCK_CHORD_BYTES;
}

static boolean dsStockSongCountsValid(const DsStockSongCounts& counts, const DsStockSongCounts& capacity) {
  return counts.events <= DS_EVENT_STORE_SLOTS && counts.events <= capacity.events &&
    counts.chords <= DS_CHORD_STORE_SLOTS && counts.chords <= capacity.chords;
}

boolean dsStockSongEncodeHeader(byte* output, const DsStockSongCounts& counts, const DsStockSongCounts& capacity) {
  if (!output || !dsStockSongCountsValid(counts, capacity)) return false;
  memcpy(output, "LDSQ", 4);
  dsStockSongPut16(output + 4, 1);
  dsStockSongPut16(output + 6, counts.events);
  dsStockSongPut16(output + 8, counts.chords);
  dsStorePut32(output + 10, dsStockSongLength(counts));
  return true;
}

DsStockSongStatus dsStockSongDecodeHeader(const byte* input, uint32_t imageLength,
                                          const DsStockSongCounts& capacity, DsStockSongCounts& counts) {
  if (!input || imageLength < DS_STOCK_HEADER_BYTES || memcmp(input, "LDSQ", 4))
    return DS_STOCK_SONG_INVALID;
  if (dsStockSongGet16(input + 4) != 1) return DS_STOCK_SONG_UNSUPPORTED;
  DsStockSongCounts decoded = {dsStockSongGet16(input + 6), dsStockSongGet16(input + 8)};
  if (!dsStockSongCountsValid(decoded, capacity) || imageLength != dsStockSongLength(decoded) ||
      imageLength != dsStoreGet32(input + 10)) return DS_STOCK_SONG_INVALID;
  counts = decoded;
  return DS_STOCK_SONG_OK;
}

boolean dsStockSongEncodeEvent(byte* output, uint16_t key, const DsEventRecord& event) {
  if (!output || key >= DS_EVENT_STORE_SLOTS ||
      !dsEventStoreEncode(&event, output + 2, DS_EVENT_STORE_RECORD_SIZE)) return false;
  dsStockSongPut16(output, key);
  return true;
}

boolean dsStockSongDecodeEvent(const byte* input, uint16_t& key, DsEventRecord& event) {
  if (!input) return false;
  uint16_t decodedKey = dsStockSongGet16(input);
  if (decodedKey >= DS_EVENT_STORE_SLOTS ||
      dsEventStoreDecode(input + 2, DS_EVENT_STORE_RECORD_SIZE, event) != DS_EVENT_READY) return false;
  key = decodedKey;
  return true;
}

boolean dsStockSongEncodeChord(byte* output, uint16_t key, byte name, uint32_t intervals) {
  if (!output || key >= DS_CHORD_STORE_SLOTS || !name ||
      !dsChordStoreEncode(name, intervals, output + 2, DS_CHORD_STORE_RECORD_SIZE)) return false;
  dsStockSongPut16(output, key);
  return true;
}

boolean dsStockSongDecodeChord(const byte* input, uint16_t& key, byte& name, uint32_t& intervals) {
  if (!input || !input[2]) return false;
  uint16_t decodedKey = dsStockSongGet16(input);
  if (decodedKey >= DS_CHORD_STORE_SLOTS ||
      dsChordStoreDecode(input + 2, DS_CHORD_STORE_RECORD_SIZE, name, intervals) != DS_CUSTOM_PRESENT) return false;
  key = decodedKey;
  return true;
}

static void dsStockSongAdvance(DsStockSongCursor& cursor, const byte* bytes, uint16_t length) {
  cursor.offset += length;
  cursor.crc = dsStoreCrc(cursor.crc, bytes, length);
}

static byte* dsStockSongSettingsChunk(DsStockSongCursor& cursor, DsSongSettingsImage& image, uint16_t& length) {
  uint16_t size;
  byte* section = dsSongSettingsSection(image, cursor.section, size);
  if (!section || cursor.sectionOffset >= size) return NULL;
  byte* chunk = section + cursor.sectionOffset;
  length = size - cursor.sectionOffset;
  if (length > 64) length = 64;
  cursor.sectionOffset += length;
  if (cursor.sectionOffset == size) {
    cursor.sectionOffset = 0;
    ++cursor.section;
  }
  return chunk;
}

static void dsStockSongReadChunk(DsStockSongReader& reader, byte* output, uint16_t length) {
  memcpy(output, reader.bytes + reader.cursor.offset, length);
  dsStockSongAdvance(reader.cursor, output, length);
}

void dsStockSongBeginRead(DsStockSongReader& reader, const byte* bytes, uint32_t length,
                          const DsStockSongCounts& capacity, DsSongSettingsImage& image) {
  reader = {};
  reader.bytes = bytes;
  reader.image = &image;
  reader.length = length;
  reader.capacity = capacity;
  reader.cursor.crc = 0xffffffffu;
  reader.status = DS_STOCK_READ_PENDING;
  image.valid = false;
}

// The file owner holds the bounded, memory-mapped extent immutable until
// validation and application finish.
DsStockSongReadStatus dsStockSongReadService(DsStockSongReader& reader, DsEngine& engine, DsSongSettingsScratch& scratch) {
  if (reader.status != DS_STOCK_READ_PENDING) return reader.status;
  DsSongSettingsImage& image = *reader.image;
  const uint32_t recordOffset = reader.cursor.offset;
  if (!recordOffset) {
    DsStockSongStatus status = dsStockSongDecodeHeader(reader.bytes, reader.length, reader.capacity, reader.counts);
    if (status == DS_STOCK_SONG_UNSUPPORTED) return reader.status = DS_STOCK_READ_UNSUPPORTED;
    if (status != DS_STOCK_SONG_OK) return reader.status = DS_STOCK_READ_INVALID;
    dsStockSongAdvance(reader.cursor, reader.bytes, DS_STOCK_HEADER_BYTES);
    return reader.status;
  }
  if (recordOffset < DS_STOCK_EVENTS_START) {
    uint16_t length;
    byte* chunk = dsStockSongSettingsChunk(reader.cursor, image, length);
    if (!chunk) return reader.status = DS_STOCK_READ_INVALID;
    dsStockSongReadChunk(reader, chunk, length);
    return reader.status;
  }
  const uint32_t chordStart = dsStockSongChordStart(reader.counts);
  const uint32_t crcStart = reader.length - 4;
  if (recordOffset < chordStart) {
    const byte* record = reader.bytes + recordOffset;
    uint16_t key;
    DsEventRecord event;
    if (!dsStockSongDecodeEvent(record, key, event) || (recordOffset != DS_STOCK_EVENTS_START && key <= reader.lastKey) ||
        !dsStockSongEventValid(engine, event)) return reader.status = DS_STOCK_READ_INVALID;
    reader.lastKey = key;
    dsStockSongAdvance(reader.cursor, record, DS_STOCK_EVENT_BYTES);
    return reader.status;
  }
  if (recordOffset < crcStart) {
    const byte* record = reader.bytes + recordOffset;
    uint16_t key;
    byte name;
    uint32_t intervals;
    if (!dsStockSongDecodeChord(record, key, name, intervals) ||
        (recordOffset != chordStart && key <= reader.lastKey)) return reader.status = DS_STOCK_READ_INVALID;
    reader.lastKey = key;
    dsStockSongAdvance(reader.cursor, record, DS_STOCK_CHORD_BYTES);
    return reader.status;
  }
  const byte* checksum = reader.bytes + crcStart;
  if (dsStoreGet32(checksum) != ~reader.cursor.crc || !dsSongSettingsValid(engine, image, scratch))
    return reader.status = DS_STOCK_READ_INVALID;
  image.eventLease = NULL;
  image.valid = true;
  return reader.status = DS_STOCK_READ_READY;
}

void dsStockSongBeginWrite(DsStockSongWriter& writer, DsStoreWrite write, void* context,
                           const DsStockSongCounts& counts, const DsStockSongCounts& capacity) {
  writer = {};
  writer.write = write;
  writer.context = context;
  writer.counts = counts;
  writer.cursor.crc = 0xffffffffu;
  writer.status = dsStockSongCountsValid(counts, capacity) ? DS_STOCK_WRITE_PENDING : DS_STOCK_WRITE_INVALID;
}

// The file owner holds the captured settings and packed records stable until
// the sink has received the last chunk. The spare extent is verified before publication.
DsStockSongWriteStatus dsStockSongWriteService(DsStockSongWriter& writer, DsSongSettingsImage& image,
                                              const byte* events, const byte* chords) {
  if (writer.status != DS_STOCK_WRITE_PENDING) return writer.status;
  if ((writer.counts.events && !events) || (writer.counts.chords && !chords))
    return writer.status = DS_STOCK_WRITE_INVALID;

  const uint32_t offset = writer.cursor.offset;
  const uint32_t chordStart = dsStockSongChordStart(writer.counts);
  const uint32_t crcStart = dsStockSongLength(writer.counts) - 4;
  byte header[DS_STOCK_HEADER_BYTES];
  const byte* chunk;
  uint16_t length;
  if (!offset) {
    dsStockSongEncodeHeader(header, writer.counts, writer.counts);
    chunk = header;
    length = sizeof(header);
  }
  else if (offset < DS_STOCK_EVENTS_START) {
    chunk = dsStockSongSettingsChunk(writer.cursor, image, length);
    if (!chunk) return writer.status = DS_STOCK_WRITE_INVALID;
  }
  else if (offset < chordStart) {
    chunk = events + (offset - DS_STOCK_EVENTS_START);
    length = DS_STOCK_EVENT_BYTES;
  }
  else if (offset < crcStart) {
    chunk = chords + (offset - chordStart);
    length = DS_STOCK_CHORD_BYTES;
  }
  else {
    dsStorePut32(header, ~writer.cursor.crc);
    chunk = header;
    length = 4;
  }
  if (writer.write && !writer.write(writer.context, offset, chunk, length)) return writer.status = DS_STOCK_WRITE_IO;
  if (offset == crcStart) return writer.status = DS_STOCK_WRITE_DONE;
  dsStockSongAdvance(writer.cursor, chunk, length);
  return writer.status;
}

// The stopped file owner retains exclusive access to the validated image,
// engine, and scratch for the entire restore.
boolean dsStockSongApplyBegin(DsStockSongApply& apply, DsEngine& engine, const DsStockSongReader& reader,
                              DsStockSongRecords& records, DsSongSettingsScratch& scratch) {
  if (reader.status != DS_STOCK_READ_READY || !dsStockSongCountsValid(reader.counts, records.capacity) ||
      (reader.counts.events && !records.events) || (reader.counts.chords && !records.chords)) return false;
  const DsSongSettingsImage& image = *reader.image;
  if ((apply.status >= DS_STOCK_APPLY_CORE && apply.status <= DS_STOCK_APPLY_RECORDS) ||
      !image.valid || !engine.generator || !engine.generator->bound || !engine.generator->song ||
      !engine.virtualCv || engine.virtualCv->owner != &engine ||
      !dsSongStateQuiescent(engine, false, true) ||
      (engine.asyncEngine && engine.asyncEngine->virtualClock) ||
      !dsCoreSettingsDecode(engine, scratch.core, image.core, sizeof(image.core))) return false;
  engine.chord.hasCurrentChord = false;
  apply.index = 0;
  apply.recordOffset = 0;
  apply.status = DS_STOCK_APPLY_CORE;
  return true;
}

DsStockSongApplyStatus dsStockSongApplyService(DsStockSongApply& apply, DsEngine& engine, const DsStockSongReader& reader,
                                              DsStockSongRecords& records, DsSongSettingsScratch& scratch) {
  switch (apply.status) {
    case DS_STOCK_APPLY_CORE: {
      DsParamCall result = dsSongCoreApplyValue(engine, apply.index, scratch.core.values[apply.index]);
      if (result != DS_PARAM_READY) apply.status = DS_STOCK_APPLY_INVALID;
      else if (++apply.index == DS_CORE_SETTINGS_COUNT) apply.status = DS_STOCK_APPLY_PATTERNS;
      break;
    }
    case DS_STOCK_APPLY_PATTERNS:
      apply.status = dsSongApplyPatterns(engine, *reader.image, scratch) ? DS_STOCK_APPLY_AUX : DS_STOCK_APPLY_INVALID;
      break;
    case DS_STOCK_APPLY_AUX:
      apply.status = dsSongApplyAux(engine, *reader.image, scratch) ? DS_STOCK_APPLY_MODULATION : DS_STOCK_APPLY_INVALID;
      break;
    case DS_STOCK_APPLY_MODULATION:
      apply.status = dsSongApplyModulation(engine, *reader.image, scratch) ? DS_STOCK_APPLY_RECORDS : DS_STOCK_APPLY_INVALID;
      break;
    case DS_STOCK_APPLY_RECORDS: {
      const uint32_t eventBytes = dsStockSongChordStart(reader.counts) - DS_STOCK_EVENTS_START;
      const uint32_t total = reader.length - DS_STOCK_EVENTS_START - 4;
      const uint32_t offset = apply.recordOffset;
      if (offset < total) {
        const bool readingEvents = offset < eventBytes;
        uint32_t length = (readingEvents ? eventBytes : total) - offset;
        if (length > 64) length = 64;
        byte* output = readingEvents ? records.events + offset : records.chords + offset - eventBytes;
        memcpy(output, reader.bytes + DS_STOCK_EVENTS_START + offset, length);
        apply.recordOffset += length;
      }
      if (apply.recordOffset == total) {
        records.counts = reader.counts;
        apply.status = DS_STOCK_APPLY_DONE;
      }
      break;
    }
    default:
      break;
  }
  return apply.status;
}

