/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The owner must load and validate manifest from metadata, reserve the same
// backing device, and keep all objects alive until the phase is released.
boolean dsMappedEventPhaseInit(DsMappedEventPhase& phase, DsSnapshot& metadata, DsSnapshot& backing,
                               DsMappedManifest& manifest, const DsEventAsyncOps& delegate) {
  if (!delegate.draw || !delegate.begin || !delegate.poll || !delegate.cancel || &metadata == &backing ||
      metadata.status != DS_SNAPSHOT_READY || metadata.latestLength != DS_MAPPED_MANIFEST_BYTES ||
      !dsMappedManifestMatches(manifest, backing)) return false;
  DsEventAsyncOps checked = delegate;
  memset(&phase, 0, sizeof(phase));
  phase.metadata = &metadata;
  phase.backing = &backing;
  phase.manifest = &manifest;
  phase.delegate = checked;
  return true;
}

static DsEventRead dsMappedEventPhaseRead(void* raw, byte segment, byte step, byte lane, DsEventRecord& event) {
  return dsMappedEventReaderRead(&((DsMappedEventPhase*)raw)->reader, segment, step, lane, event);
}
static byte dsMappedEventPhaseDraw(void* raw, byte maximum) {
  DsMappedEventPhase& phase = *(DsMappedEventPhase*)raw;
  return phase.delegate.draw(phase.delegate.context, maximum);
}
static DsEventOperationResult dsMappedEventPhaseBegin(void* raw, DsEngine& engine, const DsEventRecord& event) {
  DsMappedEventPhase& phase = *(DsMappedEventPhase*)raw;
  return phase.delegate.begin(phase.delegate.context, engine, event);
}
static DsEventOperationProgress dsMappedEventPhasePoll(void* raw, DsEngine& engine) {
  DsMappedEventPhase& phase = *(DsMappedEventPhase*)raw;
  return phase.delegate.poll(phase.delegate.context, engine);
}
static void dsMappedEventPhaseCancel(void* raw) {
  DsMappedEventPhase& phase = *(DsMappedEventPhase*)raw;
  phase.delegate.cancel(phase.delegate.context);
}
static DsEventOperationResult dsMappedEventPhaseLease(void* raw, DsEngine& engine, boolean acquire) {
  DsMappedEventPhase& phase = *(DsMappedEventPhase*)raw;
  if (!phase.metadata || !phase.backing || !phase.manifest) return DS_EVENT_OP_FAILED;
  if (acquire) {
    if (phase.publishBarrier) return DS_EVENT_OP_BUSY;
    if (phase.owner || phase.reader.backing.snapshot) return DS_EVENT_OP_BUSY;
    if (!dsSnapshotReadable(*phase.metadata)) {
      DsSnapshotStatus status = phase.metadata->status;
      return status == DS_SNAPSHOT_SCANNING || status == DS_SNAPSHOT_SELECTING ||
        status == DS_SNAPSHOT_COMMITTING ? DS_EVENT_OP_BUSY : DS_EVENT_OP_FAILED;
    }
    if (phase.backing->status == DS_SNAPSHOT_SCANNING || phase.backing->status == DS_SNAPSHOT_SELECTING ||
        phase.backing->status == DS_SNAPSHOT_COMMITTING) return DS_EVENT_OP_BUSY;
    if (phase.metadata->pins == 255 || phase.backing->pins == 255) return DS_EVENT_OP_BUSY;
    ++phase.metadata->pins;
    if (!dsMappedManifestMatches(*phase.manifest, *phase.backing) ||
        !dsMappedEventReaderBind(phase.reader, *phase.backing, phase.manifest->eventOffset, phase.manifest->map)) {
      --phase.metadata->pins;
      return DS_EVENT_OP_FAILED;
    }
    if (phase.delegate.lease) {
      DsEventOperationResult result = phase.delegate.lease(phase.delegate.context, engine, true);
      if (result != DS_EVENT_OP_ACCEPTED) {
        dsMappedEventReaderUnbind(phase.reader);
        --phase.metadata->pins;
        return result;
      }
    }
    phase.owner = &engine;
    return DS_EVENT_OP_ACCEPTED;
  }
  if (phase.owner != &engine || !phase.reader.backing.snapshot || !phase.metadata->pins) return DS_EVENT_OP_FAILED;
  DsEventOperationResult result = phase.delegate.lease ? phase.delegate.lease(phase.delegate.context, engine, false) : DS_EVENT_OP_ACCEPTED;
  if (!dsMappedEventReaderUnbind(phase.reader)) result = DS_EVENT_OP_FAILED;
  --phase.metadata->pins;
  phase.owner = NULL;
  return result;
}

DsEventAsyncOps dsMappedEventPhaseOperations(DsMappedEventPhase& phase) {
  DsEventAsyncOps result = {&phase, dsMappedEventPhaseRead, dsMappedEventPhaseDraw,
    dsMappedEventPhaseBegin, dsMappedEventPhasePoll, dsMappedEventPhaseCancel, dsMappedEventPhaseLease};
  return result;
}
