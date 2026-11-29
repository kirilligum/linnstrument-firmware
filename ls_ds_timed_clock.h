/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TIMED_CLOCK_H
#define LS_DS_TIMED_CLOCK_H
#include "ls_ds_clock.h"
#include "ls_ds_pulse_queue.h"

// Experimental owner. Zero-initialize once and serialize access. The borrowed
// clock and slots must not overlap this object or each other and remain
// exclusively controlled by this owner until close. Do not copy or move an
// active owner.
// It does not own MIDI, note cleanup, UI events, or a physical output. The
// caller orders commands against all other inputs before submitting them.
struct DsTimedClock {
  DsInternalClock* clock;
  void* beatOwner;
  DsPulseQueue queue;
  double queuedTempo, expectedTempo;
  uint32_t tempoTime, expectedBeatMicros;
  uint16_t pending, maxBacklog;
  bool active, fault, tempoPending;
};
bool dsTouchCaptureAllowsClockHorizon(const DsTimedClock& clock, uint32_t horizon);
enum DsTimedClockResult { DS_TIMED_CLOCK_READY, DS_TIMED_CLOCK_BUSY,
  DS_TIMED_CLOCK_INVALID, DS_TIMED_CLOCK_FAULT };
// Init starts a stopped caller-owned clock. Attach preserves an already
// started clock only when it has no outstanding whole pulse. Attach preserves
// lastMicros, so the caller must supply the intended time horizon. Direct
// clock writes are forbidden while attached; integrity checks do not detect
// every possible out-of-band modification.
bool dsTimedClockInit(DsTimedClock& owner, DsInternalClock& clock,
  DsPulseTimeInterval* slots, uint16_t capacity, uint32_t now, double tempo, uint16_t maxBacklog);
bool dsTimedClockAttach(DsTimedClock& owner, DsInternalClock& clock,
  DsPulseTimeInterval* slots, uint16_t capacity, uint16_t maxBacklog);
// Detach preserves the borrowed clock; close stops it. Both require no
// outstanding pulse, tempo command, or attached system-beat owner.
bool dsTimedClockDetach(DsTimedClock& owner);
bool dsTimedClockClose(DsTimedClock& owner);
// Abort stops the clock and discards both; first release the system-beat owner.
// the external owner must separately stop notes and lower any output.
bool dsTimedClockAbort(DsTimedClock& owner);
// Bulk accumulation is safe only when no intervening pulse or event can
// change tempo. BUSY does not publish now; retain that horizon and retry.
DsTimedClockResult dsTimedClockAccumulate(DsTimedClock& owner, uint32_t now);
// Stops at the first nominal pulse at or before now. If a pulse is produced,
// peek, dispatch all ordered side effects, and commit before advancing again.
// reached reports whether the requested horizon was reached. The owner of
// other events must choose an earlier horizon when one precedes the pulse.
DsTimedClockResult dsTimedClockAdvanceBoundary(DsTimedClock& owner, uint32_t now, bool& reached);
// BUSY retains the command. Retry with identical now and tempo after draining
// pulses; all later input must wait until this command completes or is aborted.
DsTimedClockResult dsTimedClockSetTempo(DsTimedClock& owner, uint32_t now, double tempo);
// Apply an automation change belonging to the currently held pulse, without
// committing that pulse. The event broker must establish the event order.
DsTimedClockResult dsTimedClockSetTempoAtHeldPulse(DsTimedClock& owner,
  uint64_t token, uint32_t timestamp, double tempo);
DsTimedClockResult dsTimedClockPeek(DsTimedClock& owner, bool& available, uint32_t& timestamp, uint64_t& token);
DsTimedClockResult dsTimedClockCommit(DsTimedClock& owner, uint64_t token);
#endif
