/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The owner must fence other writers and retain this task and snapshot until
// completion. The committed root must continue to protect the old bank.
void dsSnapshotUploadInit(DsSnapshotUpload& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSnapshotUploadRead(void* context, uint32_t offset, byte* output, uint16_t count) {
  DsSnapshotUpload& task = *(DsSnapshotUpload*)context;
  if (!task.pending || offset != task.cursor || count != task.count) return false;
  memcpy(output, task.chunk, count);
  return true;
}

boolean dsSnapshotUploadBegin(DsSnapshotUpload& task, DsSnapshot& destination, uint32_t length, uint32_t crc) {
  if (task.status != DS_UPLOAD_IDLE || !length || destination.status != DS_SNAPSHOT_READY ||
      !destination.found || destination.pins || destination.latestBank > 1 ||
      destination.protectedBank != destination.latestBank ||
      dsStoreOverlaps(&task, sizeof(task), &destination, sizeof(destination)) ||
      dsStoreOverlaps(&task, sizeof(task), destination.device.context, 1)) return false;
  if (!dsSnapshotBeginWrite(destination, length, dsSnapshotUploadRead, &task)) return false;
  task.destination = &destination;
  task.length = length;
  task.expectedCrc = crc;
  task.status = DS_UPLOAD_RECEIVING;
  return true;
}

// An accepted chunk remains pending until cursor advances. The host must wait
// for that acknowledgement before sending the next chunk.
boolean dsSnapshotUploadOffer(DsSnapshotUpload& task, uint32_t offset, const byte* data, uint16_t count) {
  if (task.status != DS_UPLOAD_RECEIVING || task.pending || offset != task.cursor || !data ||
      task.cursor >= task.length || !count || count > sizeof(task.chunk) ||
      count != (task.length - task.cursor < sizeof(task.chunk) ? task.length - task.cursor : sizeof(task.chunk)) ||
      dsStoreOverlaps(&task, sizeof(task), data, count) ||
      dsStoreOverlaps(task.destination, sizeof(*task.destination), data, count)) return false;
  memcpy(task.chunk, data, count);
  task.count = count;
  task.pending = true;
  return true;
}

boolean dsSnapshotUploadCancel(DsSnapshotUpload& task) {
  if (task.commitAttempted || (task.status != DS_UPLOAD_RECEIVING && task.status != DS_UPLOAD_VERIFYING &&
      task.status != DS_UPLOAD_PUBLISHING)) return false;
  task.status = DS_UPLOAD_CANCELLING;
  return true;
}

DsUploadStatus dsSnapshotUploadService(DsSnapshotUpload& task) {
  if (!task.destination) return task.status;
  DsSnapshot& store = *task.destination;
  if (task.status == DS_UPLOAD_RECEIVING) {
    if (store.status != DS_SNAPSHOT_WRITING) task.status = DS_UPLOAD_FAILED;
    else {
      // Check the complete transport CRC before the snapshot header is written.
      if (store.phase == 2 && ~store.crc != task.expectedCrc) {
        task.failed = true;
        task.status = DS_UPLOAD_CANCELLING;
      }
      else if (dsSnapshotWriteService(store)) {
        if (task.pending && store.cursor != task.cursor) {
          task.cursor = store.cursor;
          task.pending = false;
        }
        if (store.status == DS_SNAPSHOT_DONE) {
          if (dsSnapshotBeginVerify(store)) task.status = DS_UPLOAD_VERIFYING;
          else { task.failed = true; task.status = DS_UPLOAD_CANCELLING; }
        }
      }
    }
  }
  else if (task.status == DS_UPLOAD_VERIFYING) {
    if (store.status != DS_SNAPSHOT_VERIFYING) task.status = DS_UPLOAD_FAILED;
    else if (dsSnapshotVerifyService(store)) {
      if (store.status == DS_SNAPSHOT_VERIFIED) task.status = DS_UPLOAD_PUBLISHING;
      else if (store.status != DS_SNAPSHOT_VERIFYING) task.status = DS_UPLOAD_FAILED;
    }
  }
  else if (task.status == DS_UPLOAD_PUBLISHING && !store.pins) {
    task.commitAttempted = true;
    if (dsSnapshotPublish(store)) task.status = DS_UPLOAD_DONE;
  }
  else if (task.status == DS_UPLOAD_CANCELLING && dsSnapshotAbort(store))
    task.status = task.failed ? DS_UPLOAD_FAILED : DS_UPLOAD_CANCELLED;
  return task.status;
}
