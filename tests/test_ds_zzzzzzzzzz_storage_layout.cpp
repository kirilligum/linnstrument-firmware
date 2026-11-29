/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_storage_layout_partitions_full_capacity_without_overlap) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  DsStoreDevice device = dsEventStoreTestBacking(fake);
  DsStorageLayout layout = {};
  CHECK(dsStorageLayoutInit(layout, device));
  CHECK_EQ(DS_LAYOUT_BYTES, 2038498u);
  CHECK_EQ(layout.events.base, 0u);
  CHECK_EQ(layout.events.size, DS_LAYOUT_EVENT_BYTES);
  CHECK_EQ(layout.chords.base, layout.events.base + layout.events.size);
  CHECK_EQ(layout.manifest.base, layout.chords.base + layout.chords.size);
  CHECK_EQ(layout.staging.base, layout.manifest.base + layout.manifest.size);
  CHECK_EQ(layout.root.base, layout.staging.base + layout.staging.size);
  CHECK_EQ(layout.root.base + layout.root.size, DS_LAYOUT_BYTES);
  CHECK_EQ(layout.panelScratch.base, DS_LAYOUT_BYTES);
  CHECK_EQ(layout.panelScratch.size, DS_PANEL_SCRATCH_BYTES);
  CHECK(layout.panelScratch.context == device.context);
  DsStoreDevice panelScratch;
  CHECK(dsPanelScratchDevice(device, panelScratch));
  CHECK_EQ(panelScratch.base, layout.panelScratch.base);
  CHECK_EQ(panelScratch.size, layout.panelScratch.size);
  CHECK_EQ(device.size - DS_LAYOUT_BYTES, 58654u);
  DsSnapshot events, chords, manifest, staging, root;
  CHECK(dsSnapshotInit(events, layout.events));
  CHECK(dsSnapshotInit(chords, layout.chords));
  CHECK(dsSnapshotInit(manifest, layout.manifest));
  CHECK(dsSnapshotInit(staging, layout.staging));
  CHECK(dsSnapshotInit(root, layout.root));
  DsStoreDevice* regions[] = {&layout.events, &layout.chords, &layout.manifest, &layout.staging, &layout.root};
  for (byte i = 0; i < 5; ++i) {
    byte first = i + 1, last = i + 5;
    CHECK(regions[i]->write(regions[i]->context, regions[i]->base, &first, 1));
    CHECK(regions[i]->write(regions[i]->context, regions[i]->base + regions[i]->size - 1, &last, 1));
  }
  for (byte i = 0; i < 5; ++i) {
    byte value = 0;
    CHECK(regions[i]->read(regions[i]->context, regions[i]->base, &value, 1));
    CHECK_EQ(value, i + 1);
    CHECK(regions[i]->read(regions[i]->context, regions[i]->base + regions[i]->size - 1, &value, 1));
    CHECK_EQ(value, i + 5);
  }
  DsStorageLayout original = layout;
  device.size = DS_LAYOUT_BYTES - 1;
  CHECK(!dsStorageLayoutInit(layout, device));
  CHECK(!memcmp(&original, &layout, sizeof(layout)));
  device.size = DS_LAYOUT_BYTES;
  device.base = UINT32_MAX - DS_LAYOUT_BYTES + 1;
  CHECK(!dsStorageLayoutInit(layout, device));
  CHECK(!memcmp(&original, &layout, sizeof(layout)));
  device.base = 0;
  device.size = DS_LAYOUT_BYTES + DS_PANEL_SCRATCH_BYTES - 1;
  CHECK(dsStorageLayoutInit(layout, device));
  CHECK_EQ(layout.panelScratch.size, 0u);
  CHECK(layout.panelScratch.read == NULL);
  device.base = 17;
  device.size = DS_LAYOUT_BYTES + DS_PANEL_SCRATCH_BYTES;
  CHECK(dsStorageLayoutInit(layout, device));
  CHECK_EQ(layout.panelScratch.base, 17u + DS_LAYOUT_BYTES);
  CHECK_EQ(layout.panelScratch.size, DS_PANEL_SCRATCH_BYTES);
}
