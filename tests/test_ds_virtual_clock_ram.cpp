/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_virtual_clock_ram_store_holds_upstream_scheduler_capacity) {
  linn::reset();
  byte bytes[802];
  memset(bytes, 0xa5, sizeof(bytes));
  DsVirtualClockRamStore store = {};
  DsStoreDevice device = {};
  CHECK(!dsVirtualClockRamStoreInit(store, 0, 800, device));
  CHECK(!dsVirtualClockRamStoreInit(store, (byte*)&store, sizeof(store), device));
  CHECK(dsVirtualClockRamStoreInit(store, bytes + 1, 800, device));
  byte sample[8] = {};
  CHECK(!device.read(device.context, 799, sample, sizeof(sample)));
  CHECK(!device.write(device.context, 799, sample, sizeof(sample)));
  CHECK(!device.read(device.context, 0, bytes + 1, sizeof(sample)));
  CHECK(!device.write(device.context, 0, bytes + 1, sizeof(sample)));
  CHECK(!device.write(device.context, 0, (byte*)&store, sizeof(store)));
  DsVirtualClockQueue queue = {};
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  for (uint32_t i = 0; i < 100; ++i)
    CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100 - i), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 1), DS_VCLOCK_QUEUE_FULL);
  bool expired = false;
  uint32_t deadline = 0;
  for (uint32_t i = 1; i <= 100; ++i) {
    CHECK_EQ(dsVirtualClockQueueService(queue, i, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
    CHECK(expired); CHECK_EQ(deadline, i);
    CHECK_EQ(dsVirtualClockQueueService(queue, i, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
    CHECK(!expired);
  }
  CHECK_EQ(bytes[0], 0xa5); CHECK_EQ(bytes[801], 0xa5);
  CHECK(dsVirtualClockQueueClose(queue));
}
