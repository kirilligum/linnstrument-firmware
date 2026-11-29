/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

struct DsPanelScratchTestDevice {
  std::vector<byte> bytes;
  bool failRead, failWrite, corruptWrite;
  DsPanelScratch* reenter;
  DsPanelScratchResult reentryResult;
  unsigned reads;
};

static bool dsPanelScratchTestRead(void* raw, uint32_t address, byte* output, uint16_t length) {
  DsPanelScratchTestDevice& fake = *(DsPanelScratchTestDevice*)raw;
  ++fake.reads;
  if (fake.reenter) {
    double ignored = 0;
    fake.reentryResult = dsPanelScratchGet(*fake.reenter, DS_PAGE_SONG, 0, ignored);
  }
  if (fake.failRead || address > fake.bytes.size() || length > fake.bytes.size() - address) return false;
  memcpy(output, &fake.bytes[address], length);
  return true;
}

static bool dsPanelScratchTestWrite(void* raw, uint32_t address, const byte* input, uint16_t length) {
  DsPanelScratchTestDevice& fake = *(DsPanelScratchTestDevice*)raw;
  if (address > fake.bytes.size() || length > fake.bytes.size() - address) return false;
  if (fake.failWrite) { memcpy(&fake.bytes[address], input, length / 2); return false; }
  memcpy(&fake.bytes[address], input, length);
  if (fake.corruptWrite) fake.bytes[address] ^= 1;
  return true;
}

TEST(ds_panel_scratch_stores_all_routes_losslessly_outside_song_layout) {
  linn::reset();
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xa5), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice full = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_TEST_SNAPSHOT_STORE_BYTES};
  DsStoreDevice device = {};
  CHECK(dsPanelScratchDevice(full, device));
  CHECK_EQ(device.base, DS_LAYOUT_BYTES);
  CHECK_EQ(device.size, DS_PANEL_SCRATCH_BYTES);
  CHECK(device.base + device.size <= full.size);
  DsPanelScratch store;
  CHECK(dsPanelScratchInit(store, device));
  uint16_t ordinal = 0;
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) {
    for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
      double value = ordinal + 0.125;
      CHECK_EQ(dsPanelScratchPut(store, page, index, value), DS_PANEL_SCRATCH_READY);
      ++ordinal;
    }
  }
  CHECK_EQ(ordinal, DS_PANEL_DEFERRED_SLOTS);
  CHECK_EQ(store.count, DS_PANEL_DEFERRED_SLOTS);
  ordinal = 0;
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) {
    for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
      double value = 0;
      CHECK_EQ(dsPanelScratchGet(store, page, index, value), DS_PANEL_SCRATCH_READY);
      CHECK(value == ordinal + 0.125);
      ++ordinal;
    }
  }
  const double exact = 1.0000000001;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, exact), DS_PANEL_SCRATCH_READY);
  double value = 0;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == exact);
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 1, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == 1.125);
  CHECK_EQ(dsPanelScratchRemove(store, DS_PAGE_SONG, 0), DS_PANEL_SCRATCH_READY);
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_ABSENT);
  CHECK_EQ(store.count, DS_PANEL_DEFERRED_SLOTS - 1);
  CHECK_EQ(fake.bytes[DS_LAYOUT_BYTES - 1], 0xa5);
  CHECK_EQ(fake.bytes[DS_LAYOUT_BYTES + DS_PANEL_SCRATCH_BYTES], 0xa5);
  DsStoreDevice small = full;
  small.size = DS_LAYOUT_BYTES + DS_PANEL_SCRATCH_BYTES - 1;
  CHECK(!dsPanelScratchDevice(small, device));
  CHECK_EQ(device.base, DS_LAYOUT_BYTES);
  CHECK(!dsPanelScratchDevice(full, full));

  DsEventStoreTestDevice scratchBacking = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  full = dsEventStoreTestBacking(scratchBacking);
  CHECK(dsPanelScratchDevice(full, device));
  CHECK(dsPanelScratchInit(store, device));
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 2, exact), DS_PANEL_SCRATCH_READY);
  scratchBacking.failWrite = true;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 2, 2.25), DS_PANEL_SCRATCH_IO_ERROR);
  scratchBacking.failWrite = false;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 2, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == exact);
  CHECK_EQ(scratchBacking.data[DS_LAYOUT_BYTES - 1], 0xff);
}

TEST(ds_panel_scratch_failed_overwrite_preserves_previously_verified_value) {
  linn::reset();
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_PANEL_SCRATCH_BYTES, 0xff), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice device = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_PANEL_SCRATCH_BYTES};
  DsPanelScratch store;
  CHECK(dsPanelScratchInit(store, device));
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, 1.0000000001), DS_PANEL_SCRATCH_READY);
  fake.failWrite = true;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, 3.5), DS_PANEL_SCRATCH_IO_ERROR);
  fake.failWrite = false;
  double value = 0;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == 1.0000000001);
  fake.corruptWrite = true;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, 3.5), DS_PANEL_SCRATCH_IO_ERROR);
  fake.corruptWrite = false;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == 1.0000000001);
  fake.failRead = true;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, 3.5), DS_PANEL_SCRATCH_IO_ERROR);
  fake.failRead = false;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == 1.0000000001);
  fake.reenter = &store;
  CHECK_EQ(dsPanelScratchPut(store, DS_PAGE_SONG, 0, 3.5), DS_PANEL_SCRATCH_READY);
  CHECK_EQ(fake.reentryResult, DS_PANEL_SCRATCH_BUSY);
  fake.reenter = NULL;
  CHECK_EQ(dsPanelScratchGet(store, DS_PAGE_SONG, 0, value), DS_PANEL_SCRATCH_READY);
  CHECK(value == 3.5);
  CHECK_EQ(store.count, 1);
}

TEST(ds_panel_scratch_session_retries_io_errors_without_losing_pending_values) {
  linn::reset();
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_PANEL_SCRATCH_BYTES, 0xff), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice device = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_PANEL_SCRATCH_BYTES};
  DsPanelScratch scratch;
  CHECK(dsPanelScratchInit(scratch, device));
  DsPanelDeferredSession session;
  CHECK(sizeof(session) + sizeof(scratch) < sizeof(double) * DS_PANEL_DEFERRED_SLOTS / 2);
  CHECK(dsPanelDeferredSessionInitScratch(session, scratch));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_SONG;
  panel.selection[panel.page] = 2;
  panel.decimalPlaces = 2;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_APPLIED);
  fake.failWrite = true;
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 25), DS_PANEL_ERROR);
  CHECK_EQ(session.pending.count, 0);
  CHECK(engine.runtime.clock.tempo == 120);
  fake.failWrite = false;
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 25), DS_PANEL_APPLIED);
  DsPanelReadout readout;
  CHECK(dsPanelDescribeDeferred(panel, engine, session, readout));
  CHECK(std::strcmp(readout.value, "120.25") == 0);
  fake.failRead = true;
  CHECK(!dsPanelDescribeDeferred(panel, engine, session, readout));
  CHECK_EQ(dsPanelDeferredSessionSelect(session, panel), DS_PANEL_ERROR);
  CHECK(!session.preview.valid);
  fake.failRead = false;
  panel.selection[panel.page] = 0;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 2), DS_PANEL_APPLIED);
  CHECK_EQ(session.pending.count, 2);
  CHECK_EQ(scratch.count, 2);
  CHECK(dsPanelDeferredSessionRelease(session));
  CHECK_EQ(dsPanelDeferredSessionService(session, 10, 1), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(engine.harmony.tonic, 2);
  fake.failRead = true;
  CHECK_EQ(dsPanelDeferredSessionService(session, 20, 2), DS_DEFER_COMMIT_ERROR);
  CHECK_EQ(session.commit.applied, 1);
  CHECK_EQ(session.pending.count, 1);
  CHECK_EQ(scratch.count, 1);
  CHECK(engine.runtime.clock.tempo == 120);
  fake.failRead = false;
  CHECK(dsPanelDeferredSessionRetry(session));
  CHECK(!dsPanelDeferredSessionRetry(session));
  CHECK_EQ(dsPanelDeferredSessionService(session, 30, 2), DS_DEFER_COMMIT_DONE);
  CHECK(!dsPanelDeferredSessionRetry(session));
  CHECK_EQ(session.commit.applied, 2);
  CHECK_EQ(scratch.count, 0);
  CHECK(engine.runtime.clock.tempo == 120.25);
}

TEST(ds_panel_scratch_commit_route_swap_is_atomic_across_read_failure) {
  linn::reset();
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_PANEL_SCRATCH_BYTES, 0xff), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice device = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_PANEL_SCRATCH_BYTES};
  DsPanelScratch scratch;
  CHECK(dsPanelScratchInit(scratch, device));
  DsPanelDeferred pending;
  CHECK(dsPanelDeferredInitScratch(pending, scratch));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK_EQ(dsPanelLfoDelta(engine, DS_PANEL_LFO_TARGET_BASE + 5, 5, 100), DS_PANEL_APPLIED);
  DsVirtualCvCcRoute bus = bank.ccRoutes[0];
  bus.enabled = true;
  bus.channel = 2;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, bus));
  const byte lfoChannel = 9 + 9;
  const byte busChannel = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 1;
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, lfoChannel, 2));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, busChannel, 1));
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  fake.failRead = true;
  for (int i = 0; i < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++i)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_ERROR);
  CHECK_EQ(task.applied, 0);
  CHECK_EQ(pending.count, 2);
  CHECK_EQ(scratch.count, 2);
  CHECK_EQ(engine.ccRoutes[0].channel, 1);
  CHECK_EQ(bank.ccRoutes[0].channel, 2);
  fake.failRead = false;
  CHECK(dsPanelDeferredCommitRetry(task));
  for (int i = 0; i < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++i)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(task.applied, 2);
  CHECK_EQ(pending.count, 0);
  CHECK_EQ(scratch.count, 0);
  CHECK_EQ(engine.ccRoutes[0].channel, 2);
  CHECK_EQ(bank.ccRoutes[0].channel, 1);
}

TEST(ds_panel_scratch_commit_limits_reads_and_publishes_full_graph_atomically) {
  linn::reset();
  DsPanelScratchTestDevice fake = {std::vector<byte>(DS_PANEL_SCRATCH_BYTES, 0xff), false, false, false, NULL, DS_PANEL_SCRATCH_READY};
  DsStoreDevice device = {&fake, dsPanelScratchTestRead, dsPanelScratchTestWrite, 0, DS_PANEL_SCRATCH_BYTES};
  DsPanelScratch scratch;
  CHECK(dsPanelScratchInit(scratch, device));
  DsPanelDeferred pending;
  CHECK(dsPanelDeferredInitScratch(pending, scratch));
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK_EQ(dsPanelLfoDelta(engine, DS_PANEL_LFO_TARGET_BASE + 5, 5, 100), DS_PANEL_APPLIED);
  DsVirtualCvCcRoute bus = bank.ccRoutes[0];
  bus.enabled = true;
  bus.channel = 2;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, bus));
  for (byte i = 0; i < 4; ++i) {
    for (byte field = 5; field < DS_PANEL_LFO_FIELDS; ++field) {
      int32_t value;
      CHECK(dsPanelLfoValue(engine, DS_PANEL_LFO_TARGET_BASE + i * DS_PANEL_LFO_FIELDS + field, value));
      if (i == 0 && field == 9) value = 2;
      CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, 9 + i * DS_PANEL_LFO_FIELDS + field, value));
    }
    for (byte field = 0; field < 5; ++field) {
      int32_t value;
      CHECK(dsPanelBusValue(engine, DS_PANEL_BUS_TARGET_BASE + i * DS_PANEL_BUS_FIELDS + field, value));
      if (i == 0 && field == 1) value = 1;
      CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD,
        9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + i * DS_PANEL_BUS_FIELDS + field, value));
    }
  }
  CHECK_EQ(pending.count, 48);
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  fake.reads = 0;
  int calls = 0;
  bool injected = false, retried = false;
  while (task.status == DS_DEFER_COMMIT_RUNNING && calls++ < 400) {
    if (!injected && fake.reads == 24) { fake.failRead = true; injected = true; }
    unsigned before = fake.reads;
    dsPanelDeferredCommitService(task, 100, 32);
    CHECK(fake.reads - before <= 1);
    if (task.status == DS_DEFER_COMMIT_ERROR && injected && !retried) {
      CHECK_EQ(engine.ccRoutes[0].channel, 1);
      CHECK_EQ(bank.ccRoutes[0].channel, 2);
      CHECK_EQ(task.applied, 0);
      fake.failRead = false;
      CHECK(dsPanelDeferredCommitRetry(task));
      retried = true;
    }
    if (task.status == DS_DEFER_COMMIT_RUNNING) {
      CHECK_EQ(engine.ccRoutes[0].channel, 1);
      CHECK_EQ(bank.ccRoutes[0].channel, 2);
      CHECK_EQ(task.applied, 0);
    }
  }
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK(retried);
  CHECK_EQ(task.applied, 48);
  CHECK_EQ(fake.reads, 49u);
  CHECK_EQ(pending.count, 0);
  CHECK_EQ(scratch.count, 0);
  CHECK_EQ(engine.ccRoutes[0].channel, 2);
  CHECK_EQ(bank.ccRoutes[0].channel, 1);
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, 9 + 9, 1));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 1, 2));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (int i = 0; i < 20 && !task.routeActive; ++i) dsPanelDeferredCommitService(task, 100, 32);
  CHECK(task.routeActive);
  CHECK(dsPanelDeferredCommitCancel(task));
  CHECK_EQ(task.applied, 0);
  CHECK_EQ(scratch.count, 0);
  CHECK_EQ(engine.ccRoutes[0].channel, 2);
  CHECK_EQ(bank.ccRoutes[0].channel, 1);

  // An unrelated automation edit during graph preparation must survive. Sent
  // state changes are not configuration and must not cause perpetual retry.
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, 9 + 9, 3));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (int i = 0; i < 20 && !task.routeActive; ++i) dsPanelDeferredCommitService(task, 100, 32);
  CHECK(task.routeActive);
  CHECK_EQ(dsPanelLfoApplyValue(engine, DS_PANEL_LFO_TARGET_BASE + DS_PANEL_LFO_FIELDS + 8, 7, 100),
           DS_PANEL_APPLIED);
  uint32_t lastSent = 1234;
  bool restarted = false;
  for (int i = 0; i < 200 && task.status != DS_DEFER_COMMIT_DONE; ++i) {
    bank.ccRoutes[0].lastSentMicros = lastSent++;
    dsPanelDeferredCommitService(task, 100, 32);
    if (task.status == DS_DEFER_COMMIT_WAIT && !task.routeActive) restarted = true;
  }
  CHECK(restarted);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(engine.routes[1].offset, 7);
  CHECK_EQ(engine.ccRoutes[0].channel, 3);
  CHECK_EQ(bank.ccRoutes[0].lastSentMicros, lastSent - 1);
}
