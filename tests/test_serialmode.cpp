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
// Switching between MIDI and serial mode from the outside: NRPN 271 and the serial m command.

TEST(flash_buffer_writes_require_aligned_addresses) {
  linn::reset();
  DueFlashStorage* flash = new DueFlashStorage(131072u);
  byte data[] = {0x12, 0x34, 0x56, 0x78};
  CHECK(flash->write(12, data, sizeof(data)));
  CHECK(!flash->write(13, data, sizeof(data)));
  CHECK_EQ(flash->read(12), 0x12); CHECK_EQ(flash->read(13), 0x34);
  CHECK_EQ(flash->read(14), 0x56); CHECK_EQ(flash->read(15), 0x78);
  CHECK(flash->write(13, (byte)0xab)); CHECK_EQ(flash->read(13), 0xab);
  delete flash;
}

TEST(flash_write_limit_prevents_crossing_reserved_program_region) {
  linn::reset();
  CHECK_EQ(SETTINGS_OFFSET, LINN_SETTINGS_FLASH_BASE);
  CHECK(SETTINGS_OFFSET + sizeof(unsigned long) + 2 * sizeof(Configuration) <= LINN_FLASH_WRITE_LIMIT);
  byte data[] = {0x12, 0x34, 0x56, 0x78, 0x9a};
  dueFlashStorage.storage[LINN_FLASH_WRITE_LIMIT] = 0x5a;
  CHECK(dueFlashStorage.write(LINN_FLASH_WRITE_LIMIT - 1, (byte)0x66));
  CHECK(!dueFlashStorage.write(LINN_FLASH_WRITE_LIMIT, (byte)0x77));
  CHECK(!dueFlashStorage.write(LINN_FLASH_WRITE_LIMIT - 4, data, sizeof(data)));
  CHECK(!dueFlashStorage.write(UINT32_MAX, data, 2));
  CHECK(!dueFlashStorage.write(0, data, 0));
  CHECK(!dueFlashStorage.write(0, (byte*)NULL, 1));
  CHECK_EQ(dueFlashStorage.read(LINN_FLASH_WRITE_LIMIT - 1), 0x66);
  CHECK_EQ(dueFlashStorage.read(LINN_FLASH_WRITE_LIMIT), 0x5a);
  DueFlashStorage* targetLimit = new DueFlashStorage(131072u);
  CHECK(targetLimit->write(131071u, (byte)0x55));
  CHECK(!targetLimit->write(131072u, (byte)0x77));
  CHECK(!targetLimit->write(131068u, data, sizeof(data)));
  CHECK_EQ(targetLimit->read(131071u), 0x55);
  delete targetLimit;
  DueFlashStorage* unrestricted = new DueFlashStorage;
  CHECK(unrestricted->write(LINN_FAKE_FLASH_SIZE - 1, (byte)0x42));
  CHECK_EQ(unrestricted->read(LINN_FAKE_FLASH_SIZE - 1), 0x42);
  delete unrestricted;
}

TEST(serial_restore_rejects_invalid_flash_extents_before_data_acknowledgement) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  int32_t excessive = LINN_FLASH_WRITE_LIMIT - SETTINGS_OFFSET + 1;
  std::vector<uint8_t> stream = {'r'};
  stream.insert(stream.end(), (uint8_t*)&excessive, (uint8_t*)&excessive + 4);
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK(host::serialOutputText() == "ACK\n");
  CHECK(!waitingForCommands);
  CHECK(Device.serialMode);
  CHECK_EQ(dueFlashStorage.read(LINN_FLASH_WRITE_LIMIT), 0xff);

  for (byte failure = 0; failure < 5; ++failure) {
    linn::reset();
    switchSerialMode(true);
    dueFlashStorage.write(PROJECTS_OFFSET, failure == 1 ? 2 : 0);
    for (byte i = 0; i < PROJECT_INDEXES_COUNT; ++i) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, i), i);
    dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, 0), failure == 2 ? MAX_PROJECTS + 1 : failure == 3 ? 255 : failure == 4 ? 1 : 0);
    host::feedSerial("5, 4, 3, 2, 1 ...\n");
    linn::pumpSerial();
    host::clearSerialOutput();
    int32_t size = sizeof(SequencerProject);
    std::vector<uint8_t> command = {'q', 17};
    command.insert(command.end(), (uint8_t*)&size, (uint8_t*)&size + 4);
    command.push_back(failure == 0 ? MAX_PROJECTS : 0);
    host::feedSerial(command.data(), command.size());
    linn::pumpSerial();
    CHECK(host::serialOutputText() == "ACK\nACK\nACK\n");
    CHECK(!waitingForCommands);
    CHECK(Device.serialMode);
    CHECK_EQ(dueFlashStorage.read(LINN_FLASH_WRITE_LIMIT), 0xff);
  }
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  const byte single[] = {'j', 0};
  host::feedSerial(single, sizeof(single));
  linn::pumpSerial();
  CHECK(host::serialOutputText() == "ACK\n");
  CHECK(!waitingForCommands);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  host::feedSerial("p");
  linn::pumpSerial();
  CHECK(host::serialOutputText() == "ACK\n");
  CHECK(!waitingForCommands);
}

TEST(nrpn_271_enters_serial_mode) {
  linn::reset();
  CHECK(!Device.serialMode);
  receivedNrpn(271, 1, 0);
  CHECK(Device.serialMode);
  CHECK_EQ(host::pinState(35), HIGH);
}

TEST(nrpn_271_ignores_other_values) {
  linn::reset();
  receivedNrpn(271, 0, 0);
  CHECK(!Device.serialMode);
  receivedNrpn(271, 2, 0);
  CHECK(!Device.serialMode);
}

TEST(serial_handshake_answers_go_code) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  CHECK(host::serialOutputText() == "LinnStruments are go!\n");
}

TEST(serial_unknown_command_resets_the_handshake) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  host::feedSerial("D");
  linn::pumpSerial();
  CHECK(host::serialOutput().empty());
  CHECK(!waitingForCommands);
  CHECK(Device.serialMode);
}

TEST(serial_m_command_returns_to_midi_mode) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  host::feedSerial("m");
  linn::pumpSerial();
  CHECK(host::serialOutputText() == "ACK\n");
  CHECK(!Device.serialMode);
  CHECK_EQ(host::pinState(35), LOW);
}

TEST(serial_command_without_handshake_is_ignored) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("m");
  linn::pumpSerial();
  CHECK(host::serialOutputText().empty());
  CHECK(Device.serialMode);
}

// the batch checksum is the standard CRC-32, checked against its reference vector
TEST(serial_crc_is_ieee_crc32) {
  uint8_t vector[] = "123456789";
  CHECK_EQ(crc_byte_array(vector, 9), 0xCBF43926u);
}

TEST(serial_s_command_streams_the_settings_in_crc_batches) {
  linn::reset();
  switchSerialMode(true);
  const int size = sizeof(Configuration);
  const int batches = (size + 95) / 96;
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  host::feedSerial("s");
  for (int i = 0; i < batches; ++i) {
    host::feedSerial("co");
  }
  linn::pumpSerial();
  std::vector<uint8_t> out = host::serialOutput();
  std::string head = "LinnStruments are go!\nACK\n";
  CHECK(out.size() > head.size() + 4);
  CHECK(std::string(out.begin(), out.begin() + head.size()) == head);
  int32_t announced;
  memcpy(&announced, &out[head.size()], 4);
  CHECK_EQ(announced, size);
  CHECK_EQ(out.size(), head.size() + 4 + size + 4 * batches + 4);
  CHECK(std::string(out.end() - 4, out.end()) == "ACK\n");
  size_t at = head.size() + 4;
  int crcMismatches = 0;
  for (int i = 0; i < batches && at + 4 <= out.size(); ++i) {
    int n = min(96, size - i * 96);
    uint32_t expected = crc_byte_array(&out[at], (uint8_t)n);
    uint32_t sent;
    memcpy(&sent, &out[at + n], 4);
    if (sent != expected) ++crcMismatches;
    at += n + 4;
  }
  CHECK_EQ(crcMismatches, 0);
}

// The r command, the way the Updater restores settings after a flash: a 32-bit size, then the
// settings in batches of 96 bytes, each answered with c and followed by its CRC-32, which the
// instrument accepts with o or refuses with w and waits for again.
static void addBatches(std::vector<uint8_t>& stream, const std::vector<uint8_t>& blob, int corruptBatch) {
  for (size_t at = 0, batch = 0; at < blob.size(); at += 96, ++batch) {
    size_t n = min((size_t)96, blob.size() - at);
    uint32_t crc = crc_byte_array((uint8_t*)&blob[at], (uint8_t)n);
    if ((int)batch == corruptBatch) {
      stream.insert(stream.end(), blob.begin() + at, blob.begin() + at + n);
      uint32_t wrong = crc ^ 1;
      stream.insert(stream.end(), (uint8_t*)&wrong, (uint8_t*)&wrong + 4);
    }
    stream.insert(stream.end(), blob.begin() + at, blob.begin() + at + n);
    stream.insert(stream.end(), (uint8_t*)&crc, (uint8_t*)&crc + 4);
  }
}

static std::vector<uint8_t> restoreStream(const std::vector<uint8_t>& blob, int32_t announcedSize, int corruptBatch = -1) {
  std::vector<uint8_t> stream;
  stream.push_back('r');
  stream.insert(stream.end(), (uint8_t*)&announcedSize, (uint8_t*)&announcedSize + 4);
  addBatches(stream, blob, corruptBatch);
  return stream;
}

static std::vector<uint8_t> blobWithRowOffset(byte rowOffset, boolean calibrated) {
  Configuration blob = config;
  blob.settings.global.rowOffset = rowOffset;
  blob.device.calibrated = calibrated;
  return std::vector<uint8_t>((uint8_t*)&blob, (uint8_t*)&blob + sizeof(Configuration));
}

// counts a CRC answer after the handshake reply, whose "go" has an o of its own
static int countByte(const std::vector<uint8_t>& out, uint8_t value) {
  int n = 0;
  for (size_t i = strlen("LinnStruments are go!\n"); i < out.size(); ++i) if (out[i] == value) ++n;
  return n;
}

TEST(serial_r_command_restores_the_settings_and_leaves_serial_mode) {
  linn::reset();
  switchSerialMode(true);
  std::vector<uint8_t> blob = blobWithRowOffset(7, true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size());
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(Global.rowOffset, 7);
  CHECK(Device.calibrated);
  CHECK(!Device.serialMode);
  CHECK_EQ(host::pinState(35), LOW);
  CHECK_EQ(displayMode, displayNormal);
  CHECK_EQ(countByte(out, 'o'), (int)((blob.size() + 95) / 96));
  CHECK_EQ(countByte(out, 'w'), 0);
  CHECK(std::string(out.end() - 4, out.end()) == "ACK\n");
  Global.rowOffset = 2;
  Device.calibrated = false;
  loadSettings();
  CHECK_EQ(Global.rowOffset, 7);
  CHECK(Device.calibrated);
  CHECK(!Device.serialMode);
}

TEST(serial_restore_reports_flash_write_failure_without_success_acknowledgement) {
  linn::reset();
  switchSerialMode(true);
  std::vector<uint8_t> blob = blobWithRowOffset(7, true);
  dueFlashStorage.failWriteAfter(0, 0);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size());
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK(Device.serialMode);
  CHECK(!waitingForCommands);
  CHECK_EQ(Global.rowOffset, 5);
  std::vector<uint8_t> response = host::serialOutput();
  CHECK_EQ(countByte(response, 'o'), 1);
  CHECK(response.size() >= 4);
  if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
}

TEST(serial_restore_requires_verified_persistence_before_success_ack) {
  for (byte failure = 0; failure < 3; ++failure) {
    linn::reset();
    switchSerialMode(true);
    std::vector<uint8_t> blob = blobWithRowOffset(7, true);
    int batches = (blob.size() + 95) / 96;
    if (failure == 0) dueFlashStorage.failWriteAfter(batches, 0);
    else dueFlashStorage.corruptWriteAfter(batches + (failure == 2 ? 1 : 0));
    host::feedSerial("5, 4, 3, 2, 1 ...\n");
    std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size());
    host::feedSerial(stream.data(), stream.size());
    linn::pumpSerial();
    CHECK(Device.serialMode);
    CHECK(!waitingForCommands);
    CHECK_EQ(host::pinState(35), HIGH);
    std::vector<uint8_t> response = host::serialOutput();
    CHECK(response.size() >= 4);
    if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
  }
}

TEST(serial_restore_keeps_serial_mode_when_settings_request_midi_and_sequencer_runs) {
  linn::reset();
  Device.serialMode = false;
  std::vector<uint8_t> blob = blobWithRowOffset(7, true);
  switchSerialMode(true);
  seqState[LEFT].running = true;
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size());
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK(Device.serialMode);
  CHECK_EQ(host::pinState(35), HIGH);
  CHECK(!waitingForCommands);
  std::vector<uint8_t> response = host::serialOutput();
  CHECK(response.size() >= 4);
  if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
  seqState[LEFT].running = false;
}

TEST(serial_restore_asks_again_for_a_batch_whose_crc_is_wrong) {
  linn::reset();
  switchSerialMode(true);
  std::vector<uint8_t> blob = blobWithRowOffset(9, true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size(), 2);
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(countByte(out, 'w'), 1);
  CHECK_EQ(countByte(out, 'o'), (int)((blob.size() + 95) / 96));
  CHECK_EQ(Global.rowOffset, 9);
}

// A blob whose size matches no layout must not be acknowledged as a successful restore.
TEST(serial_restore_refuses_wrong_size_without_success_ack) {
  linn::reset();
  switchSerialMode(true);
  std::vector<uint8_t> blob = blobWithRowOffset(7, true);
  blob.pop_back();
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  std::vector<uint8_t> stream = restoreStream(blob, (int32_t)blob.size());
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK_EQ(Global.rowOffset, 5);
  CHECK(Device.serialMode);
  CHECK(!waitingForCommands);
  std::vector<uint8_t> response = host::serialOutput();
  CHECK(response.size() >= 4);
  if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
}

TEST(serial_restore_gives_up_after_two_seconds_without_data) {
  linn::reset();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  host::feedSerial("r\x10\x00");
  linn::pumpSerial();
  CHECK(!waitingForCommands);
  CHECK(Device.serialMode);
}

TEST(serial_project_restore_reports_flash_write_failure) {
  linn::reset();
  switchSerialMode(true);
  dueFlashStorage.write(PROJECTS_OFFSET, 0);
  for (byte i = 0; i < PROJECT_INDEXES_COUNT; ++i) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, i), i);
  std::vector<uint8_t> blob(sizeof(SequencerProject), 0x37);
  int32_t size = blob.size();
  std::vector<uint8_t> stream = {'q', 17};
  stream.insert(stream.end(), (uint8_t*)&size, (uint8_t*)&size + 4);
  stream.push_back(0);
  addBatches(stream, blob, -1);
  dueFlashStorage.failWriteAfter(0, 0);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK(Device.serialMode);
  CHECK(!waitingForCommands);
  std::vector<uint8_t> response = host::serialOutput();
  CHECK_EQ(countByte(response, 'o'), 1);
  CHECK(response.size() >= 4);
  if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
}

TEST(serial_project_round_trip_preserves_raw_project_bytes) {
  linn::reset();
  switchSerialMode(true);
  dueFlashStorage.write(PROJECTS_OFFSET, 0);
  for (byte i = 0; i <= MAX_PROJECTS; ++i) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, i), i);
  std::vector<uint8_t> blob(sizeof(SequencerProject));
  uint32_t random = 1;
  for (size_t i = 0; i < blob.size(); ++i) {
    random ^= random << 13; random ^= random >> 17; random ^= random << 5;
    blob[i] = random;
  }
  const byte project = 3;
  int32_t size = blob.size();
  std::vector<uint8_t> stream;
  stream.push_back('q');
  stream.push_back(17);
  stream.insert(stream.end(), (uint8_t*)&size, (uint8_t*)&size + 4);
  stream.push_back(project);
  addBatches(stream, blob, -1);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  host::feedSerial(stream.data(), stream.size());
  linn::pumpSerial();
  CHECK(waitingForCommands);
  std::vector<uint8_t> response = host::serialOutput();
  CHECK(response.size() >= 4);
  if (response.size() < 4) return;
  CHECK(std::string(response.end() - 4, response.end()) == "ACK\n");
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  CHECK(readValidProjectMap(marker, indexes));
  CHECK_EQ(indexes[project], MAX_PROJECTS);
  CHECK_EQ(indexes[MAX_PROJECTS], project);
  host::clearSerialOutput();
  host::feedSerial("j");
  host::feedSerial(&project, 1);
  int batches = (size + 95) / 96;
  for (int i = 0; i < batches; ++i) host::feedSerial("co");
  linn::pumpSerial();
  response = host::serialOutput();
  const size_t header = 4 + 4 + 1 + 4;
  CHECK_EQ(response.size(), header + blob.size() + 4 * batches + 4);
  if (response.size() != header + blob.size() + 4 * batches + 4) return;
  CHECK(std::string(response.begin(), response.begin() + 8) == "ACK\nACK\n");
  int32_t reported;
  memcpy(&reported, &response[9], 4);
  CHECK_EQ(reported, size);
  size_t offset = header;
  for (size_t i = 0; i < blob.size(); i += 96) {
    size_t count = min((size_t)96, blob.size() - i);
    CHECK(memcmp(&response[offset], &blob[i], count) == 0);
    offset += count + 4;
  }
  CHECK(std::string(response.end() - 4, response.end()) == "ACK\n");
}

TEST(serial_backup_all_projects_follows_valid_rotated_mapping) {
  linn::reset();
  switchSerialMode(true);
  dueFlashStorage.write(PROJECTS_OFFSET, 0);
  for (byte i = 0; i < PROJECT_INDEXES_COUNT; ++i) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, i), i);
  dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, 0), MAX_PROJECTS);
  dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, MAX_PROJECTS), 0);
  for (byte slot = 0; slot <= MAX_PROJECTS; ++slot) {
    uint32_t offset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + slot * SINGLE_PROJECT_SIZE;
    memset(dueFlashStorage.storage + offset, slot, sizeof(SequencerProject));
  }
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  host::feedSerial("p");
  const size_t size = sizeof(SequencerProject);
  const size_t batches = (size + 95) / 96;
  for (size_t i = 0; i < MAX_PROJECTS * batches; ++i) host::feedSerial("co");
  linn::pumpSerial();
  std::vector<uint8_t> response = host::serialOutput();
  const size_t expectedSize = 4 + 1 + 4 + MAX_PROJECTS * (size + 4 * batches) + 4;
  CHECK_EQ(response.size(), expectedSize);
  if (response.size() != expectedSize) return;
  CHECK(std::string(response.begin(), response.begin() + 4) == "ACK\n");
  CHECK_EQ(response[4], MAX_PROJECTS);
  int32_t reported;
  memcpy(&reported, &response[5], sizeof(reported));
  CHECK_EQ(reported, size);
  size_t position = 9;
  for (byte project = 0; project < MAX_PROJECTS; ++project) {
    byte expected = project == 0 ? MAX_PROJECTS : project;
    for (size_t at = 0; at < size; at += 96) {
      size_t count = min((size_t)96, size - at);
      for (size_t i = 0; i < count; ++i) CHECK_EQ(response[position + i], expected);
      position += count + 4;
    }
  }
  CHECK(std::string(response.end() - 4, response.end()) == "ACK\n");
}


TEST(serial_restore_detects_silent_corrupt_batch_writes) {
  for (byte project = 0; project < 2; ++project) {
    linn::reset();
    switchSerialMode(true);
    std::vector<uint8_t> stream;
    if (!project) {
      std::vector<uint8_t> blob = blobWithRowOffset(7, true);
      stream = restoreStream(blob, (int32_t)blob.size());
    }
    else {
      dueFlashStorage.write(PROJECTS_OFFSET, 0);
      for (byte i = 0; i < PROJECT_INDEXES_COUNT; ++i) dueFlashStorage.write(PROJECT_INDEX_OFFSET(0, i), i);
      std::vector<uint8_t> blob(sizeof(SequencerProject), 0x37);
      int32_t size = blob.size();
      stream.push_back('q');
      stream.push_back(17);
      stream.insert(stream.end(), (uint8_t*)&size, (uint8_t*)&size + 4);
      stream.push_back(0);
      addBatches(stream, blob, -1);
    }
    dueFlashStorage.corruptWriteAfter(0);
    host::feedSerial("5, 4, 3, 2, 1 ...\n");
    host::feedSerial(stream.data(), stream.size());
    linn::pumpSerial();
    CHECK(Device.serialMode);
    CHECK(!waitingForCommands);
    std::vector<uint8_t> response = host::serialOutput();
    CHECK_EQ(countByte(response, 'o'), 1);
    CHECK(response.size() >= 4);
    if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
  }
}

TEST(serial_project_restore_keeps_old_slot_until_verified_map_commit) {
  for (byte failure = 0; failure < 4; ++failure) {
    linn::reset();
    writeInitialProjectSettings();
    switchSerialMode(true);
    byte marker, indexes[PROJECT_INDEXES_COUNT];
    CHECK(readValidProjectMap(marker, indexes));
    const byte project = 3, oldSlot = indexes[project], spare = indexes[MAX_PROJECTS];
    uint32_t oldOffset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + oldSlot * SINGLE_PROJECT_SIZE;
    std::vector<byte> old(sizeof(SequencerProject), 0x5a), replacement(sizeof(SequencerProject), 0xa7);
    CHECK(dueFlashStorage.write(oldOffset, old.data(), old.size()));
    int32_t size = replacement.size();
    int batches = (size + 95) / 96;
    std::vector<byte> stream = {'q', 17};
    stream.insert(stream.end(), (byte*)&size, (byte*)&size + 4);
    stream.push_back(project);
    addBatches(stream, replacement, -1);
    if (failure == 0) dueFlashStorage.failWriteAfter(1, 7);
    else if (failure == 1) dueFlashStorage.failWriteAfter(batches, 0);
    else dueFlashStorage.failWriteAfter(batches + 1, failure == 3 ? 1 : 0);
    host::feedSerial("5, 4, 3, 2, 1 ...\n");
    host::feedSerial(stream.data(), stream.size());
    linn::pumpSerial();
    CHECK(!waitingForCommands);
    CHECK(Device.serialMode);
    std::vector<byte> response = host::serialOutput();
    CHECK(response.size() >= 4);
    if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) != "ACK\n");
    CHECK(!memcmp(dueFlashStorage.readAddress(oldOffset), old.data(), old.size()));
    byte afterMarker, after[PROJECT_INDEXES_COUNT];
    CHECK(readValidProjectMap(afterMarker, after));
    CHECK_EQ(afterMarker, failure == 3 ? 1 - marker : marker);
    CHECK_EQ(after[project], failure == 3 ? spare : oldSlot);
    if (failure == 3) {
      uint32_t newOffset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + spare * SINGLE_PROJECT_SIZE;
      CHECK(!memcmp(dueFlashStorage.readAddress(newOffset), replacement.data(), replacement.size()));
    }
  }
}

TEST(serial_project_restore_all_projects_rotates_spare_and_preserves_each_result) {
  linn::reset();
  writeInitialProjectSettings();
  switchSerialMode(true);
  host::feedSerial("5, 4, 3, 2, 1 ...\n");
  linn::pumpSerial();
  host::clearSerialOutput();
  for (byte project = 0; project < MAX_PROJECTS; ++project) {
    std::vector<byte> blob(sizeof(SequencerProject));
    for (size_t i = 0; i < blob.size(); ++i) blob[i] = (byte)(project * 17u + i * 37u);
    int32_t size = blob.size();
    std::vector<byte> stream = {'q', 17};
    stream.insert(stream.end(), (byte*)&size, (byte*)&size + 4);
    stream.push_back(project);
    addBatches(stream, blob, -1);
    host::feedSerial(stream.data(), stream.size());
    linn::pumpSerial();
    std::vector<byte> response = host::serialOutput();
    CHECK(response.size() >= 4);
    if (response.size() >= 4) CHECK(std::string(response.end() - 4, response.end()) == "ACK\n");
    CHECK(waitingForCommands);
    if (!waitingForCommands) return;
    host::clearSerialOutput();
  }
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  boolean valid = readValidProjectMap(marker, indexes);
  CHECK(valid);
  if (!valid) return;
  for (byte project = 0; project < MAX_PROJECTS; ++project) {
    uint32_t offset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + indexes[project] * SINGLE_PROJECT_SIZE;
    for (size_t i = 0; i < sizeof(SequencerProject); ++i)
      CHECK_EQ(dueFlashStorage.read(offset + i), (byte)(project * 17u + i * 37u));
  }
}
