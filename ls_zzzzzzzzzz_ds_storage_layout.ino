/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// This layout is provisional. Its owner must reserve the whole device region,
// validate the physical chip and exclude all other accesses and reformatting.
boolean dsStorageLayoutInit(DsStorageLayout& layout, const DsStoreDevice& device) {
  if (!device.read || !device.write || device.size < DS_LAYOUT_BYTES ||
      device.base > UINT32_MAX - device.size ||
      dsStoreOverlaps(&layout, sizeof(layout), &device, sizeof(device))) return false;
  DsStorageLayout next = {};
  next.events = device;
  next.events.size = DS_LAYOUT_EVENT_BYTES;
  next.chords = device;
  next.chords.base += DS_LAYOUT_EVENT_BYTES;
  next.chords.size = DS_LAYOUT_CHORD_BYTES;
  next.manifest = device;
  next.manifest.base += DS_LAYOUT_EVENT_BYTES + DS_LAYOUT_CHORD_BYTES;
  next.manifest.size = DS_LAYOUT_MANIFEST_BYTES;
  next.staging = device;
  next.staging.base += DS_LAYOUT_EVENT_BYTES + DS_LAYOUT_CHORD_BYTES + DS_LAYOUT_MANIFEST_BYTES;
  next.staging.size = DS_LAYOUT_STAGING_BYTES;
  next.root = device;
  next.root.base += DS_LAYOUT_EVENT_BYTES + DS_LAYOUT_CHORD_BYTES + DS_LAYOUT_MANIFEST_BYTES + DS_LAYOUT_STAGING_BYTES;
  next.root.size = DS_LAYOUT_ROOT_BYTES;
  // Optional transient scratch lies outside every persistent song region.
  if (device.size - DS_LAYOUT_BYTES >= DS_PANEL_SCRATCH_BYTES) {
    next.panelScratch = device;
    next.panelScratch.base += DS_LAYOUT_BYTES;
    next.panelScratch.size = DS_PANEL_SCRATCH_BYTES;
  }
  layout = next;
  return true;
}
