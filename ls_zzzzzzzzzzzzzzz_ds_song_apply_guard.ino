/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

#if defined(__GNUC__)
__attribute__((noinline))
#endif
boolean dsSongStateQuiescent(DsEngine& candidate, boolean forLoad, boolean surfaceFrozen) {
  if (candidate.runtime.lattice.enabled || candidate.runtime.lattice.pulsing || candidate.runtime.fault ||
      candidate.runtime.notes.panic || candidate.runtime.notes.activeCount || candidate.chord.pendingCount ||
      (forLoad && candidate.chord.hasCurrentChord) || candidate.cvPending.active || candidate.midiPendingCount || candidate.randomOwner ||
      (candidate.generator && candidate.generator->pending) ||
      (candidate.asyncEngine && ((forLoad && candidate.asyncEngine->virtualClock) ||
                                 candidate.asyncEngine->engine != &candidate || candidate.asyncEngine->runtime.servicing ||
                                 candidate.asyncEngine->runtime.continuation.active)) ||
      (candidate.virtualNotes && (candidate.virtualNotes->activeCount || candidate.virtualNotes->panic)) ||
      (!surfaceFrozen && dsSurfaceActive() && dsSurfaceMode->engine == &candidate)) return false;
  for (byte i = 0; i < 3; ++i) if (candidate.tracks[i].pending.count) return false;
  return true;
}

boolean dsSongCandidateIdle(DsEngine& candidate) { return dsSongStateQuiescent(candidate, true, false); }
boolean dsSongCaptureIdle(DsEngine& candidate) { return dsSongStateQuiescent(candidate, false, false); }

// Shared admission for restoring into a fresh, stopped candidate. The caller
// still owns and quarantines every object and device until activation.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
boolean dsSongCandidateGuard(DsSongInspectTask& inspection, DsEngine& candidate, boolean quarantined) {
  if (!quarantined || !dsSongProofMatches(inspection) || !dsSongCandidateIdle(candidate)) return false;
  const void* objects[] = {&inspection, &candidate, inspection.image, inspection.scratch, inspection.lease, inspection.lease->snapshot};
  const size_t sizes[] = {sizeof(inspection), sizeof(candidate), sizeof(*inspection.image), sizeof(*inspection.scratch),
    sizeof(*inspection.lease), sizeof(*inspection.lease->snapshot)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    for (byte j = i + 1; j < sizeof(objects) / sizeof(objects[0]); ++j)
      if (dsStoreOverlaps(objects[i], sizes[i], objects[j], sizes[j])) return false;
  return dsSnapshotSliceLeaseRead(inspection.lease, 0, NULL, 0);
}
