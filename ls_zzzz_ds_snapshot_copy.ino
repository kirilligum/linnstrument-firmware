/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSnapshotCopyInit(DsSnapshotCopy& task) { memset(&task, 0, sizeof(task)); }

static boolean dsSnapshotCopySource(void* context, uint32_t offset, byte* output, uint16_t length) {
  DsSnapshotCopy& task = *(DsSnapshotCopy*)context;
  DsSnapshot& source = *task.source;
  if (!task.pinned || !source.pins || !dsSnapshotReadable(source) || source.latestBank != task.bank ||
      source.latestGeneration != task.generation || source.latestLength != task.length || source.latestCrc != task.crc)
    return false;
  return dsSnapshotRead(source, offset, output, length);
}

// The owner retains both snapshot objects, their shared device, and exclusive
// destination write ownership until terminal status. Device regions must be
// physically disjoint, including aliases not detectable through callbacks.
boolean dsSnapshotCopyBegin(DsSnapshotCopy& task, DsSnapshot& source, DsSnapshot& destination) {
  if (task.status != DS_COPY_IDLE && task.status != DS_COPY_DONE &&
      task.status != DS_COPY_CANCELLED && task.status != DS_COPY_FAILED) return false;
  if (&source == &destination || source.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(source) ||
      source.pins == 255 || source.device.context != destination.device.context ||
      source.device.read != destination.device.read || source.device.write != destination.device.write ||
      (source.device.base < destination.device.base + destination.device.size &&
       destination.device.base < source.device.base + source.device.size)) return false;
  task.source = &source;
  task.destination = &destination;
  task.generation = source.latestGeneration;
  task.length = source.latestLength;
  task.crc = source.latestCrc;
  task.bank = source.latestBank;
  task.pinned = task.commitAttempted = task.failed = false;
  if (!dsSnapshotBeginWrite(destination, task.length, dsSnapshotCopySource, &task)) return false;
  ++source.pins;
  task.pinned = true;
  task.status = DS_COPY_WRITING;
  return true;
}

static void dsSnapshotCopyRelease(DsSnapshotCopy& task) {
  if (task.pinned && task.source && task.source->pins) --task.source->pins;
  task.pinned = false;
}

boolean dsSnapshotCopyCancel(DsSnapshotCopy& task) {
  if (task.commitAttempted || (task.status != DS_COPY_WRITING && task.status != DS_COPY_VERIFYING &&
      task.status != DS_COPY_PUBLISHING)) return false;
  task.status = DS_COPY_CANCELLING;
  return true;
}

DsSnapshotCopyStatus dsSnapshotCopyService(DsSnapshotCopy& task) {
  if (!task.source || !task.destination) return task.status;
  DsSnapshot& destination = *task.destination;
  if (task.status == DS_COPY_WRITING) {
    if (destination.status != DS_SNAPSHOT_WRITING) {
      dsSnapshotCopyRelease(task);
      task.status = DS_COPY_FAILED;
    }
    else if (dsSnapshotWriteService(destination) && destination.status == DS_SNAPSHOT_DONE) {
      if (~destination.crc != task.crc || !dsSnapshotBeginVerify(destination)) {
        task.failed = true;
        task.status = DS_COPY_CANCELLING;
      }
      else task.status = DS_COPY_VERIFYING;
    }
  }
  else if (task.status == DS_COPY_VERIFYING) {
    if (destination.status != DS_SNAPSHOT_VERIFYING) {
      dsSnapshotCopyRelease(task);
      task.status = DS_COPY_FAILED;
    }
    else if (dsSnapshotVerifyService(destination)) {
      if (destination.status == DS_SNAPSHOT_VERIFIED) task.status = DS_COPY_PUBLISHING;
      else if (destination.status != DS_SNAPSHOT_VERIFYING) {
        dsSnapshotCopyRelease(task);
        task.status = DS_COPY_FAILED;
      }
    }
  }
  else if (task.status == DS_COPY_PUBLISHING && !destination.pins) {
    task.commitAttempted = true;
    if (dsSnapshotPublish(destination)) {
      dsSnapshotCopyRelease(task);
      task.status = DS_COPY_DONE;
    }
  }
  else if (task.status == DS_COPY_CANCELLING && dsSnapshotAbort(destination)) {
    dsSnapshotCopyRelease(task);
    task.status = task.failed ? DS_COPY_FAILED : DS_COPY_CANCELLED;
  }
  return task.status;
}
