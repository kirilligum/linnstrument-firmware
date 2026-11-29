/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsStockEventGeneratorAvailable(const DsEngine& engine) {
  return engine.generator && engine.generator->bound && engine.generator->song;
}

static boolean dsStockSongEventValid(DsEngine& engine, const DsEventRecord& event) {
  return dsEventDraftValidate(engine, event, dsStockEventGeneratorAvailable(engine));
}

static bool dsStockSongEditReady(const DsMode& mode) {
  return !mode.engine->runtime.lattice.pulsing && !dsSurfaceRuntimeBusy() && !dsStockFileSongLocked(mode);
}

static uint16_t dsStockSongLowerBound(const byte* records, uint16_t count, byte width, uint16_t key) {
  uint16_t first = 0, last = count;
  while (first < last) {
    uint16_t middle = first + (last - first) / 2;
    if (dsStockSongGet16(records + (uint32_t)middle * width) < key) first = middle + 1;
    else last = middle;
  }
  return first;
}

static const byte* dsStockSongFind(const byte* records, uint16_t count, byte width, uint16_t key) {
  uint16_t index = dsStockSongLowerBound(records, count, width, key);
  if (index == count) return NULL;
  const byte* record = records + (uint32_t)index * width;
  return dsStockSongGet16(record) == key ? record : NULL;
}

static byte* dsStockResizeRange(byte* records, uint16_t& count, byte width, uint16_t first,
                                uint16_t removed, uint16_t added) {
  byte* output = records + (uint32_t)first * width;
  if (removed != added) {
    memmove(output + (uint32_t)added * width, output + (uint32_t)removed * width,
            (uint32_t)(count - first - removed) * width);
    count = count - removed + added;
  }
  return output;
}

static DsStockEditResult dsStockSongEditRecord(byte* records, uint16_t& count, uint16_t capacity, byte width,
                                               uint16_t key, const byte* packed) {
  if (!records || count > capacity) return DS_STOCK_EDIT_INVALID;
  uint16_t index = dsStockSongLowerBound(records, count, width, key);
  byte* position = records + (uint32_t)index * width;
  bool exists = index < count && dsStockSongGet16(position) == key;
  if (packed && exists && !memcmp(position, packed, width)) return DS_STOCK_EDIT_UNCHANGED;
  if (!packed && !exists) return DS_STOCK_EDIT_UNCHANGED;
  if (packed && !exists && count == capacity) return DS_STOCK_EDIT_FULL;
  dsStockResizeRange(records, count, width, index, exists, packed != NULL);
  if (packed) memcpy(position, packed, width);
  return DS_STOCK_EDIT_CHANGED;
}

DsStockEditResult dsStockSongEditEvent(DsStockSongRecords& song, DsEngine& engine, byte segment, byte step, byte lane,
                                       const DsEventRecord* event) {
  uint16_t key;
  if (!dsEventStoreIndex(segment, step, lane, key)) return DS_STOCK_EDIT_INVALID;
  byte packed[DS_STOCK_EVENT_BYTES];
  if (event && (!dsStockSongEventValid(engine, *event) || !dsStockSongEncodeEvent(packed, key, *event)))
    return DS_STOCK_EDIT_INVALID;
  return dsStockSongEditRecord(song.events, song.counts.events, song.capacity.events, DS_STOCK_EVENT_BYTES,
    key, event ? packed : NULL);
}

DsEventRead dsStockSongReadEvent(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  uint16_t key;
  if (!raw || !dsEventStoreIndex(segment, step, lane, key)) return DS_EVENT_CORRUPT;
  DsStockSongRecords& song = *(DsStockSongRecords*)raw;
  if (song.counts.events && !song.events) return DS_EVENT_CORRUPT;
  const byte* record = dsStockSongFind(song.events, song.counts.events, DS_STOCK_EVENT_BYTES, key);
  if (!record) return DS_EVENT_ABSENT;
  return dsStockSongDecodeEvent(record, key, event) ? DS_EVENT_READY : DS_EVENT_CORRUPT;
}

static const uint16_t DS_STOCK_SEGMENT_SLOTS = 16 * 15;

static bool dsStockEventRange(const DsStockSongRecords& song, byte segment, uint16_t& key,
                              uint16_t& first, uint16_t& end) {
  if (!song.events || song.counts.events > song.capacity.events || !dsEventStoreIndex(segment, 1, 1, key))
    return false;
  first = dsStockSongLowerBound(song.events, song.counts.events, DS_STOCK_EVENT_BYTES, key);
  end = dsStockSongLowerBound(song.events, song.counts.events, DS_STOCK_EVENT_BYTES, key + DS_STOCK_SEGMENT_SLOTS);
  return true;
}

static bool dsStockEventSlots(const DsStockSongRecords& song, byte segment, uint16_t* slots) {
  memset(slots, 0, 16 * sizeof(*slots));
  uint16_t key, first, end;
  if (!dsStockEventRange(song, segment, key, first, end)) return false;
  for (uint16_t index = first; index < end; ++index) {
    uint16_t slot = dsStockSongGet16(song.events + (uint32_t)index * DS_STOCK_EVENT_BYTES) - key;
    slots[slot / 15] |= 1u << (slot % 15);
  }
  return true;
}

static bool dsStockEventMaskSelects(const byte* mask, uint16_t slot) {
  return mask[slot / 8] & (1u << (slot % 8));
}

static DsStockEditResult dsStockSongEditEventBatch(DsStockSongRecords& song, DsEngine& engine, byte segment,
                                                    const byte* mask, const DsEventRecord* event) {
  uint16_t key, first, end;
  if (!dsStockEventRange(song, segment, key, first, end)) return DS_STOCK_EDIT_INVALID;
  byte packed[DS_STOCK_EVENT_BYTES];
  if (event && (!dsStockSongEventValid(engine, *event) || !dsStockSongEncodeEvent(packed, key, *event)))
    return DS_STOCK_EDIT_INVALID;

  const byte width = DS_STOCK_EVENT_BYTES;
  uint16_t removed = 0, added = 0;
  for (uint16_t index = first; index < end; ++index)
    if (dsStockEventMaskSelects(mask, dsStockSongGet16(song.events + (uint32_t)index * width) - key)) ++removed;
  if (event)
    for (uint16_t slot = 0; slot < DS_STOCK_SEGMENT_SLOTS; ++slot)
      if (dsStockEventMaskSelects(mask, slot)) ++added;
  if (song.counts.events - removed + added > song.capacity.events) return DS_STOCK_EDIT_FULL;
  if (!removed && !added) return DS_STOCK_EDIT_UNCHANGED;

  // Compact the retained records, move the tail once, then merge from the
  // right so that opening a slot cannot overwrite any retained record.
  uint16_t retainedEnd = first;
  for (uint16_t index = first; index < end; ++index) {
    const byte* record = song.events + (uint32_t)index * width;
    if (!dsStockEventMaskSelects(mask, dsStockSongGet16(record) - key)) {
      memmove(song.events + (uint32_t)retainedEnd * width, record, width);
      ++retainedEnd;
    }
  }
  uint16_t output = retainedEnd + added;
  dsStockResizeRange(song.events, song.counts.events, width, first, end - first, output - first);
  if (event) {
    for (uint16_t slot = DS_STOCK_SEGMENT_SLOTS; slot > 0;) {
      --slot;
      const uint16_t slotKey = key + slot;
      if (dsStockEventMaskSelects(mask, slot)) {
        dsStockSongPut16(packed, slotKey);
        --output;
        memcpy(song.events + (uint32_t)output * width, packed, width);
      }
      else if (retainedEnd > first) {
        const byte* record = song.events + (uint32_t)(retainedEnd - 1) * width;
        if (dsStockSongGet16(record) == slotKey) {
          --output;
          memmove(song.events + (uint32_t)output * width, record, width);
          --retainedEnd;
        }
      }
    }
  }
  return DS_STOCK_EDIT_CHANGED;
}

DsStockEditResult dsStockSongEditChord(DsStockSongRecords& song, byte scale, byte pattern, byte degree, byte step,
                                       byte tag, uint32_t intervals) {
  uint32_t key;
  if (!dsChordStoreIndex(scale, pattern, degree, step, key) || (!tag && intervals)) return DS_STOCK_EDIT_INVALID;
  byte packed[DS_STOCK_CHORD_BYTES];
  if (tag && !dsStockSongEncodeChord(packed, key, tag, intervals)) return DS_STOCK_EDIT_INVALID;
  return dsStockSongEditRecord(song.chords, song.counts.chords, song.capacity.chords, DS_STOCK_CHORD_BYTES,
    key, tag ? packed : NULL);
}

DsCustomChordStatus dsStockSongReadChord(const DsStockSongRecords& song, byte scale, byte pattern, byte degree, byte step,
                                        byte& tag, uint32_t& intervals) {
  uint32_t key;
  if (!dsChordStoreIndex(scale, pattern, degree, step, key) || (song.counts.chords && !song.chords)) return DS_CUSTOM_CORRUPT;
  const byte* record = dsStockSongFind(song.chords, song.counts.chords, DS_STOCK_CHORD_BYTES, key);
  if (!record) {
    tag = 0;
    intervals = 0;
    return DS_CUSTOM_DEFAULT;
  }
  uint16_t decodedKey;
  return dsStockSongDecodeChord(record, decodedKey, tag, intervals) ? DS_CUSTOM_PRESENT : DS_CUSTOM_CORRUPT;
}

static uint16_t dsStockChordBound(const DsStockSongRecords& song, uint16_t key) {
  return dsStockSongLowerBound(song.chords, song.counts.chords, DS_STOCK_CHORD_BYTES, key);
}

static bool dsStockChordRecordsValid(const DsStockSongRecords& song) {
  return song.chords && song.counts.chords <= song.capacity.chords;
}

static DsStockEditResult dsStockSongPropagateChord(DsStockSongRecords& song, byte scale, byte degree,
                                                    byte tag, uint32_t intervals) {
  if (!dsStockChordRecordsValid(song) || (!tag && intervals)) return DS_STOCK_EDIT_INVALID;
  uint32_t keys[4];
  uint16_t replaced = 0;
  for (byte pattern = 0; pattern < 4; ++pattern) {
    if (!dsChordStoreIndex(scale, pattern, degree, 0, keys[pattern])) return DS_STOCK_EDIT_INVALID;
    replaced += dsStockChordBound(song, keys[pattern] + 16) - dsStockChordBound(song, keys[pattern]);
  }
  const byte added = tag ? 16 : 0;
  if ((uint16_t)(song.counts.chords - replaced + 4 * added) > song.capacity.chords) return DS_STOCK_EDIT_FULL;
  if (!replaced && !added) return DS_STOCK_EDIT_UNCHANGED;
  byte packed[DS_STOCK_CHORD_BYTES];
  if (tag && !dsStockSongEncodeChord(packed, keys[0], tag, intervals)) return DS_STOCK_EDIT_INVALID;
  const byte width = DS_STOCK_CHORD_BYTES;
  for (byte pattern = 0; pattern < 4; ++pattern) {
    uint16_t first = dsStockChordBound(song, keys[pattern]);
    uint16_t end = dsStockChordBound(song, keys[pattern] + 16);
    byte* output = dsStockResizeRange(song.chords, song.counts.chords, width, first, end - first, added);
    for (byte step = 0; step < added; ++step) {
      dsStockSongPut16(output, keys[pattern] + step);
      memcpy(output + 2, packed + 2, width - 2);
      output += width;
    }
  }
  return DS_STOCK_EDIT_CHANGED;
}

static void dsStockReverseChordRecords(byte* records, uint16_t first, uint16_t end) {
  const byte width = DS_STOCK_CHORD_BYTES;
  while (first + 1 < end) {
    --end;
    byte value[DS_STOCK_CHORD_BYTES];
    byte* left = records + (uint32_t)first * width;
    byte* right = records + (uint32_t)end * width;
    memcpy(value, left, width);
    memcpy(left, right, width);
    memcpy(right, value, width);
    ++first;
  }
}

// Keys wrap within a span. The records that wrap already form one sorted
// suffix, so a rotation preserves the order of both parts without sorting.
static void dsStockRotateChordSpan(DsStockSongRecords& song, uint16_t key, uint16_t length, uint16_t amount) {
  uint16_t first = dsStockChordBound(song, key);
  uint16_t end = dsStockChordBound(song, key + length);
  uint16_t splitKey = key + length - amount;
  uint16_t split = dsStockChordBound(song, splitKey);
  for (uint16_t i = first; i < end; ++i) {
    byte* record = song.chords + (uint32_t)i * DS_STOCK_CHORD_BYTES;
    uint16_t old = dsStockSongGet16(record);
    dsStockSongPut16(record, old < splitKey ? old + amount : old + amount - length);
  }
  if (first == split || split == end) return;
  dsStockReverseChordRecords(song.chords, first, split);
  dsStockReverseChordRecords(song.chords, split, end);
  dsStockReverseChordRecords(song.chords, first, end);
}

static DsPanelResult dsStockTransformChordPattern(DsMode& mode, int8_t delta, bool loop, bool transpose) {
  DsEngine& engine = *mode.engine;
  if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
  DsEngineChord& chord = engine.chord;
  byte pattern = chord.activePattern;
  DsStockSongRecords& song = *mode.stockRecords;
  if (!dsStockChordRecordsValid(song) || (delta != -1 && delta != 1) ||
      pattern > 3 || chord.lengths[pattern] < 1 || chord.lengths[pattern] > 16) return DS_PANEL_INVALID;

  byte length = loop ? chord.lengths[pattern] : 16;
  byte amount = dsTransformWrap(delta, length);
  if (!amount) return DS_PANEL_APPLIED;
  byte* steps = chord.steps[pattern];
  for (byte i = 0; i < 16; ++i) if (steps[i] > 14) return DS_PANEL_INVALID;
  for (byte scale = 1; scale <= 9; ++scale) {
    uint32_t key;
    dsChordStoreIndex(scale, pattern, 1, 0, key);
    if (transpose) dsStockRotateChordSpan(song, key, 14 * 16, 7 * 16);
    else {
      for (byte degree = 0; degree < 14; ++degree)
        dsStockRotateChordSpan(song, key + degree * 16, length, amount);
    }
  }
  if (transpose) {
    for (byte i = 0; i < 16; ++i) if (steps[i]) steps[i] = steps[i] <= 7 ? steps[i] + 7 : steps[i] - 7;
  }
  else {
    byte original[16];
    memcpy(original, steps, length);
    for (byte i = 0; i < length; ++i) steps[(i + amount) % length] = original[i];
  }
  return DS_PANEL_APPLIED;
}

static DsStockRecordSpan dsStockRecordSpan(const byte* records, uint16_t count, byte width,
                                            uint16_t key, uint16_t length) {
  uint16_t first = dsStockSongLowerBound(records, count, width, key);
  uint16_t end = dsStockSongLowerBound(records, count, width, key + length);
  return {key, first, (uint16_t)(end - first)};
}

// Splice disjoint ranges. Move the tail first so the source position can be
// adjusted before copying, including when it is in that tail.
static void dsStockCopyRecordSpan(byte* records, uint16_t& count, byte width,
                                  DsStockRecordSpan source, DsStockRecordSpan target) {
  const int16_t change = (int16_t)source.count - target.count;
  byte* output = dsStockResizeRange(records, count, width, target.index, target.count, source.count);
  if (source.key > target.key) source.index += change;
  memmove(output, records + (uint32_t)source.index * width, (uint32_t)source.count * width);
  for (uint16_t i = 0; i < source.count; ++i, output += width)
    dsStockSongPut16(output, dsStockSongGet16(output) - source.key + target.key);
}

// Preflight every range against the shared pool. Applying shrinking ranges
// before growing ranges keeps every intermediate splice inside the pool.
static DsStockEditResult dsStockCopyRecordRanges(byte* records, uint16_t& count, uint16_t capacity, byte width,
                                                  uint16_t source, uint16_t target, uint16_t span,
                                                  uint16_t stride, byte groups) {
  if (source == target) return DS_STOCK_EDIT_UNCHANGED;
  int32_t nextCount = count;
  bool any = false;
  for (byte group = 0; group < groups; ++group) {
    const uint16_t offset = group * stride;
    const DsStockRecordSpan from = dsStockRecordSpan(records, count, width, source + offset, span);
    const DsStockRecordSpan to = dsStockRecordSpan(records, count, width, target + offset, span);
    nextCount += (int16_t)from.count - to.count;
    any |= from.count || to.count;
  }
  if (nextCount > capacity) return DS_STOCK_EDIT_FULL;
  if (!any) return DS_STOCK_EDIT_UNCHANGED;
  for (byte pass = 0; pass < 2; ++pass) for (byte group = 0; group < groups; ++group) {
    const uint16_t offset = group * stride;
    const DsStockRecordSpan from = dsStockRecordSpan(records, count, width, source + offset, span);
    const DsStockRecordSpan to = dsStockRecordSpan(records, count, width, target + offset, span);
    if ((from.count > to.count) == (pass != 0) && (from.count || to.count))
      dsStockCopyRecordSpan(records, count, width, from, to);
  }
  return DS_STOCK_EDIT_CHANGED;
}

DsStockEditResult dsStockSongCopySegment(DsStockSongRecords& song, byte source, byte destination) {
  uint16_t sourceKey, targetKey;
  if (!song.events || song.counts.events > song.capacity.events ||
      !dsEventStoreIndex(source, 1, 1, sourceKey) || !dsEventStoreIndex(destination, 1, 1, targetKey))
    return DS_STOCK_EDIT_INVALID;
  return dsStockCopyRecordRanges(song.events, song.counts.events, song.capacity.events, DS_STOCK_EVENT_BYTES,
                                 sourceKey, targetKey, DS_STOCK_SEGMENT_SLOTS, 0, 1);
}

static DsStockEditResult dsStockSongCopyChordPattern(DsStockSongRecords& song, byte source, byte destination) {
  uint32_t sourceKey, targetKey;
  if (!dsStockChordRecordsValid(song) || !dsChordStoreIndex(1, source, 1, 0, sourceKey) ||
      !dsChordStoreIndex(1, destination, 1, 0, targetKey)) return DS_STOCK_EDIT_INVALID;
  const uint16_t span = 14 * 16;
  return dsStockCopyRecordRanges(song.chords, song.counts.chords, song.capacity.chords, DS_STOCK_CHORD_BYTES,
                                 sourceKey, targetKey, span, 4 * span, 9);
}

static DsPanelResult dsStockEditPanelResult(DsStockEditResult result, DsPanelResult full) {
  switch (result) {
    case DS_STOCK_EDIT_CHANGED: return DS_PANEL_APPLIED;
    case DS_STOCK_EDIT_UNCHANGED: return DS_PANEL_IGNORED;
    case DS_STOCK_EDIT_FULL: return full;
    default: return DS_PANEL_INVALID;
  }
}

static DsPanelResult dsStockEventEditResult(DsStockEditResult result) {
  return dsStockEditPanelResult(result, DS_PANEL_EVENT_POOL_FULL);
}

static DsPanelResult dsStockSurfaceCopySegment(DsMode& mode, byte source, byte destination, byte pattern) {
  DsEngine& engine = *mode.engine;
  if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
  DsArranger candidate = engine.arranger;
  if (pattern && !dsArrangerTogglePattern(candidate, engine.chord.activePattern + 1, destination, pattern))
    return DS_PANEL_INVALID;
  DsStockEditResult result = dsStockSongCopySegment(*mode.stockRecords, source, destination);
  DsPanelResult feedback = dsStockEventEditResult(result);
  if (pattern && (feedback == DS_PANEL_APPLIED || feedback == DS_PANEL_IGNORED)) {
    engine.arranger = candidate;
    return DS_PANEL_APPLIED;
  }
  return feedback;
}

static DsPanelResult dsStockShiftSegments(DsMode& mode, byte segment, int8_t amount) {
  DsEngine& engine = *mode.engine;
  if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
  DsStockSongRecords& song = *mode.stockRecords;
  if (!song.events || song.counts.events > song.capacity.events ||
      dsArrangerShiftSource(0, segment, amount) == -2) return DS_PANEL_INVALID;

  DsArranger candidate = engine.arranger;
  byte destination[64];
  memset(destination, 0xff, sizeof(destination));
  for (byte i = 0; i < 64; ++i) {
    int16_t source = dsArrangerShiftSource(i, segment, amount);
    candidate.raw[i] = source < 0 ? 0 : engine.arranger.raw[source];
    if (source >= 0) destination[source] = i;
  }
  if (!dsArrangerRebuild(candidate, engine.chord.activePattern + 1)) return DS_PANEL_INVALID;

  // A shift preserves relative order. Compact away clipped events and
  // rekey every surviving group before publishing the new arrangement.
  const byte width = DS_STOCK_EVENT_BYTES;
  uint16_t retained = 0;
  for (uint16_t i = 0; i < song.counts.events; ++i) {
    byte* record = song.events + (uint32_t)i * width;
    uint16_t key = dsStockSongGet16(record);
    byte moved = destination[key / DS_STOCK_SEGMENT_SLOTS];
    if (moved == 255) continue;
    byte* output = song.events + (uint32_t)retained * width;
    memmove(output, record, width);
    dsStockSongPut16(output, moved * DS_STOCK_SEGMENT_SLOTS + key % DS_STOCK_SEGMENT_SLOTS);
    ++retained;
  }
  song.counts.events = retained;
  engine.arranger = candidate;
  return DS_PANEL_APPLIED;
}
