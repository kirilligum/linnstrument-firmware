/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsTimelineSourceValid(const DsTimelineSource& source) {
  return source.context && source.peek && source.commit;
}
static boolean dsTimelineValid(const DsTimeline& timeline) {
  return timeline.sources && timeline.count && timeline.count <= 8 && timeline.action && timeline.context &&
    (!timeline.pending || (timeline.fenced && timeline.selected < timeline.count)) &&
    !dsStoreOverlaps(&timeline, sizeof(timeline), timeline.sources,
                     (size_t)timeline.count * sizeof(DsTimelineSource));
}
static boolean dsTimelineIntact(const DsTimeline& timeline, const DsTimeline& before) {
  return timeline.active && timeline.servicing && !timeline.fault &&
    timeline.sources == before.sources && timeline.action == before.action && timeline.context == before.context &&
    timeline.token == before.token && timeline.last == before.last && timeline.horizon == before.horizon &&
    timeline.timestamp == before.timestamp && timeline.count == before.count && timeline.selected == before.selected &&
    timeline.pending == before.pending && timeline.fenced == before.fenced &&
    timeline.selectedSource.context == before.selectedSource.context &&
    timeline.selectedSource.peek == before.selectedSource.peek &&
    timeline.selectedSource.commit == before.selectedSource.commit &&
    timeline.selectedSource.priority == before.selectedSource.priority &&
    timeline.selectedSource.release == before.selectedSource.release;
}
static boolean dsTimelineSameSource(const DsTimelineSource& a, const DsTimelineSource& b) {
  return a.context == b.context && a.peek == b.peek && a.commit == b.commit &&
    a.priority == b.priority && a.release == b.release;
}
static boolean dsTimelineReleaseProbe(DsTimeline& timeline, byte index,
                                      const DsTimelineSource& source, uint64_t token) {
  if (!source.release) return true;
  DsTimeline before = timeline;
  boolean released = source.release(source.context, token);
  return released && dsTimelineIntact(timeline, before) && dsTimelineSameSource(source, timeline.sources[index]);
}
static DsTimelineResult dsTimelineFail(DsTimeline& timeline) {
  timeline.fault = true;
  timeline.servicing = false;
  return DS_TIMELINE_FAULT;
}

boolean dsTimelineInit(DsTimeline& timeline, const DsTimelineSource* sources, byte count,
  DsTimelineAction action, void* context, uint32_t start) {
  if (timeline.active || timeline.servicing || !sources || !count || count > 8 || !action || !context ||
      dsStoreOverlaps(&timeline, sizeof(timeline), sources, (size_t)count * sizeof(*sources)) ||
      dsStoreOverlaps(&timeline, sizeof(timeline), context, 1)) return false;
  for (byte i = 0; i < count; ++i) {
    if (!dsTimelineSourceValid(sources[i]) || dsStoreOverlaps(&timeline, sizeof(timeline), sources[i].context, 1)) return false;
    for (byte j = 0; j < i; ++j)
      if (sources[i].context == sources[j].context && (sources[i].release || sources[j].release)) return false;
  }
  memset(&timeline, 0, sizeof(timeline));
  timeline.sources = sources;
  timeline.count = count;
  timeline.action = action;
  timeline.context = context;
  timeline.last = start;
  timeline.active = true;
  return true;
}

boolean dsTimelineClose(DsTimeline& timeline) {
  if (!timeline.active || timeline.servicing || timeline.fault || timeline.pending || timeline.fenced) return false;
  timeline.active = false;
  return true;
}

boolean dsTimelineAbort(DsTimeline& timeline) {
  if (!timeline.active || timeline.servicing) return false;
  timeline.active = false;
  timeline.pending = timeline.fenced = false;
  return true;
}

DsTimelineResult dsTimelineService(DsTimeline& timeline, uint32_t horizon) {
  if (!timeline.active || timeline.servicing) return DS_TIMELINE_INVALID;
  if (timeline.fault) return DS_TIMELINE_FAULT;
  if (!dsTimelineValid(timeline)) return dsTimelineFail(timeline);
  if ((timeline.fenced && timeline.horizon != horizon) || (uint32_t)(horizon - timeline.last) > 0x7fffffffu)
    return DS_TIMELINE_INVALID;
  if (!dsTouchCaptureAllowsHorizon(timeline, horizon)) return DS_TIMELINE_INVALID;
  timeline.horizon = horizon;
  timeline.fenced = true;
  timeline.servicing = true;
  if (!timeline.pending) {
    boolean found = false;
    uint32_t bestDistance = 0;
    byte bestPriority = 0;
    for (byte i = 0; i < timeline.count; ++i) {
      DsTimelineSource source = timeline.sources[i];
      if (!dsTimelineSourceValid(source)) return dsTimelineFail(timeline);
      uint32_t timestamp = 0;
      uint64_t token = 0;
      DsTimeline before = timeline;
      DsTimelineProbe result = source.peek(source.context, timestamp, token);
      if (!dsTimelineIntact(timeline, before) || !dsTimelineSameSource(source, timeline.sources[i]))
        return dsTimelineFail(timeline);
      if (result == DS_TIMELINE_SOURCE_BUSY) {
        if (found && !dsTimelineReleaseProbe(timeline, timeline.selected, timeline.selectedSource, timeline.token))
          return dsTimelineFail(timeline);
        timeline.servicing = false; return DS_TIMELINE_WAIT;
      }
      if (result == DS_TIMELINE_SOURCE_ERROR || (result != DS_TIMELINE_EMPTY && result != DS_TIMELINE_ITEM))
        return dsTimelineFail(timeline);
      if (result == DS_TIMELINE_EMPTY) continue;
      uint32_t distance = timestamp - timeline.last;
      if (distance > 0x7fffffffu) return dsTimelineFail(timeline);
      if (distance > (uint32_t)(horizon - timeline.last)) {
        if (!dsTimelineReleaseProbe(timeline, i, source, token)) return dsTimelineFail(timeline);
        continue;
      }
      if (!found || distance < bestDistance || (distance == bestDistance && source.priority < bestPriority)) {
        if (found && !dsTimelineReleaseProbe(timeline, timeline.selected, timeline.selectedSource, timeline.token))
          return dsTimelineFail(timeline);
        found = true;
        bestDistance = distance;
        bestPriority = source.priority;
        timeline.selected = i;
        timeline.selectedSource = source;
        timeline.timestamp = timestamp;
        timeline.token = token;
      }
      else if (!dsTimelineReleaseProbe(timeline, i, source, token)) return dsTimelineFail(timeline);
    }
    if (!found) {
      timeline.last = horizon;
      timeline.fenced = false;
      timeline.servicing = false;
      return DS_TIMELINE_READY;
    }
  }
  DsTimelineSource source = timeline.sources[timeline.selected];
  if (!dsTimelineSourceValid(source) || !dsTimelineSameSource(source, timeline.selectedSource))
    return dsTimelineFail(timeline);
  if (timeline.pending) {
    uint32_t timestamp = 0;
    uint64_t token = 0;
    DsTimeline beforePeek = timeline;
    DsTimelineProbe probe = source.peek(source.context, timestamp, token);
    if (!dsTimelineIntact(timeline, beforePeek) ||
        !dsTimelineSameSource(source, timeline.sources[timeline.selected])) return dsTimelineFail(timeline);
    if (probe == DS_TIMELINE_SOURCE_BUSY) { timeline.servicing = false; return DS_TIMELINE_WAIT; }
    if (probe != DS_TIMELINE_ITEM || timestamp != timeline.timestamp || token != timeline.token)
      return dsTimelineFail(timeline);
  }
  DsTimeline before = timeline;
  DsTimelineDispatch result = timeline.action(timeline.context, timeline.selected, timeline.timestamp,
                                              timeline.token, timeline.pending);
  if (!dsTimelineIntact(timeline, before) || !dsTimelineSameSource(source, timeline.sources[timeline.selected]))
    return dsTimelineFail(timeline);
  if (result == DS_TIMELINE_PENDING) {
    timeline.pending = true;
    timeline.servicing = false;
    return DS_TIMELINE_WAIT;
  }
  if (result != DS_TIMELINE_ACCEPTED) return dsTimelineFail(timeline);
  before = timeline;
  boolean committed = source.commit(source.context, timeline.token);
  if (!committed || !dsTimelineIntact(timeline, before) ||
      !dsTimelineSameSource(source, timeline.sources[timeline.selected])) return dsTimelineFail(timeline);
  timeline.last = timeline.timestamp;
  timeline.pending = false;
  timeline.servicing = false;
  return DS_TIMELINE_MORE;
}
