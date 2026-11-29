/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>

void dsSongTransactionInit(DsSongTransaction& task) { memset(&task, 0, sizeof(task)); }

// The staging snapshot is already committed and inspected. No live engine,
// surface or other writer may access these objects or regions until terminal
// status. Failure leaves prepared banks and a partial candidate: discard the
// candidate and recover the old root before exposing anything to the player.
boolean dsSongTransactionBegin(DsSongTransaction& task, DsSongInspectTask& inspection,
    DsEngine& candidate, DsSnapshot* const* stores, boolean quarantined) {
  if ((task.status >= DS_SONG_TX_EVENTS && task.status <= DS_SONG_TX_ROOT) ||
      task.status == DS_SONG_TX_RECOVERING || !stores ||
      !dsSongCandidateGuard(inspection, candidate, quarantined) ||
      dsStoreOverlaps(&task, sizeof(task), &inspection, sizeof(inspection)) ||
      dsStoreOverlaps(&task, sizeof(task), &candidate, sizeof(candidate)) ||
      dsStoreOverlaps(&task, sizeof(task), inspection.image, sizeof(*inspection.image)) ||
      dsStoreOverlaps(&task, sizeof(task), inspection.scratch, sizeof(*inspection.scratch)) ||
      dsStoreOverlaps(&task, sizeof(task), inspection.lease, sizeof(*inspection.lease)) ||
      dsStoreOverlaps(&task, sizeof(task), stores, 5 * sizeof(*stores))) return false;
  for (byte i = 0; i < 5; ++i) {
    DsSnapshot* s = stores[i];
    if (!s || (s->status != DS_SNAPSHOT_READY && s->status != DS_SNAPSHOT_EMPTY) ||
        dsStoreOverlaps(&task, sizeof(task), s, sizeof(*s)) ||
        dsStoreOverlaps(&inspection, sizeof(inspection), s, sizeof(*s)) ||
        dsStoreOverlaps(&candidate, sizeof(candidate), s, sizeof(*s)) ||
        dsStoreOverlaps(inspection.image, sizeof(*inspection.image), s, sizeof(*s)) ||
        dsStoreOverlaps(inspection.scratch, sizeof(*inspection.scratch), s, sizeof(*s)) ||
        dsStoreOverlaps(inspection.lease, sizeof(*inspection.lease), s, sizeof(*s)) ||
        dsStoreOverlaps(stores, 5 * sizeof(*stores), s, sizeof(*s)) ||
        s->device.context != stores[0]->device.context || s->device.read != stores[0]->device.read ||
        s->device.write != stores[0]->device.write) return false;
    for (byte j = 0; j < i; ++j) {
      DsSnapshot* other = stores[j];
      if (dsStoreOverlaps(s, sizeof(*s), other, sizeof(*other)) ||
          ((uint64_t)s->device.base < (uint64_t)other->device.base + other->device.size &&
           (uint64_t)other->device.base < (uint64_t)s->device.base + s->device.size)) return false;
    }
  }
  if (inspection.lease->snapshot != stores[3] || stores[3]->status != DS_SNAPSHOT_READY ||
      stores[4]->pins) return false;
  if (stores[4]->status == DS_SNAPSHOT_READY)
    for (byte i = 0; i < 4; ++i) if (stores[i]->protectedBank > 1) return false;
  memset(&task, 0, sizeof(task));
  task.inspection = &inspection;
  task.candidate = &candidate;
  for (byte i = 0; i < 5; ++i) task.stores[i] = stores[i];
  task.status = DS_SONG_TX_EVENTS;
  return true;
}

boolean dsSongTransactionCancel(DsSongTransaction& task) {
  if (task.status < DS_SONG_TX_EVENTS || task.status > DS_SONG_TX_ROOT || task.cancelling) return false;
  if (task.started) {
    if ((task.status == DS_SONG_TX_EVENTS || task.status == DS_SONG_TX_CHORDS) &&
        !dsSongExtractCancel(task.job.extract)) return false;
    if (task.status == DS_SONG_TX_MANIFEST && !dsSnapshotStreamCancel(task.job.manifestStream, false)) return false;
    if (task.status == DS_SONG_TX_APPLY && !dsSongApplyCancel(task.job.apply)) return false;
    if (task.status == DS_SONG_TX_ROOT && !dsRootPublishCancel(task.job.root)) return false;
  }
  task.cancelling = true;
  if (!task.started || task.status == DS_SONG_TX_APPLY) task.status = DS_SONG_TX_CANCELLED;
  return true;
}

DsSongTransactionStatus dsSongTransactionService(DsSongTransaction& task) {
  if (task.status < DS_SONG_TX_EVENTS || task.status > DS_SONG_TX_ROOT) return task.status;
  if (!task.started) {
    if (task.status == DS_SONG_TX_EVENTS || task.status == DS_SONG_TX_CHORDS)
      new (&task.job.extract) DsSongExtractTask();
    else if (task.status == DS_SONG_TX_MANIFEST)
      new (&task.job.manifestStream) DsSnapshotStream();
    else if (task.status == DS_SONG_TX_APPLY)
      new (&task.job.apply) DsSongApplyTask();
    else
      new (&task.job.root) DsRootPublishTask();
    boolean ok = false;
    if (task.status == DS_SONG_TX_EVENTS || task.status == DS_SONG_TX_CHORDS)
      ok = dsSongExtractBegin(task.job.extract, *task.inspection, *task.inspection->lease,
                              *task.stores[task.status == DS_SONG_TX_CHORDS ? 1 : 0],
                              task.status == DS_SONG_TX_CHORDS);
    else if (task.status == DS_SONG_TX_MANIFEST) {
      ok = dsSongManifestPrepare(*task.inspection, *task.stores[0], task.manifest, sizeof(task.manifest));
      if (ok) {
        task.manifestSource.bytes = task.manifest;
        task.manifestSource.length = sizeof(task.manifest);
        ok = dsSnapshotStreamBeginSource(task.job.manifestStream, *task.stores[2], dsMemorySourceRead,
                                          &task.manifestSource, task.manifestSource.length);
      }
    }
    else if (task.status == DS_SONG_TX_APPLY)
      ok = dsSongApplyBegin(task.job.apply, *task.inspection, *task.candidate, true);
    else if (task.status == DS_SONG_TX_ROOT)
      ok = dsSongCandidateGuard(*task.inspection, *task.candidate, true) &&
           ((task.requestLow || task.requestHigh) ?
            dsRootPublishBeginReceipt(task.job.root, *task.stores[4], task.stores, task.requestLow, task.requestHigh) :
            dsRootPublishBegin(task.job.root, *task.stores[4], task.stores));
    if (!ok) task.status = DS_SONG_TX_FAILED;
    else task.started = true;
    return task.status;
  }
  boolean done = false, failed = false;
  if (task.status == DS_SONG_TX_EVENTS || task.status == DS_SONG_TX_CHORDS) {
    DsSnapshotStreamStatus s = dsSongExtractService(task.job.extract);
    done = s == DS_STREAM_DONE || s == DS_STREAM_CANCELLED;
    failed = s == DS_STREAM_FAILED;
  }
  else if (task.status == DS_SONG_TX_MANIFEST) {
    DsSnapshotStreamStatus s = dsSnapshotStreamService(task.job.manifestStream);
    done = s == DS_STREAM_DONE || s == DS_STREAM_CANCELLED;
    failed = s == DS_STREAM_FAILED;
  }
  else if (task.status == DS_SONG_TX_APPLY) {
    DsSongApplyStatus s = dsSongApplyService(task.job.apply);
    done = s == DS_SONG_APPLY_DONE || s == DS_SONG_APPLY_CANCELLED;
    failed = s == DS_SONG_APPLY_FAILED;
  }
  else {
    DsSnapshotStreamStatus s = dsRootPublishService(task.job.root);
    done = s == DS_STREAM_DONE || s == DS_STREAM_CANCELLED;
    failed = s == DS_STREAM_FAILED;
  }
  if (failed) task.status = DS_SONG_TX_FAILED;
  else if (done && task.cancelling) task.status = DS_SONG_TX_CANCELLED;
  else if (done) { task.status = (DsSongTransactionStatus)(task.status + 1); task.started = false; }
  return task.status;
}

// Releases the inspected staging lease and reselects the last verified root.
// The candidate is still discarded: rebuilding and activating the old engine
// is the owner's responsibility. A failed recovery requires a fresh boot scan.
boolean dsSongTransactionRollbackBegin(DsSongTransaction& task) {
  if ((task.status != DS_SONG_TX_FAILED && task.status != DS_SONG_TX_CANCELLED) ||
      !task.inspection || !task.inspection->lease || task.stores[4]->status != DS_SNAPSHOT_READY ||
      task.stores[4]->latestLength != DS_ROOT_RECORD_BYTES || task.stores[4]->pins) return false;
  DsSnapshotSliceLease& lease = *task.inspection->lease;
  if (!lease.active || lease.inUse || lease.snapshot != task.stores[3] || lease.snapshot->pins != 1) return false;
  for (byte i = 0; i < 4; ++i)
    if (task.stores[i]->status != DS_SNAPSHOT_READY || (i != 3 && task.stores[i]->pins)) return false;
  if (!dsSnapshotSliceLeaseRelease(lease)) return false;
  new (&task.job.recovery) DsRootRecoveryTask();
  if (!dsRootRecoveryBegin(task.job.recovery, *task.stores[4], task.stores)) {
    task.status = DS_SONG_TX_RECOVERY_FAILED;
    return false;
  }
  task.status = DS_SONG_TX_RECOVERING;
  return true;
}

DsSongTransactionStatus dsSongTransactionRollbackService(DsSongTransaction& task) {
  if (task.status != DS_SONG_TX_RECOVERING) return task.status;
  DsRootRecoveryStatus status = dsRootRecoveryService(task.job.recovery);
  if (status == DS_ROOT_RECOVERY_DONE) task.status = DS_SONG_TX_RECOVERED;
  else if (status == DS_ROOT_RECOVERY_FAILED || status == DS_ROOT_RECOVERY_CANCELLED)
    task.status = DS_SONG_TX_RECOVERY_FAILED;
  return task.status;
}
