/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

DsTimelineProbe dsTimedClockTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  boolean available = false;
  DsTimedClockResult result = dsTimedClockPeek(*(DsTimedClock*)context, available, timestamp, token);
  if (result == DS_TIMED_CLOCK_BUSY) return DS_TIMELINE_SOURCE_BUSY;
  if (result != DS_TIMED_CLOCK_READY) return DS_TIMELINE_SOURCE_ERROR;
  return available ? DS_TIMELINE_ITEM : DS_TIMELINE_EMPTY;
}

boolean dsTimedClockTimelineCommit(void* context, uint64_t token) {
  return context && dsTimedClockCommit(*(DsTimedClock*)context, token) == DS_TIMED_CLOCK_READY;
}

DsTimelineProbe dsMidiTransportTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token) {
  if (!context) return DS_TIMELINE_SOURCE_ERROR;
  DsMidiTransportQueue& queue = *(DsMidiTransportQueue*)context;
  if (!queue.active || queue.fault || queue.head >= DS_MIDI_INPUT_QUEUE_CAPACITY ||
      queue.count > DS_MIDI_INPUT_QUEUE_CAPACITY ||
      dsStoreOverlaps(&queue, sizeof(queue), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&queue, sizeof(queue), &token, sizeof(token)) ||
      dsStoreOverlaps(&timestamp, sizeof(timestamp), &token, sizeof(token))) return DS_TIMELINE_SOURCE_ERROR;
  if (queue.servicing) return DS_TIMELINE_SOURCE_BUSY;
  if (!queue.count) return DS_TIMELINE_EMPTY;
  DsMidiTransportEvent event;
  uint64_t nextToken = 0;
  if (!dsMidiTransportQueuePeek(queue, event, nextToken) || event.kind < DS_MIDI_INPUT_CLOCK ||
      event.kind > DS_MIDI_INPUT_SPP ||
      (event.kind == DS_MIDI_INPUT_SPP ? event.data > 16383 : event.data != 0))
    return DS_TIMELINE_SOURCE_ERROR;
  timestamp = event.timestamp;
  token = nextToken;
  return DS_TIMELINE_ITEM;
}

boolean dsMidiTransportTimelineCommit(void* context, uint64_t token) {
  if (!context) return false;
  DsMidiTransportQueue& queue = *(DsMidiTransportQueue*)context;
  return !queue.servicing && dsMidiTransportQueueCommit(queue, token);
}

DsTimelineResult dsTimelineNextClockBoundary(DsTimeline& timeline, DsTimedClock& clock,
    uint32_t requested, uint32_t& boundary) {
  if (!timeline.active || timeline.servicing || !clock.active || timeline.fenced || timeline.pending ||
      dsStoreOverlaps(&timeline, sizeof(timeline), &clock, sizeof(clock))) return DS_TIMELINE_INVALID;
  if (timeline.fault) return DS_TIMELINE_FAULT;
  if (!dsTimelineValid(timeline)) return dsTimelineFail(timeline);
  if (!dsTouchCaptureAllowsHorizon(timeline, requested)) return DS_TIMELINE_INVALID;
  if (clock.fault || !dsTimedClockValid(clock)) {
    clock.fault = true;
    return dsTimelineFail(timeline);
  }
  if (dsStoreOverlaps(&boundary, sizeof(boundary), &timeline, sizeof(timeline)) ||
      dsStoreOverlaps(&boundary, sizeof(boundary), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&boundary, sizeof(boundary), clock.clock, sizeof(*clock.clock)) ||
      dsStoreOverlaps(&boundary, sizeof(boundary), clock.queue.slots,
                      (size_t)clock.queue.capacity * sizeof(*clock.queue.slots)) ||
      dsStoreOverlaps(&boundary, sizeof(boundary), timeline.sources,
                      (size_t)timeline.count * sizeof(DsTimelineSource))) return DS_TIMELINE_INVALID;
  uint32_t best = requested - timeline.last;
  if (best > 0x7fffffffu || clock.clock->lastMicros != timeline.last ||
      clock.pending || clock.tempoPending) return DS_TIMELINE_INVALID;
  byte matches = 0;
  for (byte i = 0; i < timeline.count; ++i) {
    const DsTimelineSource& source = timeline.sources[i];
    if (source.context == &clock && source.peek == dsTimedClockTimelinePeek &&
        source.commit == dsTimedClockTimelineCommit) ++matches;
  }
  if (matches != 1) return DS_TIMELINE_INVALID;
  timeline.servicing = true;
  for (byte i = 0; i < timeline.count; ++i) {
    DsTimelineSource source = timeline.sources[i];
    if (!dsTimelineSourceValid(source)) return dsTimelineFail(timeline);
    if (source.context == &clock && source.peek == dsTimedClockTimelinePeek &&
        source.commit == dsTimedClockTimelineCommit) continue;
    uint32_t timestamp = 0;
    uint64_t token = 0;
    DsTimeline before = timeline;
    DsTimedClock beforeClock;
    DsInternalClock beforeInternal;
    // Preserve padding bytes too, so comparison does not depend on what a
    // compiler chooses to copy for a structure assignment.
    memcpy(&beforeClock, &clock, sizeof(clock));
    memcpy(&beforeInternal, clock.clock, sizeof(beforeInternal));
    DsTimelineProbe result = source.peek(source.context, timestamp, token);
    if (!dsTimelineIntact(timeline, before) || !dsTimelineSameSource(source, timeline.sources[i]) ||
        memcmp(&clock, &beforeClock, sizeof(clock)) ||
        memcmp(beforeClock.clock, &beforeInternal, sizeof(beforeInternal))) {
      clock.fault = true;
      return dsTimelineFail(timeline);
    }
    if (result == DS_TIMELINE_SOURCE_BUSY) { timeline.servicing = false; return DS_TIMELINE_WAIT; }
    if (result == DS_TIMELINE_SOURCE_ERROR || (result != DS_TIMELINE_EMPTY && result != DS_TIMELINE_ITEM))
      return dsTimelineFail(timeline);
    if (result == DS_TIMELINE_ITEM) {
      uint32_t distance = timestamp - timeline.last;
      if (distance > 0x7fffffffu) return dsTimelineFail(timeline);
      if (distance < best) best = distance;
      if (!dsTimelineReleaseProbe(timeline, i, source, token) ||
          memcmp(&clock, &beforeClock, sizeof(clock)) ||
          memcmp(beforeClock.clock, &beforeInternal, sizeof(beforeInternal))) {
        clock.fault = true;
        return dsTimelineFail(timeline);
      }
    }
  }
  timeline.servicing = false;
  boundary = timeline.last + best;
  return DS_TIMELINE_READY;
}

DsTimelineResult dsTimelineServiceAtClockHorizon(DsTimeline& timeline, DsTimedClock& clock, uint32_t horizon) {
  if (!timeline.active || timeline.servicing || !clock.active ||
      dsStoreOverlaps(&timeline, sizeof(timeline), &clock, sizeof(clock))) return DS_TIMELINE_INVALID;
  if (timeline.fault) return DS_TIMELINE_FAULT;
  if (!dsTimelineValid(timeline)) return dsTimelineFail(timeline);
  if (clock.fault || !dsTimedClockValid(clock)) {
    clock.fault = true;
    return dsTimelineFail(timeline);
  }
  // A retained tempo command is not a source event in this adapter. Let the
  // caller resolve its ordering instead of advancing past it invisibly.
  if (clock.tempoPending) return DS_TIMELINE_INVALID;
  byte matches = 0;
  for (byte i = 0; i < timeline.count; ++i) {
    const DsTimelineSource& source = timeline.sources[i];
    if (source.context == &clock && source.peek == dsTimedClockTimelinePeek &&
        source.commit == dsTimedClockTimelineCommit) ++matches;
  }
  uint32_t clockDistance = clock.clock->lastMicros - timeline.last;
  uint32_t horizonDistance = horizon - timeline.last;
  if (matches != 1 || clockDistance > 0x7fffffffu || horizonDistance > clockDistance)
    return DS_TIMELINE_INVALID;
  DsTimelineResult result = dsTimelineService(timeline, horizon);
  // Publish pause only after the broker has committed the clock pulse.
  if (result == DS_TIMELINE_MORE && timeline.selectedSource.context == &clock &&
      dsSurfaceActive() && dsSurfaceMode->asyncEngine &&
      dsSurfaceMode->asyncEngine->runtime.timelineClock == &clock)
    dsSurfaceOrderedPauseObserve(*dsSurfaceMode);
  return result;
}

boolean dsTimelineClockRunBegin(DsTimelineClockRun& run, DsTimeline& timeline,
    DsTimedClock& clock, uint32_t target) {
  if (run.active || run.servicing || !timeline.active || timeline.fault || timeline.servicing ||
      timeline.fenced || timeline.pending || !dsTimelineValid(timeline) ||
      !clock.active || clock.fault || !dsTimedClockValid(clock) || clock.pending || clock.tempoPending ||
      clock.clock->lastMicros != timeline.last || (uint32_t)(target - timeline.last) > 0x7fffffffu ||
      dsStoreOverlaps(&run, sizeof(run), &timeline, sizeof(timeline)) ||
      dsStoreOverlaps(&run, sizeof(run), &clock, sizeof(clock)) ||
      dsStoreOverlaps(&run, sizeof(run), clock.clock, sizeof(*clock.clock)) ||
      dsStoreOverlaps(&run, sizeof(run), clock.queue.slots,
                      (size_t)clock.queue.capacity * sizeof(*clock.queue.slots)) ||
      dsStoreOverlaps(&run, sizeof(run), timeline.context, 1) ||
      dsStoreOverlaps(&run, sizeof(run), timeline.sources, (size_t)timeline.count * sizeof(DsTimelineSource)))
    return false;
  if (!dsTouchCaptureAllowsHorizon(timeline, target)) return false;
  for (byte i = 0; i < timeline.count; ++i)
    if (dsStoreOverlaps(&run, sizeof(run), timeline.sources[i].context, 1)) return false;
  run.timeline = &timeline;
  run.clock = &clock;
  run.target = target;
  run.horizon = timeline.last;
  run.fault = false;
  run.active = true;
  return true;
}

boolean dsTimelineClockRunAbort(DsTimelineClockRun& run) {
  if (!run.active || run.servicing || !run.timeline || !run.clock ||
      run.timeline->active || run.clock->active) return false;
  run.active = false;
  return true;
}

DsTimelineResult dsTimelineClockRunService(DsTimelineClockRun& run) {
  if (!run.active || run.servicing || !run.timeline || !run.clock) return DS_TIMELINE_INVALID;
  if (run.fault) return DS_TIMELINE_FAULT;
  DsTimeline& timeline = *run.timeline;
  DsTimedClock& clock = *run.clock;
  run.servicing = true;
  DsTimelineResult result;
  if (!timeline.fenced) {
    uint32_t boundary = 0;
    DsTimelineClockRun before = run;
    result = dsTimelineNextClockBoundary(timeline, clock, run.target, boundary);
    if (run.timeline != before.timeline || run.clock != before.clock || run.target != before.target ||
        run.horizon != before.horizon || !run.active || !run.servicing || run.fault) {
      run.fault = true; run.servicing = false; return DS_TIMELINE_FAULT;
    }
    if (result == DS_TIMELINE_WAIT) { run.servicing = false; return result; }
    if (result != DS_TIMELINE_READY) { run.fault = true; run.servicing = false; return DS_TIMELINE_FAULT; }
    boolean reached = false;
    if (dsTimedClockAdvanceBoundary(clock, boundary, reached) != DS_TIMED_CLOCK_READY) {
      run.fault = true; run.servicing = false; return DS_TIMELINE_FAULT;
    }
    run.horizon = clock.clock->lastMicros;
  }
  DsTimelineClockRun before = run;
  result = dsTimelineServiceAtClockHorizon(timeline, clock, run.horizon);
  if (run.timeline != before.timeline || run.clock != before.clock || run.target != before.target ||
      run.horizon != before.horizon || !run.active || !run.servicing || run.fault ||
      result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) {
    run.fault = true; run.servicing = false; return DS_TIMELINE_FAULT;
  }
  run.servicing = false;
  if (result == DS_TIMELINE_READY && timeline.last == run.target) {
    run.active = false;
    return DS_TIMELINE_READY;
  }
  return result == DS_TIMELINE_READY ? DS_TIMELINE_MORE : result;
}
