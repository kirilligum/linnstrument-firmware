/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_TOUCH_QUEUE_H
#define LS_DS_TOUCH_QUEUE_H
#include <stdint.h>

enum DsTouchKind { DS_TOUCH_DOWN = 1, DS_TOUCH_MOVE, DS_TOUCH_UP, DS_TOUCH_STOP, DS_TOUCH_MIDI_NOTE };
// MIDI notes use x for the note and millis for the velocity.
struct DsTouchEvent {
  uint32_t micros, millis;
  uint16_t x;
  uint8_t column, row, kind;
};
struct DsTouchQueue {
  DsTouchEvent* slots;
  uint64_t serial;
  uint32_t lastMicros, stopMicros, stopMillis;
  uint16_t capacity, head, count, stopAhead;
  bool active, fault, stopPending;
};
// Zero-initialize once. Caller owns and serializes queue and slot storage.
// Init preserves the serial across reopen; close requires an empty queue.
// Overflow or out-of-order capture faults without silently losing events.
// Abort may discard events only after the owner has stopped outputs and
// resolved all held touches and pending dispatch. Consecutive timestamps and
// all live events must fit within one timer half-cycle. This queue does not
// establish a physical scan watermark or capture sensor data itself.
bool dsTouchQueueInit(DsTouchQueue& queue, DsTouchEvent* slots, uint16_t capacity, uint32_t start);
bool dsTouchQueueClose(DsTouchQueue& queue);
bool dsTouchQueueAbort(DsTouchQueue& queue);
// While empty, periodically advance the capture watermark so long idle
// periods do not make the next 32-bit timestamp ambiguous. This only records
// the caller's watermark; it does not establish one for physical input.
bool dsTouchQueueAdvanceWatermark(DsTouchQueue& queue, uint32_t now);
bool dsTouchQueuePush(DsTouchQueue& queue, const DsTouchEvent& event);
bool dsTouchQueuePeek(const DsTouchQueue& queue, DsTouchEvent& event, uint64_t& token);
bool dsTouchQueueCommit(DsTouchQueue& queue, uint64_t token);
// Outputs and source storage must not overlap. The event remains stable until
// commit; a source owner must prevent older arrivals across a broker horizon.
DsTimelineProbe dsTouchTimelinePeek(void* context, uint32_t& timestamp, uint64_t& token);
bool dsTouchTimelineCommit(void* context, uint64_t token);
#endif
