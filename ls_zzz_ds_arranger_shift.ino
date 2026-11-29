/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The task and engine must remain alive. Snapshot writes, scans and publication
// belong to this task until it finishes. Do not call from engine callbacks.
void dsLiveArrangerShiftInit(DsLiveArrangerShift& task) { memset(&task, 0, sizeof(task)); }

boolean dsLiveArrangerShiftBegin(DsLiveArrangerShift& task, DsEngine& engine, DsSnapshot& store,
                                 uint32_t arrangerOffset, uint32_t eventOffset, byte position, int8_t amount) {
  if (task.status != DS_LIVE_SHIFT_IDLE && task.status != DS_LIVE_SHIFT_DONE &&
      task.status != DS_LIVE_SHIFT_CANCELLED && task.status != DS_LIVE_SHIFT_CONFLICT &&
      task.status != DS_LIVE_SHIFT_FAILED) return false;
  if (store.status != DS_SNAPSHOT_READY || !dsSnapshotReadable(store) ||
      arrangerOffset > store.latestLength || 64 > store.latestLength - arrangerOffset) return false;
  byte source[64];
  if (!dsSnapshotRead(store, arrangerOffset, source, sizeof(source)) ||
      memcmp(source, engine.arranger.raw, sizeof(source))) return false;
  for (byte i = 0; i < 64; ++i) {
    int16_t from = dsArrangerShiftSource(i, position, amount);
    if (from == -2) return false;
    task.shifted[i] = from < 0 ? 0 : source[from];
  }
  memcpy(task.expected, source, sizeof(source));
  dsEventEditInit(task.edit);
  if (!dsArrangerShiftBegin(task.edit, store, arrangerOffset, eventOffset, position, amount)) return false;
  task.edit.publishOwned = true;
  task.engine = &engine;
  task.status = DS_LIVE_SHIFT_RUNNING;
  return true;
}

boolean dsLiveArrangerShiftCancel(DsLiveArrangerShift& task) {
  if (task.status != DS_LIVE_SHIFT_RUNNING || !dsEventEditCancel(task.edit)) return false;
  task.status = DS_LIVE_SHIFT_CANCELLING;
  return true;
}

// Device callbacks must not reenter the engine. Waiting for both pins and the
// active lattice pulse keeps an event phase on one version.
DsLiveShiftStatus dsLiveArrangerShiftService(DsLiveArrangerShift& task) {
  if (!task.engine || !task.edit.snapshot) return task.status;
  DsSnapshot& store = *task.edit.snapshot;
  if (task.status == DS_LIVE_SHIFT_RUNNING && task.edit.status == DS_EVENT_EDIT_WAITING) {
    if (memcmp(task.expected, task.engine->arranger.raw, sizeof(task.expected))) {
      if (dsEventEditCancel(task.edit)) task.status = DS_LIVE_SHIFT_CONFLICT_CANCELLING;
      else task.status = DS_LIVE_SHIFT_FAILED;
      return task.status;
    }
    if (store.pins || task.engine->runtime.lattice.pulsing || dsSurfaceRuntimeBusy()) return task.status;
    DsArranger candidate = task.engine->arranger;
    memcpy(candidate.raw, task.shifted, sizeof(candidate.raw));
    if (!dsArrangerRebuild(candidate, task.engine->chord.activePattern + 1)) {
      if (dsEventEditCancel(task.edit)) task.status = DS_LIVE_SHIFT_CONFLICT_CANCELLING;
      else task.status = DS_LIVE_SHIFT_FAILED;
      return task.status;
    }
    if (!dsSnapshotPublish(store)) return task.status;
    task.engine->arranger = candidate;
    task.edit.status = DS_EVENT_EDIT_DONE;
    task.status = DS_LIVE_SHIFT_DONE;
  }
  else if (task.status == DS_LIVE_SHIFT_RUNNING || task.status == DS_LIVE_SHIFT_CANCELLING ||
           task.status == DS_LIVE_SHIFT_CONFLICT_CANCELLING) {
    DsEventEditStatus result = dsEventEditService(task.edit);
    if (result == DS_EVENT_EDIT_FAILED) task.status = DS_LIVE_SHIFT_FAILED;
    else if (result == DS_EVENT_EDIT_CANCELLED) task.status =
      task.status == DS_LIVE_SHIFT_CONFLICT_CANCELLING ? DS_LIVE_SHIFT_CONFLICT : DS_LIVE_SHIFT_CANCELLED;
    else if (result == DS_EVENT_EDIT_DONE) task.status = DS_LIVE_SHIFT_FAILED;
  }
  return task.status;
}
