/* LinnStrument project restore transaction, Apache-2.0. */

static_assert(LINN_PROJECT_MAP_SLOTS == PROJECT_INDEXES_COUNT, "update the project restore map");

// The owner excludes all other project-map writers until completion or cancel.
// A failed marker write is ambiguous even if its new value can be read back.
void linnProjectRestoreInit(LinnProjectRestore& task) {
  memset(&task, 0, sizeof(task));
}

boolean linnProjectRestoreBegin(LinnProjectRestore& task, byte project, uint32_t size) {
  if (task.servicing || (task.status != LINN_RESTORE_IDLE && task.status != LINN_RESTORE_DONE &&
      task.status != LINN_RESTORE_FAILED && task.status != LINN_RESTORE_CONFLICT && task.status != LINN_RESTORE_CANCELLED) ||
      project >= MAX_PROJECTS || size != sizeof(SequencerProject)) return false;
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  if (!readValidProjectMap(marker, indexes)) return false;
  memcpy(task.indexes, indexes, sizeof(task.indexes));
  task.marker = marker;
  task.project = project;
  task.spare = indexes[MAX_PROJECTS];
  task.written = 0;
  task.status = LINN_RESTORE_WRITING;
  return true;
}

static boolean linnProjectRestoreFresh(const LinnProjectRestore& task) {
  byte marker, indexes[PROJECT_INDEXES_COUNT];
  return readValidProjectMap(marker, indexes) && marker == task.marker &&
    !memcmp(indexes, task.indexes, sizeof(indexes));
}

// A call writes one exact serial-sized chunk and verifies its bytes. Inputs
// are not retained. A storage callback may have written a prefix on failure.
LinnProjectRestoreStatus linnProjectRestoreWrite(LinnProjectRestore& task, const byte* data, uint16_t length) {
  if (task.status != LINN_RESTORE_WRITING || task.servicing) return task.status;
  if (task.written >= sizeof(SequencerProject)) { task.status = LINN_RESTORE_FAILED; return task.status; }
  uint32_t remaining = sizeof(SequencerProject) - task.written;
  uint16_t expected = remaining < 96 ? remaining : 96;
  if (!data || !expected || length != expected || dsStoreOverlaps(&task, sizeof(task), data, length)) {
    task.status = LINN_RESTORE_FAILED;
    return task.status;
  }
  task.servicing = true;
  if (!linnProjectRestoreFresh(task)) task.status = LINN_RESTORE_CONFLICT;
  else {
    uint32_t offset = PROJECTS_OFFSET + PROJECTS_MARKERS_SIZE + task.spare * SINGLE_PROJECT_SIZE + task.written;
    if (dsStoreOverlaps(data, length, dueFlashStorage.readAddress(0), LINN_FLASH_WRITE_LIMIT) ||
        !dueFlashStorage.write(offset, const_cast<byte*>(data), length) ||
        memcmp(dueFlashStorage.readAddress(offset), data, length)) task.status = LINN_RESTORE_FAILED;
    else {
      task.written += length;
      if (task.written == sizeof(SequencerProject)) task.status = LINN_RESTORE_READY;
    }
  }
  task.servicing = false;
  return task.status;
}

LinnProjectRestoreStatus linnProjectRestoreCommit(LinnProjectRestore& task) {
  if (task.status != LINN_RESTORE_READY || task.servicing) return task.status;
  task.servicing = true;
  if (!linnProjectRestoreFresh(task)) task.status = LINN_RESTORE_CONFLICT;
  else {
    byte indexes[PROJECT_INDEXES_COUNT];
    memcpy(indexes, task.indexes, sizeof(indexes));
    indexes[task.project] = task.spare;
    indexes[MAX_PROJECTS] = task.indexes[task.project];
    byte next = 1 - task.marker;
    uint32_t mapOffset = PROJECT_INDEX_OFFSET(next, 0);
    if (!dueFlashStorage.write(mapOffset, indexes, sizeof(indexes)) ||
        memcmp(dueFlashStorage.readAddress(mapOffset), indexes, sizeof(indexes))) task.status = LINN_RESTORE_FAILED;
    else if (!dueFlashStorage.write(PROJECTS_OFFSET, next) || dueFlashStorage.read(PROJECTS_OFFSET) != next)
      task.status = LINN_RESTORE_UNCONFIRMED;
    else task.status = LINN_RESTORE_DONE;
  }
  task.servicing = false;
  return task.status;
}

boolean linnProjectRestoreCancel(LinnProjectRestore& task) {
  if (task.servicing || (task.status != LINN_RESTORE_WRITING && task.status != LINN_RESTORE_READY &&
      task.status != LINN_RESTORE_FAILED && task.status != LINN_RESTORE_CONFLICT)) return false;
  task.status = LINN_RESTORE_CANCELLED;
  return true;
}
