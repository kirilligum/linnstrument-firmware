/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsTouchCapture* dsTouchCaptureBinding = NULL;

static boolean dsTouchCaptureInputsQuarantined() {
  for (byte column = 1; column < NUMCOLS; ++column)
    for (byte row = 0; row < NUMROWS; ++row)
      if (cell(column, row).touched == touchedCell) return false;
  return true;
}

static void dsTouchCaptureFail(DsTouchCapture& capture) {
  capture.fault = true;
  if (!capture.replay) return;
  capture.replay->fault = true;
  if (!capture.replay->mode || !capture.replay->mode->engine) return;
  DsMode& mode = *capture.replay->mode;
  mode.phase = DS_MODE_FAULT; mode.engine->runtime.fault = true;
  dsRuntimeBeginPanic(mode.engine->runtime);
  if (mode.engine->virtualNotes) dsMidiBeginPanic(*mode.engine->virtualNotes);
}

static boolean dsTouchCaptureBaseSourcesValid(const DsTouchReplay& replay,
    const DsSurfaceOrderedComposition& composition, const DsTimelineSource& clock,
    const DsTimelineSource& touch, const DsTimelineSource& start) {
  return clock.context == composition.runtime->clock && clock.peek == dsTimedClockTimelinePeek &&
    clock.commit == dsTimedClockTimelineCommit && clock.priority < touch.priority &&
    touch.context == replay.queue && touch.peek == dsTouchTimelinePeek && touch.commit == dsTouchTimelineCommit &&
    touch.priority < start.priority && start.context == replay.start && start.peek == dsSurfaceOrderedResumePeek &&
    start.commit == dsSurfaceOrderedResumeCommit && start.release == dsSurfaceOrderedResumeRelease;
}

static boolean dsTouchCaptureCompositionValid(const DsTouchReplay& replay, const DsTimeline& timeline) {
  if (!replay.active || replay.fault || !replay.mode || !replay.mode->asyncEngine || !replay.start ||
      replay.start->dependent != &replay || !dsSurfaceOrderedResumeValid(*replay.start) || !replay.start->source ||
      !replay.start->source->beat || !replay.start->source->beat->clock ||
      !dsTimelineValid(timeline) || timeline.action != dsSurfaceOrderedCompositionAction || !timeline.context ||
      replay.source >= timeline.count || replay.start->sourceIndex >= timeline.count) return false;
  const DsSurfaceOrderedComposition& composition = *(const DsSurfaceOrderedComposition*)timeline.context;
  if (composition.mode != replay.mode || composition.touch != &replay || composition.start != replay.start ||
      !composition.runtime || !composition.runtime->active ||
      composition.runtime->runtime != &replay.mode->asyncEngine->runtime ||
      composition.runtime->clock != replay.start->source->beat->clock ||
      composition.runtime->source >= timeline.count || composition.runtime->source == replay.source ||
      composition.runtime->source == replay.start->sourceIndex || replay.source == replay.start->sourceIndex)
    return false;
  const DsTimelineSource& clock = timeline.sources[composition.runtime->source];
  const DsTimelineSource& touch = timeline.sources[replay.source];
  const DsTimelineSource& start = timeline.sources[replay.start->sourceIndex];
  if (!dsTouchCaptureBaseSourcesValid(replay, composition, clock, touch, start)) return false;
  const DsAsyncEngine& async = *replay.mode->asyncEngine;
  if (composition.pulse) {
    const DsVirtualPulseSource& pulse = *composition.pulse;
    if (!replay.mode->engine || !composition.pulseAdapter ||
        !dsSurfaceOrderedPulseAdapterConnected(*replay.mode, *composition.pulseAdapter) ||
        composition.pulseAdapter->pulseSource != &pulse || !pulse.active || pulse.fault ||
        !replay.mode->engine->virtualCv || !dsVirtualPulseBoundTo(pulse, *replay.mode->engine->virtualCv) ||
        pulse.source >= timeline.count ||
        pulse.source == composition.runtime->source || pulse.source == replay.source ||
        pulse.source == replay.start->sourceIndex) return false;
    const DsTimelineSource& low = timeline.sources[pulse.source];
    if (low.context != &pulse || low.peek != dsVirtualPulsePeek || low.commit != dsVirtualPulseCommit ||
        low.release != dsVirtualPulseRelease || low.priority >= clock.priority ||
        (composition.deadline && composition.deadline->source == pulse.source)) return false;
    if (!composition.deadline) return !async.virtualClock && !async.runtime.timelineDependent;
  }
  else if (composition.pulseAdapter) return false;
  if (!composition.deadline) return !async.virtualClock && !async.runtime.timelineDependent;
  const DsVirtualDeadlineSource& deadline = *composition.deadline;
  if (!deadline.active || deadline.fault || deadline.source >= timeline.count ||
      deadline.source == composition.runtime->source || deadline.source == replay.source ||
      deadline.source == replay.start->sourceIndex || !async.virtualClock || !async.virtualClock->active ||
      async.virtualClock->fault || async.virtualClock->engineOwner != &async ||
      async.virtualClock->deadline != &deadline || async.runtime.timelineDependent != async.virtualClock) return false;
  const DsTimelineSource& low = timeline.sources[deadline.source];
  return low.context == &deadline && low.peek == dsVirtualDeadlinePeek &&
    low.commit == dsVirtualDeadlineCommit && low.release == dsVirtualDeadlineRelease && low.priority < clock.priority;
}

boolean dsTouchCaptureBound() { return dsTouchCaptureBinding != NULL; }
boolean dsTouchCaptureFaulted() { return dsTouchCaptureBinding && dsTouchCaptureBinding->fault; }

boolean dsTouchCaptureAllowsHorizon(const DsTimeline& timeline, uint32_t horizon) {
#if !defined(LINN_DESKTOP) && !defined(DS_ORDERED_CAPTURE_ENABLED)
  (void)timeline; (void)horizon;
  return true;
#else
  if (!dsTouchCaptureBinding || dsTouchCaptureBinding->timeline != &timeline) return true;
  const DsTouchCapture& capture = *dsTouchCaptureBinding;
  return capture.active && !capture.fault && capture.scannerSealed && timeline.active && !timeline.fault &&
    capture.replay && capture.replay->capture == &capture && !capture.replay->fault &&
    capture.replay->mode && dsSurfaceActive() && dsSurfaceMode == capture.replay->mode &&
    dsTouchCaptureCompositionValid(*capture.replay, timeline) &&
    (uint32_t)(capture.scannerWatermark - horizon) <= 0x7fffffffu;
#endif
}

boolean dsTouchCaptureAllowsClockHorizon(const DsTimedClock& clock, uint32_t horizon) {
#if !defined(LINN_DESKTOP) && !defined(DS_ORDERED_CAPTURE_ENABLED)
  (void)clock; (void)horizon;
  return true;
#else
  if (!dsTouchCaptureBinding) return true;
  const DsTouchCapture& capture = *dsTouchCaptureBinding;
  if (!capture.active || !capture.replay || !capture.replay->start || !capture.replay->start->source ||
      !capture.replay->start->source->beat || !capture.replay->start->source->beat->clock || !capture.timeline)
    return false;
  if (capture.replay->start->source->beat->clock != &clock) return true;
  return dsTouchCaptureAllowsHorizon(*capture.timeline, horizon);
#endif
}

boolean dsTouchCaptureOwns(byte column, byte row) {
  return dsTouchCaptureBinding && column >= 1 && column <= 25 && row < 8 &&
    (dsTouchCaptureBinding->held[column - 1] & (1u << row));
}

boolean dsTouchCaptureInstall(DsTouchCapture& capture, DsTouchReplay& replay, DsTimeline& timeline) {
#if !defined(LINN_DESKTOP) && !defined(DS_ORDERED_CAPTURE_ENABLED)
  (void)capture; (void)replay; (void)timeline;
  return false;
#else
  if (dsTouchCaptureBinding || capture.active || capture.servicing || !replay.active || replay.fault ||
      replay.servicing || replay.capture || replay.pause.active || !replay.mode || !replay.queue || !replay.start ||
      !dsSurfaceActive() || dsSurfaceMode != replay.mode || !dsSurfaceOrderedResumeValid(*replay.start) ||
      replay.start->dependent != &replay || !replay.start->completed || replay.start->dispatched ||
      replay.start->stopPending || replay.start->resetStage || replay.start->source->scheduled ||
      replay.start->source->held || replay.mode->asyncEngine->runtime.servicing ||
      replay.mode->asyncEngine->runtime.continuation.active ||
      !replay.queue->active || replay.queue->fault || !dsTouchQueueValid(*replay.queue) || replay.queue->count || replay.queue->stopPending ||
      !timeline.active || timeline.fault || timeline.servicing || timeline.fenced || timeline.pending ||
      !dsTimelineValid(timeline) || replay.source >= timeline.count || replay.start->sourceIndex >= timeline.count ||
      replay.source == replay.start->sourceIndex || !replay.start->source->beat ||
      !replay.start->source->beat->clock || !replay.start->source->beat->clock->clock ||
      !dsTouchCaptureCompositionValid(replay, timeline)) return false;
  DsTimedClock& clock = *replay.start->source->beat->clock;
  if (clock.clock->lastMicros != timeline.last ||
      replay.queue->lastMicros != timeline.last || clock.pending || clock.tempoPending) return false;
  const void* objects[] = {&replay, replay.mode, replay.mode->engine, replay.mode->asyncEngine,
    replay.mode->panel, replay.mode->grid, replay.queue, replay.queue->slots, replay.start,
    replay.start->source, replay.start->source->beat, &clock, clock.clock, clock.queue.slots,
    &timeline, timeline.sources, timeline.context, ((DsSurfaceOrderedComposition*)timeline.context)->runtime};
  const size_t sizes[] = {sizeof(replay), sizeof(*replay.mode), sizeof(*replay.mode->engine),
    sizeof(*replay.mode->asyncEngine), sizeof(*replay.mode->panel), sizeof(*replay.mode->grid),
    sizeof(*replay.queue), (size_t)replay.queue->capacity * sizeof(*replay.queue->slots), sizeof(*replay.start),
    sizeof(*replay.start->source), sizeof(*replay.start->source->beat), sizeof(clock), sizeof(*clock.clock),
    (size_t)clock.queue.capacity * sizeof(*clock.queue.slots), sizeof(timeline),
    (size_t)timeline.count * sizeof(*timeline.sources), sizeof(DsSurfaceOrderedComposition), sizeof(DsTimelineRuntime)};
  for (byte i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i)
    if (dsStoreOverlaps(&capture, sizeof(capture), objects[i], sizes[i])) return false;
  if (!dsTouchCaptureInputsQuarantined()) return false;
  memset(capture.held, 0, sizeof(capture.held));
  capture.replay = &replay; capture.timeline = &timeline; capture.scannerWatermark = 0;
  capture.fault = capture.servicing = capture.scannerSealed = false;
  capture.active = true; replay.capture = &capture; dsTouchCaptureBinding = &capture;
  return true;
#endif
}

boolean dsTouchCaptureRemove(DsTouchCapture& capture) {
  if (dsTouchCaptureBinding != &capture || !capture.active || capture.fault || capture.servicing ||
      !capture.replay || capture.replay->capture != &capture || capture.replay->servicing || capture.replay->fault ||
      !capture.timeline || capture.timeline->active || capture.timeline->fault || capture.timeline->servicing ||
      !capture.replay->queue || !capture.replay->queue->active ||
      capture.replay->queue->fault || !dsTouchQueueValid(*capture.replay->queue) || capture.replay->queue->count || capture.replay->queue->stopPending ||
      capture.replay->pause.active || !capture.replay->mode || !capture.replay->mode->panel ||
      !capture.replay->mode->grid || !capture.replay->start || !capture.replay->start->completed ||
      !dsSurfaceOrderedResumeValid(*capture.replay->start) || capture.replay->start->dependent != capture.replay ||
      capture.replay->start->dispatched || capture.replay->start->stopPending || capture.replay->start->resetStage ||
      capture.replay->start->source->scheduled || capture.replay->start->source->held ||
      !dsSurfaceActive() || dsSurfaceMode != capture.replay->mode) return false;
  for (byte i = 0; i < 25; ++i) if (capture.held[i]) return false;
  for (byte i = 0; i < 4; ++i) if (capture.replay->mode->panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (capture.replay->mode->grid->owner[i]) return false;
  capture.replay->capture = NULL; dsTouchCaptureBinding = NULL; capture.active = false; return true;
}

boolean dsTouchCaptureAbort(DsTouchCapture& capture, boolean touchesQuarantined) {
  if (dsTouchCaptureBinding != &capture || !capture.active || capture.servicing || !touchesQuarantined ||
      !capture.replay || capture.replay->capture != &capture || capture.replay->servicing ||
      !capture.replay->queue || capture.replay->queue->active || !capture.timeline ||
      capture.timeline->active || capture.timeline->servicing)
    return false;
  if (!dsTouchCaptureInputsQuarantined()) return false;
  capture.replay->capture = NULL; dsTouchCaptureBinding = NULL; capture.active = false; return true;
}

boolean dsTouchCaptureSealScanner() {
  if (!dsTouchCaptureBinding || !dsTouchCaptureBinding->active) return false;
  DsTouchCapture& capture = *dsTouchCaptureBinding;
  if (capture.fault) return false;
  if (capture.servicing || !capture.replay || capture.replay->capture != &capture ||
      capture.replay->fault || capture.replay->servicing || !capture.replay->mode || !capture.replay->queue ||
      !capture.replay->queue->active || capture.replay->queue->fault || !dsTouchQueueValid(*capture.replay->queue) ||
      !capture.replay->start || !dsSurfaceOrderedResumeValid(*capture.replay->start) ||
      capture.replay->start->dependent != capture.replay ||
      !capture.timeline || !capture.timeline->active || capture.timeline->fault || capture.timeline->servicing ||
      !dsTimelineValid(*capture.timeline) || capture.replay->source >= capture.timeline->count ||
      !dsTouchCaptureCompositionValid(*capture.replay, *capture.timeline) ||
      !dsSurfaceActive() || dsSurfaceMode != capture.replay->mode) {
    dsTouchCaptureFail(capture); return false;
  }
  if (capture.scannerSealed) {
    uint32_t published = capture.timeline->fenced ? capture.timeline->horizon : capture.timeline->last;
    uint32_t ahead = published - capture.scannerWatermark;
    if (ahead && ahead <= 0x7fffffffu) { dsTouchCaptureFail(capture); return false; }
  }
  uint32_t sample = micros();
  uint32_t elapsed = sample - capture.timeline->last;
  if (!elapsed) return false;
  if (elapsed > 0x7fffffffu) { dsTouchCaptureFail(capture); return false; }
  uint32_t watermark = sample - 1;
  if (capture.scannerSealed && (uint32_t)(watermark - capture.scannerWatermark) > 0x7fffffffu) {
    dsTouchCaptureFail(capture); return false;
  }
  if (!capture.replay->queue->count && !capture.replay->queue->stopPending && !dsTouchQueueAdvanceWatermark(*capture.replay->queue, watermark)) {
    dsTouchCaptureFail(capture); return false;
  }
  capture.scannerWatermark = watermark;
  capture.scannerSealed = true;
  return true;
}

boolean dsTouchCaptureSensor(byte kind, uint32_t nowMicros, uint32_t nowMillis) {
  if (!dsTouchCaptureBinding || !dsTouchCaptureBinding->active ||
      sensorCol < 1 || sensorCol >= NUMCOLS || sensorRow >= 8 || kind < DS_TOUCH_DOWN || kind > DS_TOUCH_UP)
    return false;
  DsTouchCapture& capture = *dsTouchCaptureBinding;
  if (capture.servicing) { dsTouchCaptureFail(capture); return false; }
  byte& held = capture.held[sensorCol - 1]; byte bit = 1u << sensorRow;
  if (capture.fault) { if (kind == DS_TOUCH_UP) held &= ~bit; return false; }
  if (!capture.replay || capture.replay->capture != &capture || capture.replay->fault || capture.replay->servicing ||
      !capture.replay->queue || !capture.replay->start || capture.replay->start->dependent != capture.replay ||
      !capture.timeline || !capture.timeline->active || capture.timeline->fault || capture.timeline->servicing ||
      !dsTimelineValid(*capture.timeline) || capture.replay->source >= capture.timeline->count ||
      capture.replay->start->sourceIndex >= capture.timeline->count ||
      !dsTouchCaptureCompositionValid(*capture.replay, *capture.timeline) ||
      !dsSurfaceOrderedResumeValid(*capture.replay->start) || !dsSurfaceActive() || dsSurfaceMode != capture.replay->mode ||
      (uint32_t)(nowMicros - capture.timeline->last) > 0x7fffffffu ||
      (capture.scannerSealed && (!(uint32_t)(nowMicros - capture.scannerWatermark) ||
       (uint32_t)(nowMicros - capture.scannerWatermark) > 0x7fffffffu)) ||
      (capture.timeline->fenced && (!(uint32_t)(nowMicros - capture.timeline->horizon) ||
       (uint32_t)(nowMicros - capture.timeline->horizon) > 0x7fffffffu)) ||
      (kind == DS_TOUCH_DOWN ? (held & bit) != 0 : (held & bit) == 0)) {
    dsTouchCaptureFail(capture); return false;
  }
  if (kind == DS_TOUCH_MOVE && dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow) != DS_PANEL_STRIP) return true;
  capture.servicing = true;
  boolean accepted = dsSurfaceCaptureTouch(*capture.replay->queue, kind, nowMicros, nowMillis);
  capture.servicing = false;
  if (capture.fault) return false;
  if (accepted) {
    if (kind == DS_TOUCH_DOWN) held |= bit;
    else if (kind == DS_TOUCH_UP) held &= ~bit;
    return true;
  }
  dsTouchCaptureFail(capture);
  return false;
}

boolean dsTouchCaptureMidiNote(byte note, byte velocity, uint32_t nowMicros) {
  if (!dsTouchCaptureBinding || !dsTouchCaptureBinding->active || note > 127 || !velocity || velocity > 127)
    return false;
  DsTouchCapture& capture = *dsTouchCaptureBinding;
  if (capture.fault || capture.servicing || !capture.replay || capture.replay->capture != &capture ||
      capture.replay->fault || !capture.replay->queue ||
      !capture.timeline || !capture.timeline->active || capture.timeline->fault ||
      ((capture.replay->servicing || capture.timeline->servicing) && !capture.timeline->fenced) ||
      !dsTouchCaptureCompositionValid(*capture.replay, *capture.timeline) ||
      !dsSurfaceActive() || dsSurfaceMode != capture.replay->mode ||
      (uint32_t)(nowMicros - capture.timeline->last) > 0x7fffffffu ||
      (capture.timeline->fenced && (!(uint32_t)(nowMicros - capture.timeline->horizon) ||
       (uint32_t)(nowMicros - capture.timeline->horizon) > 0x7fffffffu))) {
    dsTouchCaptureFail(capture); return false;
  }
  DsTouchEvent event = {nowMicros, velocity, note, 1, 0, DS_TOUCH_MIDI_NOTE};
  capture.servicing = true;
  boolean accepted = dsTouchQueuePush(*capture.replay->queue, event);
  capture.servicing = false;
  if (!accepted || capture.fault) { dsTouchCaptureFail(capture); return false; }
  return true;
}

// The scanner owner seals this timestamp after capture.
boolean dsTouchCaptureRequestStop(uint32_t nowMicros, uint32_t nowMillis) {
  if (!dsTouchCaptureBinding || !dsTouchCaptureBinding->active) return false;
  DsTouchCapture& capture = *dsTouchCaptureBinding;
  if (capture.fault || !capture.replay || capture.replay->capture != &capture || capture.replay->fault ||
      !capture.replay->queue || !capture.replay->queue->active || capture.replay->queue->fault ||
      !dsTouchQueueValid(*capture.replay->queue) || !capture.timeline || !capture.timeline->active || capture.timeline->fault)
    return false;
  if (capture.servicing || capture.replay->servicing || capture.timeline->servicing ||
      !dsSurfaceActive() || dsSurfaceMode != capture.replay->mode ||
      !dsTouchCaptureCompositionValid(*capture.replay, *capture.timeline)) return false;
  if (capture.replay->queue->stopPending) return true;
  if (!capture.timeline->active ||
      (uint32_t)(nowMicros - capture.timeline->last) > 0x7fffffffu ||
      (capture.scannerSealed && (!(uint32_t)(nowMicros - capture.scannerWatermark) ||
       (uint32_t)(nowMicros - capture.scannerWatermark) > 0x7fffffffu)) ||
      (capture.timeline->fenced && (!(uint32_t)(nowMicros - capture.timeline->horizon) ||
       (uint32_t)(nowMicros - capture.timeline->horizon) > 0x7fffffffu))) return false;
  if (!dsTouchQueueRequestStop(*capture.replay->queue, nowMicros, nowMillis)) { dsTouchCaptureFail(capture); return false; }
  return true;
}
