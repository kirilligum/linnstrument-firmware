/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TIMELINE_H
#define LS_DS_TIMELINE_H
#include <stdint.h>

// A source must expose its earliest pending event and keep a peeked event
// stable until commit or explicit release. It must distinguish an unavailable source from empty. All callbacks are serialized;
// direct changes to the owner or descriptors during a callback are forbidden.
enum DsTimelineProbe { DS_TIMELINE_EMPTY, DS_TIMELINE_ITEM, DS_TIMELINE_SOURCE_BUSY,
  DS_TIMELINE_SOURCE_ERROR };
enum DsTimelineDispatch { DS_TIMELINE_ACCEPTED, DS_TIMELINE_PENDING, DS_TIMELINE_DISPATCH_ERROR };
typedef DsTimelineProbe (*DsTimelinePeek)(void*, uint32_t&, uint64_t&);
typedef bool (*DsTimelineCommit)(void*, uint64_t);
typedef bool (*DsTimelineRelease)(void*, uint64_t);
typedef DsTimelineDispatch (*DsTimelineAction)(void*, uint8_t, uint32_t, uint64_t, bool);
struct DsTimelineSource {
  void* context;
  DsTimelinePeek peek;
  DsTimelineCommit commit;
  uint8_t priority; // Smaller value wins equal-time ties; index breaks ties.
  // Optional synchronous release of an unselected ITEM. A source without a
  // release callback keeps every peek stable until its eventual commit or the
  // owner's explicit cleanup. BUSY and EMPTY must not create reservations.
  // Reserving sources must use distinct context pointers.
  DsTimelineRelease release;
};
struct DsTimeline {
  const DsTimelineSource* sources;
  DsTimelineSource selectedSource;
  DsTimelineAction action;
  void* context;
  uint64_t token;
  uint32_t last, horizon, timestamp;
  uint8_t count, selected;
  bool active, fault, servicing, pending, fenced;
};
bool dsTouchCaptureAllowsHorizon(const DsTimeline& timeline, uint32_t horizon);
enum DsTimelineResult { DS_TIMELINE_READY, DS_TIMELINE_MORE, DS_TIMELINE_WAIT,
  DS_TIMELINE_INVALID, DS_TIMELINE_FAULT };
// Zero-initialize once. This experimental broker supports at most eight source
// descriptors; product source capacity and scan time are not yet qualified.
// The source array, contexts and callback remain live and
// unchanged until close; source storage must be exclusively owned. Context
// objects must not overlap this timeline or mutable descriptor storage. The
// caller must provide a complete watermark through the requested horizon and prevent
// late earlier events, including during pending dispatch. All event timestamps
// must stay within the unambiguous half-cycle after last.
bool dsTimelineInit(DsTimeline& timeline, const DsTimelineSource* sources, uint8_t count,
  DsTimelineAction action, void* context, uint32_t start);
// Close requires a drained, non-faulted timeline. Abort discards broker
// state only after the owner resolves source reservations and partial work.
bool dsTimelineClose(DsTimeline& timeline);
bool dsTimelineAbort(DsTimeline& timeline);
// Processes at most one event. MORE or WAIT requires the same horizon until
// READY. Abort does not release source peeks; the owner must resolve or cancel
// all source reservations and partial dispatches and stop outputs as needed.
// After any fault the owner must stop outputs and resolve partial work.
DsTimelineResult dsTimelineService(DsTimeline& timeline, uint32_t horizon);
#endif
