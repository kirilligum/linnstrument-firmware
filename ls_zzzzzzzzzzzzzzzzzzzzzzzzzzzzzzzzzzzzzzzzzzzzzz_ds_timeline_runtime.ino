/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsTimelineRuntimeAttach(DsTimelineRuntime& bridge, DsAsyncRuntime& runtime,
    DsTimedClock& clock, byte source, byte stageBudget) {
  if (bridge.active || source >= 8 || !stageBudget || !runtime.runtime || !runtime.runtime->asyncOwned ||
      !runtime.callback || !runtime.cancel || runtime.cancelled || runtime.timelineOwned || runtime.timelineClock || runtime.timelineDependent ||
      runtime.servicing || runtime.continuation.active || runtime.runtime->fault ||
      runtime.runtime->lattice.fault || runtime.runtime->lattice.pulsing || runtime.midiClock ||
      runtime.midiSyncLost || runtime.midiRestartRequired || !clock.active || clock.fault ||
      !dsTimedClockValid(clock) || clock.clock != &runtime.runtime->clock ||
      clock.pending || clock.tempoPending ||
      dsStoreOverlaps(&bridge, sizeof(bridge), &runtime, sizeof(runtime)) ||
      dsStoreOverlaps(&bridge, sizeof(bridge), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&bridge, sizeof(bridge), clock.queue.slots,
                      (size_t)clock.queue.capacity * sizeof(*clock.queue.slots)) ||
      dsStoreOverlaps(&clock, sizeof(clock), &runtime, sizeof(runtime)) ||
      dsStoreOverlaps(&clock, sizeof(clock), runtime.runtime, sizeof(*runtime.runtime)) ||
      dsStoreOverlaps(&bridge, sizeof(bridge), runtime.runtime, sizeof(*runtime.runtime))) return false;
  bridge.runtime = &runtime;
  bridge.clock = &clock;
  bridge.source = source;
  bridge.stageBudget = stageBudget;
  bridge.active = true;
  runtime.timelineOwned = true;
  runtime.timelineClock = &clock;
  return true;
}

boolean dsTimelineRuntimeDetach(DsTimelineRuntime& bridge) {
  if (!bridge.active || !bridge.runtime || !bridge.runtime->runtime || !bridge.clock ||
      !bridge.runtime->timelineOwned || bridge.runtime->timelineClock != bridge.clock || bridge.runtime->timelineDependent ||
      !bridge.runtime->runtime->asyncOwned || bridge.runtime->runtime->fault || bridge.clock->fault ||
      !dsTimedClockValid(*bridge.clock) || bridge.clock->clock != &bridge.runtime->runtime->clock ||
      bridge.runtime->servicing || bridge.runtime->continuation.active || bridge.clock->pending ||
      bridge.clock->tempoPending || bridge.runtime->runtime->lattice.pulsing) return false;
  if (!dsTimedClockDetach(*bridge.clock)) return false;
  bridge.runtime->timelineOwned = false;
  bridge.runtime->timelineClock = NULL;
  bridge.active = false;
  return true;
}

boolean dsTimelineRuntimeStop(DsTimelineRuntime& bridge, DsTimeline& timeline, boolean stopCommitted) {
  if (!stopCommitted || !bridge.active || !bridge.runtime || !bridge.runtime->runtime || !bridge.clock ||
      !bridge.runtime->timelineOwned || bridge.runtime->timelineClock != bridge.clock || bridge.runtime->timelineDependent ||
      !bridge.runtime->runtime->asyncOwned || bridge.runtime->runtime->fault || bridge.runtime->runtime->lattice.fault ||
      bridge.runtime->servicing || bridge.runtime->continuation.active || bridge.runtime->continuation.servicing ||
      bridge.runtime->runtime->lattice.pulsing || bridge.runtime->cancelled || bridge.runtime->midiClock ||
      bridge.runtime->midiSyncLost || bridge.runtime->midiRestartRequired || !bridge.clock->active || bridge.clock->fault || bridge.clock->beatOwner ||
      !dsTimedClockValid(*bridge.clock) || bridge.clock->clock != &bridge.runtime->runtime->clock ||
      bridge.clock->tempoPending || !timeline.active || timeline.fault || timeline.servicing || timeline.pending ||
      !timeline.sources || bridge.source >= timeline.count || timeline.sources[bridge.source].context != bridge.clock ||
      timeline.sources[bridge.source].peek != dsTimedClockTimelinePeek ||
      timeline.sources[bridge.source].commit != dsTimedClockTimelineCommit) return false;
  // Both operations have been admitted above and neither invokes callbacks.
  if (!dsTimelineAbort(timeline) || !dsTimedClockAbort(*bridge.clock)) return false;
  bridge.runtime->timelineOwned = false;
  bridge.runtime->timelineClock = NULL;
  bridge.active = false;
  return true;
}

boolean dsTimelineRuntimeStopForSurface(DsTimelineRuntime& bridge, DsTimeline& timeline, boolean stopCommitted) {
  if (!bridge.active || !bridge.clock || !bridge.clock->clock) return false;
  DsInternalClock* clock = bridge.clock->clock;
  double tempo = bridge.clock->expectedTempo;
  uint32_t timestamp = timeline.last;
  if (!dsTimelineRuntimeStop(bridge, timeline, stopCommitted)) return false;
  // Stop validates this tempo and has no callbacks between validation and here.
  return dsInternalClockStart(*clock, timestamp, tempo);
}

boolean dsTimelineRuntimeAbort(DsTimelineRuntime& bridge) {
  if (!bridge.active || !bridge.runtime || !bridge.clock || !bridge.runtime->timelineOwned ||
      bridge.runtime->timelineClock != bridge.clock || bridge.runtime->servicing ||
      bridge.runtime->continuation.servicing) return false;
  dsAsyncRuntimeAbort(*bridge.runtime);
  if (bridge.runtime->timelineDependent) return false;
  if (!dsTimedClockAbort(*bridge.clock)) return false;
  bridge.runtime->timelineOwned = false;
  bridge.runtime->timelineClock = NULL;
  bridge.active = false;
  return true;
}

DsTimelineDispatch dsTimelineRuntimePulse(void* context, byte source,
    uint32_t timestamp, uint64_t token, boolean resume) {
  if (!context) return DS_TIMELINE_DISPATCH_ERROR;
  DsTimelineRuntime& bridge = *(DsTimelineRuntime*)context;
  if (!bridge.active || source != bridge.source || !bridge.runtime || !bridge.clock || !bridge.stageBudget)
    return DS_TIMELINE_DISPATCH_ERROR;
  DsAsyncRuntime& task = *bridge.runtime;
  DsTimedClock& owner = *bridge.clock;
  if (!task.timelineOwned || task.timelineClock != &owner || !task.runtime ||
      !task.runtime->asyncOwned || !task.callback || !task.cancel ||
      task.servicing || task.cancelled || task.midiClock || task.midiSyncLost || task.midiRestartRequired ||
      task.runtime->fault || owner.tempoPending || owner.clock != &task.runtime->clock ||
      resume != task.continuation.active) return DS_TIMELINE_DISPATCH_ERROR;
  boolean available = false;
  uint32_t actualTime = 0;
  uint64_t actualToken = 0;
  if (dsTimedClockPeek(owner, available, actualTime, actualToken) != DS_TIMED_CLOCK_READY ||
      !available || actualTime != timestamp || actualToken != token) return DS_TIMELINE_DISPATCH_ERROR;
  task.servicing = true;
  DsRuntime& runtime = *task.runtime;
  runtime.outputBlocked = false;
  boolean ending = resume && runtime.notes.panic && dsSurfaceActive() && dsSurfaceMode->engine &&
    dsSurfaceMode->asyncEngine && &dsSurfaceMode->asyncEngine->runtime == &task &&
    dsSurfaceMode->engine->arrangementEnded && dsSurfacePlayback == DS_SURFACE_PLAYING;
  if (!ending && !task.noteBridge && !dsMidiServiceNotes(runtime.notes, 2048)) runtime.outputBlocked = true;
  if (!resume && !dsLatticeAsyncBegin(task.continuation, runtime.lattice, dsAsyncRuntimeDispatch, &task)) {
    task.servicing = false;
    dsAsyncRuntimeAbort(task);
    return DS_TIMELINE_DISPATCH_ERROR;
  }
  DsLatticeAsyncResult pump = dsAsyncNoteBridgePump(task);
  if (pump == DS_LATTICE_ASYNC_PENDING) { task.servicing = false; return DS_TIMELINE_PENDING; }
  if (pump != DS_LATTICE_ASYNC_READY) { task.servicing = false; dsAsyncRuntimeAbort(task); return DS_TIMELINE_DISPATCH_ERROR; }
  DsLatticeAsyncResult result = dsLatticeAsyncService(task.continuation, bridge.stageBudget);
  task.servicing = false;
  if (runtime.fault || result == DS_LATTICE_ASYNC_ERROR || result == DS_LATTICE_ASYNC_INVALID) {
    dsAsyncRuntimeAbort(task);
    return DS_TIMELINE_DISPATCH_ERROR;
  }
  return result == DS_LATTICE_ASYNC_PENDING ? DS_TIMELINE_PENDING : DS_TIMELINE_ACCEPTED;
}
