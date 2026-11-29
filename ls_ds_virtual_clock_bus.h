/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_CLOCK_BUS_H
#define LS_DS_VIRTUAL_CLOCK_BUS_H

// Experimental exclusive owner of one virtual bus and deadline heap. A high
// is applied only after its timer is durably admitted to the transient heap;
// each selected expiration lowers the bus, including overlapping highs. The
// caller advances heap.now in event order before starting a high, serializes
// other bus writers, and stops outputs on any fault. Optional CC queue
// admission preserves edge ordering; physical delivery timing is not proven.
struct DsClockCcSink;
struct DsVirtualCvCcRoute;
struct DsVirtualClockBus {
  DsVirtualCvBus* bus;
  DsVirtualDeadlineSource* deadline;
  DsClockCcSink* ccSink;
  DsVirtualCvCcRoute* scratchSharedRoute; // Unsafe isolated prototype only.
  int32_t scratchMinimum, scratchMaximum;
  uint8_t scratchChannel, scratchControl;
  void* engineOwner;
  void* stopOwner;
  DsVirtualClockQueueAsync operation;
  uint32_t last, pendingTime;
  bool active, fault, servicing, highEdgePending;
};
enum DsVirtualClockBusResult { DS_VCLOCK_BUS_READY, DS_VCLOCK_BUS_PENDING,
  DS_VCLOCK_BUS_FULL, DS_VCLOCK_BUS_INVALID, DS_VCLOCK_BUS_FAULT, DS_VCLOCK_BUS_DUE };
// Initialize the deadline source first with dsVirtualClockBusLow and this
// zero-initialized owner as its output context, then attach the bus here.
bool dsVirtualClockBusInit(DsVirtualClockBus& owner, DsVirtualCvBus& bus,
  DsVirtualDeadlineSource& deadline);
// Optional binding, before the first pulse. The caller owns the route and must
// disable other senders for that CC. The sink must outlive this owner.
bool dsVirtualClockBusBindCc(DsVirtualClockBus& owner, DsClockCcSink& sink);
// With all broker dispatch stopped, cancel any unadmitted high and admit a
// final low if needed. Retry PENDING at the same timestamp; then abort the bus
// and separately discard the deadline heap. Queue admission is not delivery.
DsTimelineDispatch dsVirtualClockBusQuietCc(DsVirtualClockBus& owner, uint32_t timestamp);
bool dsVirtualClockBusRebaseDetached(DsVirtualClockBus& owner, uint32_t now, bool producersStopped);
bool dsVirtualClockBusClose(DsVirtualClockBus& owner);
// Abort lowers the bus and cancels an in-flight insertion. The caller must
// separately abort the broker and deadline source, and discard the heap.
// A bound sink must first have no pending CC and its last admitted edge low.
bool dsVirtualClockBusAbort(DsVirtualClockBus& owner);
// Move the heap horizon without consuming a deadline. A deadline at or before
// now returns DUE and must be dispatched first. Performs at most one store read.
DsVirtualClockBusResult dsVirtualClockBusAdvance(DsVirtualClockBus& owner, uint32_t now);
DsVirtualClockBusResult dsVirtualClockBusBeginHigh(DsVirtualClockBus& owner, uint32_t now, uint32_t duration);
DsVirtualClockBusResult dsVirtualClockBusPoll(DsVirtualClockBus& owner);
DsTimelineDispatch dsVirtualClockBusLow(void* context, uint32_t timestamp, bool resume);

// Experimental reusable low-and-discard operation. Zero-initialize once. Keep
// the task and all dependencies alive, fence every writer and service all
// earlier deadlines before beginning. With a CC sink, ACCEPTED means queued,
// not delivered; without one the caller owns any external output cleanup.
struct DsVirtualClockStopTask {
  DsVirtualClockBus* owner;
  DsVirtualCvBus* bus;
  DsVirtualDeadlineSource* source;
  DsVirtualClockQueue* queue;
  DsClockCcSink* sink;
  void* engineOwner;
  DsStoreDevice device;
  uint64_t serial;
  uint32_t timestamp, count, capacity, ownerLast, sinkLast;
  int32_t voltage;
  uint32_t pulseStart, pulseDuration;
  uint8_t sourceIndex, channel, control, lowValue, highValue;
  bool pulseActive, sinkSent, sinkHigh, queueInclusive, active, fault;
};
bool dsVirtualClockStopBegin(DsVirtualClockStopTask& task, DsVirtualClockBus& owner, uint32_t timestamp);
DsTimelineDispatch dsVirtualClockStopPoll(DsVirtualClockStopTask& task);
// Cancellation faults the owner; quiet and abort it before reuse. If the
// snapshot is corrupt, abandon only after the broker stops and every original
// output route has been independently quieted.
bool dsVirtualClockStopCancel(DsVirtualClockStopTask& task, bool brokerStopped);
bool dsVirtualClockStopAbandon(DsVirtualClockStopTask& task, bool brokerStopped, bool outputsQuiet);
#endif
