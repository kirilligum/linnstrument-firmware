/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static const byte DS_STOCK_EXTENTS = DS_STOCK_LIBRARY_SLOTS + 1;
static const byte DS_STOCK_NO_EXTENT = 255;
static const uint16_t DS_STOCK_DIRECTORY_BYTES = 2 * DUE_FLASH_PAGE_BYTES;
static const uint16_t DS_STOCK_DIRECTORY_CRC = DUE_FLASH_PAGE_BYTES - 4;
static const byte DS_STOCK_DIRECTORY_SLOTS = 12;
static const byte DS_STOCK_DIRECTORY_PREFS = DS_STOCK_DIRECTORY_SLOTS + 3 * DS_STOCK_LIBRARY_SLOTS;

static_assert(LINN_FLASH_WRITE_LIMIT % 16384u == 0, "DS flash starts at a lock boundary");
#ifndef LINN_FAKE_FLASH_SIZE
static_assert(IFLASH1_SIZE == 262144u && 16384u == IFLASH1_LOCK_REGION_SIZE, "DS flash geometry");
#endif

static uint32_t dsStockDirectoryOffset(byte directory) {
  return LINN_FLASH_WRITE_LIMIT + (uint32_t)directory * DS_STOCK_DIRECTORY_BYTES;
}

static uint32_t dsStockExtentOffset(const DsStockLibrary& library, byte extent) {
  return dsStockDirectoryOffset(2) + (uint32_t)extent * library.extentBytes;
}

static const byte* dsStockDirectoryPage(byte directory) {
  return dueFlashStorage.readAddress(dsStockDirectoryOffset(directory));
}

static boolean dsStockErased(const byte* bytes, uint16_t size) {
  for (uint16_t i = 0; i < size; ++i) if (bytes[i] != 0xff) return false;
  return true;
}

static DsStockLibraryPreferences dsStockLibraryDefaults() {
  return {DS_STOCK_STARTUP_BLANK, DS_STOCK_NO_EXTENT, 2, 3, 2, {6, 6, 6}, {7, 2, 5, 3}, {2, 2}};
}

static boolean dsStockLibraryPreferencesValid(const DsStockLibraryPreferences& prefs) {
  if (prefs.startup < DS_STOCK_STARTUP_BLANK || prefs.startup > DS_STOCK_STARTUP_TEMPLATE ||
      (prefs.lastSlot >= DS_STOCK_SONG_SLOTS && prefs.lastSlot != DS_STOCK_NO_EXTENT) ||
      prefs.syncViews < 1 || prefs.syncViews > 2 || prefs.preview < 1 || prefs.preview > 2 ||
      prefs.notifications < 1 || prefs.notifications > 4) return false;
  for (byte i = 0; i < 3; ++i) if (prefs.encoders[i] < 1 || prefs.encoders[i] > 8) return false;
  for (byte i = 0; i < 4; ++i) if (prefs.dashboards[i] < 1 || prefs.dashboards[i] > 7) return false;
  for (byte i = 0; i < 2; ++i) if (prefs.continueMode[i] < 1 || prefs.continueMode[i] > 2) return false;
  return true;
}

static uint32_t dsStockDirectoryCrc(const byte* header, const byte* masks) {
  return ~dsStoreCrc(dsStoreCrc(0xffffffffu, header, DS_STOCK_DIRECTORY_CRC), masks, DUE_FLASH_PAGE_BYTES);
}

static void dsStockEmptyDirectory(const DsStockLibrary& library, byte* page) {
  memset(page, 0xff, DUE_FLASH_PAGE_BYTES);
  memcpy(page, "LDSD", 4);
  dsStockSongPut16(page + 4, 1);
  dsStockSongPut16(page + 6, library.extentBytes);
  dsStorePut32(page + 8, 0);
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot)
    dsStockSongPut16(page + DS_STOCK_DIRECTORY_SLOTS + 3 * slot + 1, 0);
  const DsStockLibraryPreferences prefs = dsStockLibraryDefaults();
  memcpy(page + DS_STOCK_DIRECTORY_PREFS, &prefs, sizeof(prefs));
  const byte* masks = dsStockDirectoryPage(1) + DUE_FLASH_PAGE_BYTES;
  dsStorePut32(page + DS_STOCK_DIRECTORY_CRC, dsStockDirectoryCrc(page, masks));
}

// Before a song extent is written, directory 1 publishes the empty library.
// Retry initialization only when the stored bits match a partial empty header.
static bool dsStockInitialDirectoryInterrupted(const DsStockLibrary& library) {
  const byte* initial = dsStockDirectoryPage(1);
  if (!dsStockErased(dsStockDirectoryPage(0), DS_STOCK_DIRECTORY_BYTES) ||
      !dsStockErased(initial + DUE_FLASH_PAGE_BYTES, DUE_FLASH_PAGE_BYTES)) return false;
  byte empty[DUE_FLASH_PAGE_BYTES];
  dsStockEmptyDirectory(library, empty);
  for (uint16_t i = 0; i < DUE_FLASH_PAGE_BYTES; ++i) if ((initial[i] & empty[i]) != empty[i]) return false;
  return true;
}

static DsStockLibraryStatus dsStockDirectoryCheck(const DsStockLibrary& library, const byte* header) {
  const byte* masks = header + DUE_FLASH_PAGE_BYTES;
  if (memcmp(header, "LDSD", 4) ||
      dsStoreGet32(header + DS_STOCK_DIRECTORY_CRC) != dsStockDirectoryCrc(header, masks))
    return DS_STOCK_LIBRARY_INVALID;
  if (dsStockSongGet16(header + 4) != 1 || dsStockSongGet16(header + 6) != library.extentBytes)
    return DS_STOCK_LIBRARY_UNSUPPORTED;
  byte used = 0;
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    const byte* entry = header + DS_STOCK_DIRECTORY_SLOTS + 3 * slot;
    const byte extent = entry[0];
    const uint16_t length = dsStockSongGet16(entry + 1);
    if (extent == DS_STOCK_NO_EXTENT) {
      if (length) return DS_STOCK_LIBRARY_INVALID;
    }
    else {
      if (extent >= DS_STOCK_EXTENTS || (used & (1u << extent)) ||
          length < DS_STOCK_FIXED_BYTES || length > dsStockSongLength(library.capacity))
        return DS_STOCK_LIBRARY_INVALID;
      used |= 1u << extent;
    }
  }
  DsStockLibraryPreferences preferences;
  memcpy(&preferences, header + DS_STOCK_DIRECTORY_PREFS, sizeof(preferences));
  if (!dsStockLibraryPreferencesValid(preferences) ||
      (!dsStockErased(masks, DS_MASK_BANK_BYTES) && !dsMaskBankValidate(masks, DS_MASK_BANK_BYTES)))
    return DS_STOCK_LIBRARY_INVALID;
  return DS_STOCK_LIBRARY_READY;
}

DsStockLibraryStatus dsStockLibraryOpen(DsStockLibrary& library, const DsStockSongCounts& capacity) {
  library = {};
  library.status = DS_STOCK_LIBRARY_INVALID;
  library.directory = DS_STOCK_NO_EXTENT;
  if (!dsStockSongCountsValid(capacity, capacity)) return library.status;
  uint32_t bytes = dsStockSongLength(capacity);
  bytes = (bytes + DUE_FLASH_PAGE_BYTES - 1) / DUE_FLASH_PAGE_BYTES * DUE_FLASH_PAGE_BYTES;
  if (bytes > 0xffffu || DS_STOCK_EXTENTS * bytes + 2u * DS_STOCK_DIRECTORY_BYTES > LINN_DS_FLASH_BYTES)
    return library.status;
  library.capacity = capacity;
  library.extentBytes = bytes;
  uint32_t generation = 0;
  bool erased = true;
  for (byte i = 0; i < 2; ++i) {
    const byte* page = dsStockDirectoryPage(i);
    const DsStockLibraryStatus status = dsStockDirectoryCheck(library, page);
    if (status == DS_STOCK_LIBRARY_INVALID) {
      erased = erased && dsStockErased(page, DS_STOCK_DIRECTORY_BYTES);
      continue;
    }
    erased = false;
    uint32_t next = dsStoreGet32(page + 8);
    uint32_t distance = next - generation;
    if (library.directory == DS_STOCK_NO_EXTENT || (distance && distance < 0x80000000u)) {
      library.directory = i;
      library.status = status;
      generation = next;
    }
  }
  if (erased || (library.directory == DS_STOCK_NO_EXTENT && dsStockInitialDirectoryInterrupted(library)))
    library.status = DS_STOCK_LIBRARY_READY;
  return library.status;
}

bool dsStockLibrarySong(const DsStockLibrary& library, byte slot, DsMemorySource& out) {
  if (library.status != DS_STOCK_LIBRARY_READY || slot >= DS_STOCK_LIBRARY_SLOTS) return false;
  out = {};
  if (library.directory != DS_STOCK_NO_EXTENT) {
    const byte* entry = dsStockDirectoryPage(library.directory) + DS_STOCK_DIRECTORY_SLOTS + 3 * slot;
    if (entry[0] != DS_STOCK_NO_EXTENT) {
      out.bytes = dueFlashStorage.readAddress(dsStockExtentOffset(library, entry[0]));
      out.length = dsStockSongGet16(entry + 1);
    }
  }
  return true;
}

static byte dsStockLibrarySpare(const DsStockLibrary& library) {
  byte used = 0;
  if (library.directory != DS_STOCK_NO_EXTENT) {
    const byte* entries = dsStockDirectoryPage(library.directory) + DS_STOCK_DIRECTORY_SLOTS;
    for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
      byte extent = entries[3 * slot];
      if (extent != DS_STOCK_NO_EXTENT) used |= 1u << extent;
    }
  }
  byte extent = 0;
  while (used & (1u << extent)) ++extent;
  return extent;
}

bool dsStockLibraryGlobals(const DsStockLibrary& library, DsStockLibraryPreferences& prefs, DsMemorySource& masks) {
  if (library.status != DS_STOCK_LIBRARY_READY) return false;
  masks = {};
  if (library.directory == DS_STOCK_NO_EXTENT) {
    prefs = dsStockLibraryDefaults();
    return true;
  }
  const byte* directory = dsStockDirectoryPage(library.directory);
  memcpy(&prefs, directory + DS_STOCK_DIRECTORY_PREFS, sizeof(prefs));
  const byte* data = directory + DUE_FLASH_PAGE_BYTES;
  if (!dsStockErased(data, DS_MASK_BANK_BYTES)) masks = {data, DS_MASK_BANK_BYTES};
  return true;
}

static bool dsStockFileAvailable(const DsStockLibrary& library, const DsStockFile& file) {
  return library.status == DS_STOCK_LIBRARY_READY && !library.busy &&
    (file.status == DS_STOCK_FILE_IDLE || file.status >= DS_STOCK_FILE_DONE);
}

static bool dsStockCanAccess(const DsStockLibrary& library, const DsStockFile& file, DsEngine& engine) {
  return dsStockFileAvailable(library, file) && dsSongStateQuiescent(engine, false, true);
}

static void dsStockBeginAccess(DsStockLibrary& library, DsStockFile& file, DsStockFileStatus status) {
  file = {};
  file.library = &library;
  file.status = status;
  library.busy = true;
}

bool dsStockLibraryLoadBegin(DsStockLibrary& library, DsStockFile& file, byte slot, DsEngine& engine,
                             DsSongSettingsImage& image) {
  DsMemorySource current;
  if (!dsStockCanAccess(library, file, engine) || !dsStockLibrarySong(library, slot, current)) return false;
  if (!current.bytes) {
    file.status = DS_STOCK_FILE_EMPTY;
    return true;
  }
  dsStockBeginAccess(library, file, DS_STOCK_FILE_READ);
  dsStockSongBeginRead(file.reader, current.bytes, current.length, library.capacity, image);
  return true;
}

static void dsStockWriteBegin(DsStockLibrary& library, DsStockFile& file, byte slot, byte extent, uint16_t length) {
  const DsStockFileStatus status = library.directory == DS_STOCK_NO_EXTENT ? DS_STOCK_FILE_INITIALIZE :
    (length ? DS_STOCK_FILE_PROGRAM : DS_STOCK_FILE_MASKS);
  dsStockBeginAccess(library, file, status);
  file.slot = slot;
  file.extent = extent;
  file.length = length;
  memset(file.page, 0xff, sizeof(file.page));
}

bool dsStockLibraryDeleteBegin(DsStockLibrary& library, DsStockFile& file, byte slot, DsEngine& engine) {
  DsMemorySource current;
  if (!dsStockCanAccess(library, file, engine) || !dsStockLibrarySong(library, slot, current)) return false;
  if (!current.bytes) {
    file.status = DS_STOCK_FILE_DONE;
    return true;
  }
  dsStockWriteBegin(library, file, slot, DS_STOCK_NO_EXTENT, 0);
  return true;
}

// The stopped file owner keeps the encoded mask buffer readable and immutable
// until publication or cancellation. An empty source clears the global masks.
bool dsStockLibraryGlobalsBegin(DsStockLibrary& library, DsStockFile& file, const DsStockLibraryPreferences& prefs,
                                const DsMemorySource& masks, DsEngine& engine) {
  if (!dsStockCanAccess(library, file, engine) || !dsStockLibraryPreferencesValid(prefs) ||
      ((masks.bytes || masks.length) && !dsMaskBankValidate(masks.bytes, masks.length))) return false;
  dsStockWriteBegin(library, file, DS_STOCK_NO_EXTENT, DS_STOCK_NO_EXTENT, 0);
  file.preferences = prefs;
  file.replacementMasks = masks.bytes;
  return true;
}

static boolean dsStockSavePage(DsStockFile& file) {
  if (!dueFlashStorage.writeReservedPage(file.extentBase + file.written, file.page)) return false;
  file.written += DUE_FLASH_PAGE_BYTES;
  file.buffered = 0;
  memset(file.page, 0xff, sizeof(file.page));
  return true;
}

static boolean dsStockSaveChunk(void* raw, uint32_t offset, const byte* bytes, uint16_t size) {
  DsStockFile& file = *(DsStockFile*)raw;
  if (offset != (uint32_t)file.written + file.buffered || offset > file.length || size > file.length - offset)
    return false;
  uint16_t first = DUE_FLASH_PAGE_BYTES - file.buffered;
  if (first > size) first = size;
  memcpy(file.page + file.buffered, bytes, first);
  file.buffered += first;
  if (file.buffered == DUE_FLASH_PAGE_BYTES && !dsStockSavePage(file)) return false;
  if (first < size) {
    file.buffered = size - first;
    memcpy(file.page, bytes + first, file.buffered);
  }
  return true;
}

static bool dsStockReceiveBegin(DsStockLibrary& library, DsStockFile& file, byte slot, uint32_t length) {
  if (!dsStockFileAvailable(library, file) || slot >= DS_STOCK_LIBRARY_SLOTS ||
      length < DS_STOCK_FIXED_BYTES || length > dsStockSongLength(library.capacity)) return false;
  dsStockWriteBegin(library, file, slot, dsStockLibrarySpare(library), length);
  file.extentBase = dsStockExtentOffset(library, file.extent);
  file.status = DS_STOCK_FILE_RECEIVE;
  return true;
}

static bool dsStockLibraryCaptureBegin(DsStockLibrary& library, DsStockFile& file, byte slot, DsEngine& engine,
                             const DsStockSongRecords& records, DsSongSettingsImage& image,
                             DsSongSettingsScratch& scratch) {
  if (!dsStockCanAccess(library, file, engine) ||
      !dsStockSongCountsValid(records.counts, library.capacity) ||
      !dsStockSongCountsValid(records.counts, records.capacity) ||
      !dsSongSettingsEncodeBlocks(engine, image, scratch))
    return false;
  if (slot == DS_STOCK_NO_EXTENT) {
    dsStockBeginAccess(library, file, DS_STOCK_FILE_CHECK);
    dsStockSongBeginWrite(file.writer, NULL, NULL, records.counts, library.capacity);
    return true;
  }
  const byte extent = dsStockLibrarySpare(library);
  dsStockWriteBegin(library, file, slot, extent, dsStockSongLength(records.counts));
  file.extentBase = dsStockExtentOffset(library, file.extent);
  dsStockSongBeginWrite(file.writer, dsStockSaveChunk, &file, records.counts, library.capacity);
  return true;
}

bool dsStockLibrarySaveBegin(DsStockLibrary& library, DsStockFile& file, byte slot, DsEngine& engine,
                             const DsStockSongRecords& records, DsSongSettingsImage& image,
                             DsSongSettingsScratch& scratch) {
  return slot < DS_STOCK_LIBRARY_SLOTS && dsStockLibraryCaptureBegin(library, file, slot, engine, records, image, scratch);
}

static DsStockFileStatus dsStockFileFinish(DsStockFile& file, DsStockFileStatus status) {
  file.library->busy = false;
  return file.status = status;
}

bool dsStockFileCancel(DsStockFile& file) {
  if (file.status <= DS_STOCK_FILE_IDLE || file.status >= DS_STOCK_FILE_DONE ||
      file.status == DS_STOCK_FILE_APPLY) return false;
  dsStockFileFinish(file, DS_STOCK_FILE_CANCELLED);
  return true;
}

static void dsStockSaveHeader(DsStockFile& file, byte nextDirectory) {
  byte* page = file.page;
  memcpy(page, dsStockDirectoryPage(file.library->directory), DUE_FLASH_PAGE_BYTES);
  dsStorePut32(page + 8, dsStoreGet32(page + 8) + 1);
  if (file.slot == DS_STOCK_NO_EXTENT) {
    memcpy(page + DS_STOCK_DIRECTORY_PREFS, &file.preferences, sizeof(file.preferences));
  }
  else {
    byte* entry = page + DS_STOCK_DIRECTORY_SLOTS + 3 * file.slot;
    entry[0] = file.extent;
    dsStockSongPut16(entry + 1, file.length);
    byte& lastSlot = page[DS_STOCK_DIRECTORY_PREFS + 1];
    if (file.slot < DS_STOCK_SONG_SLOTS) {
      if (file.length) lastSlot = file.slot;
      else if (lastSlot == file.slot) lastSlot = DS_STOCK_NO_EXTENT;
    }
  }
  dsStorePut32(page + DS_STOCK_DIRECTORY_CRC,
    dsStockDirectoryCrc(page, dsStockDirectoryPage(nextDirectory) + DUE_FLASH_PAGE_BYTES));
}

static bool dsStockPublishDirectory(DsStockLibrary& library, byte directory, const byte* page) {
  dueFlashStorage.writeReservedPage(dsStockDirectoryOffset(directory), page);
  const byte* written = dsStockDirectoryPage(directory);
  if (memcmp(written, page, DUE_FLASH_PAGE_BYTES) || dsStockDirectoryCheck(library, written) != DS_STOCK_LIBRARY_READY)
    return false;
  library.directory = directory;
  return true;
}

static bool dsStockPublishEmptyDirectory(DsStockFile& file) {
  dsStockEmptyDirectory(*file.library, file.page);
  if (!dsStockPublishDirectory(*file.library, 1, file.page)) return false;
  memset(file.page, 0xff, sizeof(file.page));
  return true;
}

// The stopped caller keeps the engine, image, packed records and scratch
// exclusive for this operation. It publishes a recalled song after DONE.
DsStockFileStatus dsStockFileService(DsStockFile& file, DsEngine& engine, DsStockSongRecords& records,
                                    DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (file.status <= DS_STOCK_FILE_IDLE || file.status >= DS_STOCK_FILE_DONE) return file.status;
  DsStockLibrary& library = *file.library;
  byte next = library.directory == 0 ? 1 : 0;
  switch (file.status) {
    case DS_STOCK_FILE_INITIALIZE:
      if (!dsStockPublishEmptyDirectory(file)) return dsStockFileFinish(file, DS_STOCK_FILE_IO);
      file.status = file.length ? DS_STOCK_FILE_PROGRAM : DS_STOCK_FILE_MASKS;
      break;
    case DS_STOCK_FILE_PROGRAM:
    case DS_STOCK_FILE_CHECK: {
      const DsStockSongWriteStatus state = dsStockSongWriteService(file.writer, image, records.events, records.chords);
      if (state == DS_STOCK_WRITE_DONE) {
        if (file.status == DS_STOCK_FILE_CHECK) return dsStockFileFinish(file, DS_STOCK_FILE_DONE);
        file.status = DS_STOCK_FILE_FLUSH;
      }
      else if (state == DS_STOCK_WRITE_IO) return dsStockFileFinish(file, DS_STOCK_FILE_IO);
      else if (state != DS_STOCK_WRITE_PENDING) return dsStockFileFinish(file, DS_STOCK_FILE_INVALID);
      break;
    }
    case DS_STOCK_FILE_FLUSH:
      if (file.buffered && !dsStockSavePage(file)) return dsStockFileFinish(file, DS_STOCK_FILE_IO);
      dsStockSongBeginRead(file.reader, dueFlashStorage.readAddress(file.extentBase), file.length, library.capacity, image);
      file.status = DS_STOCK_FILE_VERIFY;
      break;
    case DS_STOCK_FILE_VERIFY:
    case DS_STOCK_FILE_READ: {
      const DsStockSongReadStatus state = dsStockSongReadService(file.reader, engine, scratch);
      if (state == DS_STOCK_READ_PENDING) break;
      if (state == DS_STOCK_READ_UNSUPPORTED) return dsStockFileFinish(file, DS_STOCK_FILE_UNSUPPORTED);
      if (state != DS_STOCK_READ_READY) return dsStockFileFinish(file, DS_STOCK_FILE_INVALID);
      if (file.status == DS_STOCK_FILE_VERIFY) file.status = DS_STOCK_FILE_MASKS;
      else if (dsStockSongApplyBegin(file.apply, engine, file.reader, records, scratch))
        file.status = DS_STOCK_FILE_APPLY;
      else return dsStockFileFinish(file, DS_STOCK_FILE_INVALID);
      break;
    }
    case DS_STOCK_FILE_APPLY: {
      const DsStockSongApplyStatus state = dsStockSongApplyService(file.apply, engine, file.reader, records, scratch);
      if (state == DS_STOCK_APPLY_DONE) return dsStockFileFinish(file, DS_STOCK_FILE_DONE);
      if (state == DS_STOCK_APPLY_INVALID) return dsStockFileFinish(file, DS_STOCK_FILE_APPLY_FAILED);
      break;
    }
    case DS_STOCK_FILE_MASKS: {
      if (library.directory == DS_STOCK_NO_EXTENT) {
        if (!dsStockPublishEmptyDirectory(file)) return dsStockFileFinish(file, DS_STOCK_FILE_IO);
        break;
      }
      const uint32_t address = dsStockDirectoryOffset(next) + DUE_FLASH_PAGE_BYTES;
      if (file.slot == DS_STOCK_NO_EXTENT) {
        memset(file.page, 0xff, sizeof(file.page));
        if (file.replacementMasks) memcpy(file.page, file.replacementMasks, DS_MASK_BANK_BYTES);
      }
      else memcpy(file.page, dsStockDirectoryPage(library.directory) + DUE_FLASH_PAGE_BYTES, sizeof(file.page));
      if (!dueFlashStorage.writeReservedPage(address, file.page) ||
          memcmp(dueFlashStorage.readAddress(address), file.page, sizeof(file.page)))
        return dsStockFileFinish(file, DS_STOCK_FILE_IO);
      file.status = DS_STOCK_FILE_PUBLISH;
      break;
    }
    case DS_STOCK_FILE_PUBLISH: {
      dsStockSaveHeader(file, next);
      if (!dsStockPublishDirectory(library, next, file.page))
        return dsStockFileFinish(file, DS_STOCK_FILE_IO);
      return dsStockFileFinish(file, DS_STOCK_FILE_DONE);
    }
    default:
      break;
  }
  return file.status;
}
