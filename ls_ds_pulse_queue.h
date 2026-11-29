/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_PULSE_QUEUE_H
#define LS_DS_PULSE_QUEUE_H
#include "ls_ds_pulse_time.h"

// Zero-initialize once before first use; preserve the object across close and
// reopen to retain token generation. Caller owns the non-overlapping slot
// array exclusively until close and serializes all queue operations. Start phase and
// fraction of every pushed interval are supplied by its clock owner.
// FULL means capacity or the live timer window needs draining; retain the
// triggering event and retry. Empty
// intervals only advance lastEnd; tempo and transport events need their own
// ordered timeline and are not represented in this queue. Live intervals must
// remain within one unambiguous 32-bit timer half-cycle.
struct DsPulseQueue {
  DsPulseTimeInterval* slots;
  uint64_t serial;
  uint32_t lastEnd, pending;
  uint16_t capacity, head, count;
  bool active, held, fault;
};
enum DsPulseQueueResult { DS_PULSE_QUEUE_READY, DS_PULSE_QUEUE_FULL,
  DS_PULSE_QUEUE_INVALID, DS_PULSE_QUEUE_FAULT };
bool dsPulseQueueInit(DsPulseQueue& queue, DsPulseTimeInterval* slots, uint16_t capacity, uint32_t start);
bool dsPulseQueueClose(DsPulseQueue& queue);
DsPulseQueueResult dsPulseQueuePush(DsPulseQueue& queue, uint32_t start, uint32_t end,
  uint32_t phase, double fraction, double tempo, uint32_t maxPulses);
// Peek may retire an exhausted interval but repeats a held pulse until commit.
// Tokens are scoped to this queue. Close discards held and unprocessed pulses.
// Outputs must not alias the queue, slots, or one another.
DsPulseQueueResult dsPulseQueuePeek(DsPulseQueue& queue, bool& available,
  uint32_t& timestamp, uint64_t& token);
bool dsPulseQueueCommit(DsPulseQueue& queue, uint64_t token);
#endif
