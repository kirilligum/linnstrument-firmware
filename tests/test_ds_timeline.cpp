/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

struct DsTimelineTestSource {
  uint32_t events[4];
  uint8_t count, head;
  bool busy, failCommit, reenter, reentryRejected, corruptOwner;
  DsTimeline* timeline;
};
struct DsTimelineTestAction {
  uint8_t order[8], count, calls;
  bool delayOnce, resumed, fail;
};
static DsTimelineProbe dsTimelineTestPeek(void* raw, uint32_t& timestamp, uint64_t& token) {
  DsTimelineTestSource& source = *(DsTimelineTestSource*)raw;
  if (source.reenter) { source.reenter = false; source.reentryRejected = !dsTimelineClose(*source.timeline); }
  if (source.corruptOwner) ++source.timeline->last;
  if (source.busy) return DS_TIMELINE_SOURCE_BUSY;
  if (source.head == source.count) return DS_TIMELINE_EMPTY;
  timestamp = source.events[source.head]; token = source.head;
  return DS_TIMELINE_ITEM;
}
static bool dsTimelineTestCommit(void* raw, uint64_t token) {
  DsTimelineTestSource& source = *(DsTimelineTestSource*)raw;
  if (source.failCommit || token != source.head || source.head == source.count) return false;
  ++source.head; return true;
}
static DsTimelineDispatch dsTimelineTestAction(void* raw, byte source, uint32_t, uint64_t, boolean resume) {
  DsTimelineTestAction& action = *(DsTimelineTestAction*)raw;
  ++action.calls;
  if (action.fail) return DS_TIMELINE_DISPATCH_ERROR;
  if (action.delayOnce) { action.delayOnce = false; return DS_TIMELINE_PENDING; }
  action.resumed = action.resumed || resume;
  if (action.count >= sizeof(action.order)) return DS_TIMELINE_DISPATCH_ERROR;
  action.order[action.count++] = source;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_orders_sources_and_holds_pending_dispatch) {
  linn::reset();
  DsTimelineTestSource s[3] = {};
  s[0].events[0] = 10; s[0].events[1] = 20; s[0].count = 2;
  s[1].events[0] = 10; s[1].count = 1;
  s[2].events[0] = 15; s[2].count = 1; s[2].busy = true;
  DsTimelineSource sources[3] = {
    {&s[0], dsTimelineTestPeek, dsTimelineTestCommit, 2},
    {&s[1], dsTimelineTestPeek, dsTimelineTestCommit, 1},
    {&s[2], dsTimelineTestPeek, dsTimelineTestCommit, 0}
  };
  DsTimelineTestAction action = {}; action.delayOnce = true;
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsTimelineTestAction, &action, 0));
  s[0].timeline = &timeline; s[0].reenter = true;
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_WAIT);
  CHECK(s[0].reentryRejected); CHECK_EQ(action.calls, 0);
  CHECK_EQ(dsTimelineService(timeline, 21), DS_TIMELINE_INVALID);
  s[2].busy = false;
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_WAIT);
  CHECK_EQ(action.calls, 1); CHECK_EQ(s[1].head, 0);
  CHECK(!dsTimelineClose(timeline));
  CHECK_EQ(dsTimelineService(timeline, 21), DS_TIMELINE_INVALID);
  CHECK_EQ(action.calls, 1);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK(action.resumed); CHECK_EQ(s[1].head, 1);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 20), DS_TIMELINE_READY);
  CHECK_EQ(action.count, 4);
  CHECK_EQ(action.order[0], 1); CHECK_EQ(action.order[1], 0);
  CHECK_EQ(action.order[2], 2); CHECK_EQ(action.order[3], 0);
  CHECK_EQ(timeline.last, 20u); CHECK(dsTimelineClose(timeline));
}

TEST(ds_timeline_wrap_and_commit_failure_are_explicit) {
  linn::reset();
  DsTimelineTestSource s = {};
  s.events[0] = 0xfffffff8u; s.events[1] = 5; s.count = 2;
  DsTimelineSource source = {&s, dsTimelineTestPeek, dsTimelineTestCommit, 0};
  DsTimelineTestAction action = {};
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0xfffffff0u));
  CHECK_EQ(dsTimelineService(timeline, 5), DS_TIMELINE_MORE);
  CHECK_EQ(timeline.last, 0xfffffff8u);
  s.failCommit = true;
  CHECK_EQ(dsTimelineService(timeline, 5), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.count, 2); CHECK_EQ(s.head, 1);
  CHECK_EQ(dsTimelineService(timeline, 5), DS_TIMELINE_FAULT);
  CHECK_EQ(action.count, 2); CHECK(!dsTimelineClose(timeline)); CHECK(dsTimelineAbort(timeline));
  timeline = {}; action = {}; s = {};
  s.events[0] = 99; s.count = 1;
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 100));
  CHECK_EQ(dsTimelineService(timeline, 101), DS_TIMELINE_FAULT);
  CHECK_EQ(action.count, 0); CHECK(!dsTimelineClose(timeline)); CHECK(dsTimelineAbort(timeline));
}

TEST(ds_timeline_breaks_equal_priorities_by_source_index) {
  linn::reset();
  DsTimelineTestSource s[2] = {};
  s[0].events[0] = s[1].events[0] = 10; s[0].count = s[1].count = 1;
  DsTimelineSource sources[2] = {
    {&s[0], dsTimelineTestPeek, dsTimelineTestCommit, 1},
    {&s[1], dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_READY);
  CHECK_EQ(action.count, 2); CHECK_EQ(action.order[0], 0); CHECK_EQ(action.order[1], 1);
  CHECK(dsTimelineClose(timeline));
}

TEST(ds_timeline_rejects_changed_source_during_pending_dispatch) {
  linn::reset();
  DsTimelineTestSource s = {};
  s.events[0] = 10; s.count = 1;
  DsTimelineSource source = {&s, dsTimelineTestPeek, dsTimelineTestCommit, 0};
  DsTimelineTestAction action = {}; action.delayOnce = true;
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_WAIT);
  CHECK_EQ(action.calls, 1); CHECK_EQ(s.head, 0);
  ++source.priority;
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.calls, 1); CHECK_EQ(s.head, 0);
  CHECK(!dsTimelineClose(timeline)); CHECK(dsTimelineAbort(timeline));
}

TEST(ds_timeline_faults_if_a_source_mutates_the_owner) {
  linn::reset();
  DsTimelineTestSource s = {};
  s.events[0] = 10; s.count = 1; s.corruptOwner = true;
  DsTimelineSource source = {&s, dsTimelineTestPeek, dsTimelineTestCommit, 0};
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  s.timeline = &timeline;
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.count, 0); CHECK_EQ(s.head, 0);
  CHECK(!dsTimelineClose(timeline)); CHECK(dsTimelineAbort(timeline));
}

TEST(ds_timeline_requires_explicit_abort_for_pending_dispatch) {
  linn::reset();
  DsTimelineTestSource s = {}; s.events[0] = 10; s.count = 1;
  DsTimelineSource source = {&s, dsTimelineTestPeek, dsTimelineTestCommit, 0};
  DsTimelineTestAction action = {}; action.delayOnce = true;
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_WAIT);
  CHECK(timeline.pending); CHECK(!dsTimelineClose(timeline));
  // The production owner must clean up the partial action and source first.
  CHECK(dsTimelineAbort(timeline)); CHECK_EQ(s.head, 0); CHECK_EQ(action.calls, 1);
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_INVALID);
}

TEST(ds_timeline_rechecks_held_event_before_resuming) {
  linn::reset();
  DsTimelineTestSource s = {}; s.events[0] = 10; s.count = 1;
  DsTimelineSource source = {&s, dsTimelineTestPeek, dsTimelineTestCommit, 0};
  DsTimelineTestAction action = {}; action.delayOnce = true;
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_WAIT);
  CHECK_EQ(action.calls, 1); CHECK_EQ(s.head, 0);
  s.busy = true;
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_WAIT);
  CHECK_EQ(action.calls, 1); CHECK_EQ(s.head, 0);
  s.busy = false; s.events[0] = 9;
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.calls, 1); CHECK_EQ(s.head, 0);
  CHECK(dsTimelineAbort(timeline));
  timeline = {}; action = {}; s = {};
  s.events[0] = s.events[1] = 10; s.count = 2; action.delayOnce = true;
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_WAIT);
  s.head = 1;
  CHECK_EQ(dsTimelineService(timeline, 10), DS_TIMELINE_FAULT);
  CHECK_EQ(action.calls, 1); CHECK(dsTimelineAbort(timeline));
}

struct DsTimelineClockAction { DsTimedClock* clock; uint8_t order[4], count; };
static DsTimelineDispatch dsTimelineClockAction(void* raw, byte source, uint32_t timestamp,
                                                uint64_t token, boolean resume) {
  DsTimelineClockAction& action = *(DsTimelineClockAction*)raw;
  if (resume || action.count >= sizeof(action.order)) return DS_TIMELINE_DISPATCH_ERROR;
  if (!source && dsTimedClockSetTempoAtHeldPulse(*action.clock, token, timestamp, 240) != DS_TIMED_CLOCK_READY)
    return DS_TIMELINE_DISPATCH_ERROR;
  action.order[action.count++] = source;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_composes_with_timed_clock_without_crossing_its_horizon) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK(!reached); CHECK_EQ(clock.lastMicros, 10417u);
  DsTimelineTestSource ui = {}; ui.events[0] = 10417; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineClockAction action = {&owner, {}, 0}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineClockAction, &action, 0));
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 10418), DS_TIMELINE_INVALID);
  CHECK_EQ(action.count, 0); CHECK_EQ(owner.pending, 1);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 10417), DS_TIMELINE_MORE);
  CHECK_EQ(owner.pending, 0); CHECK(clock.tempo == 240.0);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 10417), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 10417), DS_TIMELINE_READY);
  CHECK_EQ(action.count, 2); CHECK_EQ(action.order[0], 0); CHECK_EQ(action.order[1], 1);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK_EQ(clock.lastMicros, 15626u);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 15626), DS_TIMELINE_MORE);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 15626), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline));
  DsTimeline ahead = {};
  CHECK(dsTimelineInit(ahead, sources, 2, dsTimelineClockAction, &action, 15627));
  CHECK_EQ(dsTimelineServiceAtClockHorizon(ahead, owner, 15627), DS_TIMELINE_INVALID);
  CHECK(dsTimelineClose(ahead)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_clock_horizon_requires_one_direct_clock_source) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui = {};
  DsTimelineSource missing[1] = {{&ui, dsTimelineTestPeek, dsTimelineTestCommit, 0}};
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, missing, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 0), DS_TIMELINE_INVALID);
  CHECK(dsTimelineClose(timeline));
  DsTimelineSource duplicate[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 1}
  };
  CHECK(dsTimelineInit(timeline, duplicate, 2, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 0), DS_TIMELINE_INVALID);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_clock_horizon_faults_on_corrupt_clock_owner) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineSource source = {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  clock.lastMicros = 1;
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 2), DS_TIMELINE_FAULT);
  CHECK(owner.fault); CHECK(timeline.fault); CHECK_EQ(action.count, 0);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockAbort(owner));
}

TEST(ds_timeline_clock_horizon_faults_on_corrupt_timeline) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineSource source = {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  timeline.count = 0;
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 0), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.count, 0);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_clock_horizon_does_not_skip_a_pending_tempo_command) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, 100000, reached), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsTimedClockSetTempo(owner, 10417, 240), DS_TIMED_CLOCK_BUSY);
  DsTimelineSource source = {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0};
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, &source, 1, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 10417), DS_TIMELINE_INVALID);
  CHECK_EQ(action.count, 0); CHECK_EQ(owner.pending, 1);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockAbort(owner));
}

static DsTimelineDispatch dsTimelineExternalTempoAction(void* raw, byte source, uint32_t timestamp,
                                                        uint64_t, boolean resume) {
  DsTimedClock& owner = *(DsTimedClock*)raw;
  if (resume || source != 1) return DS_TIMELINE_DISPATCH_ERROR;
  return dsTimedClockSetTempo(owner, timestamp, 240) == DS_TIMED_CLOCK_READY ?
    DS_TIMELINE_ACCEPTED : DS_TIMELINE_DISPATCH_ERROR;
}

TEST(ds_timeline_external_tempo_fences_clock_before_the_next_pulse) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 5000; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineExternalTempoAction, &owner, 0));
  bool reached = false;
  uint32_t boundary = 123;
  ui.busy = true;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 100000, boundary), DS_TIMELINE_WAIT);
  CHECK_EQ(boundary, 123u); CHECK_EQ(clock.lastMicros, 0u);
  ui.busy = false;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 100000, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 5000u);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, boundary, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached); CHECK_EQ(owner.pending, 0); CHECK_EQ(clock.lastMicros, 5000u);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 5000), DS_TIMELINE_MORE);
  CHECK(clock.tempo == 240.0); CHECK_EQ(ui.head, 1);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, 5000), DS_TIMELINE_READY);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 100000, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 100000u);
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, boundary, reached), DS_TIMED_CLOCK_READY);
  CHECK(!reached); CHECK_EQ(owner.pending, 1); CHECK_EQ(clock.lastMicros, 7709u);
  // This test does not dispatch the subsequent pulse; abort after cleanup.
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockAbort(owner));
}

TEST(ds_timeline_clock_boundary_rejects_unaligned_and_stale_events) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0xfffffff0u, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 5; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineTestAction, &action, 0xfffffff0u));
  uint32_t boundary = 99;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 20, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 5u);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 0x80000000u, boundary), DS_TIMELINE_INVALID);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 20, timeline.last), DS_TIMELINE_INVALID);
  ui.events[0] = 0xffffffefu;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 20, boundary), DS_TIMELINE_FAULT);
  CHECK_EQ(boundary, 5u); CHECK(timeline.fault);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_clock_boundary_checks_sources_and_owner_integrity) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {};
  DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui[2] = {};
  ui[0].events[0] = 9000; ui[1].events[0] = 3000;
  ui[0].count = ui[1].count = 1;
  DsTimelineSource sources[3] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui[0], dsTimelineTestPeek, dsTimelineTestCommit, 1},
    {&ui[1], dsTimelineTestPeek, dsTimelineTestCommit, 2}
  };
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsTimelineTestAction, &action, 0));
  uint32_t boundary = 99;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 10000, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 3000u);
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 2000, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 2000u);
  ui[0].timeline = &timeline; ui[0].corruptOwner = true;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 10000, boundary), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK(owner.fault); CHECK_EQ(boundary, 2000u);
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockAbort(owner));
}

struct DsTimelineMidiAction { DsMidiTransportQueue* queue; byte kind; uint16_t position; uint32_t time; };
static DsTimelineDispatch dsTimelineMidiAction(void* raw, byte, uint32_t timestamp,
                                               uint64_t token, boolean resume) {
  DsTimelineMidiAction& action = *(DsTimelineMidiAction*)raw;
  DsMidiTransportEvent event = {}; uint64_t actual = 0;
  if (resume || !dsMidiTransportQueuePeek(*action.queue, event, actual) ||
      token != actual || timestamp != event.timestamp) return DS_TIMELINE_DISPATCH_ERROR;
  action.kind = event.kind; action.position = event.data; action.time = timestamp;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_midi_queue_preserves_events_until_broker_commit) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsMidiTransportQueue queue = {}; dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_SPP, 42, 5000));
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&queue, dsMidiTransportTimelinePeek, dsMidiTransportTimelineCommit, 1}
  };
  DsTimelineMidiAction action = {&queue, 0, 0, 0}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineMidiAction, &action, 0));
  uint32_t boundary = 123; queue.servicing = true;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 10000, boundary), DS_TIMELINE_WAIT);
  CHECK_EQ(boundary, 123u); CHECK_EQ(queue.count, 1);
  queue.servicing = false;
  CHECK_EQ(dsTimelineNextClockBoundary(timeline, owner, 10000, boundary), DS_TIMELINE_READY);
  CHECK_EQ(boundary, 5000u); CHECK_EQ(queue.count, 1);
  bool reached = false;
  CHECK_EQ(dsTimedClockAdvanceBoundary(owner, boundary, reached), DS_TIMED_CLOCK_READY);
  CHECK(reached);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, boundary), DS_TIMELINE_MORE);
  CHECK_EQ(action.kind, DS_MIDI_INPUT_SPP); CHECK_EQ(action.position, 42);
  CHECK_EQ(action.time, 5000u); CHECK_EQ(queue.count, 0);
  CHECK_EQ(dsTimelineServiceAtClockHorizon(timeline, owner, boundary), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_midi_queue_reports_corruption_without_consuming) {
  linn::reset();
  DsMidiTransportQueue queue = {}; dsMidiTransportQueueInit(queue);
  CHECK(dsMidiTransportQueuePush(queue, DS_MIDI_INPUT_START, 0, 5));
  uint32_t timestamp = 33; uint64_t token = 44;
  CHECK_EQ(dsMidiTransportTimelinePeek(&queue, timestamp, token), DS_TIMELINE_ITEM);
  CHECK_EQ(timestamp, 5u); CHECK_EQ(token, 1u);
  CHECK(!dsMidiTransportTimelineCommit(&queue, token + 1));
  queue.events[queue.head].data = 1; timestamp = 33; token = 44;
  CHECK_EQ(dsMidiTransportTimelinePeek(&queue, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK_EQ(timestamp, 33u); CHECK_EQ(token, 44u); CHECK_EQ(queue.count, 1);
  queue.fault = true;
  CHECK_EQ(dsMidiTransportTimelinePeek(&queue, timestamp, token), DS_TIMELINE_SOURCE_ERROR);
}

struct DsTimelineRunAction { DsTimedClock* clock; byte pulses, edits, first; bool delay, resumed; };
static DsTimelineDispatch dsTimelineRunAction(void* raw, byte source, uint32_t timestamp,
                                              uint64_t, boolean resume) {
  DsTimelineRunAction& action = *(DsTimelineRunAction*)raw;
  if (action.first == 255) action.first = source;
  if (!source) {
    if (resume) return DS_TIMELINE_DISPATCH_ERROR;
    ++action.pulses; return DS_TIMELINE_ACCEPTED;
  }
  if (action.delay && !resume) { action.delay = false; return DS_TIMELINE_PENDING; }
  action.resumed = action.resumed || resume;
  if (source != 1) return DS_TIMELINE_DISPATCH_ERROR;
  if (action.clock->pending) {
    boolean available = false; uint32_t pulseTime = 0; uint64_t pulseToken = 0;
    if (dsTimedClockPeek(*action.clock, available, pulseTime, pulseToken) != DS_TIMED_CLOCK_READY ||
        !available || pulseTime != timestamp ||
        dsTimedClockSetTempoAtHeldPulse(*action.clock, pulseToken, pulseTime, 240) != DS_TIMED_CLOCK_READY)
      return DS_TIMELINE_DISPATCH_ERROR;
  }
  else if (dsTimedClockSetTempo(*action.clock, timestamp, 240) != DS_TIMED_CLOCK_READY)
    return DS_TIMELINE_DISPATCH_ERROR;
  ++action.edits;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_clock_run_fences_and_drains_intervening_events) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 5000; ui.count = 1; ui.busy = true;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineRunAction action = {&owner, 0, 0, 255, true, false}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineRunAction, &action, 0));
  DsTimelineClockRun run = {};
  CHECK(dsTimelineClockRunBegin(run, timeline, owner, 20000));
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_WAIT);
  CHECK_EQ(clock.lastMicros, 0u); CHECK_EQ(action.edits, 0);
  ui.busy = false;
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 100 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK(!run.active);
  CHECK_EQ(action.edits, 1); CHECK_EQ(action.pulses, 3); CHECK(action.resumed);
  CHECK_EQ(clock.lastMicros, 20000u); CHECK_EQ(timeline.last, 20000u);
  CHECK_EQ(owner.pending, 0); CHECK(clock.tempo == 240.0);
  CHECK(dsTimelineClockRunBegin(run, timeline, owner, 20000));
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_READY);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_clock_run_fault_requires_explicit_abort) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 100, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 99; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 1}
  };
  DsTimelineRunAction action = {&owner, 0, 0, 255, false, false}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineRunAction, &action, 100));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 200));
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_FAULT);
  CHECK(run.fault); CHECK(timeline.fault); CHECK_EQ(clock.lastMicros, 100u);
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_FAULT);
  CHECK(!dsTimelineClockRunAbort(run));
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockAbort(owner)); CHECK(dsTimelineClockRunAbort(run));
}

TEST(ds_timeline_clock_run_obeys_equal_time_priority) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineTestSource ui = {}; ui.events[0] = 10417; ui.count = 1;
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 1},
    {&ui, dsTimelineTestPeek, dsTimelineTestCommit, 0}
  };
  DsTimelineRunAction action = {&owner, 0, 0, 255, false, false}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineRunAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 10417));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 20 && result == DS_TIMELINE_MORE; ++i) result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.first, 1); CHECK_EQ(action.edits, 1);
  CHECK_EQ(action.pulses, 1); CHECK_EQ(owner.pending, 0); CHECK(clock.tempo == 240.0);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockClose(owner));
}

struct DsTimelineLeaseTest { uint32_t time; byte releases; bool pinned, done, busy, failRelease; };
static DsTimelineProbe dsTimelineLeasePeek(void* raw, uint32_t& timestamp, uint64_t& token) {
  DsTimelineLeaseTest& source = *(DsTimelineLeaseTest*)raw;
  if (source.busy) return DS_TIMELINE_SOURCE_BUSY;
  if (source.done) return DS_TIMELINE_EMPTY;
  source.pinned = true; timestamp = source.time; token = 1; return DS_TIMELINE_ITEM;
}
static bool dsTimelineLeaseRelease(void* raw, uint64_t token) {
  DsTimelineLeaseTest& source = *(DsTimelineLeaseTest*)raw;
  if (source.failRelease || !source.pinned || token != 1) return false;
  source.pinned = false; ++source.releases; return true;
}
static bool dsTimelineLeaseCommit(void* raw, uint64_t token) {
  DsTimelineLeaseTest& source = *(DsTimelineLeaseTest*)raw;
  if (!source.pinned || token != 1) return false;
  source.pinned = false; source.done = true; return true;
}
struct DsTimelineLeaseAction { DsTimelineLeaseTest* later; byte order[2], count; };
static DsTimelineDispatch dsTimelineLeaseAction(void* raw, byte source, uint32_t,
                                                uint64_t, boolean resume) {
  DsTimelineLeaseAction& action = *(DsTimelineLeaseAction*)raw;
  if (resume || action.count >= 2) return DS_TIMELINE_DISPATCH_ERROR;
  if (source == 1) {
    if (action.later->pinned) return DS_TIMELINE_DISPATCH_ERROR;
    action.later->time = 15;
  }
  action.order[action.count++] = source;
  return DS_TIMELINE_ACCEPTED;
}

TEST(ds_timeline_releases_unselected_lookahead_before_dispatch) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineLeaseTest early = {10, 0, false, false, false, false};
  DsTimelineLeaseTest later = {100, 0, false, false, false, false};
  DsTimelineSource sources[3] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&early, dsTimelineLeasePeek, dsTimelineLeaseCommit, 1, dsTimelineLeaseRelease},
    {&later, dsTimelineLeasePeek, dsTimelineLeaseCommit, 2, dsTimelineLeaseRelease}
  };
  DsTimelineLeaseAction action = {&later, {}, 0}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 3, dsTimelineLeaseAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 20));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 20 && result == DS_TIMELINE_MORE; ++i) result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.count, 2);
  CHECK_EQ(action.order[0], 1); CHECK_EQ(action.order[1], 2);
  CHECK(early.done); CHECK(later.done); CHECK(!early.pinned); CHECK(!later.pinned);
  CHECK(early.releases > 0); CHECK(later.releases > 0);
  CHECK(dsTimelineClose(timeline)); CHECK(dsTimedClockClose(owner));
}

TEST(ds_timeline_releases_prior_candidate_when_a_source_is_busy) {
  linn::reset();
  DsTimelineLeaseTest early = {10, 0, false, false, false, false};
  DsTimelineLeaseTest other = {20, 0, false, false, true, false};
  DsTimelineSource sources[2] = {
    {&early, dsTimelineLeasePeek, dsTimelineLeaseCommit, 0, dsTimelineLeaseRelease},
    {&other, dsTimelineLeasePeek, dsTimelineLeaseCommit, 1, dsTimelineLeaseRelease}
  };
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  DsTimelineSource duplicate[2] = {sources[0], sources[0]};
  CHECK(!dsTimelineInit(timeline, duplicate, 2, dsTimelineTestAction, &action, 0));
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineTestAction, &action, 0));
  CHECK_EQ(dsTimelineService(timeline, 30), DS_TIMELINE_WAIT);
  CHECK(!early.pinned); CHECK_EQ(early.releases, 1); CHECK_EQ(action.calls, 0);
  early.failRelease = true;
  CHECK_EQ(dsTimelineService(timeline, 30), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK_EQ(action.calls, 0);
  early.pinned = false; CHECK(dsTimelineAbort(timeline));
}

TEST(ds_timeline_releases_failure_faults_clock_and_broker) {
  linn::reset();
  DsPulseTimeInterval slots[1] = {}; DsInternalClock clock = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsTimelineLeaseTest source = {10, 0, false, false, false, true};
  DsTimelineSource sources[2] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&source, dsTimelineLeasePeek, dsTimelineLeaseCommit, 1, dsTimelineLeaseRelease}
  };
  DsTimelineTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsTimelineTestAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 20));
  CHECK_EQ(dsTimelineClockRunService(run), DS_TIMELINE_FAULT);
  CHECK(timeline.fault); CHECK(owner.fault); CHECK_EQ(action.calls, 0);
  source.pinned = false;
  CHECK(dsTimelineAbort(timeline)); CHECK(dsTimedClockAbort(owner)); CHECK(dsTimelineClockRunAbort(run));
}
