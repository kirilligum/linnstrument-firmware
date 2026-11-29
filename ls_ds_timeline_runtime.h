/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TIMELINE_RUNTIME_H
#define LS_DS_TIMELINE_RUNTIME_H

// Experimental pulse dispatcher for the generic timeline. The caller must
// own both objects and all other runtime entry points while attached. The
// engine's service preparation and exact service timestamp, input watermarks,
// note cleanup, and transport policy remain the caller's responsibility.
struct DsTimelineRuntime {
  DsAsyncRuntime* runtime;
  DsTimedClock* clock;
  uint8_t source, stageBudget;
  bool active;
};
// First K2 during internal-clock playback: admit MIDI Stop before committing
// the quantized pause request. Caller identifies the unambiguous K2 gesture,
// serializes the mode and retries a pending dispatch with the same timestamp.
struct DsSurfaceOrderedPause {
  DsMode* mode;
  uint32_t timestamp;
  bool active, pending, sendMidi;
};
// Experimental ordered-start controller. Zero-initialize before attachment.
// The owner pins all objects and
// serializes the controller with the clock, touch replay and MIDI queue. It
// has an opt-in scanner adapter but no product lifecycle. The ordered
// second-K2 path requires the caller to service backing storage while
// retaining the triggering touch; external clock reset remains unsupported.
struct DsSurfaceOrderedResume {
  DsMode* mode;
  DsQuarterResume* source;
  void* dependent;
  uint32_t stopTimestamp;
  uint8_t sourceIndex, resetStage;
  bool active, dispatched, completed, stopRequested, stopPending, sendMidi;
  bool restartAsStart, startedStopped;
};
bool dsSurfaceOrderedResumeAttach(DsSurfaceOrderedResume& task, DsMode& mode,
  DsQuarterResume& source, uint8_t sourceIndex);
// The owner restores the retained upstream method before a stopped or paused
// start if the controller was attached after prior transport activity.
bool dsSurfaceOrderedResumeSetStartMethod(DsSurfaceOrderedResume& task, bool start);
bool dsSurfaceOrderedResumeBegin(DsSurfaceOrderedResume& task, DsMode& mode,
  DsQuarterResume& source, uint8_t sourceIndex, uint32_t timestamp);
DsTimelineProbe dsSurfaceOrderedResumePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsSurfaceOrderedResumeRelease(void* context, uint64_t token);
bool dsSurfaceOrderedResumeCommit(void* context, uint64_t token);
DsTimelineDispatch dsSurfaceOrderedResumeDispatch(void* context, uint8_t source,
  uint32_t timestamp, uint64_t token, bool resume);
DsTimelineDispatch dsSurfaceOrderedResumePause(DsSurfaceOrderedResume& task, uint32_t timestamp, bool resume);
// Experimental second K2 during an ordered start. The caller retains the
// triggering event and services storage while retrying the same timestamp.
DsTimelineDispatch dsSurfaceOrderedResumeReset(DsSurfaceOrderedResume& task, uint32_t timestamp, bool resume);
bool dsSurfaceOrderedResumeCancelPause(DsSurfaceOrderedResume& task, uint32_t timestamp);
// Only after broker dispatch stops; cancels a Stop that was never admitted.
bool dsSurfaceOrderedResumeCancelPendingPause(DsSurfaceOrderedResume& task, uint32_t timestamp);
// Stop broker dispatch first. A Stop already admitted during reset remains in
// the MIDI queue and is the owner's responsibility to drain or reconcile.
bool dsSurfaceOrderedResumeCancelPendingReset(DsSurfaceOrderedResume& task, uint32_t timestamp);
// Close only after the broker has stopped using this source.
bool dsSurfaceOrderedResumeClose(DsSurfaceOrderedResume& task);
// Only after stopping broker dispatch and resolving any admitted output.
bool dsSurfaceOrderedResumeAbort(DsSurfaceOrderedResume& task);
bool dsSurfaceOrderedPauseBegin(DsSurfaceOrderedPause& task, DsMode& mode, uint32_t timestamp);
DsTimelineDispatch dsSurfaceOrderedPauseService(DsSurfaceOrderedPause& task, bool resume);
bool dsSurfaceOrderedPauseCancel(DsSurfaceOrderedPause& task);
// Call after a complete ordered pulse to publish the quantized pause state.
bool dsSurfaceOrderedPauseObserve(DsMode& mode);
bool dsTimelineRuntimeAttach(DsTimelineRuntime& bridge, DsAsyncRuntime& runtime,
  DsTimedClock& clock, uint8_t source, uint8_t stageBudget);
// Detach only after the broker and runtime are drained; it detaches the
// borrowed clock too. Abort faults the runtime and stops the clock; the owner
// must abort the broker and clean up outputs.
bool dsTimelineRuntimeDetach(DsTimelineRuntime& bridge);
// Once an ordered stop has committed, and all other sources and outputs are
// quiesced, discard future clock pulses without faulting the runtime. The
// caller must finish note cleanup and restart the internal clock before any
// subsequent legacy service. Never use during a partially dispatched event.
bool dsTimelineRuntimeStop(DsTimelineRuntime& bridge, DsTimeline& timeline, bool stopCommitted);
// Variant for handing control to the existing surface, which services its
// internal clock while stopped. Restart at the committed stop timestamp.
bool dsTimelineRuntimeStopForSurface(DsTimelineRuntime& bridge, DsTimeline& timeline, bool stopCommitted);
bool dsTimelineRuntimeAbort(DsTimelineRuntime& bridge);
// After abort has stopped dispatch and faulted the async runtime, retry this
// operation at a stable timestamp until the virtual clock's CC is low and the
// dependency is released. The caller still owns broker and deadline cleanup.
DsTimelineDispatch dsAsyncEngineQuietAbortedClock(DsAsyncEngine& task, uint32_t timestamp);
// Same bounded clock-output cleanup after a committed normal stop. Broker
// dispatch must already be stopped; this does not itself stop transport.
DsTimelineDispatch dsAsyncEngineQuietClockForStop(DsAsyncEngine& task, uint32_t timestamp, bool stopCommitted);
DsTimelineDispatch dsTimelineRuntimePulse(void* context, uint8_t source,
  uint32_t timestamp, uint64_t token, bool resume);
#endif
