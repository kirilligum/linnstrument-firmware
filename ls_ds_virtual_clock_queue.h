/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_CLOCK_QUEUE_H
#define LS_DS_VIRTUAL_CLOCK_QUEUE_H
#include <stdint.h>
#include "ls_ds_store.h"

// Each deadline consumes four bytes plus a CRC-32, including unused heap slots.
const uint8_t DS_VCLOCK_TIMER_RECORD_BYTES = 8;
// Zero-initialize before first use. Caller owns an exclusive, byte-addressable
// transient region. Contents are invalid after close or fault and must not
// overlap song or recovery storage. I/O failure invalidates the whole queue;
// the owner must lower the clock bus and complete output cleanup on fault.
struct DsVirtualClockQueue {
  DsStoreDevice device;
  void* stopOwner;
  void* deadlineOwner;
  uint32_t count, capacity, now;
  bool active, fault, busy, draining, drainInclusive;
};
// Internal callback snapshot, declared here for sketch prototype generation.
struct DsVirtualClockQueueSnapshot {
  DsStoreDevice device;
  void* deadlineOwner;
  uint32_t count, now;
  bool draining, drainInclusive;
};
enum DsVirtualClockQueueResult {
  DS_VCLOCK_QUEUE_READY, DS_VCLOCK_QUEUE_MORE, DS_VCLOCK_QUEUE_FULL,
  DS_VCLOCK_QUEUE_INVALID, DS_VCLOCK_QUEUE_FAULT
};
enum DsVirtualClockRootResult { DS_VCLOCK_ROOT_READY, DS_VCLOCK_ROOT_BUSY,
  DS_VCLOCK_ROOT_INVALID, DS_VCLOCK_ROOT_FAULT };
bool dsVirtualClockQueueInit(DsVirtualClockQueue& queue, const DsStoreDevice& device, uint32_t now);
bool dsVirtualClockQueueClose(DsVirtualClockQueue& queue);
// Inspect a verified root without advancing queue.now or removing it. A
// draining or busy heap reports BUSY. Caller serializes all queue operations
// and must hold the root stable through the event owner's reservation. Output
// arguments must not alias each other, the queue, or backing storage.
DsVirtualClockRootResult dsVirtualClockQueuePeekRoot(DsVirtualClockQueue& queue,
  bool& available, uint32_t& deadline);
DsVirtualClockQueueResult dsVirtualClockQueueSchedule(DsVirtualClockQueue& queue,
                                                       uint32_t now, uint32_t duration);
// Drain at a fixed horizon before advancing time. The caller chooses whether
// deadlines exactly at the horizon are included. For high-before-low ties,
// drain exclusively, schedule the high, then drain inclusively at that same
// horizon before advancing. Source clock tie order is not yet established.
// Output arguments must not alias each other, the queue or its backing store.
DsVirtualClockQueueResult dsVirtualClockQueueService(DsVirtualClockQueue& queue,
                                                      uint32_t now, bool inclusive, bool& expired,
                                                      uint32_t& deadline);
#endif
