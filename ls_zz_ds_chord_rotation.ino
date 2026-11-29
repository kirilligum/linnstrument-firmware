/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/functions.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

void dsChordRotationInit(DsChordRotation& task) {
  memset(&task, 0, sizeof(task));
}

// The store must exclude writes to the selected pattern until commit or abort.
boolean dsChordRotationBegin(DsChordRotation& task, const DsEngineChord& chord,
                             byte pattern, int32_t offset, boolean loop,
                             const DsChordEditStore& store) {
  if (task.status == DS_CHORD_ROTATION_BEGIN || task.status == DS_CHORD_ROTATION_STAGE ||
      task.status == DS_CHORD_ROTATION_COMMIT || pattern > 3 ||
      chord.lengths[pattern] < 1 || chord.lengths[pattern] > 16 ||
      !store.begin || !store.stage || !store.commit || !store.abort) return false;
  task.store = store;
  task.pattern = pattern;
  task.patternLength = chord.lengths[pattern];
  task.length = loop ? task.patternLength : 16;
  task.rotation = dsTransformWrap(offset, task.length);
  task.next = 0;
  memcpy(task.original, chord.steps[pattern], sizeof(task.original));
  memcpy(task.rotated, task.original, sizeof(task.rotated));
  for (byte i = 0; i < task.length; ++i)
    task.rotated[(i + task.rotation) % task.length] = task.original[i];
  task.status = task.rotation ? DS_CHORD_ROTATION_BEGIN : DS_CHORD_ROTATION_DONE;
  return true;
}

void dsChordRotationCancel(DsChordRotation& task) {
  if (task.status == DS_CHORD_ROTATION_BEGIN || task.status == DS_CHORD_ROTATION_STAGE ||
      task.status == DS_CHORD_ROTATION_COMMIT) {
    task.store.abort(task.store.context);
    task.status = DS_CHORD_ROTATION_FAILED;
  }
}

DsChordRotationStatus dsChordRotationService(DsChordRotation& task, DsEngineChord& chord) {
  if (task.status != DS_CHORD_ROTATION_BEGIN && task.status != DS_CHORD_ROTATION_STAGE &&
      task.status != DS_CHORD_ROTATION_COMMIT) return task.status;
  if (chord.lengths[task.pattern] != task.patternLength ||
      memcmp(chord.steps[task.pattern], task.original, sizeof(task.original))) {
    dsChordRotationCancel(task);
    return task.status;
  }
  DsChordEditResult result;
  if (task.status == DS_CHORD_ROTATION_BEGIN) {
    result = task.store.begin(task.store.context, task.pattern);
    if (result == DS_CHORD_EDIT_READY) task.status = DS_CHORD_ROTATION_STAGE;
  }
  else if (task.status == DS_CHORD_ROTATION_STAGE) {
    byte source = (task.next + task.length - task.rotation) % task.length;
    result = task.store.stage(task.store.context, task.next, source);
    if (result == DS_CHORD_EDIT_READY && ++task.next == task.length)
      task.status = DS_CHORD_ROTATION_COMMIT;
  }
  else {
    result = task.store.commit(task.store.context);
    if (result == DS_CHORD_EDIT_READY) {
      memcpy(chord.steps[task.pattern], task.rotated, sizeof(task.rotated));
      task.status = DS_CHORD_ROTATION_DONE;
    }
  }
  if (result != DS_CHORD_EDIT_READY && result != DS_CHORD_EDIT_BUSY)
    dsChordRotationCancel(task);
  return task.status;
}
