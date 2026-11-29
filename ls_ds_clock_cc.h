/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_CLOCK_CC_H
#define LS_DS_CLOCK_CC_H
#include <stdint.h>
#include "ls_ds_timeline.h"

// Zero-initialize before first use. This experimental ordered MIDI CC sink's
// owner serializes calls, keeps
// a pending edge stable, and handles stopping outputs before abandoning it.
// Queue admission is not proof that a receiver got the message on time.
struct DsClockCcSink {
  void* owner;
  uint32_t lastTime, pendingTime;
  uint8_t channel, control, lowValue, highValue;
  bool active, sent, high, pending, pendingHigh;
};
bool dsClockCcInit(DsClockCcSink& sink, uint8_t channel, uint8_t control,
                   uint8_t lowValue, uint8_t highValue);
DsTimelineDispatch dsClockCcEmit(DsClockCcSink& sink, uint32_t timestamp, bool high, bool resume);
// A pending edge has not entered the MIDI queue and can be cancelled. The
// caller must still admit a low before closing if an earlier high was sent.
bool dsClockCcCancelPending(DsClockCcSink& sink);
// Closing requires the last admitted edge to be low and no pending edge.
bool dsClockCcClose(DsClockCcSink& sink);
#endif
