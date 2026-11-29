/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_CLOCK_QUEUE_ASYNC_H
#define LS_DS_VIRTUAL_CLOCK_QUEUE_ASYNC_H
#include "ls_ds_virtual_clock_queue.h"

// Zero-initialize before use. Owns the queue until completion or abort. Each
// poll performs at most one store callback; callback execution itself must be
// bounded by the device driver. A failed or aborted operation faults the queue.
struct DsVirtualClockQueueAsync {
  DsVirtualClockQueue* queue;
  uint32_t value, index, parent, child, childValue, root, nextCount;
  uint8_t phase;
  bool inclusive, polling;
};
enum DsVirtualClockAsyncResult {
  DS_VCLOCK_ASYNC_DONE, DS_VCLOCK_ASYNC_PENDING, DS_VCLOCK_ASYNC_DUE, DS_VCLOCK_ASYNC_FULL,
  DS_VCLOCK_ASYNC_INVALID, DS_VCLOCK_ASYNC_FAULT
};
DsVirtualClockAsyncResult dsVirtualClockAsyncSchedule(DsVirtualClockQueueAsync& op,
  DsVirtualClockQueue& queue, uint32_t now, uint32_t duration);
DsVirtualClockAsyncResult dsVirtualClockAsyncService(DsVirtualClockQueueAsync& op,
  DsVirtualClockQueue& queue, uint32_t now, bool inclusive);
// DUE reports a verified root immediately, while heap repair remains pending;
// lower the output immediately and keep polling. DONE with expired true also
// reports a root when removal finished in the same poll. After any expiration,
// drain the same horizon again after DONE. Outputs change only on DUE or DONE.
// Outputs must not alias each other, the operation, the queue, or its store.
DsVirtualClockAsyncResult dsVirtualClockAsyncPoll(DsVirtualClockQueueAsync& op,
  bool& expired, uint32_t& deadline);
bool dsVirtualClockAsyncAbort(DsVirtualClockQueueAsync& op);
#endif
