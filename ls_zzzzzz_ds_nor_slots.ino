/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Sixteen independent two-bank slots on a reserved 16 MiB NOR region. The
// caller identifies and exclusively owns the physical chip and selected slot.
boolean dsNorSongSlot(const DsStoreDevice& device, byte slot, DsStoreDevice& output) {
  if (!device.read || slot >= DS_NOR_SONG_SLOT_COUNT || device.size < DS_NOR_LIBRARY_BYTES ||
      (device.base & 4095u) || device.base > UINT32_MAX - device.size ||
      dsStoreOverlaps(&device, sizeof(device), &output, sizeof(output))) return false;
  DsStoreDevice next = device;
  next.base += (uint32_t)slot * DS_NOR_SONG_SLOT_BYTES;
  next.size = DS_NOR_SONG_SLOT_BYTES;
  output = next;
  return true;
}
