/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_STORE_H
#define LS_DS_STORE_H
#include <stdint.h>
#include <stddef.h>
#include "ls_ds_panel.h"

struct DsPanelScratch;
struct DsPanelDeferredSession;

bool dsStoreOverlaps(const void* first, size_t firstSize, const void* second, size_t secondSize);

// Successful writes are ordered and durable before the callback returns.
// A failed write may have written any prefix; retrying it must be safe.
// Callbacks must not invoke the engine, mode, or snapshot operations reentrantly.
typedef bool (*DsStoreRead)(void*, uint32_t, uint8_t*, uint16_t);
typedef bool (*DsStoreWrite)(void*, uint32_t, const uint8_t*, uint16_t);
struct DsStoreDevice {
  void* context;
  DsStoreRead read;
  DsStoreWrite write;
  uint32_t base;
  uint32_t size;
};


enum DsSnapshotStatus { DS_SNAPSHOT_IDLE, DS_SNAPSHOT_SCANNING, DS_SNAPSHOT_READY,
  DS_SNAPSHOT_EMPTY, DS_SNAPSHOT_CORRUPT, DS_SNAPSHOT_WRITING, DS_SNAPSHOT_DONE,
  DS_SNAPSHOT_VERIFYING, DS_SNAPSHOT_VERIFIED, DS_SNAPSHOT_COMMITTING, DS_SNAPSHOT_SELECTING };
enum DsSnapshotSelectResult { DS_SNAPSHOT_SELECT_INVALID, DS_SNAPSHOT_SELECT_PENDING,
  DS_SNAPSHOT_SELECT_IO_WAIT, DS_SNAPSHOT_SELECT_MISMATCH, DS_SNAPSHOT_SELECT_DONE };
struct DsSnapshot {
  DsStoreDevice device;
  DsStoreRead source;
  void* sourceContext;
  uint32_t bankSize, cursor, length, generation, crc, expectedCrc;
  uint32_t latestLength, latestGeneration, latestCrc;
  uint8_t buffer[64];
  uint8_t bank, latestBank, phase, pins, protectedBank;
  bool found, degraded;
  DsSnapshotStatus status;
};

enum DsSnapshotCopyStatus { DS_COPY_IDLE, DS_COPY_WRITING, DS_COPY_VERIFYING,
  DS_COPY_PUBLISHING, DS_COPY_CANCELLING, DS_COPY_DONE, DS_COPY_CANCELLED, DS_COPY_FAILED };
struct DsSnapshotCopy {
  DsSnapshot* source;
  DsSnapshot* destination;
  uint32_t generation, length, crc;
  uint8_t bank;
  bool pinned, commitAttempted, failed;
  DsSnapshotCopyStatus status;
};

// The event reader remains pinned and immutable while a song source is read.
enum DsCanonicalEventStatus { DS_CANONICAL_READY, DS_CANONICAL_WAIT,
  DS_CANONICAL_CORRUPT, DS_CANONICAL_INVALID };
struct DsCanonicalEventSource {
  DsEventReader read;
  void* context;
  DsCanonicalEventStatus status;
};
struct DsSnapshotSliceLease {
  DsSnapshot* snapshot;
  void* deviceContext;
  DsStoreRead deviceRead;
  uint32_t deviceBase, deviceSize, generation, crc, snapshotLength, offset, length;
  uint8_t bank;
  DsCanonicalEventStatus status;
  bool active, inUse;
};
struct DsChordSource {
  DsSnapshotSliceLease* lease;
  DsCanonicalEventStatus status;
};
const uint8_t DS_JOINED_SOURCE_MAX_PARTS = 12;
struct DsJoinedSourcePart {
  DsStoreRead read;
  void* context;
  uint32_t length;
};
struct DsJoinedSource {
  DsJoinedSourcePart parts[DS_JOINED_SOURCE_MAX_PARTS];
  uint32_t length;
  uint8_t count, failedPart; // 255 when no part failed.
};
struct DsMemorySource { const uint8_t* bytes; uint32_t length; };
enum DsSnapshotStreamStatus { DS_STREAM_IDLE, DS_STREAM_WRITING, DS_STREAM_VERIFYING,
  DS_STREAM_PUBLISHING, DS_STREAM_CANCELLING, DS_STREAM_DONE, DS_STREAM_CANCELLED, DS_STREAM_FAILED };
struct DsSnapshotStream {
  DsSnapshot* destination;
  void* sourceContext;
  bool failed, commitAttempted;
  DsSnapshotStreamStatus status;
};

// Receives a candidate into the unprotected snapshot bank. Publication here
// only makes the candidate readable; it does not change the authoritative root.
enum DsUploadStatus { DS_UPLOAD_IDLE, DS_UPLOAD_RECEIVING, DS_UPLOAD_VERIFYING,
  DS_UPLOAD_PUBLISHING, DS_UPLOAD_CANCELLING, DS_UPLOAD_DONE, DS_UPLOAD_CANCELLED, DS_UPLOAD_FAILED };
struct DsSnapshotUpload {
  DsSnapshot* destination;
  uint32_t cursor, length, expectedCrc;
  uint8_t chunk[64], count;
  bool pending, failed, commitAttempted;
  DsUploadStatus status;
};

enum DsNorHeaderStatus { DS_NOR_HEADER_EMPTY, DS_NOR_HEADER_UNCOMMITTED,
  DS_NOR_HEADER_COMMITTED, DS_NOR_HEADER_CORRUPT };
struct DsNorHeader {
  uint32_t generation, length, payloadCrc;
};
const uint8_t DS_NOR_HEADER_BYTES = 24;
enum DsNorScanStatus { DS_NOR_SCAN_IDLE, DS_NOR_SCAN_SCANNING, DS_NOR_SCAN_WRITING, DS_NOR_SCAN_READY,
  DS_NOR_SCAN_EMPTY, DS_NOR_SCAN_CORRUPT };
struct DsNorScan {
  DsStoreDevice device;
  uint32_t bankSize, cursor, crc;
  DsNorHeader candidate, latest;
  uint8_t buffer[64], bank, latestBank, phase, pins;
  bool found, degraded;
  DsNorScanStatus status;
};
struct DsNorReadLease {
  DsNorScan* scan;
  DsStoreDevice device;
  DsNorHeader header;
  uint32_t bankSize;
  uint8_t bank;
  DsCanonicalEventStatus status;
  bool active, inUse;
};

// A start callback may have issued the command even if it returns false.
// It must finish its SPI frame before returning. Poll reports whether the
// device is ready; false means an I/O error, not proof of readiness.
typedef bool (*DsNorEraseStart)(void*, uint32_t);
typedef bool (*DsNorProgramStart)(void*, uint32_t, const uint8_t*, uint8_t);
typedef bool (*DsNorPoll)(void*, bool&);
struct DsNorIo {
  void* context;
  DsStoreRead read;
  DsNorEraseStart eraseStart;
  DsNorProgramStart programStart;
  DsNorPoll poll;
};
const uint32_t DS_NOR_SONG_SLOT_BYTES = 1048576u;
const uint8_t DS_NOR_SONG_SLOT_COUNT = 16;
const uint32_t DS_NOR_LIBRARY_BYTES = DS_NOR_SONG_SLOT_BYTES * DS_NOR_SONG_SLOT_COUNT;
enum DsNorWriteStatus { DS_NOR_WRITE_IDLE, DS_NOR_WRITE_ERASING, DS_NOR_WRITE_WRITING,
  DS_NOR_WRITE_HEADER, DS_NOR_WRITE_VERIFYING, DS_NOR_WRITE_COMMITTING,
  DS_NOR_WRITE_CANCELLING, DS_NOR_WRITE_DONE, DS_NOR_WRITE_CANCELLED, DS_NOR_WRITE_FAILED };
struct DsNorWrite {
  DsNorScan* scan;
  DsNorIo io;
  DsStoreRead source;
  void* sourceContext;
  uint32_t length, expectedCrc, generation, cursor, sector, crc;
  uint8_t buffer[64], verify[64], bank, phase, count;
  bool commandPending, commitAttempted;
  DsNorWriteStatus status;
};
struct DsNorStageTask {
  DsSnapshotStream stream;
  DsNorReadLease* lease;
};
struct DsNorArchiveTask {
  DsNorWrite write;
  DsSnapshotSliceLease* lease;
  bool failed;
};

enum DsSlotSaveStatus { DS_SLOT_SAVE_IDLE, DS_SLOT_SAVE_SCANNING, DS_SLOT_SAVE_WRITING,
  DS_SLOT_SAVE_DONE, DS_SLOT_SAVE_CANCELLED, DS_SLOT_SAVE_FAILED };
struct DsSlotSaveTask {
  DsNorScan scan;
  DsNorArchiveTask archive;
  DsSnapshotSliceLease source;
  DsNorIo io;
  DsSlotSaveStatus status;
};

const uint32_t DS_EVENT_STORE_SLOTS = 64u * 16u * 15u;
const uint8_t DS_EVENT_STORE_RECORD_SIZE = 31;
const uint32_t DS_EVENT_STORE_BYTES = DS_EVENT_STORE_SLOTS * DS_EVENT_STORE_RECORD_SIZE;
const uint32_t DS_CHORD_STORE_SLOTS = 9u * 4u * 14u * 16u;
const uint8_t DS_CHORD_STORE_RECORD_SIZE = 4;
const uint32_t DS_CHORD_STORE_BYTES = DS_CHORD_STORE_SLOTS * DS_CHORD_STORE_RECORD_SIZE;
// Versioned global mask bank, excluding the enclosing snapshot checksum.
const uint16_t DS_MASK_BANK_BYTES = 4 + 9 * 8 * 3;
const uint16_t DS_LFO_CONFIG_BYTES = 4 + 4 * 24;
struct DsLfoConfigRecord {
  uint32_t phaseOffset;
  uint16_t rateMilliHz, syncDivision;
  uint8_t wave, resetPolicy;
  DsModRoute route;
  DsCcRoute cc;
};
struct DsLfoConfigBank { DsLfoConfigRecord records[4]; };
const uint16_t DS_PATTERN_BANK_BYTES = 4 + 64 + 4 + 3 * (128 + 4 + 24) + 64 + 1;
struct DsPatternBank {
  uint8_t chord[4][16], chordLengths[4];
  uint16_t sequence[3][4][16];
  uint8_t sequenceLengths[3][4];
  DsSeqTransforms transforms[3];
  uint8_t arranger[64];
  bool arrangerLoop;
};
// One provisional component of a song; runtime note and queue state is excluded.
const uint16_t DS_MIDI_HARMONIZER_CONFIG_BYTES = 20;
struct DsMidiHarmonizerSettings {
  DsHarmonizerConfig config;
  uint8_t voice, durationIndex, inputPort;
};
// Fixed-order upstream parameter subset. Pattern data and other blocks are separate.
const uint8_t DS_CORE_SETTINGS_COUNT = 82;
const uint16_t DS_CORE_SETTINGS_BYTES = 4 + 8 * DS_CORE_SETTINGS_COUNT;
struct DsCoreSettings { double values[DS_CORE_SETTINGS_COUNT]; };
const uint16_t DS_CV_SOURCE_CONFIG_BYTES = 16;
struct DsCvSourceSettings {
  int32_t center, amplitude;
  uint16_t duration;
  uint8_t source;
  bool enabled;
};
const uint16_t DS_GENERATOR_CONFIG_BYTES = 8;
struct DsGeneratorSettings {
  uint8_t chordAlgorithm, sequenceAlgorithm, previousThird, selectedTrack;
};
const uint16_t DS_NATIVE_SETTINGS_BYTES = 12;
struct DsNativeSettings {
  uint8_t chordPattern, dedupeIndex;
  bool arrangerEnabled;
  uint8_t sequencePattern[3], selectedTrack;
  uint8_t crowClockIndex;
  uint8_t crowOutputMode[4];
  bool midiClockOutput;
};
const uint16_t DS_VIRTUAL_CONFIG_BYTES = 4 + 4 * 85;
struct DsVirtualConfigRecord {
  double values[6];
  DsVirtualEnvelopeConfig envelope;
  uint32_t tuningMilliHz, portamentoMicros;
  int32_t minimum, maximum;
  uint8_t channel, control;
  bool enabled;
};
struct DsVirtualConfigBank { DsVirtualConfigRecord records[4]; };
struct DsSongEventLease;
struct DsSongSettingsImage {
  uint8_t pattern[DS_PATTERN_BANK_BYTES], masks[DS_MASK_BANK_BYTES], core[DS_CORE_SETTINGS_BYTES];
  uint8_t midi[DS_MIDI_HARMONIZER_CONFIG_BYTES], cv[DS_CV_SOURCE_CONFIG_BYTES];
  uint8_t generator[DS_GENERATOR_CONFIG_BYTES], lfo[DS_LFO_CONFIG_BYTES], virtualCv[DS_VIRTUAL_CONFIG_BYTES];
  uint8_t native[DS_NATIVE_SETTINGS_BYTES];
  const DsSongEventLease* eventLease;
  uint32_t eventGeneration, eventCrc, backingGeneration, backingCrc;
  uint8_t eventBank, backingBank;
  bool valid, inUse;
};
struct DsGenerationHarmonyScratch { DsNoteMapContext prepared, verified; };
union DsSongSettingsScratch {
  DsGenerationHarmonyScratch generationHarmony;
  DsPatternBank pattern;
  DsCoreSettings core;
  struct { DsLfoConfigBank lfo; DsVirtualConfigBank virtualCv; } modulation;
};
bool dsSongSettingsValid(DsEngine& engine, const DsSongSettingsImage& image, DsSongSettingsScratch& scratch);
enum DsMaskTransferStatus { DS_MASK_TRANSFER_IDLE, DS_MASK_TRANSFER_READING, DS_MASK_TRANSFER_WAITING,
  DS_MASK_TRANSFER_WRITING, DS_MASK_TRANSFER_VERIFYING, DS_MASK_TRANSFER_PUBLISHING,
  DS_MASK_TRANSFER_CANCELLING, DS_MASK_TRANSFER_DONE, DS_MASK_TRANSFER_CANCELLED, DS_MASK_TRANSFER_FAILED };
struct DsMaskBankTransfer {
  DsSnapshot* snapshot;
  DsEngine* engine;
  uint32_t generation, crc, expectedCrc;
  uint16_t cursor;
  uint8_t bank;
  uint8_t bytes[DS_MASK_BANK_BYTES];
  bool pinned, commitAttempted, loading;
  DsMaskTransferStatus status;
};
struct DsChordSnapshotReader {
  DsSnapshot* snapshot;
  uint32_t chordOffset;
};
enum DsChordLabelStatus { DS_CHORD_LABEL_DEFAULT, DS_CHORD_LABEL_CUSTOM, DS_CHORD_LABEL_BUSY,
  DS_CHORD_LABEL_CORRUPT, DS_CHORD_LABEL_INVALID, DS_CHORD_LABEL_TOO_SMALL };
struct DsEventSnapshotReader {
  DsSnapshot* snapshot;
  void* deviceContext;
  DsStoreRead deviceRead;
  uint32_t deviceBase, deviceSize, eventOffset, generation;
  uint8_t bank;
};

// A map may refer to each physical segment at most once; 255 represents a
// blank segment. The owner must persist the map and keep its backing snapshot
// immutable for the lifetime of every map that refers to it.
struct DsEventSegmentMap { uint8_t segment[64]; };
struct DsMappedEventReader {
  DsEventSnapshotReader backing;
  DsEventSegmentMap map;
};

const uint16_t DS_MAPPED_MANIFEST_BYTES = 160;
struct DsMappedManifest {
  uint32_t backingBase, backingSize, generation, length, crc, eventOffset;
  uint8_t bank;
  uint8_t arranger[64];
  DsEventSegmentMap map;
};

struct DsEventSnapshotPhase {
  DsEventSnapshotReader reader;
  DsSnapshot* snapshot;
  DsEventAsyncOps delegate;
  DsEngine* owner;
  uint32_t eventOffset;
};
struct DsMappedEventPhase {
  DsMappedEventReader reader;
  DsSnapshot* metadata;
  DsSnapshot* backing;
  DsMappedManifest* manifest;
  DsEventAsyncOps delegate;
  DsEngine* owner;
  bool publishBarrier;
};
struct DsSongEventLease {
  DsMappedEventReader reader;
  DsCanonicalEventSource source;
  DsSnapshot* metadata;
  void* deviceContext;
  DsStoreRead deviceRead;
  uint32_t deviceBase, deviceSize, generation, crc;
  uint8_t bank, arranger[64];
  bool active, inUse;
};
const uint16_t DS_SONG_SOURCE_HEADER_BYTES = 24;
const uint16_t DS_SONG_SETTINGS_BYTES = DS_PATTERN_BANK_BYTES + DS_MASK_BANK_BYTES +
  DS_CORE_SETTINGS_BYTES + DS_MIDI_HARMONIZER_CONFIG_BYTES + DS_CV_SOURCE_CONFIG_BYTES +
  DS_GENERATOR_CONFIG_BYTES + DS_LFO_CONFIG_BYTES + DS_VIRTUAL_CONFIG_BYTES + DS_NATIVE_SETTINGS_BYTES;
const uint32_t DS_SONG_SOURCE_BYTES = DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES +
  DS_CHORD_STORE_BYTES + DS_SONG_SETTINGS_BYTES;
const uint8_t DS_STOCK_HEADER_BYTES = 14;
const uint8_t DS_STOCK_EVENT_BYTES = 2 + DS_EVENT_STORE_RECORD_SIZE;
const uint8_t DS_STOCK_CHORD_BYTES = 2 + DS_CHORD_STORE_RECORD_SIZE;
const uint16_t DS_STOCK_FIXED_BYTES = DS_STOCK_HEADER_BYTES + DS_SONG_SETTINGS_BYTES + 4;
struct DsStockSongCounts { uint16_t events, chords; };
constexpr DsStockSongCounts DS_STOCK_PRODUCT_CAPACITY = {512, 256};
enum DsStockSongStatus { DS_STOCK_SONG_OK, DS_STOCK_SONG_UNSUPPORTED, DS_STOCK_SONG_INVALID };
struct DsStockSongCursor {
  uint32_t offset, crc;
  uint16_t sectionOffset;
  uint8_t section;
};
enum DsStockSongReadStatus { DS_STOCK_READ_IDLE, DS_STOCK_READ_PENDING, DS_STOCK_READ_READY,
  DS_STOCK_READ_INVALID, DS_STOCK_READ_UNSUPPORTED };
struct DsStockSongReader {
  const uint8_t* bytes;
  DsSongSettingsImage* image;
  uint32_t length;
  DsStockSongCursor cursor;
  DsStockSongCounts capacity, counts;
  uint16_t lastKey;
  DsStockSongReadStatus status;
};
enum DsStockSongWriteStatus { DS_STOCK_WRITE_IDLE, DS_STOCK_WRITE_PENDING, DS_STOCK_WRITE_DONE,
  DS_STOCK_WRITE_INVALID, DS_STOCK_WRITE_IO };
struct DsStockSongWriter {
  DsStoreWrite write;
  void* context;
  DsStockSongCounts counts;
  DsStockSongCursor cursor;
  DsStockSongWriteStatus status;
};
enum DsStockSongApplyStatus { DS_STOCK_APPLY_IDLE, DS_STOCK_APPLY_CORE, DS_STOCK_APPLY_PATTERNS,
  DS_STOCK_APPLY_AUX, DS_STOCK_APPLY_MODULATION, DS_STOCK_APPLY_RECORDS, DS_STOCK_APPLY_DONE, DS_STOCK_APPLY_INVALID };
struct DsStockSongApply {
  uint32_t recordOffset;
  DsStockSongApplyStatus status;
  uint8_t index;
};
struct DsStockRecordSpan {
  uint16_t key, index, count;
};

struct DsStockSongRecords {
  uint8_t* events;
  uint8_t* chords;
  DsStockSongCounts counts, capacity;
};
enum DsStockEditResult { DS_STOCK_EDIT_CHANGED, DS_STOCK_EDIT_UNCHANGED, DS_STOCK_EDIT_FULL, DS_STOCK_EDIT_INVALID };
const uint8_t DS_STOCK_SONG_SLOTS = 4;
const uint8_t DS_STOCK_TEMPLATE_SLOT = DS_STOCK_SONG_SLOTS;
const uint8_t DS_STOCK_LIBRARY_SLOTS = DS_STOCK_SONG_SLOTS + 1;
enum DsStockStartup { DS_STOCK_STARTUP_BLANK = 1, DS_STOCK_STARTUP_LAST, DS_STOCK_STARTUP_TEMPLATE };
enum DsStockLibraryStatus { DS_STOCK_LIBRARY_IDLE, DS_STOCK_LIBRARY_READY, DS_STOCK_LIBRARY_INVALID, DS_STOCK_LIBRARY_UNSUPPORTED };
struct DsStockLibraryPreferences {
  uint8_t startup, lastSlot, syncViews, notifications, preview;
  uint8_t encoders[3], dashboards[4], continueMode[2];
};
static_assert(sizeof(DsStockLibraryPreferences) == 14, "directory preference layout");
struct DsStockLibrary {
  DsStockSongCounts capacity;
  uint16_t extentBytes;
  uint8_t directory;
  DsStockLibraryStatus status;
  bool busy;
};
enum DsStockFileStatus { DS_STOCK_FILE_IDLE, DS_STOCK_FILE_READ, DS_STOCK_FILE_APPLY, DS_STOCK_FILE_INITIALIZE,
  DS_STOCK_FILE_PROGRAM, DS_STOCK_FILE_CHECK, DS_STOCK_FILE_RECEIVE, DS_STOCK_FILE_FLUSH, DS_STOCK_FILE_VERIFY, DS_STOCK_FILE_MASKS, DS_STOCK_FILE_PUBLISH,
  DS_STOCK_FILE_DONE, DS_STOCK_FILE_EMPTY, DS_STOCK_FILE_IO, DS_STOCK_FILE_INVALID, DS_STOCK_FILE_UNSUPPORTED,
  DS_STOCK_FILE_APPLY_FAILED, DS_STOCK_FILE_CANCELLED };
struct DsStockFile {
  DsStockLibrary* library;
  DsStockSongWriter writer;
  DsStockSongReader reader;
  DsStockSongApply apply;
  const uint8_t* replacementMasks;
  DsStockLibraryPreferences preferences;
  uint32_t extentBase;
  uint16_t length, buffered, written;
  uint8_t slot, extent;
  DsStockFileStatus status;
  uint8_t page[DUE_FLASH_PAGE_BYTES];
};
struct DsStockFileSurface {
  DsMode* mode;
  DsStockLibrary* library;
  DsStockFile file;
  union {
    DsSongSettingsImage image;
    double deferredValues[DS_PANEL_DEFERRED_SLOTS];
  };
  DsSongSettingsScratch scratch;
  uint32_t savedCrc;
  bool newSong;
  byte preferencePending;
};
static_assert(sizeof(double) * DS_PANEL_DEFERRED_SLOTS <= sizeof(DsSongSettingsImage),
              "deferred edits must fit in the stock File workspace");
static_assert(DS_SONG_SOURCE_BYTES == 510425u, "update the DST5 host format before changing song size");
static_assert(DS_SONG_SOURCE_BYTES <= DS_NOR_SONG_SLOT_BYTES / 2 - DS_NOR_HEADER_BYTES,
              "provisional full song exceeds a NOR slot bank");
// Provisional two-bank allocation, not an on-device format or a complete song schema.
const uint32_t DS_LAYOUT_EVENT_BYTES = 2u * (DS_EVENT_STORE_BYTES + 24u);
const uint32_t DS_LAYOUT_CHORD_BYTES = 2u * (DS_CHORD_STORE_BYTES + 24u);
const uint32_t DS_LAYOUT_MANIFEST_BYTES = 2u * (DS_MAPPED_MANIFEST_BYTES + 24u);
const uint32_t DS_LAYOUT_STAGING_BYTES = 2u * (DS_SONG_SOURCE_BYTES + 24u);
const uint16_t DS_ROOT_RECORD_BYTES = 128;
const uint32_t DS_LAYOUT_ROOT_BYTES = 2u * (DS_ROOT_RECORD_BYTES + 24u);
const uint32_t DS_LAYOUT_BYTES = DS_LAYOUT_EVENT_BYTES + DS_LAYOUT_CHORD_BYTES +
  DS_LAYOUT_MANIFEST_BYTES + DS_LAYOUT_STAGING_BYTES + DS_LAYOUT_ROOT_BYTES;
struct DsStorageLayout { DsStoreDevice events, chords, manifest, staging, root, panelScratch; };
struct DsRootReference { uint32_t base, size, generation, length, crc; uint8_t bank; };
struct DsRootRecord { DsRootReference references[4]; uint32_t requestLow, requestHigh, requestCrc; bool receiptHistorical; };
struct DsRootPublishTask {
  DsSnapshotStream stream;
  DsMemorySource source;
  DsRootRecord record;
  DsSnapshot* snapshots[4];
  DsStoreDevice devices[4];
  uint8_t bytes[DS_ROOT_RECORD_BYTES];
  bool active;
};
bool dsRootPublishBeginCarry(DsRootPublishTask& task, DsSnapshot& root,
                             DsSnapshot* const* snapshots, const DsRootRecord& previous);
bool dsRootPublishBeginReceipt(DsRootPublishTask& task, DsSnapshot& root,
                               DsSnapshot* const* snapshots, uint32_t low, uint32_t high);
enum DsRootRecoveryStatus { DS_ROOT_RECOVERY_IDLE, DS_ROOT_RECOVERY_READING,
  DS_ROOT_RECOVERY_SELECTING, DS_ROOT_RECOVERY_DONE, DS_ROOT_RECOVERY_CANCELLED, DS_ROOT_RECOVERY_FAILED };
struct DsRootRecoveryTask {
  DsSnapshotSliceLease lease;
  DsSnapshot* snapshots[4];
  DsRootRecord record;
  uint32_t crc;
  uint8_t bytes[DS_ROOT_RECORD_BYTES], cursor, index;
  bool selecting;
  DsRootRecoveryStatus status;
};
enum DsStorageBootStatus { DS_STORAGE_BOOT_IDLE, DS_STORAGE_BOOT_SCANNING, DS_STORAGE_BOOT_RECOVERING,
  DS_STORAGE_BOOT_READY, DS_STORAGE_BOOT_EMPTY, DS_STORAGE_BOOT_INCOMPLETE, DS_STORAGE_BOOT_FAILED,
  DS_STORAGE_BOOT_CANCELLED };
struct DsStorageBootTask {
  DsStorageLayout layout;
  void* panelScratchOwner;
  DsSnapshot stores[5];
  DsRootRecoveryTask recovery;
  uint8_t index;
  bool started, liveReserved, liveWriter;
  DsStorageBootStatus status;
};
enum DsBlankInitStatus { DS_BLANK_IDLE, DS_BLANK_EVENTS, DS_BLANK_CHORDS,
  DS_BLANK_MANIFEST, DS_BLANK_DONE, DS_BLANK_CANCELLED, DS_BLANK_FAILED };
struct DsBlankInitTask {
  DsStorageBootTask* boot;
  DsSnapshotStream stream;
  DsMemorySource manifestSource;
  uint8_t arranger[64], manifest[DS_MAPPED_MANIFEST_BYTES];
  uint32_t length;
  DsBlankInitStatus status;
  bool started, cancelling;
};
struct DsSongSource {
  DsJoinedSource joined;
  DsMemorySource memory[10];
  DsChordSource chordSource;
  DsSongSettingsImage* image;
  DsSongEventLease* events;
  DsSnapshotSliceLease* chords;
  uint8_t header[DS_SONG_SOURCE_HEADER_BYTES];
  DsCanonicalEventStatus status;
  bool active, consumer;
};
struct DsSongSaveTask {
  DsSnapshotStream stream;
  DsSongSource* source;
};
enum DsBlankFinishStatus { DS_BLANK_FINISH_IDLE, DS_BLANK_FINISH_SAVING,
  DS_BLANK_FINISH_ROOT, DS_BLANK_FINISH_DONE, DS_BLANK_FINISH_CANCELLED, DS_BLANK_FINISH_FAILED };
struct DsBlankCaptureJob {
  DsMappedManifest manifest;
  DsMappedEventPhase phase;
  DsSongEventLease events;
  DsSnapshotSliceLease chords;
  DsSongSource source;
  DsSongSaveTask save;
};
struct DsBlankFinishTask {
  DsStorageBootTask* boot;
  DsEngine* engine;
  union { DsBlankCaptureJob capture; DsRootPublishTask root; } job;
  DsSnapshot* candidates[4];
  DsBlankFinishStatus status;
  bool started, cancelling, live, liveRootAttempted, background;
};
enum DsStorageStartupStatus { DS_STARTUP_IDLE, DS_STARTUP_SCANNING, DS_STARTUP_PREPARING,
  DS_STARTUP_PUBLISHING, DS_STARTUP_RESCANNING, DS_STARTUP_READY, DS_STARTUP_EMPTY,
  DS_STARTUP_INCOMPLETE, DS_STARTUP_CANCELLED, DS_STARTUP_FAILED };
struct DsStorageStartupTask {
  DsStorageBootTask* boot;
  DsBlankInitTask* blank;
  DsBlankFinishTask* finish;
  DsEngine* engine;
  DsSongSettingsImage* image;
  DsSongSettingsScratch* scratch;
  DsStoreDevice device;
  DsStorageStartupStatus status;
  bool initializeBlank;
};
void dsStorageStartupInit(DsStorageStartupTask& task);
bool dsStorageStartupBegin(DsStorageStartupTask& task, DsStorageBootTask& boot,
    DsBlankInitTask& blank, DsBlankFinishTask& finish, DsEngine& engine,
    DsSongSettingsImage& image, DsSongSettingsScratch& scratch,
    const DsStoreDevice& device, bool initializeBlank);
enum DsSongInspectStatus { DS_INSPECT_IDLE, DS_INSPECT_HEADER, DS_INSPECT_EVENTS,
  DS_INSPECT_CHORDS, DS_INSPECT_SETTINGS, DS_INSPECT_VALIDATE, DS_INSPECT_DONE,
  DS_INSPECT_CANCELLED, DS_INSPECT_CORRUPT, DS_INSPECT_UNSUPPORTED };
struct DsSongInspectTask {
  DsSnapshotSliceLease* lease;
  DsEngine* engine;
  DsSongSettingsImage* image;
  DsSongSettingsScratch* scratch;
  DsSnapshot* proofSnapshot;
  uint32_t proofGeneration, proofCrc, proofImageCrc;
  uint8_t proofBank;
  uint32_t cursor, crc, eventCrc, chordCrc;
  uint16_t sectionCursor;
  uint8_t section, buffer[64];
  bool generatorAvailable, unsupported;
  DsSongInspectStatus status;
};
struct DsSongExtractTask {
  DsSnapshotStream stream;
  DsSongInspectTask* inspection;
  DsSnapshotSliceLease* lease;
  uint32_t offset, length, expectedCrc;
  bool active;
};
enum DsSongCoreApplyStatus { DS_CORE_APPLY_IDLE, DS_CORE_APPLY_RUNNING, DS_CORE_APPLY_DONE,
  DS_CORE_APPLY_CANCELLED, DS_CORE_APPLY_FAILED };
struct DsSongCoreApplyTask {
  DsSongInspectTask* inspection;
  DsEngine* engine;
  uint8_t cursor;
  DsSongCoreApplyStatus status;
};
enum DsSongApplyStatus { DS_SONG_APPLY_IDLE, DS_SONG_APPLY_CORE, DS_SONG_APPLY_PATTERN,
  DS_SONG_APPLY_AUX, DS_SONG_APPLY_MODULATION, DS_SONG_APPLY_DONE, DS_SONG_APPLY_CANCELLED, DS_SONG_APPLY_FAILED };
struct DsSongApplyTask {
  DsSongCoreApplyTask core;
  DsSongInspectTask* inspection;
  DsEngine* candidate;
  DsSongApplyStatus status;
};

enum DsBootLoadStatus { DS_BOOT_LOAD_IDLE, DS_BOOT_LOAD_INSPECT, DS_BOOT_LOAD_MANIFEST,
  DS_BOOT_LOAD_EVENTS, DS_BOOT_LOAD_APPLY, DS_BOOT_LOAD_DONE, DS_BOOT_LOAD_CANCELLED,
  DS_BOOT_LOAD_FAILED, DS_BOOT_LOAD_UNSUPPORTED };
struct DsBootLoadTask {
  DsStorageBootTask* boot;
  DsEngine* candidate;
  DsSongSettingsImage* image;
  DsSongSettingsScratch* scratch;
  DsSnapshotSliceLease stage, metadata;
  DsSongInspectTask inspection;
  DsSongApplyTask apply;
  DsMappedManifest manifest;
  DsMappedEventReader reader;
  DsCanonicalEventSource events;
  uint32_t cursor, crc;
  uint8_t buffer[64];
  DsBootLoadStatus status;
};

// The caller initializes the load member before installing the owner. The
// owner retains the manifest before switching members; old references expire.
union DsOwnerTaskWorkspace {
  DsBootLoadTask load;
  DsBlankFinishTask save;
};

// The owner activates scan only during recovery. Cancelling or resolving it
// invalidates all scan references and restores the image member.
struct DsOwnerGenerationScratch {
  alignas(uint64_t) uint8_t bytes[sizeof(DsSongSettingsImage)];
};
union DsOwnerImageWorkspace {
  DsSongSettingsImage image;
  DsStorageBootTask scan;
  DsOwnerGenerationScratch generation;
};

struct DsOwnerFreshWorkspace {
  DsStorageStartupTask startup;
  DsBlankInitTask blank;
};

enum DsModeOwnerStatus { DS_OWNER_IDLE, DS_OWNER_REQUESTED, DS_OWNER_CLEANUP, DS_OWNER_WAIT_OUTPUT,
  DS_OWNER_TAKEOVER, DS_OWNER_PREPARE, DS_OWNER_BOOTSTRAPPING, DS_OWNER_LOADING, DS_OWNER_ACTIVE, DS_OWNER_STOPPING,
  DS_OWNER_SAVING, DS_OWNER_SAVE_FAILED, DS_OWNER_RECOVERING, DS_OWNER_LEAVING,
  DS_OWNER_WAIT_EXIT, DS_OWNER_RESTORE_ENTRY, DS_OWNER_RESTORE_EXIT, DS_OWNER_RESCANNING, DS_OWNER_FAULTED, DS_OWNER_FAILED };
struct DsModeOwner {
  DsMode* mode;
  DsWorkspaceTransfer* transfer;
  DsStorageBootTask* boot;
  DsOwnerTaskWorkspace* tasks;
  DsBootLoadTask* load;
  DsBlankFinishTask* save;
  DsStorageBootTask* recoveryScan;
  DsOwnerImageWorkspace* imageWorkspace;
  DsOwnerImageWorkspace* generationImageBacking;
  DsSongSettingsScratch* generationScratchBacking;
  DsOwnerFreshWorkspace* fresh;
  DsSongSettingsImage* image;
  DsSongSettingsScratch* scratch;
  DsMappedEventPhase* phase;
  DsChordSnapshotReader* chords;
  DsPanelScratch* panelScratch;
  DsPanelDeferredSession* panelSession;
  DsPanelScratch* configuredPanelScratch;
  DsPanelDeferredSession* configuredPanelSession;
  DsMappedShift* configuredMappedShift;
  DsMappedEventEdit* configuredMappedEvent;
  DsMappedEventGrid* configuredEventGrid;
  DsMappedManifest manifest;
  uint16_t divisions[DS_LATTICE_PARTS], tempo, watchdog, maxBacklog;
  uint8_t swings[DS_LATTICE_PARTS], eventBudget;
  uint32_t seed;
  DsModeOwnerStatus status;
  bool installed, cancelRequested, failed, recoveryVerified, checkpoint, arenaEventEditor, arenaPanelScratch;
  bool backgroundSaving, backgroundFailed, rescanAfterCancel, generationScratchActive, generationScratchExecuting;
};

enum DsIntegrationStatus { DS_INTEGRATION_IDLE, DS_INTEGRATION_SCANNING,
  DS_INTEGRATION_READY, DS_INTEGRATION_INCOMPLETE, DS_INTEGRATION_FAILED };
struct DsIntegration {
  DsMode mode;
  DsWorkspaceTransfer transfer;
  DsStorageBootTask boot;
  DsOwnerTaskWorkspace tasks;
  DsOwnerImageWorkspace images;
  DsOwnerFreshWorkspace fresh;
  DsSongSettingsScratch scratch;
  DsMappedEventPhase phase;
  DsChordSnapshotReader chords;
  DsModeOwner owner;
  DsIntegrationStatus status;
};
bool dsIntegrationRunnerInstall(DsIntegration& integration);
bool dsIntegrationRunnerRemove(DsIntegration& integration);
bool dsIntegrationRunnerBlocksExternal();
bool dsIntegrationRunnerBlocksTouch();
bool dsIntegrationRunnerFaulted(const DsMode& mode);
bool dsIntegrationRunnerDiscardFault(DsMode& mode);
bool dsModeOwnerDiscardFault(DsModeOwner& owner);
void* dsModeOwnerBorrowGenerationScratch(DsModeOwner& owner);
bool dsModeOwnerReleaseGenerationScratch(DsModeOwner& owner, void* scratch);
DsModeOwner* dsIntegrationRunnerOwnerForMode(const DsMode& mode);
bool dsIntegrationRunnerGenerationScratchActive(const DsMode& mode);
bool dsModeOwnerGenerationScratchHeld(const DsModeOwner& owner, const void* scratch);
bool dsIntegrationRunnerAllows(const DsModeOwner& owner);
bool dsIntegrationRunnerOwnsOwner(const DsModeOwner& owner);
struct DsOrderedExit;
struct DsSurfaceOrderedOwner;
bool dsIntegrationRunnerBindOrderedExit(DsIntegration& integration, DsOrderedExit& task, DsSurfaceOrderedOwner& owner);
bool dsIntegrationRunnerUnbindOrderedExit(DsIntegration& integration);
bool dsIntegrationRunnerHasOrderedExit(const DsModeOwner& owner);
bool dsIntegrationRunnerRequestOrderedExit(DsModeOwner& owner);
bool dsIntegrationRunnerOrderedExitTransition(const DsIntegration& integration);
bool dsIntegrationRunnerServiceOrderedExitForFile(DsIntegration& integration, uint32_t now, uint16_t budget, bool outputDelivered, bool producersStopped);
bool dsIntegrationRunnerReattachOrderedAfterLoad(DsIntegration& integration);
void dsIntegrationRunnerQuarantineOrderedLoad(DsIntegration& integration);
void dsIntegrationRunnerService();
enum DsSlotDeleteStatus { DS_SLOT_DELETE_IDLE, DS_SLOT_DELETE_SCANNING, DS_SLOT_DELETE_WRITING,
  DS_SLOT_DELETE_DONE, DS_SLOT_DELETE_CANCELLED, DS_SLOT_DELETE_FAILED };
struct DsSlotDeleteTask {
  DsNorScan scan;
  DsNorWrite write;
  DsNorIo io;
  DsSlotDeleteStatus status;
};

enum DsSlotCheckpointStatus { DS_SLOT_CHECKPOINT_IDLE, DS_SLOT_CHECKPOINT_SAVING,
  DS_SLOT_CHECKPOINT_ARCHIVING, DS_SLOT_CHECKPOINT_DONE, DS_SLOT_CHECKPOINT_CANCELLED,
  DS_SLOT_CHECKPOINT_FAILED };
struct DsOrderedCheckpoint;
struct DsSlotCheckpointTask {
  DsOrderedCheckpoint* orderedCheckpoint;
  DsSlotSaveTask save;
  DsIntegration* integration;
  DsStoreDevice device;
  DsNorIo io;
  uint8_t slot;
  bool cancelRequested;
  DsSlotCheckpointStatus status;
};

enum DsSongExportStatus { DS_SONG_EXPORT_IDLE, DS_SONG_EXPORT_READING,
  DS_SONG_EXPORT_CHUNK, DS_SONG_EXPORT_DONE, DS_SONG_EXPORT_CORRUPT };
struct DsSongExport {
  DsSnapshotSliceLease lease;
  DsIntegration* integration;
  uint32_t cursor, crc;
  uint8_t chunk[64], count;
  DsSongExportStatus status;
};

enum DsSongUploadStatus { DS_SONG_UPLOAD_IDLE, DS_SONG_UPLOAD_RECEIVING, DS_SONG_UPLOAD_STAGED,
  DS_SONG_UPLOAD_DISCARDING, DS_SONG_UPLOAD_RECOVERING, DS_SONG_UPLOAD_DISCARDED,
  DS_SONG_UPLOAD_FAILED, DS_SONG_UPLOAD_RECOVERY_FAILED, DS_SONG_UPLOAD_APPLYING, DS_SONG_UPLOAD_COMMITTED };
struct DsSongUpload {
  DsIntegration* integration;
  DsSnapshotUpload upload;
  DsRootRecoveryTask recovery;
  uint32_t requestLow, requestHigh;
  bool failed;
  DsSongUploadStatus status;
};
void dsSongUploadInit(DsSongUpload& task);

enum DsSlotLoadStatus { DS_SLOT_LOAD_IDLE, DS_SLOT_LOAD_SCANNING, DS_SLOT_LOAD_STAGING,
  DS_SLOT_LOAD_RECOVERING, DS_SLOT_LOAD_STAGED, DS_SLOT_LOAD_CANCELLED,
  DS_SLOT_LOAD_FAILED, DS_SLOT_LOAD_RECOVERY_FAILED };
struct DsSlotLoadTask {
  DsNorScan scan;
  DsNorReadLease source;
  DsSongUpload* upload;
  DsIntegration* integration;
  uint8_t chunk[64];
  DsSlotLoadStatus status;
  bool failed;
};

// Inactive candidate song transaction. The owner retains exclusive access to
// all objects and regions and discards the candidate on failure or cancellation.
enum DsSongTransactionStatus { DS_SONG_TX_IDLE, DS_SONG_TX_EVENTS, DS_SONG_TX_CHORDS,
  DS_SONG_TX_MANIFEST, DS_SONG_TX_APPLY, DS_SONG_TX_ROOT, DS_SONG_TX_DONE,
  DS_SONG_TX_CANCELLED, DS_SONG_TX_FAILED, DS_SONG_TX_RECOVERING, DS_SONG_TX_RECOVERED,
  DS_SONG_TX_RECOVERY_FAILED };
struct DsSongTransaction {
  DsSongInspectTask* inspection;
  DsEngine* candidate;
  DsSnapshot* stores[5];
  union {
    DsSongExtractTask extract;
    DsSnapshotStream manifestStream;
    DsSongApplyTask apply;
    DsRootPublishTask root;
    DsRootRecoveryTask recovery;
  } job;
  DsMemorySource manifestSource;
  uint32_t requestLow, requestHigh;
  uint8_t manifest[DS_MAPPED_MANIFEST_BYTES];
  DsSongTransactionStatus status;
  bool started, cancelling;
};

enum DsSongRestoreStatus { DS_SONG_RESTORE_IDLE, DS_SONG_RESTORE_INSPECTING, DS_SONG_RESTORE_TRANSACTION,
  DS_SONG_RESTORE_VERIFYING, DS_SONG_RESTORE_ROLLING_BACK, DS_SONG_RESTORE_DONE,
  DS_SONG_RESTORE_REJECTED, DS_SONG_RESTORE_CANCELLED, DS_SONG_RESTORE_FAILED,
  DS_SONG_RESTORE_RECOVERY_FAILED };
struct DsSongRestoreTask {
  DsSongUpload* upload;
  DsEngine* candidate;
  DsSnapshotSliceLease lease;
  DsSongInspectTask inspection;
  DsSongTransaction transaction;
  DsSongRestoreStatus status;
  bool cancelled, rejected, transactionRollback;
};
void dsSongRestoreInit(DsSongRestoreTask& task);

enum DsSongHandoffStatus { DS_SONG_HANDOFF_IDLE, DS_SONG_HANDOFF_CLEANUP, DS_SONG_HANDOFF_WAIT_OUTPUT,
  DS_SONG_HANDOFF_TAKEOVER, DS_SONG_HANDOFF_RESTORE, DS_SONG_HANDOFF_RELEASE,
  DS_SONG_HANDOFF_DISCARD, DS_SONG_HANDOFF_DONE, DS_SONG_HANDOFF_CANCELLED,
  DS_SONG_HANDOFF_FAILED, DS_SONG_HANDOFF_RECOVERY_FAILED };
struct DsSongHandoff {
  DsSongUpload* upload;
  DsSongRestoreTask restore;
  DsSongHandoffStatus status;
  bool cancelRequested, cancelAttempted, failed;
};
void dsSongHandoffInit(DsSongHandoff& task);

enum DsSlotWorkflowStatus { DS_SLOT_WORKFLOW_IDLE, DS_SLOT_WORKFLOW_LEAVING,
  DS_SLOT_WORKFLOW_STAGING, DS_SLOT_WORKFLOW_HANDOFF, DS_SLOT_WORKFLOW_RETURNING,
  DS_SLOT_WORKFLOW_DONE, DS_SLOT_WORKFLOW_CANCELLED, DS_SLOT_WORKFLOW_FAILED,
  DS_SLOT_WORKFLOW_RECOVERY_FAILED };
struct DsSlotWorkflow {
  DsIntegration* integration;
  DsSlotLoadTask* load;
  DsSongUpload* upload;
  DsSongHandoff* handoff;
  DsStoreDevice device;
  uint8_t slot;
  DsSlotWorkflowStatus status, result;
  bool cancelRequested, entryRequested;
};

enum DsFileStorageStatus { DS_FILE_STORAGE_IDLE, DS_FILE_STORAGE_PENDING, DS_FILE_STORAGE_SAVING,
  DS_FILE_STORAGE_LOADING, DS_FILE_STORAGE_DELETING, DS_FILE_STORAGE_DONE,
  DS_FILE_STORAGE_CANCELLED, DS_FILE_STORAGE_FAILED, DS_FILE_STORAGE_RECOVERY_FAILED };
struct DsSurfaceOrderedOwner;
struct DsFileStorage {
  DsOrderedCheckpoint* orderedCheckpoint;
  DsSurfaceOrderedOwner* orderedOwner;
  bool orderedFault, orderedBankCleared;
  DsIntegration* integration;
  DsSlotCheckpointTask* save;
  DsSlotDeleteTask* remove;
  DsSlotLoadTask* load;
  DsSongUpload* upload;
  DsSongHandoff* handoff;
  DsSlotWorkflow* workflow;
  DsStoreDevice device;
  DsNorIo io;
  DsFileStorageStatus status;
  uint8_t action, slot;
  bool installed, servicing;
};
bool dsFileRunnerInstall(DsFileStorage& task);
bool dsFileRunnerRemove(DsFileStorage& task);
bool dsFileRunnerOwnsStorage(const DsFileStorage& task);
bool dsFileRunnerServicesOrdered(const DsSurfaceOrderedOwner& owner);
bool dsFileRunnerCanStart(const DsFileStorage& task);
bool dsFileRunnerBlocksExternal();
bool dsFileRunnerLocksRoute();
bool dsFileRunnerBlocksOrdinaryInput();
bool dsFileRunnerHasPending();
void dsFileRunnerService();

enum DsEventEditStatus : uint8_t { DS_EVENT_EDIT_IDLE, DS_EVENT_EDIT_COPYING, DS_EVENT_EDIT_VERIFYING,
  DS_EVENT_EDIT_WAITING, DS_EVENT_EDIT_CANCELLING, DS_EVENT_EDIT_DONE,
  DS_EVENT_EDIT_CANCELLED, DS_EVENT_EDIT_FAILED };
struct DsEventEdit {
  DsSnapshot* snapshot;
  uint32_t patchOffset, patchLength, copyOffset;
  uint32_t arrangerOffset, eventOffset;
  uint32_t chordOffset, chordPatternOffset;
  uint8_t patch[DS_EVENT_STORE_RECORD_SIZE];
  uint8_t batchMask[30];
  uint8_t mode;
  uint8_t shiftPosition;
  uint8_t chordPattern, chordLength, chordRotation;
  int8_t shiftAmount;
  bool publishOwned, batchClear;
  DsEventEditStatus status;
};

enum DsMappedEventEditStatus : uint8_t { DS_MAPPED_EVENT_IDLE, DS_MAPPED_EVENT_CHECKING, DS_MAPPED_EVENT_BACKING,
  DS_MAPPED_EVENT_METADATA_WRITE, DS_MAPPED_EVENT_METADATA_VERIFY, DS_MAPPED_EVENT_BARRIER,
  DS_MAPPED_EVENT_BACKING_COMMIT, DS_MAPPED_EVENT_METADATA_COMMIT, DS_MAPPED_EVENT_CANCELLING,
  DS_MAPPED_EVENT_DONE, DS_MAPPED_EVENT_CANCELLED, DS_MAPPED_EVENT_FAILED };
struct DsMappedEventEdit {
  DsMappedEventPhase* phase;
  DsEngine* engine;
  DsEventEdit backingEdit;
  DsMappedManifest original, candidate;
  DsEventRecord record;
  uint8_t bytes[DS_MAPPED_MANIFEST_BYTES];
  uint8_t batchMask[30];
  uint16_t cursor;
  uint8_t physical, step, lane, sourcePhysical, logicalSegment, copyPattern;
  bool present, clearSegment, copySegment, batch, metadataStarted, failed;
  DsMappedEventEditStatus status;
};
bool dsMappedEventEditBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                            uint8_t segment, uint8_t step, uint8_t lane, const DsEventRecord* event);
bool dsMappedEventSegmentCopyBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                                   uint8_t source, uint8_t destination, uint8_t pattern = 0);
bool dsMappedEventBatchBegin(DsMappedEventEdit& task, DsMappedEventPhase& phase, DsEngine& engine,
                             uint8_t segment, const uint8_t* mask, const DsEventRecord* event);
bool dsMappedEventEditCancel(DsMappedEventEdit& task);
DsMappedEventEditStatus dsMappedEventEditService(DsMappedEventEdit& task);

enum DsMappedEditorStatus : uint8_t { DS_MAPPED_EDITOR_IDLE, DS_MAPPED_EDITOR_LOADING, DS_MAPPED_EDITOR_CLEAN,
  DS_MAPPED_EDITOR_DIRTY, DS_MAPPED_EDITOR_SAVING, DS_MAPPED_EDITOR_CONFLICT, DS_MAPPED_EDITOR_FAILED };
struct DsMappedEventEditor {
  DsMode* mode;
  DsSnapshot* metadata;
  DsMappedEventReader reader;
  DsEventRecord saved, draft;
  uint32_t generation, crc;
  uint8_t bank, segment, step, lane;
  bool savedPresent, draftPresent, metadataPinned;
  DsMappedEditorStatus status;
};

enum DsEventDraftKind { DS_EVENT_DRAFT_UNAVAILABLE, DS_EVENT_DRAFT_NUMBER, DS_EVENT_DRAFT_OPTION,
  DS_EVENT_DRAFT_TRIGGER, DS_EVENT_DRAFT_ACTION };
struct DsEventDraftSpec {
  DsEventDraftKind kind;
  int16_t minimum, maximum;
  bool fractional;
};

enum DsMappedEventGridStatus { DS_MAPPED_GRID_IDLE, DS_MAPPED_GRID_SCANNING, DS_MAPPED_GRID_READY, DS_MAPPED_GRID_FAILED };
enum DsEventQuickState : uint8_t { DS_EVENT_QUICK_OFF, DS_EVENT_QUICK_MENU, DS_EVENT_QUICK_WAIT,
  DS_EVENT_QUICK_RUNNING, DS_EVENT_QUICK_FAILED };
enum DsEventViewField { DS_EVENT_FIELD_CATEGORY, DS_EVENT_FIELD_SUBCATEGORY, DS_EVENT_FIELD_TARGET,
  DS_EVENT_FIELD_OPERATION, DS_EVENT_FIELD_VALUE,
  DS_EVENT_FIELD_LIMIT, DS_EVENT_FIELD_MINIMUM, DS_EVENT_FIELD_MAXIMUM, DS_EVENT_FIELD_PROBABILITY,
  DS_EVENT_FIELD_COUNT };
struct DsMappedEventGrid {
  DsMode* mode;
  DsSnapshot* metadata;
  DsMappedEventReader reader;
  uint16_t slots[16], candidate[16];
  uint32_t generation, crc;
  uint8_t bank, segment, cursor;
  uint8_t stepOffset, previousPage;
  uint8_t field;
  uint16_t selectedTarget;
  uint8_t copySlots[128], copyHead, copyCount, copyHeld;
  DsEventRecord copyRecord;
  bool copyReady, copyPresent, copyRunning, copyFailed;
  bool metadataPinned, active, closeAfterSave, fieldReady;
  bool quickClear, quickCancel;
  DsEventQuickState quickState;
  DsMappedEventEditor editor;
  DsMappedEventGridStatus status;
};

struct DsEventGroup { uint16_t first, last; uint8_t category, subcategory; };

enum DsLiveShiftStatus { DS_LIVE_SHIFT_IDLE, DS_LIVE_SHIFT_RUNNING, DS_LIVE_SHIFT_CANCELLING,
  DS_LIVE_SHIFT_CONFLICT_CANCELLING, DS_LIVE_SHIFT_DONE, DS_LIVE_SHIFT_CANCELLED,
  DS_LIVE_SHIFT_CONFLICT, DS_LIVE_SHIFT_FAILED };
enum DsMappedShiftStatus : uint8_t { DS_MAPPED_SHIFT_IDLE, DS_MAPPED_SHIFT_CHECKING, DS_MAPPED_SHIFT_WRITING,
  DS_MAPPED_SHIFT_VERIFYING, DS_MAPPED_SHIFT_WAITING, DS_MAPPED_SHIFT_CANCELLING,
  DS_MAPPED_SHIFT_CONFLICT_CANCELLING, DS_MAPPED_SHIFT_DONE, DS_MAPPED_SHIFT_CANCELLED,
  DS_MAPPED_SHIFT_CONFLICT, DS_MAPPED_SHIFT_FAILED };
struct DsMappedShift {
  DsSnapshot* metadata;
  DsEngine* engine;
  DsMappedManifest* current;
  DsEventSnapshotReader backing;
  DsMappedManifest original, candidate;
  uint8_t bytes[DS_MAPPED_MANIFEST_BYTES];
  uint16_t cursor;
  uint8_t position;
  uint8_t pattern;
  bool shiftOperation;
  DsMappedShiftStatus status;
};
struct DsLiveArrangerShift {
  DsEventEdit edit;
  DsEngine* engine;
  uint8_t expected[64], shifted[64];
  DsLiveShiftStatus status;
};
enum DsLiveChordStatus { DS_LIVE_CHORD_IDLE, DS_LIVE_CHORD_RUNNING, DS_LIVE_CHORD_CANCELLING,
  DS_LIVE_CHORD_CONFLICT_CANCELLING, DS_LIVE_CHORD_DONE, DS_LIVE_CHORD_CANCELLED,
  DS_LIVE_CHORD_CONFLICT, DS_LIVE_CHORD_FAILED };
struct DsLiveChordRotation {
  DsEventEdit edit;
  DsEngine* engine;
  uint8_t expected[16], rotated[16];
  uint8_t pattern, patternLength;
  bool customEdit;
  DsLiveChordStatus status;
};
enum DsChordEditorStatus : uint8_t { DS_CHORD_EDITOR_IDLE, DS_CHORD_EDITOR_LOADING, DS_CHORD_EDITOR_READY,
  DS_CHORD_EDITOR_SAVING, DS_CHORD_EDITOR_CONFLICT, DS_CHORD_EDITOR_FAILED };
struct DsChordEditor {
  DsLiveChordRotation task;
  DsChordSnapshotReader reader;
  DsCustomChordLookup originalLookup;
  void* originalLookupContext;
  uint32_t generation, crc, savedMask, draftMask, auditionMask, propagationMask;
  int16_t quickDeltas[8];
  uint8_t bank, scale, pattern, degree, step, savedTag, draftTag;
  uint8_t quickColumn, quickRow, quickCount, propagationTag, propagationScale, quickScales[8];
  bool auditionPending, quick, quickLoaded, quickReleased, quickPropagating, quickPreloadPending, quickPreloadApplied;
  DsChordEditorStatus status;
};
#endif
