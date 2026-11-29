/* LinnStrument project restore transaction tests, Apache-2.0. */

static std::vector<byte> linnRestoreProjectBytes(byte seed) {
  std::vector<byte> bytes(sizeof(SequencerProject));
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = (byte)(seed + i * 37u);
  return bytes;
}

static void linnRestoreWriteAll(LinnProjectRestore& task, const std::vector<byte>& bytes) {
  for (size_t at = 0; at < bytes.size(); at += 96) {
    uint16_t length = min((size_t)96, bytes.size() - at);
    LinnProjectRestoreStatus expected = at + length == bytes.size() ? LINN_RESTORE_READY : LINN_RESTORE_WRITING;
    CHECK_EQ(linnProjectRestoreWrite(task, &bytes[at], length), expected);
  }
}

TEST(project_restore_transaction_publishes_verified_spare_after_complete_write) {
  linn::reset();
  writeInitialProjectSettings();
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  CHECK(readValidProjectMap(marker, indexes));
  byte oldSlot = indexes[3];
  byte spare = indexes[MAX_PROJECTS];
  uint32_t oldOffset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + oldSlot * SINGLE_PROJECT_SIZE;
  std::vector<byte> old(dueFlashStorage.storage + oldOffset, dueFlashStorage.storage + oldOffset + sizeof(SequencerProject));
  std::vector<byte> replacement = linnRestoreProjectBytes(19);
  LinnProjectRestore task;
  linnProjectRestoreInit(task);
  CHECK(linnProjectRestoreBegin(task, 3, replacement.size()));
  linnRestoreWriteAll(task, replacement);
  CHECK_EQ(dueFlashStorage.read(PROJECTS_OFFSET), marker);
  CHECK(!memcmp(dueFlashStorage.readAddress(oldOffset), old.data(), old.size()));
  CHECK_EQ(linnProjectRestoreCommit(task), LINN_RESTORE_DONE);
  byte next, after[PROJECT_INDEXES_COUNT];
  CHECK(readValidProjectMap(next, after));
  CHECK_EQ(next, 1 - marker);
  CHECK_EQ(after[3], spare);
  CHECK_EQ(after[MAX_PROJECTS], oldSlot);
  uint32_t newOffset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + spare * SINGLE_PROJECT_SIZE;
  CHECK(!memcmp(dueFlashStorage.readAddress(newOffset), replacement.data(), replacement.size()));
  CHECK(!memcmp(dueFlashStorage.readAddress(oldOffset), old.data(), old.size()));
}

TEST(project_restore_transaction_reports_partial_and_ambiguous_writes) {
  for (byte failure = 0; failure < 6; ++failure) {
    linn::reset();
    writeInitialProjectSettings();
    byte marker, indexes[PROJECT_INDEXES_COUNT];
    CHECK(readValidProjectMap(marker, indexes));
    uint32_t oldOffset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + indexes[0] * SINGLE_PROJECT_SIZE;
    std::vector<byte> old(dueFlashStorage.storage + oldOffset, dueFlashStorage.storage + oldOffset + sizeof(SequencerProject));
    std::vector<byte> replacement = linnRestoreProjectBytes(91);
    LinnProjectRestore task;
    linnProjectRestoreInit(task);
    CHECK(linnProjectRestoreBegin(task, 0, replacement.size()));
    if (failure == 0 || failure == 4) {
      if (failure == 0) {
        dueFlashStorage.failWriteAfter(1, 7);
        CHECK_EQ(linnProjectRestoreWrite(task, replacement.data(), 96), LINN_RESTORE_WRITING);
      }
      else dueFlashStorage.corruptWriteAfter(0);
      CHECK_EQ(linnProjectRestoreWrite(task, replacement.data() + (failure == 0 ? 96 : 0), 96), LINN_RESTORE_FAILED);
    }
    else {
      linnRestoreWriteAll(task, replacement);
      if (failure == 5) dueFlashStorage.corruptWriteAfter(0);
      else dueFlashStorage.failWriteAfter(failure == 1 ? 0 : 1, failure == 3 ? 1 : 0);
      CHECK_EQ(linnProjectRestoreCommit(task), failure == 1 || failure == 5 ? LINN_RESTORE_FAILED : LINN_RESTORE_UNCONFIRMED);
    }
    CHECK(!memcmp(dueFlashStorage.readAddress(oldOffset), old.data(), old.size()));
    if (failure == 2 || failure == 3) {
      CHECK_EQ(dueFlashStorage.read(PROJECTS_OFFSET) != marker, failure == 3);
      CHECK(!linnProjectRestoreBegin(task, 1, replacement.size()));
      CHECK(!linnProjectRestoreCancel(task));
    }
    else {
      CHECK_EQ(dueFlashStorage.read(PROJECTS_OFFSET), marker);
      CHECK(linnProjectRestoreCancel(task));
    }
  }
}

TEST(project_restore_transaction_rejects_stale_map_and_invalid_chunks) {
  linn::reset();
  writeInitialProjectSettings();
  std::vector<byte> replacement = linnRestoreProjectBytes(7);
  LinnProjectRestore task;
  linnProjectRestoreInit(task);
  CHECK(!linnProjectRestoreBegin(task, MAX_PROJECTS, replacement.size()));
  CHECK(!linnProjectRestoreBegin(task, 0, replacement.size() - 1));
  CHECK(linnProjectRestoreBegin(task, 0, replacement.size()));
  CHECK_EQ(linnProjectRestoreWrite(task, replacement.data(), 95), LINN_RESTORE_FAILED);
  CHECK_EQ(task.written, 0u);
  CHECK(linnProjectRestoreCancel(task));
  CHECK(linnProjectRestoreBegin(task, 0, replacement.size()));
  CHECK_EQ(linnProjectRestoreWrite(task, replacement.data(), 96), LINN_RESTORE_WRITING);
  fxd4CurrentTempo = FXD4_FROM_INT(111);
  CHECK(writeProjectToFlash(1));
  byte marker = dueFlashStorage.read(PROJECTS_OFFSET);
  CHECK_EQ(linnProjectRestoreWrite(task, replacement.data() + 96, 96), LINN_RESTORE_CONFLICT);
  CHECK_EQ(dueFlashStorage.read(PROJECTS_OFFSET), marker);
  CHECK(linnProjectRestoreCancel(task));
}
