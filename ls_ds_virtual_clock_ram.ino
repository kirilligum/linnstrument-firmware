/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsVirtualClockRamRead(void* context, uint32_t offset, byte* out, uint16_t size) {
  DsVirtualClockRamStore& store = *(DsVirtualClockRamStore*)context;
  if (!store.bytes || !out || offset > store.size || size > store.size - offset ||
      dsStoreOverlaps(&store, sizeof(store), out, size) ||
      dsStoreOverlaps(store.bytes, store.size, out, size)) return false;
  memcpy(out, store.bytes + offset, size);
  return true;
}

// The write path is nested inside queue and continuation snapshots. Inline
// these overlap checks to reduce call overhead on the nested write path.
static inline __attribute__((always_inline)) boolean dsVirtualClockRamWriteOverlaps(
    const void* first, size_t firstSize, const void* second, size_t secondSize) {
  uintptr_t a = (uintptr_t)first, b = (uintptr_t)second;
  return a <= b ? b - a < firstSize : a - b < secondSize;
}
static boolean dsVirtualClockRamWrite(void* context, uint32_t offset, const byte* in, uint16_t size) {
  DsVirtualClockRamStore& store = *(DsVirtualClockRamStore*)context;
  if (!store.bytes || !in || offset > store.size || size > store.size - offset ||
      dsVirtualClockRamWriteOverlaps(&store, sizeof(store), in, size) ||
      dsVirtualClockRamWriteOverlaps(store.bytes, store.size, in, size)) return false;
  memcpy(store.bytes + offset, in, size);
  return true;
}

boolean dsVirtualClockRamStoreInit(DsVirtualClockRamStore& store, byte* bytes,
  uint32_t size, DsStoreDevice& device) {
  if (!bytes || !size || dsStoreOverlaps(&store, sizeof(store), bytes, size) ||
      dsStoreOverlaps(&device, sizeof(device), bytes, size) ||
      dsStoreOverlaps(&store, sizeof(store), &device, sizeof(device))) return false;
  store.bytes = bytes;
  store.size = size;
  DsStoreDevice result = {&store, dsVirtualClockRamRead, dsVirtualClockRamWrite, 0, size};
  device = result;
  return true;
}
