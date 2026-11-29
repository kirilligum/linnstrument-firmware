/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TOUCH_REPLAY_H
#define LS_DS_TOUCH_REPLAY_H
#include "ls_ds_timeline_runtime.h"
#include "ls_ds_timeline_adapters.h"
#include "ls_ds_virtual_pulse.h"
#include "ls_ds_virtual_bank_clear.h"

#if defined(DS_ORDERED_CAPTURE_ENABLED) && !defined(LINN_DESKTOP)
#error Ordered scanner capture requires the Dreamsequence product binding.
#endif

// Experimental adapter for a quiescent, exclusively owned surface. The
// caller supplies all input watermarks, services deferred operations in event
// order, and resolves pending actions and held touches before close or abort.
// The physical scanner adapter is opt-in; no product lifecycle is installed.
struct DsTouchReplay {
  DsMode* mode;
  DsTouchQueue* queue;
  DsSurfaceOrderedResume* start;
  void* capture;
  DsEngineEventAdapter* shuffleAdapter;
  DsBackgroundGenerator* background;
  DsGeneratorEvent* backgroundEvent;
  DsGeneratorSong* backgroundSong;
  DsSurfaceOrderedPause pause;
  uint16_t stripPositions[9];
  uint8_t source, shuffleTarget, midiPendingHead;
  bool active, servicing, fault, shufflePending, midiPending;
};
// Experimental scanner adapter. The owner fences settings, MIDI, serial and
// other producers, keeps all objects alive and serializes dispatch. Timestamps
// are taken when the handler processes a cell, not at physical contact.
struct DsTouchCapture {
  DsTouchReplay* replay;
  DsTimeline* timeline;
  uint32_t scannerWatermark;
  uint8_t held[25];
  bool active, fault, servicing, scannerSealed;
};
// The timeline owner keeps this composition and its dependencies alive until
// the broker stops. Input watermarks and lifecycle remain owner responsibilities.
struct DsSurfaceOrderedComposition {
  DsMode* mode;
  DsTimelineRuntime* runtime;
  DsTouchReplay* touch;
  DsSurfaceOrderedResume* start;
  DsVirtualDeadlineSource* deadline;
  DsVirtualPulseSource* pulse;
  DsEngineEventAdapter* pulseAdapter;
};
bool dsSurfaceOrderedPulseAdapterConnected(const DsMode& mode, DsEngineEventAdapter& adapter);
DsTimelineDispatch dsSurfaceOrderedCompositionAction(void* context, uint8_t source,
  uint32_t timestamp, uint64_t token, bool resume);
// Caller-owned lifecycle for the internal-clock, touch and start sources.
// The caller keeps both slot arrays exclusive and supplies a complete
// watermark for every non-scanner producer until each run has finished.
struct DsSurfaceOrderedOwner {
  DsMode* mode;
  DsTimedClock clock;
  DsTimelineRuntime runtime;
  DsSystemBeat beat;
  DsQuarterResume quarter;
  DsSurfaceOrderedResume start;
  DsTouchQueue queue;
  DsTouchReplay replay;
  DsBackgroundGenerator background;
  DsTimelineSource sources[5];
  DsSurfaceOrderedComposition composition;
  DsTimeline timeline;
  DsTimelineClockRun run;
  DsTouchCapture capture;
  DsVirtualPulseClearTask endClear;
  DsVirtualClockStopTask endClock;
  DsVirtualBankClearTask endBank;
  DsVirtualCvCcRoute abortRoutes[4];
  uint32_t abortMicros, ccTimestamp, endTimestamp;
  uint8_t abortStage, endStage;
  bool active, servicing, fault, ccPending, abortBankDone, abortRoutesReady, explicitStop;
};
bool dsVirtualPulseInitOwned(DsVirtualPulseSource& pulse, DsVirtualCvBank& bank, uint8_t sourceIndex, uint32_t start, DsSurfaceOrderedOwner& owner);
enum DsOrderedCheckpointStatus { DS_ORDERED_CHECKPOINT_IDLE, DS_ORDERED_CHECKPOINT_WAIT,
  DS_ORDERED_CHECKPOINT_DONE, DS_ORDERED_CHECKPOINT_FAILED };
struct DsOrderedCheckpoint {
  DsModeOwner* modeOwner;
  DsSurfaceOrderedOwner* ordered;
  DsPulseTimeInterval* clockSlots;
  DsTouchEvent* touchSlots;
  DsVirtualPulseSource* pulse;
  DsEngineEventAdapter* pulseAdapter;
  DsVirtualClockBus* virtualClock;
  uint16_t clockCapacity, touchCapacity, maxBacklog;
  uint8_t stageBudget;
  DsOrderedCheckpointStatus status;
  bool detached, servicing, recovering;
};
enum DsOrderedExitStatus { DS_ORDERED_EXIT_IDLE, DS_ORDERED_EXIT_WAIT, DS_ORDERED_EXIT_DONE, DS_ORDERED_EXIT_FAILED };
struct DsOrderedExit {
  DsModeOwner* modeOwner;
  DsSurfaceOrderedOwner* ordered;
  DsPulseTimeInterval* clockSlots;
  DsTouchEvent* touchSlots;
  DsVirtualPulseSource* pulse;
  DsEngineEventAdapter* pulseAdapter;
  DsVirtualClockBus* virtualClock;
  uint16_t clockCapacity, touchCapacity, maxBacklog;
  uint8_t stageBudget;
  DsOrderedExitStatus status;
  bool detached, servicing, prompted;
};
bool dsOrderedExitBegin(DsOrderedExit& task, DsModeOwner& modeOwner, DsSurfaceOrderedOwner& ordered);
DsOrderedExitStatus dsOrderedExitService(DsOrderedExit& task, uint32_t now, uint16_t budget, bool outputDelivered, bool producersStopped);
bool dsOrderedCheckpointBegin(DsOrderedCheckpoint& task, DsModeOwner& modeOwner, DsSurfaceOrderedOwner& ordered);
DsOrderedCheckpointStatus dsOrderedCheckpointService(DsOrderedCheckpoint& task, uint32_t now,
  uint16_t budget, bool outputDelivered, bool producersStopped);
bool dsOrderedCheckpointRetryBeforePublication(DsOrderedCheckpoint& task, bool outputDelivered, bool producersStopped);
bool dsOrderedCheckpointBeginRecovery(DsOrderedCheckpoint& task, bool outputDelivered, bool producersStopped);
bool dsSurfaceOrderedOwnerAttach(DsSurfaceOrderedOwner& owner, DsMode& mode,
  DsPulseTimeInterval* clockSlots, uint16_t clockCapacity, DsTouchEvent* touchSlots,
  uint16_t touchCapacity, uint16_t maxBacklog, uint8_t stageBudget);
// A prepared, empty virtual-clock bus and deadline remain exclusively owned by
// the caller. Attach only while the timeline and all captured inputs are idle.
bool dsSurfaceOrderedOwnerAttachVirtualClock(DsSurfaceOrderedOwner& owner, DsVirtualClockBus& bus,
  bool producersStopped);
// Experimental ordinary pulse source; the clock-output owner cannot share the
// bank yet. The caller keeps both objects live and all other producers fenced.
bool dsSurfaceOrderedOwnerAttachVirtualPulse(DsSurfaceOrderedOwner& owner, DsVirtualPulseSource& pulse,
  DsEngineEventAdapter& adapter, bool producersStopped);
// A blocked LFO CC route pins its output timestamp; keep all producer fences
// valid and retry until READY. Draining the MIDI queue is the caller's job.
DsTimelineResult dsSurfaceOrderedOwnerService(DsSurfaceOrderedOwner& owner, uint32_t otherWatermark,
  bool otherComplete);
bool dsSurfaceOrderedOwnerClose(DsSurfaceOrderedOwner& owner);
// Producers must be stopped. Retry MORE or WAIT until READY; mode exit still
// owns MIDI note-off delivery, virtual-output cleanup and workspace release.
DsTimelineResult dsSurfaceOrderedOwnerAbort(DsSurfaceOrderedOwner& owner, bool producersStopped);
bool dsTouchCaptureInstall(DsTouchCapture& capture, DsTouchReplay& replay, DsTimeline& timeline);
bool dsTouchCaptureRemove(DsTouchCapture& capture);
// Abort only after the broker and touch queue stop and physical touches have
// been quarantined by the owner. Remaining musical cleanup is still required.
bool dsTouchCaptureAbort(DsTouchCapture& capture, bool touchesQuarantined);
bool dsTouchCaptureBound();
bool dsTouchCaptureFaulted();
bool dsTouchCaptureOwns(uint8_t column, uint8_t row);
bool dsTouchCaptureSensor(uint8_t kind, uint32_t nowMicros, uint32_t nowMillis);
bool dsTouchCaptureMidiNote(uint8_t note, uint8_t velocity, uint32_t nowMicros);
// Called only after the current physical scanner handler returns. The published
// inclusive watermark applies only to captured playing-cell events; control
// buttons, settings, MIDI and all other producers require separate fences.
bool dsTouchCaptureSealScanner();
// Enqueue a timestamped stop through the scanner source.
bool dsTouchCaptureRequestStop(uint32_t nowMicros, uint32_t nowMillis);
bool dsTouchReplayInit(DsTouchReplay& replay, DsMode& mode, DsTouchQueue& queue, uint8_t source);
bool dsTouchReplayBindResume(DsTouchReplay& replay, DsSurfaceOrderedResume& start);
bool dsTouchReplayUnbindResume(DsTouchReplay& replay);
// Stop broker dispatch first; release a held K2 whose MIDI Stop was not admitted.
bool dsTouchReplayCancelPendingResumePause(DsTouchReplay& replay);
// After broker and touch queue abort, release the controller for its own abort.
bool dsTouchReplayDetachResumeAfterAbort(DsTouchReplay& replay);
bool dsTouchReplayClose(DsTouchReplay& replay);
bool dsTouchReplayAbort(DsTouchReplay& replay);
// After stopping broker dispatch, cancel an unadmitted K2 pause and undo its
// held touch. The caller must then abort the timeline and touch queue before
// aborting replay; this intentionally faults replay against further dispatch.
bool dsTouchReplayCancelPendingPause(DsTouchReplay& replay);
DsTimelineDispatch dsTouchReplayDispatch(void* context, uint8_t source, uint32_t timestamp,
  uint64_t token, bool resume);
#endif
