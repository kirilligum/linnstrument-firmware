/*
Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/
// Settings defaults and flash storage; the migrations are in test_upgrade.cpp.

TEST(factory_custom_led_patterns_match_the_original_bytes_on_both_models) {
  const uint32_t markerCrc = 0x79cccd50;
  const uint32_t colorCrc = 0x05096b5e;
  for (byte model : {128, 200}) {
    linn::reset(model);
    CHECK_EQ(~dsStoreCrc(0xffffffffu, Device.customLeds[0], LED_LAYER_SIZE), markerCrc);
    CHECK_EQ(~dsStoreCrc(0xffffffffu, Device.customLeds[1], LED_LAYER_SIZE), colorCrc);
    for (byte value : Device.customLeds[2]) CHECK_EQ(value, 0);
  }
}

// TEST-004
TEST(ds_stock_flash_reserved_page_ranges_and_torn_write) {
  linn::reset();
  dueFlashStorage.erase();
  const uint32_t first = LINN_FLASH_WRITE_LIMIT;
  const uint32_t last = LINN_FAKE_FLASH_SIZE - 256;
  CHECK(dueFlashStorage.write(first - 1, 0x7b));
  byte data[256];
  memset(data, 0xa1, sizeof(data));
  CHECK(!dueFlashStorage.writeReservedPage(first - 256, data));
  CHECK(!dueFlashStorage.writeReservedPage(first + 4, data));
  CHECK(!dueFlashStorage.writeReservedPage(LINN_FAKE_FLASH_SIZE, data));
  CHECK(!dueFlashStorage.writeReservedPage(0xffffff00u, data));
  CHECK(!dueFlashStorage.writeReservedPage(first, NULL));
  CHECK_EQ(dueFlashStorage.read(first), 0xff);
  CHECK(dueFlashStorage.writeReservedPage(first, data));
  CHECK(dueFlashStorage.writeReservedPage(last, data));
  CHECK_EQ(dueFlashStorage.read(first - 1), 0x7b);
  CHECK_EQ(memcmp(dueFlashStorage.readAddress(first), data, sizeof(data)), 0);
  CHECK_EQ(memcmp(dueFlashStorage.readAddress(last), data, sizeof(data)), 0);
  CHECK(!dueFlashStorage.write(first, 0x42));
  memset(data, 0xb2, sizeof(data));
  dueFlashStorage.failWriteAfter(0, 7);
  CHECK(!dueFlashStorage.writeReservedPage(first, data));
  CHECK_EQ(memcmp(dueFlashStorage.readAddress(first), data, 7), 0);
  CHECK_EQ(dueFlashStorage.read(first + 7), 0xff);
  CHECK_EQ(dueFlashStorage.read(first - 1), 0x7b);
  CHECK_EQ(dueFlashStorage.read(last), 0xa1);
}

static DsStockFileStatus dsStockTestFinish(DsStockFile& save, DsEngine& engine, DsStockSongRecords& records,
                                           DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  for (uint16_t step = 0; step < 4096 && save.status < DS_STOCK_FILE_DONE; ++step)
    dsStockFileService(save, engine, records, image, scratch);
  return save.status;
}

static DsStockFileStatus dsStockTestSave(DsStockLibrary& library, DsStockFile& save, byte slot,
                                         DsEngine& engine, DsStockSongRecords& records,
                                         DsSongSettingsImage& image, DsSongSettingsScratch& scratch) {
  if (!dsStockLibrarySaveBegin(library, save, slot, engine, records, image, scratch))
    return DS_STOCK_FILE_INVALID;
  return dsStockTestFinish(save, engine, records, image, scratch);
}

static void dsStockTestFileEngine(DsEngine& engine, DsTestRandom& random, DsVirtualCvBank& virtualBank,
                                   DsGeneratorSong& generated, DsGeneratorEvent& generator) {
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  CHECK(dsVirtualCvBankInit(virtualBank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualBank));
  generated.chordAlgorithm = generated.sequenceAlgorithm = 1;
  generator.bound = true;
  generator.song = &generated;
  engine.generator = &generator;
}

TEST(ds_stock_flash_five_objects_survive_torn_replacement) {
  linn::reset();
  dueFlashStorage.erase();
  const uint32_t protectedSize = LINN_FLASH_WRITE_LIMIT;
  for (uint32_t i = 0; i < protectedSize; ++i) dueFlashStorage.storage[i] = (byte)(i ^ (i >> 8));
  std::vector<byte> protectedBefore(dueFlashStorage.storage, dueFlashStorage.storage + protectedSize);
  DsEngine engine;
  DsTestRandom random = {};
  DsVirtualCvBank virtualBank;
  DsGeneratorSong generated = {};
  DsGeneratorEvent generator = {};
  dsStockTestFileEngine(engine, random, virtualBank, generated, generator);
  DsStockSongCounts capacity = {256, 64};
  byte event[DS_STOCK_EVENT_BYTES], chord[DS_STOCK_CHORD_BYTES];
  DsStockSongRecords records = {event, chord, {}, {1, 1}};
  DsEventRecord value = {};
  value.target = DS_TARGET_TONIC;
  value.operation = DS_PARAM_SET;
  value.order = 2;
  value.probability = 100;
  CHECK_EQ(dsStockSongEditChord(records, 9, 3, 14, 15, 1, 0), DS_STOCK_EDIT_CHANGED);
  DsStockLibrary library = {};
  DsStockFile save = {};
  DsSongSettingsImage image = {};
  DsSongSettingsScratch scratch;
  const int writes = (2042 + 255) / 256 + 2;
  value.value = 1;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
  for (int fault = 0; fault <= writes; ++fault) {
    dueFlashStorage.erase();
    memcpy(dueFlashStorage.storage, protectedBefore.data(), protectedSize);
    CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
    dueFlashStorage.failWriteAfter(fault, 13);
    CHECK_EQ(dsStockTestSave(library, save, 0, engine, records, image, scratch), DS_STOCK_FILE_IO);
    DsStockLibrary firstReboot = {};
    CHECK_EQ(dsStockLibraryOpen(firstReboot, capacity), DS_STOCK_LIBRARY_READY);
    DsMemorySource absent = {};
    CHECK(dsStockLibrarySong(firstReboot, 0, absent));
    CHECK(!absent.bytes && !absent.length);
    CHECK_EQ(dsStockTestSave(firstReboot, save, 0, engine, records, image, scratch), DS_STOCK_FILE_DONE);
    CHECK_EQ(memcmp(protectedBefore.data(), dueFlashStorage.storage, protectedSize), 0);
  }
  dueFlashStorage.erase();
  memcpy(dueFlashStorage.storage, protectedBefore.data(), protectedSize);
  dueFlashStorage.storage[protectedSize] = 0;
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_INVALID);
  CHECK(!dsStockLibrarySaveBegin(library, save, 0, engine, records, image, scratch));
  CHECK_EQ(dueFlashStorage.read(protectedSize), 0);
  dueFlashStorage.erase();
  memcpy(dueFlashStorage.storage, protectedBefore.data(), protectedSize);
  value.value = 0;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  std::vector<byte> original[DS_STOCK_LIBRARY_SLOTS];
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    value.value = slot + 1;
    CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
    CHECK_EQ(dsStockTestSave(library, save, slot, engine, records, image, scratch), DS_STOCK_FILE_DONE);
    DsMemorySource entry = {};
    CHECK(dsStockLibrarySong(library, slot, entry));
    CHECK_EQ(entry.length, 2042u);
    if (entry.bytes) original[slot].assign(entry.bytes, entry.bytes + entry.length);
  }
  CHECK_EQ(memcmp(protectedBefore.data(), dueFlashStorage.storage, protectedSize), 0);
  std::vector<byte> baseline(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  value.value = -5;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);

  engine.runtime.lattice.enabled = true;
  CHECK(!dsStockLibrarySaveBegin(library, save, 0, engine, records, image, scratch));
  engine.runtime.lattice.enabled = false;
  CHECK(dsStockLibrarySaveBegin(library, save, 0, engine, records, image, scratch));
  CHECK(!dsStockLibrarySaveBegin(library, save, 1, engine, records, image, scratch));
  for (uint16_t step = 0; step < 128 && save.status < DS_STOCK_FILE_PUBLISH; ++step)
    dsStockFileService(save, engine, records, image, scratch);
  CHECK_EQ(save.status, DS_STOCK_FILE_PUBLISH);
  CHECK(dsStockFileCancel(save));
  CHECK_EQ(save.status, DS_STOCK_FILE_CANCELLED);
  DsStockLibrary cancelled = {};
  CHECK_EQ(dsStockLibraryOpen(cancelled, capacity), DS_STOCK_LIBRARY_READY);
  DsMemorySource unchanged = {};
  CHECK(dsStockLibrarySong(cancelled, 0, unchanged));
  if (unchanged.bytes && unchanged.length == original[0].size())
    CHECK_EQ(memcmp(unchanged.bytes, original[0].data(), unchanged.length), 0);
  else
    CHECK(false);

  dueFlashStorage.corruptWriteAfter(0);
  CHECK_EQ(dsStockTestSave(library, save, 0, engine, records, image, scratch), DS_STOCK_FILE_INVALID);
  CHECK(dsStockLibrarySong(library, 0, unchanged));
  if (unchanged.bytes && unchanged.length == original[0].size())
    CHECK_EQ(memcmp(unchanged.bytes, original[0].data(), unchanged.length), 0);
  else
    CHECK(false);
  for (int fault = 0; fault < writes; ++fault) {
    memcpy(dueFlashStorage.storage, baseline.data(), baseline.size());
    CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
    dueFlashStorage.failWriteAfter(fault, 13);
    CHECK_EQ(dsStockTestSave(library, save, 0, engine, records, image, scratch), DS_STOCK_FILE_IO);
    DsStockLibrary rebooted = {};
    CHECK_EQ(dsStockLibraryOpen(rebooted, capacity), DS_STOCK_LIBRARY_READY);
    for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
      DsMemorySource entry = {};
      CHECK(dsStockLibrarySong(rebooted, slot, entry));
      CHECK_EQ(entry.length, original[slot].size());
      if (entry.bytes && entry.length == original[slot].size())
        CHECK_EQ(memcmp(entry.bytes, original[slot].data(), entry.length), 0);
    }
    CHECK_EQ(memcmp(protectedBefore.data(), dueFlashStorage.storage, protectedSize), 0);
  }
  memcpy(dueFlashStorage.storage, baseline.data(), baseline.size());
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  for (byte dir = 0; dir < 2; ++dir) {
    byte* header = dueFlashStorage.readAddress(protectedSize + dir * 512);
    dsStorePut32(header + 8, dir == library.directory ? 0xffffffffu : 0xfffffffeu);
    dsStorePut32(header + 252, dsStockDirectoryCrc(header, header + 256));
  }
  dueFlashStorage.failWriteAfter(writes - 1, 256);
  CHECK_EQ(dsStockTestSave(library, save, 0, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  DsStockLibrary rebooted = {};
  CHECK_EQ(dsStockLibraryOpen(rebooted, capacity), DS_STOCK_LIBRARY_READY);
  CHECK_EQ(dsStoreGet32(dueFlashStorage.readAddress(protectedSize + rebooted.directory * 512) + 8), 0u);
  DsMemorySource entry = {};
  CHECK(dsStockLibrarySong(rebooted, 0, entry));
  CHECK_EQ(entry.length, 2042u);
  if (entry.bytes) {
    engine.chord.hasCurrentChord = true;  // The previous performance has stopped.
    CHECK(dsStockLibraryLoadBegin(rebooted, save, 0, engine, image));
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_DONE);
    CHECK(!engine.chord.hasCurrentChord);
    DsEventRecord restored = {};
    CHECK_EQ(dsStockSongReadEvent(&records, 64, 16, 15, restored), DS_EVENT_READY);
    CHECK_EQ(restored.value, -5.0);
  }
}

TEST(ds_stock_flash_directory_edit_keeps_extents_and_commits_globals) {
  linn::reset();
  dueFlashStorage.erase();
  const uint32_t dirStart = LINN_FLASH_WRITE_LIMIT;
  const uint32_t extentStart = dirStart + 4 * DUE_FLASH_PAGE_BYTES;
  for (uint32_t i = 0; i < dirStart; ++i) dueFlashStorage.storage[i] = (byte)(i ^ (i >> 8));
  DsEngine engine;
  DsTestRandom random = {};
  DsVirtualCvBank virtualBank;
  DsGeneratorSong generated = {};
  DsGeneratorEvent generator = {};
  dsStockTestFileEngine(engine, random, virtualBank, generated, generator);
  const DsStockSongCounts capacity = {256, 64};
  DsStockSongRecords records = {};
  DsStockLibrary library = {};
  DsStockFile save = {};
  DsSongSettingsImage image = {};
  DsSongSettingsScratch scratch;
  DsStockLibraryPreferences defaults = {};
  DsMemorySource masks = {};
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  CHECK(dsStockLibraryGlobals(library, defaults, masks));
  CHECK_EQ(defaults.startup, 1);
  CHECK_EQ(defaults.lastSlot, 255);
  CHECK(!masks.bytes && !masks.length);

  byte bank[DS_MASK_BANK_BYTES];
  CHECK(dsMaskBankEncode(engine, bank, sizeof(bank)));
  const DsMemorySource newMasks = {bank, sizeof(bank)};
  DsStockLibraryPreferences prefs = defaults;
  prefs.startup = 3;
  // Globals can be the first committed user operation on an erased bank.
  for (int fault = 0; fault < 3; ++fault) {
    memset(dueFlashStorage.storage + dirStart, 0xff, LINN_FAKE_FLASH_SIZE - dirStart);
    CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
    if (!dsStockLibraryGlobalsBegin(library, save, prefs, newMasks, engine)) {
      CHECK(false);
      break;
    }
    dueFlashStorage.failWriteAfter(fault, 13);
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_IO);
    CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
    DsStockLibraryPreferences prior = {};
    CHECK(dsStockLibraryGlobals(library, prior, masks));
    CHECK_EQ(prior.startup, 1);
    CHECK(!masks.bytes && !masks.length);
  }
  CHECK_EQ(dsStockTestSave(library, save, 0, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  CHECK_EQ(dsStockTestSave(library, save, 1, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  CHECK(dsStockLibraryGlobals(library, prefs, masks));
  CHECK_EQ(prefs.lastSlot, 1);
  prefs.startup = 3;
  prefs.preview = 1;
  std::vector<byte> before(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  engine.runtime.lattice.enabled = true;
  CHECK(!dsStockLibraryGlobalsBegin(library, save, prefs, newMasks, engine));
  CHECK(!dsStockLibraryDeleteBegin(library, save, 1, engine));
  engine.runtime.lattice.enabled = false;
  DsStockLibraryPreferences invalid = prefs;
  invalid.startup = 0;
  CHECK(!dsStockLibraryGlobalsBegin(library, save, invalid, newMasks, engine));
  const DsMemorySource shortMasks = {bank, sizeof(bank) - 1};
  CHECK(!dsStockLibraryGlobalsBegin(library, save, prefs, shortMasks, engine));
  CHECK(!dsStockLibraryDeleteBegin(library, save, 7, engine));

  if (dsStockLibraryGlobalsBegin(library, save, prefs, newMasks, engine)) {
    CHECK(!dsStockLibraryDeleteBegin(library, save, 1, engine));
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  }
  else CHECK(false);
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  DsStockLibraryPreferences actual = {};
  CHECK(dsStockLibraryGlobals(library, actual, masks));
  CHECK_EQ(memcmp(&actual, &prefs, sizeof(prefs)), 0);
  CHECK_EQ(masks.length, sizeof(bank));
  if (masks.bytes && masks.length == sizeof(bank)) CHECK_EQ(memcmp(bank, masks.bytes, sizeof(bank)), 0);
  CHECK_EQ(memcmp(dueFlashStorage.storage, before.data(), dirStart), 0);
  CHECK_EQ(memcmp(dueFlashStorage.storage + extentStart, before.data() + extentStart, before.size() - extentStart), 0);

  DsMemorySource retained = {};
  CHECK(dsStockLibrarySong(library, 0, retained));
  CHECK(retained.bytes && retained.length);
  for (int fault = 0; fault < 2; ++fault) {
    if (!dsStockLibraryDeleteBegin(library, save, 1, engine)) {
      CHECK(false);
      break;
    }
    dueFlashStorage.failWriteAfter(fault, 13);
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_IO);
    CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
    DsMemorySource priorSlot = {};
    CHECK(dsStockLibrarySong(library, 1, priorSlot));
    CHECK(priorSlot.bytes && priorSlot.length);
    CHECK(dsStockLibraryGlobals(library, actual, masks));
    CHECK_EQ(actual.lastSlot, 1);
  }
  if (dsStockLibraryDeleteBegin(library, save, 1, engine))
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  else CHECK(false);
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  DsMemorySource slot = {};
  CHECK(dsStockLibrarySong(library, 1, slot));
  CHECK(!slot.bytes && !slot.length);
  CHECK(dsStockLibrarySong(library, 0, slot));
  CHECK(slot.bytes == retained.bytes && slot.length == retained.length);
  CHECK(dsStockLibraryGlobals(library, actual, masks));
  CHECK_EQ(actual.startup, 3);
  CHECK_EQ(actual.lastSlot, 255);
  CHECK_EQ(masks.length, sizeof(bank));
  if (masks.bytes && masks.length == sizeof(bank)) CHECK_EQ(memcmp(bank, masks.bytes, sizeof(bank)), 0);
  CHECK_EQ(memcmp(dueFlashStorage.storage, before.data(), dirStart), 0);
  CHECK_EQ(memcmp(dueFlashStorage.storage + extentStart, before.data() + extentStart, before.size() - extentStart), 0);

  const byte published = library.directory;
  CHECK(dsStockLibraryDeleteBegin(library, save, 1, engine));
  CHECK_EQ(save.status, DS_STOCK_FILE_DONE);
  CHECK_EQ(library.directory, published);
  if (dsStockLibraryGlobalsBegin(library, save, actual, {}, engine)) {
    CHECK_EQ(dsStockTestFinish(save, engine, records, image, scratch), DS_STOCK_FILE_DONE);
    CHECK(dsStockLibraryGlobals(library, actual, masks));
    CHECK(!masks.bytes && !masks.length);
  }
  else CHECK(false);
}

TEST(ds_stock_flash_load_validates_before_changing_live_song) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  DsVirtualCvBank virtualBank;
  DsGeneratorSong generated = {};
  DsGeneratorEvent generator = {};
  dsStockTestFileEngine(engine, random, virtualBank, generated, generator);
  const DsStockSongCounts capacity = {256, 64};
  DsStockLibrary library = {};
  CHECK_EQ(dsStockLibraryOpen(library, capacity), DS_STOCK_LIBRARY_READY);
  DsStockFile file = {}, other = {};
  DsSongSettingsImage image = {};
  DsSongSettingsScratch scratch;
  byte event[DS_STOCK_EVENT_BYTES], chord[DS_STOCK_CHORD_BYTES];
  DsStockSongRecords records = {event, chord, {}, {1, 1}};
  DsEventRecord value = {};
  value.target = DS_TARGET_TONIC;
  value.operation = DS_PARAM_SET;
  value.order = 1;
  value.probability = 100;
  value.value = 5;
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, -4), DS_PARAM_READY);
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(records, 9, 3, 14, 15, 1, 0), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockTestSave(library, file, 1, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  DsMemorySource entry = {};
  CHECK(dsStockLibrarySong(library, 1, entry));
  CHECK(entry.bytes && entry.length > DS_STOCK_FIXED_BYTES);
  if (!entry.bytes || entry.length <= DS_STOCK_FIXED_BYTES) return;
  byte* bytes = dueFlashStorage.storage + (entry.bytes - dueFlashStorage.storage);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 1), DS_PARAM_READY);
  value.value = 2;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, NULL), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditEvent(records, engine, 1, 1, 1, &value), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsStockSongEditChord(records, 9, 3, 14, 15, 0, 0), DS_STOCK_EDIT_CHANGED);
  const std::vector<byte> live(event, event + sizeof(event));
  const std::vector<byte> flash(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);

  engine.runtime.lattice.enabled = true;
  CHECK(!dsStockLibraryLoadBegin(library, file, 1, engine, image));
  CHECK(engine.runtime.lattice.enabled);
  CHECK(!library.busy);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK_EQ(memcmp(event, live.data(), live.size()), 0);
  engine.runtime.lattice.enabled = false;
  CHECK(!dsStockLibraryLoadBegin(library, file, DS_STOCK_LIBRARY_SLOTS, engine, image));
  CHECK(dsStockLibraryLoadBegin(library, file, 0, engine, image));
  CHECK_EQ(file.status, DS_STOCK_FILE_EMPTY);
  CHECK(!library.busy);

  CHECK(dsStockLibrarySaveBegin(library, file, 2, engine, records, image, scratch));
  CHECK(!dsStockLibraryLoadBegin(library, other, 1, engine, image));
  CHECK(dsStockFileCancel(file));
  if (dsStockLibraryLoadBegin(library, file, 1, engine, image)) {
    CHECK(library.busy);
    CHECK(!dsStockLibrarySaveBegin(library, other, 2, engine, records, image, scratch));
    CHECK(!dsStockLibraryDeleteBegin(library, other, 1, engine));
    CHECK(!dsStockLibraryLoadBegin(library, other, 1, engine, image));
    CHECK_EQ(dsStockFileService(file, engine, records, image, scratch), DS_STOCK_FILE_READ);
    CHECK(dsStockFileCancel(file));
    CHECK_EQ(file.status, DS_STOCK_FILE_CANCELLED);
    CHECK(!library.busy);
    CHECK_EQ(engine.harmony.tonic, 1);
    CHECK_EQ(memcmp(event, live.data(), live.size()), 0);
  }
  else CHECK(false);

  // Reject a validly framed song whose checksum was damaged and a future format.
  const uint32_t crcOffset = entry.length - 4;
  bytes[crcOffset] ^= 1;
  CHECK(dsStockLibraryLoadBegin(library, file, 1, engine, image));
  CHECK_EQ(dsStockTestFinish(file, engine, records, image, scratch), DS_STOCK_FILE_INVALID);
  CHECK(!library.busy);
  bytes[crcOffset] ^= 1;
  bytes[4] = 2;
  CHECK(dsStockLibraryLoadBegin(library, file, 1, engine, image));
  CHECK_EQ(dsStockTestFinish(file, engine, records, image, scratch), DS_STOCK_FILE_UNSUPPORTED);
  CHECK(!library.busy);
  bytes[4] = 1;

  DsStockSongRecords tooSmall = {event, chord, {1, 0}, {1, 0}};
  CHECK(dsStockLibraryLoadBegin(library, file, 1, engine, image));
  CHECK_EQ(dsStockTestFinish(file, engine, tooSmall, image, scratch), DS_STOCK_FILE_INVALID);
  CHECK(!library.busy);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK_EQ(memcmp(event, live.data(), live.size()), 0);
  CHECK_EQ(records.counts.events, 1);
  CHECK_EQ(records.counts.chords, 0);

  if (dsStockLibraryLoadBegin(library, file, 1, engine, image)) {
    for (uint16_t step = 0; step < 128 && file.status == DS_STOCK_FILE_READ; ++step)
      dsStockFileService(file, engine, records, image, scratch);
    CHECK_EQ(file.status, DS_STOCK_FILE_APPLY);
    CHECK(!dsStockFileCancel(file));
    CHECK(library.busy);
    CHECK_EQ(dsStockTestFinish(file, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  }
  else CHECK(false);
  CHECK(!library.busy);
  CHECK_EQ(engine.harmony.tonic, -4);
  CHECK_EQ(records.counts.events, 1);
  CHECK_EQ(records.counts.chords, 1);
  CHECK_EQ(dsStockSongReadEvent(&records, 64, 16, 15, value), DS_EVENT_READY);
  CHECK_EQ(value.value, 5.0);
  CHECK_EQ(dsStockSongReadEvent(&records, 1, 1, 1, value), DS_EVENT_ABSENT);
  CHECK_EQ(memcmp(dueFlashStorage.storage, flash.data(), flash.size()), 0);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
}

TEST(ds_stock_flash_five_objects_fit_at_preferred_capacity) {
  linn::reset();
  const DsStockSongCounts capacity = {512, 256};
  DsStockLibrary library = {};
  const DsStockLibraryStatus opened = dsStockLibraryOpen(library, capacity);
  CHECK_EQ(opened, DS_STOCK_LIBRARY_READY);
  if (opened != DS_STOCK_LIBRARY_READY) return;
  CHECK_EQ(library.extentBytes, 20480u);

  DsEngine engine;
  DsTestRandom random = {};
  DsVirtualCvBank virtualBank;
  DsGeneratorSong generated = {};
  DsGeneratorEvent generator = {};
  dsStockTestFileEngine(engine, random, virtualBank, generated, generator);
  DsStockFile file = {};
  DsSongSettingsImage image = {};
  DsSongSettingsScratch scratch;
  byte events[512 * DS_STOCK_EVENT_BYTES], chords[256 * DS_STOCK_CHORD_BYTES];
  DsStockSongRecords records = {events, chords, {}, capacity};
  DsEventRecord event = {};
  event.target = DS_TARGET_TONIC;
  event.operation = DS_PARAM_SET;
  event.order = 2;
  event.probability = 100;
  for (uint16_t key = 15360 - capacity.events; key < 15360; ++key) {
    event.value = (int)(key % 25) - 12;
    CHECK_EQ(dsStockSongEditEvent(records, engine, key / 240 + 1, key / 15 % 16 + 1, key % 15 + 1, &event),
             DS_STOCK_EDIT_CHANGED);
  }
  for (uint16_t key = 8064 - capacity.chords; key < 8064; ++key)
    CHECK_EQ(dsStockSongEditChord(records, key / 896 + 1, key / 224 % 4, key / 16 % 14 + 1, key % 16,
                                 1, 1ul << (key % 24)), DS_STOCK_EDIT_CHANGED);

  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, slot), DS_PARAM_READY);
    event.value = slot + 1;
    CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &event), DS_STOCK_EDIT_CHANGED);
    CHECK_EQ(dsStockSongEditChord(records, 9, 3, 14, 15, 1, 1ul << slot), DS_STOCK_EDIT_CHANGED);
    CHECK_EQ(dsStockTestSave(library, file, slot, engine, records, image, scratch), DS_STOCK_FILE_DONE);
  }
  event.value = -5;
  CHECK_EQ(dsStockSongEditEvent(records, engine, 64, 16, 15, &event), DS_STOCK_EDIT_CHANGED);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, -1), DS_PARAM_READY);
  CHECK_EQ(dsStockTestSave(library, file, 0, engine, records, image, scratch), DS_STOCK_FILE_DONE);

  DsStockLibrary reopened = {};
  CHECK_EQ(dsStockLibraryOpen(reopened, capacity), DS_STOCK_LIBRARY_READY);
  for (byte slot = 0; slot < DS_STOCK_LIBRARY_SLOTS; ++slot) {
    DsMemorySource entry = {};
    CHECK(dsStockLibrarySong(reopened, slot, entry));
    CHECK_EQ(entry.length, 20435u);
    records.counts = {};
    CHECK(dsStockLibraryLoadBegin(reopened, file, slot, engine, image));
    CHECK_EQ(dsStockTestFinish(file, engine, records, image, scratch), DS_STOCK_FILE_DONE);
    CHECK_EQ(engine.harmony.tonic, slot ? slot : -1);
    CHECK_EQ(records.counts.events, capacity.events);
    CHECK_EQ(records.counts.chords, capacity.chords);
    CHECK_EQ(dsStockSongReadEvent(&records, 64, 16, 15, event), DS_EVENT_READY);
    CHECK_EQ(event.value, slot ? slot + 1 : -5);
    byte tag = 0;
    uint32_t intervals = 0;
    CHECK_EQ(dsStockSongReadChord(records, 9, 3, 14, 15, tag, intervals), DS_CUSTOM_PRESENT);
    CHECK_EQ(tag, 1);
    CHECK_EQ(intervals, 1ul << (slot ? slot : 4));
  }
}

TEST(settings_defaults) {
  linn::reset();
  CHECK_EQ(Device.version, 17);
  CHECK(!Device.serialMode);
  CHECK(!Device.calibrated);
}

TEST(settings_survive_flash_round_trip) {
  linn::reset();
  Global.rowOffset = 7;
  storeSettings();
  Global.rowOffset = 3;
  loadSettings();
  CHECK_EQ(Global.rowOffset, 7);
}

TEST(settings_second_store_keeps_the_newest_copy) {
  linn::reset();
  Global.rowOffset = 7;
  storeSettings();
  Global.rowOffset = 9;
  storeSettings();
  Global.rowOffset = 0;
  loadSettings();
  CHECK_EQ(Global.rowOffset, 9);
}

TEST(project_flash_rejects_corrupt_maps_and_preserves_valid_round_trip) {
  linn::reset();
  writeInitialProjectSettings();
  byte marker = 0xff, indexes[PROJECT_INDEXES_COUNT];
  CHECK(readValidProjectMap(marker, indexes));
  CHECK_EQ(marker, 0);
  fxd4CurrentTempo = FXD4_FROM_INT(133);
  writeProjectToFlash(0);
  CHECK(readValidProjectMap(marker, indexes));
  CHECK_EQ(marker, 1);
  CHECK_EQ(indexes[0], MAX_PROJECTS);
  Project.tempo = 77;
  loadProject(0);
  CHECK_EQ(Project.tempo, 133);

  for (byte failure = 0; failure < 3; ++failure) {
    writeInitialProjectSettings();
    if (failure == 0) dueFlashStorage.write(PROJECTS_OFFSET, 2);
    if (failure == 1) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, MAX_PROJECTS), MAX_PROJECTS + 1);
    if (failure == 2) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, MAX_PROJECTS), 0);
    std::vector<byte> before(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
    Project.tempo = 88;
    fxd4CurrentTempo = FXD4_FROM_INT(99);
    writeProjectToFlash(0);
    CHECK(!memcmp(before.data(), dueFlashStorage.storage, before.size()));
    CHECK_EQ(Project.tempo, 88);
    loadProject(0);
    CHECK_EQ(Project.tempo, 88);
  }
  std::vector<byte> before(dueFlashStorage.storage, dueFlashStorage.storage + LINN_FAKE_FLASH_SIZE);
  writeProjectToFlashRaw(MAX_PROJECTS + 1);
  CHECK(!memcmp(before.data(), dueFlashStorage.storage, before.size()));
}

TEST(settings_write_failure_does_not_publish_incomplete_copy) {
  for (byte lowPower = 0; lowPower < 2; ++lowPower) {
    linn::reset();
    Global.rowOffset = 7;
    CHECK(writeSettingsToFlash());
    byte oldMarker = dueFlashStorage.read(SETTINGS_OFFSET);
    Global.rowOffset = 9;
    Device.operatingLowPower = lowPower;
    dueFlashStorage.failWriteAfter(lowPower ? 2 : 0, 8);
    CHECK(!writeSettingsToFlash());
    CHECK_EQ(dueFlashStorage.read(SETTINGS_OFFSET), oldMarker);
    loadSettings();
    CHECK_EQ(Global.rowOffset, 7);
  }

  linn::reset();
  Global.rowOffset = 7;
  CHECK(writeSettingsToFlash());
  byte oldMarker = dueFlashStorage.read(SETTINGS_OFFSET);
  Global.rowOffset = 9;
  dueFlashStorage.failWriteAfter(1, 0);
  CHECK(!writeSettingsToFlash());
  CHECK_EQ(dueFlashStorage.read(SETTINGS_OFFSET), oldMarker);
  loadSettings();
  CHECK_EQ(Global.rowOffset, 7);
  Global.rowOffset = 9;
  dueFlashStorage.failWriteAfter(1, 1);
  CHECK(!writeSettingsToFlash());
  CHECK(dueFlashStorage.read(SETTINGS_OFFSET) != oldMarker);
  loadSettings();
  CHECK_EQ(Global.rowOffset, 9);
}

TEST(project_write_failure_does_not_publish_incomplete_copy_or_map) {
  for (byte failure = 0; failure < 3; ++failure) {
    linn::reset();
    writeInitialProjectSettings();
    fxd4CurrentTempo = FXD4_FROM_INT(133);
    CHECK(writeProjectToFlash(0));
    byte oldMarker = dueFlashStorage.read(PROJECTS_OFFSET);
    fxd4CurrentTempo = FXD4_FROM_INT(151);
    dueFlashStorage.failWriteAfter(failure, failure == 2 ? 0 : 5);
    CHECK(!writeProjectToFlash(0));
    CHECK_EQ(dueFlashStorage.read(PROJECTS_OFFSET), oldMarker);
    byte marker, indexes[PROJECT_INDEXES_COUNT];
    CHECK(readValidProjectMap(marker, indexes));
    Project.tempo = 0;
    loadProject(0);
    CHECK_EQ(Project.tempo, 133);
  }

  linn::reset();
  writeInitialProjectSettings();
  fxd4CurrentTempo = FXD4_FROM_INT(133);
  CHECK(writeProjectToFlash(0));
  byte oldMarker = dueFlashStorage.read(PROJECTS_OFFSET);
  fxd4CurrentTempo = FXD4_FROM_INT(151);
  dueFlashStorage.failWriteAfter(2, 1);
  CHECK(!writeProjectToFlash(0));
  CHECK(dueFlashStorage.read(PROJECTS_OFFSET) != oldMarker);
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  CHECK(readValidProjectMap(marker, indexes));
  Project.tempo = 0;
  loadProject(0);
  CHECK_EQ(Project.tempo, 151);
}

TEST(settings_initialization_propagates_flash_failures) {
  const int projectsStart = 1 + 2 * PROJECT_INDEXES_COUNT;
  const int settingsStart = projectsStart + MAX_PROJECTS + 1;
  const int failures[] = {0, 1, projectsStart, settingsStart, settingsStart + 1, settingsStart + 2};
  for (unsigned n = 0; n < sizeof(failures) / sizeof(failures[0]); ++n) {
    linn::reset(); dueFlashStorage.erase(); dueFlashStorage.failWriteAfter(failures[n], 0);
    CHECK(!initializeStorage()); CHECK_EQ(dueFlashStorage.read(0), 255);
  }
}
TEST(settings_initialization_rejects_silent_project_corruption) {
  for (int failure = 0; failure < 2; ++failure) {
    linn::reset(); dueFlashStorage.erase();
    dueFlashStorage.corruptWriteAfter(failure ? 1 + 2 * PROJECT_INDEXES_COUNT : 0);
    CHECK(!initializeStorage()); CHECK_EQ(dueFlashStorage.read(0), 255);
  }
}
TEST(settings_initialization_verifies_final_boot_marker) {
  const int finalWrite = 1 + 2 * PROJECT_INDEXES_COUNT + MAX_PROJECTS + 1 + 2;
  linn::reset(); dueFlashStorage.erase(); dueFlashStorage.corruptWriteAfter(finalWrite);
  CHECK(!initializeStorage()); CHECK(dueFlashStorage.read(0) != 0);
  linn::reset(); dueFlashStorage.erase(); dueFlashStorage.failWriteAfter(finalWrite, 1);
  CHECK(!initializeStorage()); CHECK_EQ(dueFlashStorage.read(0), 0);
  byte marker = dueFlashStorage.read(SETTINGS_OFFSET); CHECK(marker <= 1);
  uint32_t offset = SETTINGS_OFFSET + sizeof(unsigned long) + (marker ? sizeof(Configuration) : 0);
  CHECK(!memcmp(dueFlashStorage.readAddress(offset), &config, sizeof(config)));
  byte indexes[PROJECT_INDEXES_COUNT], mapMarker; CHECK(readValidProjectMap(mapMarker, indexes));
}
TEST(settings_initialization_failure_enters_firmware_update_mode) {
  linn::reset(); dueFlashStorage.erase(); dueFlashStorage.failWriteAfter(0, 0);
  setup();
  CHECK_EQ(operatingMode, modeFirmware); CHECK(!setupDone);
  CHECK_EQ(host::pinState(35), HIGH); CHECK_EQ(host::pinState(36), HIGH);
  CHECK_EQ(dueFlashStorage.read(0), 255);
}
