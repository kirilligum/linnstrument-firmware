/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSongCoreApplyInit(DsSongCoreApplyTask& task) { memset(&task, 0, sizeof(task)); }

static DsSongCoreApplyStatus dsSongCoreApplyFinish(DsSongCoreApplyTask& task, DsSongCoreApplyStatus status) {
  task.inspection->image->inUse = false;
  task.inspection->lease->inUse = false;
  task.status = status;
  return status;
}

// Applies only DSC1 to an exclusively owned, stopped, quarantined candidate.
// The caller must prevent all producers, MIDI output and concurrent mutations.
// On failure or cancellation the candidate may be partially modified and must
// be discarded; this does not activate the candidate or apply other blocks.
boolean dsSongCoreApplyBegin(DsSongCoreApplyTask& task, DsSongInspectTask& inspection,
                             DsEngine& candidate, boolean quarantined) {
  if (task.status == DS_CORE_APPLY_RUNNING || !dsSongCandidateGuard(inspection, candidate, quarantined)) return false;
  const void* objects[] = {&inspection, &candidate, inspection.image, inspection.scratch, inspection.lease, inspection.lease->snapshot};
  const size_t sizes[] = {sizeof(inspection), sizeof(candidate), sizeof(*inspection.image), sizeof(*inspection.scratch),
    sizeof(*inspection.lease), sizeof(*inspection.lease->snapshot)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(&task, sizeof(task), objects[i], sizes[i])) return false;
  if (!dsCoreSettingsDecode(candidate, inspection.scratch->core, inspection.image->core, sizeof(inspection.image->core))) return false;
  task.inspection = &inspection;
  task.engine = &candidate;
  task.cursor = 0;
  task.status = DS_CORE_APPLY_RUNNING;
  inspection.image->inUse = true;
  inspection.lease->inUse = true;
  return true;
}

boolean dsSongCoreApplyCancel(DsSongCoreApplyTask& task) {
  if (task.status != DS_CORE_APPLY_RUNNING) return false;
  dsSongCoreApplyFinish(task, DS_CORE_APPLY_CANCELLED);
  return true;
}

DsSongCoreApplyStatus dsSongCoreApplyService(DsSongCoreApplyTask& task) {
  if (task.status != DS_CORE_APPLY_RUNNING) return task.status;
  if (!dsSongCandidateIdle(*task.engine)) return dsSongCoreApplyFinish(task, DS_CORE_APPLY_FAILED);
  if (!dsSnapshotSliceLeaseRead(task.inspection->lease, 0, NULL, 0)) {
    if (task.inspection->lease->status == DS_CANONICAL_WAIT) return task.status;
    return dsSongCoreApplyFinish(task, DS_CORE_APPLY_FAILED);
  }
  DsParamCall result = dsSongCoreApplyValue(*task.engine, task.cursor, task.inspection->scratch->core.values[task.cursor]);
  if (result == DS_PARAM_BUSY) return task.status;
  if (result != DS_PARAM_READY) return dsSongCoreApplyFinish(task, DS_CORE_APPLY_FAILED);
  if (++task.cursor == DS_CORE_SETTINGS_COUNT) return dsSongCoreApplyFinish(task, DS_CORE_APPLY_DONE);
  return task.status;
}

DsParamCall dsSongCoreApplyValue(DsEngine& engine, uint8_t index, double value) {
  uint16_t target = dsCoreSettingsTargets[index];
  byte* voice = NULL;
  if (dsEngineVoiceTarget(engine, target, voice))
    return dsEngineSetRawVoice(engine, target, (byte)value) ? DS_PARAM_READY : DS_PARAM_ERROR;
  return dsEngineParamSet(&engine, target, false, value);
}
