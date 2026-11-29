/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsLiveChordRotationInit(DsLiveChordRotation& task) { memset(&task, 0, sizeof(task)); }

// The caller owns the task and snapshot until completion. Callbacks must not
// reenter the engine, snapshot, or this coordinator.
boolean dsLiveChordRotationBegin(DsLiveChordRotation& task, DsEngine& engine, DsSnapshot& store,
                                  uint32_t patternOffset, uint32_t chordOffset, byte pattern,
                                  int32_t offset, boolean loop) {
  if ((task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
       task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
       task.status != DS_LIVE_CHORD_FAILED) || pattern > 3 ||
      engine.chord.lengths[pattern] < 1 || engine.chord.lengths[pattern] > 16 ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      patternOffset > store.latestLength || 64 > store.latestLength - patternOffset) return false;
  byte source[16];
  if (!dsSnapshotRead(store, patternOffset + pattern * 16, source, sizeof(source)) ||
      memcmp(source, engine.chord.steps[pattern], sizeof(source))) return false;
  byte length = loop ? engine.chord.lengths[pattern] : 16;
  byte rotation = dsTransformWrap(offset, length);
  if (!rotation) return false;
  memcpy(task.expected, source, sizeof(source));
  memcpy(task.rotated, source, sizeof(source));
  for (byte i = 0; i < length; ++i) task.rotated[(i + rotation) % length] = source[i];
  dsEventEditInit(task.edit);
  if (!dsChordSnapshotRotationBegin(task.edit, store, patternOffset, chordOffset, pattern, length, offset)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.pattern = pattern;
  task.patternLength = engine.chord.lengths[pattern];
  task.customEdit = false;
  task.status = DS_LIVE_CHORD_RUNNING;
  return true;
}

boolean dsLiveChordTransposeBegin(DsLiveChordRotation& task, DsEngine& engine, DsSnapshot& store,
                                   uint32_t patternOffset, uint32_t chordOffset, byte pattern) {
  if ((task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
       task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
       task.status != DS_LIVE_CHORD_FAILED) || pattern > 3 ||
      engine.chord.lengths[pattern] < 1 || engine.chord.lengths[pattern] > 16 ||
      store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      patternOffset > store.latestLength || 64 > store.latestLength - patternOffset) return false;
  byte source[16];
  if (!dsSnapshotRead(store, patternOffset + pattern * 16, source, sizeof(source)) ||
      memcmp(source, engine.chord.steps[pattern], sizeof(source))) return false;
  memcpy(task.expected, source, sizeof(source));
  for (byte i = 0; i < sizeof(source); ++i)
    task.rotated[i] = !source[i] ? 0 : source[i] <= 7 ? source[i] + 7 : source[i] - 7;
  dsEventEditInit(task.edit);
  if (!dsChordSnapshotTransposeBegin(task.edit, store, patternOffset, chordOffset, pattern)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.pattern = pattern;
  task.patternLength = engine.chord.lengths[pattern];
  task.customEdit = false;
  task.status = DS_LIVE_CHORD_RUNNING;
  return true;
}

// The chord-only bank is independent of the pattern bank. Its old snapshot
// remains readable until the verified candidate can be published safely.
boolean dsLiveCustomChordBegin(DsLiveChordRotation& task, DsEngine& engine, DsSnapshot& store,
    uint32_t chordOffset, byte scale, byte pattern, byte degree, byte step, byte name, uint32_t intervals) {
  if (task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
      task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
      task.status != DS_LIVE_CHORD_FAILED) return false;
  dsEventEditInit(task.edit);
  if (!dsChordEditBegin(task.edit, store, chordOffset, scale, pattern, degree, step, name, intervals)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.customEdit = true;
  task.status = DS_LIVE_CHORD_RUNNING;
  return true;
}

boolean dsLiveChordPropagationBegin(DsLiveChordRotation& task, DsEngine& engine, DsSnapshot& store,
                                     uint32_t chordOffset, byte scale, byte pattern, byte degree, byte step) {
  if (task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
      task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
      task.status != DS_LIVE_CHORD_FAILED) return false;
  dsEventEditInit(task.edit);
  if (!dsChordPropagationBegin(task.edit, store, chordOffset, scale, pattern, degree, step)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.customEdit = true;
  task.status = DS_LIVE_CHORD_RUNNING;
  return true;
}

boolean dsLiveChordPropagationValueBegin(DsLiveChordRotation& task, DsEngine& engine, DsSnapshot& store,
                                          uint32_t chordOffset, byte scale, byte degree, byte name, uint32_t intervals) {
  if (task.status != DS_LIVE_CHORD_IDLE && task.status != DS_LIVE_CHORD_DONE &&
      task.status != DS_LIVE_CHORD_CANCELLED && task.status != DS_LIVE_CHORD_CONFLICT &&
      task.status != DS_LIVE_CHORD_FAILED) return false;
  dsEventEditInit(task.edit);
  if (!dsChordPropagationValueBegin(task.edit, store, chordOffset, scale, degree, name, intervals)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.customEdit = true;
  task.status = DS_LIVE_CHORD_RUNNING;
  return true;
}

boolean dsLiveChordRotationCancel(DsLiveChordRotation& task) {
  if (task.status != DS_LIVE_CHORD_RUNNING || !dsEventEditCancel(task.edit)) return false;
  task.status = DS_LIVE_CHORD_CANCELLING;
  return true;
}

DsLiveChordStatus dsLiveChordRotationService(DsLiveChordRotation& task) {
  if (!task.engine || !task.edit.snapshot) return task.status;
  DsSnapshot& store = *task.edit.snapshot;
  if (task.status == DS_LIVE_CHORD_RUNNING && task.edit.status == DS_EVENT_EDIT_WAITING) {
    if (!task.customEdit && (task.engine->chord.lengths[task.pattern] != task.patternLength ||
        memcmp(task.expected, task.engine->chord.steps[task.pattern], sizeof(task.expected)))) {
      if (dsEventEditCancel(task.edit)) task.status = DS_LIVE_CHORD_CONFLICT_CANCELLING;
      else task.status = DS_LIVE_CHORD_FAILED;
      return task.status;
    }
    if (store.pins || task.engine->runtime.lattice.pulsing || dsSurfaceRuntimeBusy()) return task.status;
    if (!dsSnapshotPublish(store)) return task.status;
    if (!task.customEdit) memcpy(task.engine->chord.steps[task.pattern], task.rotated, sizeof(task.rotated));
    task.edit.status = DS_EVENT_EDIT_DONE;
    task.status = DS_LIVE_CHORD_DONE;
  }
  else if (task.status == DS_LIVE_CHORD_RUNNING || task.status == DS_LIVE_CHORD_CANCELLING ||
           task.status == DS_LIVE_CHORD_CONFLICT_CANCELLING) {
    DsEventEditStatus result = dsEventEditService(task.edit);
    if (result == DS_EVENT_EDIT_FAILED) task.status = DS_LIVE_CHORD_FAILED;
    else if (result == DS_EVENT_EDIT_CANCELLED) task.status =
      task.status == DS_LIVE_CHORD_CONFLICT_CANCELLING ? DS_LIVE_CHORD_CONFLICT : DS_LIVE_CHORD_CANCELLED;
    else if (result == DS_EVENT_EDIT_DONE) task.status = DS_LIVE_CHORD_FAILED;
  }
  return task.status;
}
