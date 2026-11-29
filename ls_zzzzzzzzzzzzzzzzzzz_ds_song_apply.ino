/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongApplyInit(DsSongApplyTask& task) { memset(&task, 0, sizeof(task)); }

// The candidate remains quarantined and exclusively owned for the entire task.
// Failure or cancellation may leave it partially changed: discard it and
// recover the previously published root before exposing any surface or MIDI.
boolean dsSongApplyBegin(DsSongApplyTask& task, DsSongInspectTask& inspection,
                         DsEngine& candidate, boolean quarantined) {
  if ((task.status >= DS_SONG_APPLY_CORE && task.status <= DS_SONG_APPLY_MODULATION) ||
      !dsSongCandidateGuard(inspection, candidate, quarantined)) return false;
  const void* objects[] = {&inspection, &candidate, inspection.image, inspection.scratch, inspection.lease, inspection.lease->snapshot};
  const size_t sizes[] = {sizeof(inspection), sizeof(candidate), sizeof(*inspection.image), sizeof(*inspection.scratch),
    sizeof(*inspection.lease), sizeof(*inspection.lease->snapshot)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(&task, sizeof(task), objects[i], sizes[i])) return false;
  if (!dsSongCoreApplyBegin(task.core, inspection, candidate, true)) return false;
  task.inspection = &inspection;
  task.candidate = &candidate;
  task.status = DS_SONG_APPLY_CORE;
  return true;
}

boolean dsSongApplyCancel(DsSongApplyTask& task) {
  if (task.status < DS_SONG_APPLY_CORE || task.status > DS_SONG_APPLY_MODULATION) return false;
  if (task.status == DS_SONG_APPLY_CORE && !dsSongCoreApplyCancel(task.core)) return false;
  task.status = DS_SONG_APPLY_CANCELLED;
  return true;
}

DsSongApplyStatus dsSongApplyService(DsSongApplyTask& task) {
  if (task.status < DS_SONG_APPLY_CORE || task.status > DS_SONG_APPLY_MODULATION) return task.status;
  if (task.status == DS_SONG_APPLY_CORE) {
    DsSongCoreApplyStatus status = dsSongCoreApplyService(task.core);
    if (status == DS_CORE_APPLY_DONE) task.status = DS_SONG_APPLY_PATTERN;
    else if (status != DS_CORE_APPLY_RUNNING) task.status = DS_SONG_APPLY_FAILED;
  }
  else if (task.status == DS_SONG_APPLY_PATTERN)
    task.status = dsSongPatternApply(*task.inspection, *task.candidate, true) ? DS_SONG_APPLY_AUX : DS_SONG_APPLY_FAILED;
  else if (task.status == DS_SONG_APPLY_AUX)
    task.status = dsSongAuxApply(*task.inspection, *task.candidate, true) ? DS_SONG_APPLY_MODULATION : DS_SONG_APPLY_FAILED;
  else if (task.status == DS_SONG_APPLY_MODULATION)
    task.status = dsSongModulationApply(*task.inspection, *task.candidate, true) ? DS_SONG_APPLY_DONE : DS_SONG_APPLY_FAILED;
  return task.status;
}
