/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_PULSE_H
#define LS_DS_VIRTUAL_PULSE_H
#include "ls_ds_timeline.h"
#include "ls_ds_virtual_cv.h"

// Experimental low-edge source for the four ordinary virtual trigger buses.
// The bank, routes and all producers must be exclusively owned by the ordered
// timeline. Only one bank may be bound at a time. This component is not
// installed in the product; the caller must arbitrate other writes to a bus.
struct DsVirtualClockBus;
struct DsVirtualPulseSource {
  DsVirtualClockBus* scratchSharedClock; // Unsafe isolated prototype only.
  bool scratchPinnedQuiet;
  DsVirtualCvBank* bank;
  DsVirtualCvBank* reservedBank;
  void* clearOwner;
  DsVirtualCvBus buses[4];
  DsVirtualCvCcRoute routes[4];
  uint64_t serial;
  uint32_t last, deadline, highTimestamp, quietTimestamp;
  uint8_t source, selected, highBus, quietMode, quietNext, quietSent;
  bool active, fault, servicing, reserved, pending, delivered, highPending, sealed;
};
// The bound bank cannot be serviced while an edge is reserved or due, and its
// CC routes cannot change until it is released. Other producers must still use
// the same ordered timeline and its watermarks.
bool dsVirtualPulseAllowsBankService(const DsVirtualCvBank& bank, uint32_t timestamp);
bool dsVirtualPulseAllowsBankTrigger(const DsVirtualCvBank& bank);
bool dsVirtualPulseBoundTo(const DsVirtualPulseSource& source, const DsVirtualCvBank& bank);
bool dsVirtualPulseInit(DsVirtualPulseSource& source, DsVirtualCvBank& bank,
  uint8_t sourceIndex, uint32_t start);
// Advance only after every source has completed through this watermark. This
// also keeps the modular time comparison unambiguous during long idle periods.
bool dsVirtualPulseAdvance(DsVirtualPulseSource& source, uint32_t watermark);
// Close releases this source; it does not prove that external CC outputs are
// quiet. The owning mode must settle or reset those outputs separately.
bool dsVirtualPulseClose(DsVirtualPulseSource& source);
// Stop the broker and all producers first. The caller must independently quiet
// any physical outputs and discard or recover the bank before reuse.
bool dsVirtualPulseAbort(DsVirtualPulseSource& source, bool brokerStopped, bool outputsQuiet);
// Stop every producer and the broker before starting. Admit a zero-voltage CC
// for each enabled route, one at a time, and retry with the same timestamp.
// ACCEPTED means queued, not delivered: drain the MIDI queue before aborting
// with outputsQuiet. The bank must be discarded or recovered after abort.
DsTimelineDispatch dsVirtualPulseQuietCc(DsVirtualPulseSource& source, uint32_t timestamp, bool brokerStopped);
// Ordered, reusable all-low operation for a transport boundary. All earlier
// low deadlines must have been dispatched and other bank writers fenced. Begin
// before the source watermark is sealed at this timestamp. Poll until accepted;
// cancellation requires a stopped broker and faults the source
// so the owner must run quiet cleanup before releasing it. If the bank snapshot
// is corrupt, independently quiet outputs before abandoning the task.
struct DsVirtualPulseClearTask {
  DsVirtualPulseSource* source;
  uint32_t timestamp;
  uint8_t next, sent;
  bool active, fault;
};
bool dsVirtualPulseClearBegin(DsVirtualPulseClearTask& task, DsVirtualPulseSource& source, uint32_t timestamp);
DsTimelineDispatch dsVirtualPulseClearPoll(DsVirtualPulseClearTask& task);
bool dsVirtualPulseClearCancel(DsVirtualPulseClearTask& task, bool brokerStopped);
bool dsVirtualPulseClearAbandon(DsVirtualPulseClearTask& task, bool brokerStopped, bool outputsQuiet);
// A pending high must be retried with the same bus and timestamp. It blocks
// bank service and low-source probing until MIDI has admitted the edge. A new
// high at an already advanced watermark is rejected; one at the timestamp of
// a just-committed low remains valid until that watermark is advanced.
DsTimelineDispatch dsVirtualPulseTrigger(DsVirtualPulseSource& source, uint8_t bus,
  uint32_t timestamp, bool resume);
DsTimelineProbe dsVirtualPulsePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsVirtualPulseRelease(void* context, uint64_t token);
bool dsVirtualPulseCommit(void* context, uint64_t token);
DsTimelineDispatch dsVirtualPulseDispatch(void* context, uint8_t sourceIndex,
  uint32_t timestamp, uint64_t token, bool resume);
#endif
