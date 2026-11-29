/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Initialize only when no task is using this phase or its delegate.
boolean dsEventSnapshotPhaseInit(DsEventSnapshotPhase& phase, DsSnapshot& snapshot,
                                 uint32_t eventOffset, const DsEventAsyncOps& delegate) {
  if (!delegate.draw || !delegate.begin || !delegate.poll || !delegate.cancel) return false;
  DsEventAsyncOps checked = delegate;
  memset(&phase, 0, sizeof(phase));
  phase.snapshot = &snapshot;
  phase.eventOffset = eventOffset;
  phase.delegate = checked;
  return true;
}

static DsEventRead dsEventSnapshotPhaseRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  return dsEventSnapshotRead(&((DsEventSnapshotPhase*)raw)->reader, segment, step, lane, event);
}
static byte dsEventSnapshotPhaseDraw(void* raw, byte maximum) {
  DsEventSnapshotPhase& phase = *(DsEventSnapshotPhase*)raw;
  return phase.delegate.draw(phase.delegate.context, maximum);
}
static DsEventOperationResult dsEventSnapshotPhaseBegin(void* raw, DsEngine& engine, const DsEventRecord& event) {
  DsEventSnapshotPhase& phase = *(DsEventSnapshotPhase*)raw;
  return phase.delegate.begin(phase.delegate.context, engine, event);
}
static DsEventOperationProgress dsEventSnapshotPhasePoll(void* raw, DsEngine& engine) {
  DsEventSnapshotPhase& phase = *(DsEventSnapshotPhase*)raw;
  return phase.delegate.poll(phase.delegate.context, engine);
}
static void dsEventSnapshotPhaseCancel(void* raw) {
  DsEventSnapshotPhase& phase = *(DsEventSnapshotPhase*)raw;
  phase.delegate.cancel(phase.delegate.context);
}
static DsEventOperationResult dsEventSnapshotPhaseLease(void* raw, DsEngine& engine, boolean acquire) {
  DsEventSnapshotPhase& phase = *(DsEventSnapshotPhase*)raw;
  if (!phase.snapshot) return DS_EVENT_OP_FAILED;
  if (acquire) {
    if (phase.owner || phase.reader.snapshot) return DS_EVENT_OP_BUSY;
    DsSnapshotStatus status = phase.snapshot->status;
    if (status == DS_SNAPSHOT_SCANNING || status == DS_SNAPSHOT_SELECTING || status == DS_SNAPSHOT_COMMITTING ||
        ((status == DS_SNAPSHOT_WRITING || status == DS_SNAPSHOT_DONE || status == DS_SNAPSHOT_VERIFYING ||
          status == DS_SNAPSHOT_VERIFIED) && !phase.snapshot->found))
      return DS_EVENT_OP_BUSY;
    if (dsSnapshotReadable(*phase.snapshot) && phase.snapshot->pins == 255) return DS_EVENT_OP_BUSY;
    if (!dsEventSnapshotBind(phase.reader, *phase.snapshot, phase.eventOffset)) return DS_EVENT_OP_FAILED;
    if (phase.delegate.lease) {
      DsEventOperationResult result = phase.delegate.lease(phase.delegate.context, engine, true);
      if (result != DS_EVENT_OP_ACCEPTED) {
        dsEventSnapshotUnbind(phase.reader);
        return result;
      }
    }
    phase.owner = &engine;
    return DS_EVENT_OP_ACCEPTED;
  }
  if (phase.owner != &engine || !phase.reader.snapshot) return DS_EVENT_OP_FAILED;
  DsEventOperationResult result = phase.delegate.lease ? phase.delegate.lease(phase.delegate.context, engine, false) : DS_EVENT_OP_ACCEPTED;
  if (!dsEventSnapshotUnbind(phase.reader)) result = DS_EVENT_OP_FAILED;
  phase.owner = NULL;
  return result;
}

DsEventAsyncOps dsEventSnapshotPhaseOperations(DsEventSnapshotPhase& phase) {
  DsEventAsyncOps result = {&phase, dsEventSnapshotPhaseRead, dsEventSnapshotPhaseDraw,
    dsEventSnapshotPhaseBegin, dsEventSnapshotPhasePoll, dsEventSnapshotPhaseCancel, dsEventSnapshotPhaseLease};
  return result;
}
