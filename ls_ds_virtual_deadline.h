/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_DEADLINE_H
#define LS_DS_VIRTUAL_DEADLINE_H

// Experimental single-bus deadline source, with exclusive ownership of its heap
// until close or abort. The output callback must not mutate
// the source or heap. PENDING resumes with the same deadline and resume=true;
// ACCEPTED means the low output is admitted exactly once. The owner serializes
// every heap user and must use the broker's release before inserting a timer
// after an unselected peek. Pending repair must finish before any new edge.
// Equal-time high/low priority must be chosen consistently: a new timer
// cannot be inserted while the heap is draining equal-time low deadlines.
typedef DsTimelineDispatch (*DsVirtualDeadlineOutput)(void*, uint32_t, bool);
struct DsVirtualDeadlineSource {
  DsVirtualClockQueue* queue;
  DsVirtualClockQueueAsync operation;
  DsVirtualDeadlineOutput output;
  void* context;
  void* stopOwner;
  uint64_t serial;
  uint32_t deadline, count, observedNow;
  uint8_t source, phase;
  bool active, fault, servicing, reserved, reported, observedDraining, observedInclusive;
};
bool dsVirtualDeadlineInit(DsVirtualDeadlineSource& source, DsVirtualClockQueue& queue,
  uint8_t sourceIndex, DsVirtualDeadlineOutput output, void* context);
// Close requires no reservation, operation, fault, or pending deadlines.
// Abort clears this owner and faults the heap, including any in-flight operation. The caller
// must lower outputs, abort the broker, and discard or recover the heap before
// reuse; this function does not perform that cleanup.
bool dsVirtualDeadlineClose(DsVirtualDeadlineSource& source);
bool dsVirtualDeadlineAbort(DsVirtualDeadlineSource& source);
DsTimelineProbe dsVirtualDeadlinePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsVirtualDeadlineRelease(void* context, uint64_t token);
bool dsVirtualDeadlineCommit(void* context, uint64_t token);
DsTimelineDispatch dsVirtualDeadlineDispatch(void* context, uint8_t source, uint32_t timestamp,
  uint64_t token, bool resume);
#endif
