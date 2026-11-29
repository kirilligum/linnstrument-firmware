/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_PULSE_TIME_H
#define LS_DS_PULSE_TIME_H
#include <stdint.h>

// Zero-initialize before use. Experimental reconstruction of nominal 48-PPQN crossings for one interval
// at constant tempo. Begin only after earlier accumulated pulses were drained.
// Keep the interval unchanged until exhausted. This is not a MIDI input
// timestamp or proof of actual output timing.
struct DsPulseTimeInterval {
  double initialFraction, tempo;
  uint32_t initialPhase;
  uint32_t start, elapsed, next, count;
  bool active;
};
bool dsPulseTimeBegin(DsPulseTimeInterval& interval, uint32_t start, uint32_t end,
  uint32_t phase, double fraction, double tempo, uint32_t maxPulses);
bool dsPulseTimeNext(DsPulseTimeInterval& interval, bool& available, uint32_t& timestamp);
#endif
