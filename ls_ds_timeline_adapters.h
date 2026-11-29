/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TIMELINE_ADAPTERS_H
#define LS_DS_TIMELINE_ADAPTERS_H
#include "ls_ds_timeline.h"
#include "ls_ds_timed_clock.h"

// Experimental adapter. Context is a live, exclusively owned DsTimedClock.
// The broker owner must never service beyond that clock's completed horizon;
// this adapter cannot establish a watermark for other sources or hardware.
DsTimelineProbe dsTimedClockTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsTimedClockTimelineCommit(void* context, uint64_t token);
// Adapts the existing MIDI transport queue. The caller must exclusively own
// consumption, keep the queue and its head stable through commit, and order
// producer timestamps. An empty queue alone is not an input watermark. The
// peek outputs must be distinct and must not overlap the queue.
DsTimelineProbe dsMidiTransportTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsMidiTransportTimelineCommit(void* context, uint64_t token);
// At a drained, aligned boundary, choose the earliest external source event
// through requested before advancing the clock. READY publishes boundary;
// WAIT leaves it unchanged. boundary must not overlap any source context or
// other live storage. Peek reservations belong to the caller, including
// after WAIT or fault. The caller must guarantee complete source watermarks
// and prevent earlier arrivals until dispatch is complete. After advancing,
// service the resulting clock horizon before calling this again.
DsTimelineResult dsTimelineNextClockBoundary(DsTimeline& timeline, DsTimedClock& clock,
  uint32_t requested, uint32_t& boundary);
// Requires exactly one direct timed-clock source and refuses a horizon beyond
// that clock. Before advancing the clock, the caller must fence it at the
// earliest external event that can affect tempo; this helper cannot undo an
// overshoot. It refuses a separately retained tempo command. All other source
// watermarks and event ordering remain caller-owned.
DsTimelineResult dsTimelineServiceAtClockHorizon(DsTimeline& timeline, DsTimedClock& clock, uint32_t horizon);

// Experimental coordinator. The caller supplies complete input watermarks
// through target and prevents late earlier events until READY. Each service
// call performs at most one broker action. WAIT and MORE retain the target;
// do not change sources or call another owner while it is active. The run must
// not overlap source contexts, action context, or other live storage. Abort only
// drops coordinator state after the caller has cancelled reservations,
// resolved partial dispatch, aborted the broker and stopped outputs.
struct DsTimelineClockRun {
  DsTimeline* timeline;
  DsTimedClock* clock;
  uint32_t target, horizon;
  bool active, servicing, fault;
};
bool dsTimelineClockRunBegin(DsTimelineClockRun& run, DsTimeline& timeline,
  DsTimedClock& clock, uint32_t target);
DsTimelineResult dsTimelineClockRunService(DsTimelineClockRun& run);
bool dsTimelineClockRunAbort(DsTimelineClockRun& run);
#endif
