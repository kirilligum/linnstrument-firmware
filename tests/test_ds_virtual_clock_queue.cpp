/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

struct DsVirtualClockStoreTest {
  byte bytes[544];
  int writeBytesLeft;
  bool failRead, tryReentry, reentryRejected;
  unsigned reads, writes;
  DsVirtualClockQueue* queue;
};

static bool dsVirtualClockTestRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsVirtualClockStoreTest& store = *(DsVirtualClockStoreTest*)raw;
  ++store.reads;
  if (store.tryReentry) {
    store.tryReentry = false;
    store.reentryRejected = !dsVirtualClockQueueClose(*store.queue);
  }
  if (store.failRead || offset > sizeof(store.bytes) || size > sizeof(store.bytes) - offset) return false;
  memcpy(out, store.bytes + offset, size);
  return true;
}

static bool dsVirtualClockTestWrite(void* raw, uint32_t offset, const byte* input, uint16_t size) {
  DsVirtualClockStoreTest& store = *(DsVirtualClockStoreTest*)raw;
  ++store.writes;
  if (store.tryReentry) {
    store.tryReentry = false;
    store.reentryRejected = !dsVirtualClockQueueClose(*store.queue);
  }
  if (offset > sizeof(store.bytes) || size > sizeof(store.bytes) - offset) return false;
  uint16_t amount = store.writeBytesLeft < 0 || store.writeBytesLeft >= size ? size : store.writeBytesLeft;
  memcpy(store.bytes + offset, input, amount);
  if (store.writeBytesLeft >= 0) store.writeBytesLeft -= amount;
  return amount == size;
}

static DsStoreDevice dsVirtualClockTestDevice(DsVirtualClockStoreTest& store, uint32_t size) {
  DsStoreDevice device = {&store, dsVirtualClockTestRead, dsVirtualClockTestWrite, 16, size};
  return device;
}

TEST(ds_virtual_clock_queue_peeks_root_without_advancing_or_removing) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; store.queue = &queue;
  DsStoreDevice device = dsVirtualClockTestDevice(store, 24);
  CHECK(dsVirtualClockQueueInit(queue, device, 100));
  bool available = true; uint32_t deadline = 999;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_READY);
  CHECK(!available); CHECK_EQ(deadline, 999u); CHECK_EQ(queue.now, 100u);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 100, 100), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 100, 50), DS_VCLOCK_QUEUE_READY);
  store.tryReentry = true; unsigned before = store.reads;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_READY);
  CHECK(available); CHECK_EQ(deadline, 150u); CHECK_EQ(queue.now, 100u); CHECK_EQ(queue.count, 2u);
  CHECK_EQ(store.reads, before + 1); CHECK(store.reentryRejected);
  bool expired = false; uint32_t removed = 0;
  CHECK_EQ(dsVirtualClockQueueService(queue, 150, true, expired, removed), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_BUSY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 150, true, expired, removed), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_READY);
  CHECK(available); CHECK_EQ(deadline, 200u); CHECK_EQ(queue.now, 150u);
  store.bytes[16] ^= 1; available = false; deadline = 999;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_FAULT);
  CHECK(queue.fault); CHECK(!available); CHECK_EQ(deadline, 999u); CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsVirtualClockQueueInit(queue, device, 100));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 100, 50), DS_VCLOCK_QUEUE_READY);
  dsStorePut32(store.bytes + 16, 99);
  dsStorePut32(store.bytes + 20, ~dsStoreCrc(0xffffffffu, store.bytes + 16, 4));
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_FAULT);
  CHECK(queue.fault); CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_root_peek_allows_new_earlier_deadline) {
  linn::reset();
  DsVirtualClockStoreTest store = {}; store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {}; DsStoreDevice device = dsVirtualClockTestDevice(store, 24);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 500), DS_VCLOCK_QUEUE_READY);
  bool available = false; uint32_t deadline = 0;
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_READY);
  CHECK(available); CHECK_EQ(deadline, 500u); CHECK_EQ(queue.now, 0u);
  bool expired = true; uint32_t removed = 0;
  CHECK_EQ(dsVirtualClockQueueService(queue, 100, true, expired, removed), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired); CHECK_EQ(dsVirtualClockQueueSchedule(queue, 100, 50), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueuePeekRoot(queue, available, deadline), DS_VCLOCK_ROOT_READY);
  CHECK(available); CHECK_EQ(deadline, 150u); CHECK_EQ(queue.count, 2u);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_preserves_overlapping_deadlines_and_wrap) {
  linn::reset();
  DsVirtualClockStoreTest store = {};
  memset(store.bytes, 0xa5, sizeof(store.bytes));
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  DsStoreDevice device = dsVirtualClockTestDevice(store, 32);
  CHECK(dsVirtualClockQueueInit(queue, device, 1000));
  CHECK(!dsVirtualClockQueueInit(queue, device, 1000));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 1000, 1000), DS_VCLOCK_QUEUE_READY);
  bool expired = true;
  uint32_t deadline = 77;
  CHECK_EQ(dsVirtualClockQueueService(queue, 1100, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired);
  CHECK_EQ(deadline, 77u);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 1100, 50), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 1150, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK(expired);
  CHECK_EQ(deadline, 1150u);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 1150, 200), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(dsVirtualClockQueueService(queue, 1151, true, expired, deadline), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(dsVirtualClockQueueService(queue, 1150, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 1150, 200), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 1350, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 1350u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 1350, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 2000, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 2000u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 2000, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired);
  for (byte i = 0; i < 16; ++i) CHECK_EQ(store.bytes[i], 0xa5);
  for (unsigned i = 48; i < sizeof(store.bytes); ++i) CHECK_EQ(store.bytes[i], 0xa5);
  CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsVirtualClockQueueInit(queue, device, 0xfffffff0u));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0xfffffff0u, 32), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0xfffffff0u, 16), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 0u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 16, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 16u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 16, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(dsVirtualClockQueueClose(queue));
  CHECK(dsVirtualClockQueueInit(queue, device, 0xfffffff0u));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0xfffffff0u, 0x7fffffffu), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, (uint32_t)(0xfffffff0u + 0x7ffffffeu), true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired);
  CHECK_EQ(dsVirtualClockQueueService(queue, (uint32_t)(0xfffffff0u + 0x7fffffffu), true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, (uint32_t)(0xfffffff0u + 0x7fffffffu));
  CHECK_EQ(dsVirtualClockQueueService(queue, (uint32_t)(0xfffffff0u + 0x7fffffffu), true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_full_reentry_and_storage_faults) {
  linn::reset();
  DsVirtualClockStoreTest store = {};
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  store.queue = &queue;
  DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  store.tryReentry = true;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  CHECK(store.reentryRejected);
  store.reentryRejected = false;
  store.tryReentry = true;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 200), DS_VCLOCK_QUEUE_READY);
  CHECK(store.reentryRejected);
  unsigned writes = store.writes;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 1), DS_VCLOCK_QUEUE_FULL);
  CHECK_EQ(store.writes, writes);
  CHECK_EQ(queue.count, 2u);
  bool expired = true;
  uint32_t deadline = 999;
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, queue.fault, deadline), DS_VCLOCK_QUEUE_INVALID);
  CHECK(!queue.fault);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, queue.count), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(queue.count, 2u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0xffffffffu, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
  CHECK(queue.fault);
  CHECK(expired);
  CHECK_EQ(deadline, 999u);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 1), DS_VCLOCK_QUEUE_FAULT);
  CHECK(dsVirtualClockQueueClose(queue));

  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  store.writeBytesLeft = 2;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 10), DS_VCLOCK_QUEUE_FAULT);
  CHECK(queue.fault);
  CHECK(!queue.busy);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
  CHECK(dsVirtualClockQueueClose(queue));

  store.writeBytesLeft = -1;
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  store.failRead = true;
  CHECK_EQ(dsVirtualClockQueueService(queue, 50, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
  CHECK(queue.fault);
  CHECK(dsVirtualClockQueueClose(queue));

  store.failRead = false;
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_READY);
  store.bytes[16] ^= 1;
  expired = true;
  deadline = 999;
  CHECK_EQ(dsVirtualClockQueueService(queue, 50, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
  CHECK(queue.fault);
  CHECK(expired);
  CHECK_EQ(deadline, 999u);
  CHECK(dsVirtualClockQueueClose(queue));

  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  ++queue.capacity;
  writes = store.writes;
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 10), DS_VCLOCK_QUEUE_FAULT);
  CHECK(queue.fault);
  CHECK_EQ(store.writes, writes);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_rejects_invalid_storage_and_output_aliases) {
  linn::reset();
  DsVirtualClockStoreTest store = {};
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  DsStoreDevice bad = device;
  bad.size = 7;
  CHECK(!dsVirtualClockQueueInit(queue, bad, 0));
  bad.size = 9;
  CHECK(!dsVirtualClockQueueInit(queue, bad, 0));
  bad = device;
  bad.base = UINT32_MAX - 7u;
  CHECK(!dsVirtualClockQueueInit(queue, bad, 0));
  bad = device;
  bad.context = &queue;
  CHECK(!dsVirtualClockQueueInit(queue, bad, 0));
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  bool expired = true;
  uint32_t deadline = 99;
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, queue.active, deadline), DS_VCLOCK_QUEUE_INVALID);
  CHECK(queue.active);
  CHECK_EQ(dsVirtualClockQueueService(queue, 0, true, expired, queue.now), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(queue.now, 0u);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_pop_fault_does_not_acknowledge_expiry) {
  linn::reset();
  for (byte corrupt = 0; corrupt < 2; ++corrupt) {
    DsVirtualClockStoreTest store = {};
    store.writeBytesLeft = -1;
    DsVirtualClockQueue queue = {};
    DsStoreDevice device = dsVirtualClockTestDevice(store, 32);
    CHECK(dsVirtualClockQueueInit(queue, device, 0));
    for (uint32_t duration = 10; duration <= 40; duration += 10)
      CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, duration), DS_VCLOCK_QUEUE_READY);
    if (corrupt) store.bytes[16 + 3 * DS_VCLOCK_TIMER_RECORD_BYTES] ^= 1;
    else store.writeBytesLeft = 2;
    bool expired = false;
    uint32_t deadline = 999;
    CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
    CHECK(queue.fault);
    CHECK(!queue.busy);
    CHECK(!expired);
    CHECK_EQ(deadline, 999u);
    CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_FAULT);
    CHECK(dsVirtualClockQueueClose(queue));
  }
  DsVirtualClockStoreTest store = {};
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  DsStoreDevice device = dsVirtualClockTestDevice(store, 32);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  for (uint32_t duration = 10; duration <= 40; duration += 10)
    CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, duration), DS_VCLOCK_QUEUE_READY);
  bool expired = false;
  uint32_t deadline = 0;
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 10u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 20, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 20u);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_exposes_same_time_order) {
  linn::reset();
  DsVirtualClockStoreTest store = {};
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  DsStoreDevice device = dsVirtualClockTestDevice(store, 16);
  CHECK(dsVirtualClockQueueInit(queue, device, 0));
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 10), DS_VCLOCK_QUEUE_READY);
  bool expired = true;
  uint32_t deadline = 99;
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, false, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(!expired);
  CHECK_EQ(deadline, 99u);
  CHECK_EQ(dsVirtualClockQueueSchedule(queue, 10, 20), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK(expired);
  CHECK_EQ(deadline, 10u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, false, expired, deadline), DS_VCLOCK_QUEUE_INVALID);
  CHECK_EQ(dsVirtualClockQueueService(queue, 10, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK_EQ(dsVirtualClockQueueService(queue, 30, true, expired, deadline), DS_VCLOCK_QUEUE_MORE);
  CHECK_EQ(deadline, 30u);
  CHECK_EQ(dsVirtualClockQueueService(queue, 30, true, expired, deadline), DS_VCLOCK_QUEUE_READY);
  CHECK(dsVirtualClockQueueClose(queue));
}

TEST(ds_virtual_clock_queue_matches_reference_order_under_wrap) {
  linn::reset();
  DsVirtualClockStoreTest store = {};
  store.writeBytesLeft = -1;
  DsVirtualClockQueue queue = {};
  DsStoreDevice device = dsVirtualClockTestDevice(store, 512);
  uint64_t now = 0xfffffff0ull;
  CHECK(dsVirtualClockQueueInit(queue, device, (uint32_t)now));
  std::vector<uint64_t> expected;
  uint32_t random = 1;
  for (unsigned step = 0; step < 1000; ++step) {
    random = random * 1664525u + 1013904223u;
    now += 1 + (random % 20);
    for (;;) {
      bool expired = false;
      uint32_t deadline = 0;
      DsVirtualClockQueueResult result = dsVirtualClockQueueService(queue, (uint32_t)now, true, expired, deadline);
      CHECK(result == DS_VCLOCK_QUEUE_READY || result == DS_VCLOCK_QUEUE_MORE);
      if (result != DS_VCLOCK_QUEUE_READY && result != DS_VCLOCK_QUEUE_MORE) return;
      uint64_t earliest = UINT64_MAX;
      size_t which = 0;
      for (size_t i = 0; i < expected.size(); ++i)
        if (expected[i] < earliest) { earliest = expected[i]; which = i; }
      if (result == DS_VCLOCK_QUEUE_READY) {
        CHECK(!expired);
        CHECK(earliest > now);
        break;
      }
      CHECK(expired);
      CHECK(earliest <= now);
      CHECK_EQ(deadline, (uint32_t)earliest);
      if (earliest > now) return;
      expected.erase(expected.begin() + which);
    }
    for (byte i = 0; i < 2; ++i) {
      random = random * 1664525u + 1013904223u;
      uint32_t duration = 1 + random % 1000;
      DsVirtualClockQueueResult result = dsVirtualClockQueueSchedule(queue, (uint32_t)now, duration);
      if (expected.size() == queue.capacity) CHECK_EQ(result, DS_VCLOCK_QUEUE_FULL);
      else {
        CHECK_EQ(result, DS_VCLOCK_QUEUE_READY);
        if (result != DS_VCLOCK_QUEUE_READY) return;
        expected.push_back(now + duration);
      }
    }
    CHECK_EQ(queue.count, expected.size());
  }
  CHECK(dsVirtualClockQueueClose(queue));
}

struct DsQueueMutationStore {
  byte bytes[16]; DsVirtualClockQueue* queue; byte mutation;
};
static bool dsQueueMutationRead(void* raw, uint32_t offset, byte* out, uint16_t size) {
  DsQueueMutationStore& store = *(DsQueueMutationStore*)raw;
  if (offset > sizeof(store.bytes) || size > sizeof(store.bytes) - offset) return false;
  memcpy(out, store.bytes + offset, size); return true;
}
static bool dsQueueMutationWrite(void* raw, uint32_t offset, const byte* in, uint16_t size) {
  DsQueueMutationStore& store = *(DsQueueMutationStore*)raw;
  if (offset > sizeof(store.bytes) || size > sizeof(store.bytes) - offset) return false;
  memcpy(store.bytes + offset, in, size);
  switch (store.mutation) {
    case 0: ++store.queue->count; break;
    case 1: ++store.queue->capacity; break;
    case 2: ++store.queue->now; break;
    case 3: store.queue->deadlineOwner = &store; break;
    case 4: store.queue->stopOwner = &store; break;
    case 5: store.queue->device.size -= DS_VCLOCK_TIMER_RECORD_BYTES; break;
    case 6: store.queue->draining = true; break;
    case 7: store.queue->drainInclusive = true; break;
  }
  return true;
}
TEST(ds_virtual_clock_queue_rejects_store_callback_mutations) {
  linn::reset();
  for (byte mutation = 0; mutation < 8; ++mutation) {
    DsQueueMutationStore store = {}; store.mutation = mutation;
    DsVirtualClockQueue queue = {}; store.queue = &queue;
    DsStoreDevice device = {&store, dsQueueMutationRead, dsQueueMutationWrite, 0, sizeof(store.bytes)};
    CHECK(dsVirtualClockQueueInit(queue, device, 0));
    CHECK_EQ(dsVirtualClockQueueSchedule(queue, 0, 100), DS_VCLOCK_QUEUE_FAULT);
    CHECK(queue.fault); CHECK(!queue.busy);
    queue.stopOwner = NULL; queue.deadlineOwner = NULL;
    CHECK(dsVirtualClockQueueClose(queue));
  }
}
