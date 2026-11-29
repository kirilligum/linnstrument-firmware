/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_SYSTEM_BEAT_H
#define LS_DS_SYSTEM_BEAT_H

// Explicit system-beat anchor for an exclusively owned timed clock. Zero the
// object first; initialize at a known beat with no queued pulses, and preserve
// this object until close.
// A timed-clock pulse commit advances the queue serial exactly once. A caller
// must not close/reinitialize the clock or change its queue outside the owner.
struct DsSystemBeat {
  DsTimedClock* clock;
  void* dependent;
  uint64_t serial;
  double anchorBeat, anchorPhase;
  bool active;
};
bool dsSystemBeatInit(DsSystemBeat& beat, DsTimedClock& clock, double anchorBeat);
bool dsSystemBeatAt(const DsSystemBeat& beat, uint32_t timestamp, double& value);
// Norns clock.sync(1/4) chooses the next quarter-beat quantum, with the
// scheduler's float epsilon. This calculates a beat, not a MIDI deadline.
bool dsSystemBeatNextQuarter(const DsSystemBeat& beat, uint32_t timestamp, double& value);
bool dsSystemBeatClose(DsSystemBeat& beat);
#endif
