/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_PANEL_STORE_H
#define LS_DS_PANEL_STORE_H
#include "ls_ds_panel.h"
#include "ls_ds_store.h"

// Two independent copies protect the previous value from a torn replacement.
const uint32_t DS_PANEL_SCRATCH_BYTES = 2u * DS_PANEL_DEFERRED_SLOTS * 8u;
static_assert(sizeof(double) == 8, "panel scratch requires binary64 values");
enum DsPanelScratchResult { DS_PANEL_SCRATCH_READY, DS_PANEL_SCRATCH_ABSENT,
  DS_PANEL_SCRATCH_BUSY, DS_PANEL_SCRATCH_IO_ERROR, DS_PANEL_SCRATCH_INVALID };
struct DsPanelScratch {
  DsStoreDevice device;
  uint8_t present[(DS_PANEL_DEFERRED_SLOTS + 7) / 8];
  uint8_t active[(DS_PANEL_DEFERRED_SLOTS + 7) / 8];
  uint16_t count;
  bool busy;
};
DsPanelScratchResult dsPanelScratchGet(DsPanelScratch& store, uint8_t page, uint8_t index, double& value);
DsPanelScratchResult dsPanelScratchPut(DsPanelScratch& store, uint8_t page, uint8_t index, double value);
DsPanelScratchResult dsPanelScratchRemove(DsPanelScratch& store, uint8_t page, uint8_t index);
#endif
