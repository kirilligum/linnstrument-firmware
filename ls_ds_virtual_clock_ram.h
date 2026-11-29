/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_CLOCK_RAM_H
#define LS_DS_VIRTUAL_CLOCK_RAM_H
#include "ls_ds_store.h"

// The buffer is transient, exclusively owned by the queue, and must remain
// live until the queue is closed. It must not overlap this context, device,
// queue, operation state, or any I/O arguments. The caller enforces ownership.
struct DsVirtualClockRamStore {
  uint8_t* bytes;
  uint32_t size;
};
bool dsVirtualClockRamStoreInit(DsVirtualClockRamStore& store, uint8_t* bytes,
  uint32_t size, DsStoreDevice& device);
#endif
