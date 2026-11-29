/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSnapshotStreamInit(DsSnapshotStream& task) { memset(&task, 0, sizeof(task)); }

// The caller owns the destination exclusively and retains immutable, pinned,
// disjoint source sections until a terminal state. This coordinator does not
// acquire source pins or validate the semantic content of a song.
boolean dsSnapshotStreamBeginSource(DsSnapshotStream& task, DsSnapshot& destination,
                                    DsStoreRead read, void* context, uint32_t length) {
  if (task.status != DS_STREAM_IDLE && task.status != DS_STREAM_DONE &&
      task.status != DS_STREAM_CANCELLED && task.status != DS_STREAM_FAILED) return false;
  if (!read || !context || !length || !dsSnapshotBeginWrite(destination, length, read, context)) return false;
  task.destination = &destination;
  task.sourceContext = context;
  task.failed = task.commitAttempted = false;
  task.status = DS_STREAM_WRITING;
  return true;
}

boolean dsSnapshotStreamBegin(DsSnapshotStream& task, DsSnapshot& destination, DsJoinedSource& source) {
  if (!source.count || !source.length) return false;
  return dsSnapshotStreamBeginSource(task, destination, dsJoinedSourceRead, &source, source.length);
}

// A caller detecting corrupt source data can fail instead of retrying forever.
boolean dsSnapshotStreamCancel(DsSnapshotStream& task, boolean failed) {
  if (task.commitAttempted || (task.status != DS_STREAM_WRITING && task.status != DS_STREAM_VERIFYING &&
      task.status != DS_STREAM_PUBLISHING)) return false;
  task.failed = failed;
  task.status = DS_STREAM_CANCELLING;
  return true;
}

DsSnapshotStreamStatus dsSnapshotStreamService(DsSnapshotStream& task) {
  if (!task.destination || !task.sourceContext) return task.status;
  DsSnapshot& destination = *task.destination;
  if (task.status == DS_STREAM_WRITING) {
    if (destination.status != DS_SNAPSHOT_WRITING) task.status = DS_STREAM_FAILED;
    else if (dsSnapshotWriteService(destination) && destination.status == DS_SNAPSHOT_DONE) {
      if (dsSnapshotBeginVerify(destination)) task.status = DS_STREAM_VERIFYING;
      else { task.failed = true; task.status = DS_STREAM_CANCELLING; }
    }
  }
  else if (task.status == DS_STREAM_VERIFYING) {
    if (destination.status != DS_SNAPSHOT_VERIFYING) task.status = DS_STREAM_FAILED;
    else if (dsSnapshotVerifyService(destination)) {
      if (destination.status == DS_SNAPSHOT_VERIFIED) task.status = DS_STREAM_PUBLISHING;
      else if (destination.status != DS_SNAPSHOT_VERIFYING) task.status = DS_STREAM_FAILED;
    }
  }
  else if (task.status == DS_STREAM_PUBLISHING && !destination.pins) {
    task.commitAttempted = true;
    if (dsSnapshotPublish(destination)) task.status = DS_STREAM_DONE;
  }
  else if (task.status == DS_STREAM_CANCELLING && dsSnapshotAbort(destination))
    task.status = task.failed ? DS_STREAM_FAILED : DS_STREAM_CANCELLED;
  return task.status;
}
