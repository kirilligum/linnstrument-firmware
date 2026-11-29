/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <float.h>

// The caller reserves the entire tail region and excludes all other writers.
// Neither this scratch space nor its occupancy bits survive a session restart.
boolean dsPanelScratchDevice(const DsStoreDevice& device, DsStoreDevice& scratch) {
  if (!device.read || !device.write || device.size < DS_LAYOUT_BYTES ||
      device.size - DS_LAYOUT_BYTES < DS_PANEL_SCRATCH_BYTES ||
      device.base > UINT32_MAX - device.size ||
      dsStoreOverlaps(&device, sizeof(device), &scratch, sizeof(scratch))) return false;
  DsStoreDevice next = device;
  next.base += DS_LAYOUT_BYTES;
  next.size = DS_PANEL_SCRATCH_BYTES;
  scratch = next;
  return true;
}

// The caller must not reinitialize the store while an operation owns it.
boolean dsPanelScratchInit(DsPanelScratch& store, const DsStoreDevice& device) {
  if (!device.read || !device.write || device.size < DS_PANEL_SCRATCH_BYTES ||
      device.base > UINT32_MAX - device.size ||
      dsStoreOverlaps(&store, sizeof(store), &device, sizeof(device))) return false;
  DsStoreDevice next = device;
  memset(&store, 0, sizeof(store));
  store.device = next;
  return true;
}

static uint32_t dsPanelScratchAddress(const DsPanelScratch& store, uint16_t slot, byte bank) {
  return store.device.base + ((uint32_t)slot * 2u + bank) * 8u;
}

DsPanelScratchResult dsPanelScratchGet(DsPanelScratch& store, byte page, byte index, double& value) {
  uint16_t slot;
  if (!dsPanelDeferredSlot(page, index, slot) || dsStoreOverlaps(&store, sizeof(store), &value, sizeof(value)))
    return DS_PANEL_SCRATCH_INVALID;
  if (store.busy) return DS_PANEL_SCRATCH_BUSY;
  byte mask = 1u << (slot % 8);
  if (!(store.present[slot / 8] & mask)) return DS_PANEL_SCRATCH_ABSENT;
  byte bytes[8];
  store.busy = true;
  boolean ok = store.device.read(store.device.context,
    dsPanelScratchAddress(store, slot, (store.active[slot / 8] & mask) != 0), bytes, sizeof(bytes));
  store.busy = false;
  if (!ok) return DS_PANEL_SCRATCH_IO_ERROR;
  double next;
  memcpy(&next, bytes, sizeof(next));
  if (next != next || next > DBL_MAX || next < -DBL_MAX) return DS_PANEL_SCRATCH_IO_ERROR;
  value = next;
  return DS_PANEL_SCRATCH_READY;
}

DsPanelScratchResult dsPanelScratchPut(DsPanelScratch& store, byte page, byte index, double value) {
  uint16_t slot;
  if (!dsPanelDeferredSlot(page, index, slot) || value != value || value > DBL_MAX || value < -DBL_MAX)
    return DS_PANEL_SCRATCH_INVALID;
  if (store.busy) return DS_PANEL_SCRATCH_BUSY;
  byte mask = 1u << (slot % 8);
  boolean present = store.present[slot / 8] & mask;
  byte bank = present ? !(store.active[slot / 8] & mask) : 0;
  byte bytes[8], verify[8];
  memcpy(bytes, &value, sizeof(bytes));
  uint32_t address = dsPanelScratchAddress(store, slot, bank);
  store.busy = true;
  boolean ok = store.device.write(store.device.context, address, bytes, sizeof(bytes)) &&
    store.device.read(store.device.context, address, verify, sizeof(verify)) &&
    !memcmp(bytes, verify, sizeof(bytes));
  store.busy = false;
  if (!ok) return DS_PANEL_SCRATCH_IO_ERROR;
  if (bank) store.active[slot / 8] |= mask;
  else store.active[slot / 8] &= ~mask;
  if (!present) { store.present[slot / 8] |= mask; ++store.count; }
  return DS_PANEL_SCRATCH_READY;
}

DsPanelScratchResult dsPanelScratchRemove(DsPanelScratch& store, byte page, byte index) {
  uint16_t slot;
  if (!dsPanelDeferredSlot(page, index, slot)) return DS_PANEL_SCRATCH_INVALID;
  if (store.busy) return DS_PANEL_SCRATCH_BUSY;
  byte mask = 1u << (slot % 8);
  if (!(store.present[slot / 8] & mask)) return DS_PANEL_SCRATCH_ABSENT;
  store.present[slot / 8] &= ~mask;
  --store.count;
  return DS_PANEL_SCRATCH_READY;
}
