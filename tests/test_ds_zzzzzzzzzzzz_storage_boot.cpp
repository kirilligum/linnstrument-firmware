/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
static void dsBootTestScan(DsSnapshot& store) {
  CHECK(dsSnapshotBeginScan(store));
  while (store.status == DS_SNAPSHOT_SCANNING) CHECK(dsSnapshotScanService(store));
}

struct DsBootFilteredDevice { DsEventStoreTestDevice* device; uint32_t blockedStart, blockedEnd; unsigned blockedReads; };
static bool dsBootFilteredRead(void* raw, uint32_t address, byte* output, uint16_t length) {
  DsBootFilteredDevice& filter = *(DsBootFilteredDevice*)raw;
  if (address < filter.blockedEnd && filter.blockedStart < address + length) {
    ++filter.blockedReads;
    return false;
  }
  return dsEventStoreTestRead(filter.device, address, output, length);
}
static bool dsBootFilteredWrite(void* raw, uint32_t address, const byte* input, uint16_t length) {
  return dsEventStoreTestWrite(((DsBootFilteredDevice*)raw)->device, address, input, length);
}

TEST(ds_integration_scans_enters_saves_and_reopens) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsIntegration integration = {};
  CHECK(dsIntegrationBegin(integration, device));
  CHECK(!dsIntegrationBegin(integration, device));
  for (int i = 0; i < 1000 && integration.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.status, DS_INTEGRATION_READY);
  CHECK_EQ(integration.boot.status, DS_STORAGE_BOOT_EMPTY);
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
  CHECK(dsModeSelectorRequest());
  dsIntegrationService(integration, micros(), 512, false, false);
  CHECK_EQ(integration.owner.status, DS_OWNER_REQUESTED);
  for (int i = 0; i < 200 && integration.owner.status != DS_OWNER_BOOTSTRAPPING; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.owner.status, DS_OWNER_BOOTSTRAPPING);
  CHECK(dsModeOwnerRequestExit(integration.owner));
  for (int i = 0; i < 1000 && integration.owner.status != DS_OWNER_IDLE; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.owner.status, DS_OWNER_IDLE);
  CHECK(integration.owner.fresh != NULL);
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && integration.owner.status != DS_OWNER_ACTIVE &&
       integration.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.owner.status, DS_OWNER_ACTIVE);
  if (integration.owner.status != DS_OWNER_ACTIVE) return;
  CHECK(dsSurfaceActive());
  CHECK(dsModeOwnerRequestExit(integration.owner));
  for (int i = 0; i < 200000 && integration.owner.status != DS_OWNER_IDLE &&
       integration.owner.status != DS_OWNER_FAILED; ++i) {
    dsIntegrationService(integration, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(integration.owner.status, DS_OWNER_IDLE);
  CHECK(!dsSurfaceActive());
  CHECK(dsModeOwnerRemove(integration.owner));
  DsIntegration reopened = {};
  CHECK(dsIntegrationBegin(reopened, device));
  for (int i = 0; i < 200000 && reopened.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(reopened, micros(), 512, true, true);
  CHECK_EQ(reopened.status, DS_INTEGRATION_READY);
  CHECK_EQ(reopened.boot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && reopened.owner.status != DS_OWNER_ACTIVE &&
       reopened.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(reopened, micros(), 512, true, true);
  CHECK_EQ(reopened.owner.status, DS_OWNER_ACTIVE);
  CHECK(dsModeOwnerRequestExit(reopened.owner));
  for (int i = 0; i < 200000 && reopened.owner.status != DS_OWNER_IDLE &&
       reopened.owner.status != DS_OWNER_FAILED; ++i) {
    dsIntegrationService(reopened, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(reopened.owner.status, DS_OWNER_IDLE);
  CHECK(dsModeOwnerRemove(reopened.owner));
}

TEST(ds_integration_runner_drives_selector_and_waits_for_din_delivery) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  const DsStoreDevice device = dsEventStoreTestBacking(fake);
  DsIntegration runtime = {};
  CHECK(dsIntegrationBegin(runtime, device));
  CHECK(dsIntegrationRunnerInstall(runtime));
  CHECK(!dsIntegrationRunnerInstall(runtime));
  bool previousSetupDone = setupDone;
  byte previousMidiIo = Global.midiIO;
  setupDone = true;
  Global.midiIO = 0;
  for (int i = 0; i < 10000 && runtime.status == DS_INTEGRATION_SCANNING; ++i) {
    host::advanceMicros(100);
    loop();
  }
  CHECK_EQ(runtime.status, DS_INTEGRATION_READY);
  CHECK(dsModeSelectorAvailable());
  changeMidiIO(1);
  CHECK(!dsModeSelectorAvailable());
  changeMidiIO(0);
  displayMode = displayPerSplit;
  CHECK(dsModeSelectorAvailable());
  host::setSerialTransmitterBusy(true);
  CHECK(dsModeSelectorRequest());
  displayMode = displayNormal;
  CHECK(dsIntegrationRunnerBlocksExternal());
  changeMidiIO(1);
  CHECK_EQ(Global.midiIO, 0);
  if (Global.midiIO != 0) Global.midiIO = 0;
  switchSerialMode(true);
  CHECK(!Device.serialMode);
  changeUserFirmwareMode(true);
  CHECK(!userFirmwareActive);
  for (int i = 0; i < 10000 && runtime.owner.status != DS_OWNER_WAIT_OUTPUT &&
       runtime.owner.status != DS_OWNER_FAILED; ++i) {
    host::advanceMicros(100);
    loop();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_WAIT_OUTPUT);
  for (int i = 0; i < 10; ++i) { host::advanceMicros(100); loop(); }
  CHECK_EQ(runtime.owner.status, DS_OWNER_WAIT_OUTPUT);
  host::setSerialTransmitterBusy(false);
  for (int i = 0; i < 300000 && runtime.owner.status != DS_OWNER_ACTIVE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i) {
    host::advanceMicros(100);
    loop();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  CHECK(dsSurfaceActive());
  CHECK(!dsIntegrationRunnerBlocksExternal());
  // Active playback owns the MIDI route and surface until exit completes.
  changeMidiIO(1);
  CHECK_EQ(Global.midiIO, 0);
  Global.midiIO = 0;
  switchSerialMode(true);
  CHECK(!Device.serialMode);
  if (Device.serialMode) switchSerialMode(false);
  changeUserFirmwareMode(true);
  CHECK(!userFirmwareActive);
  if (userFirmwareActive) changeUserFirmwareMode(false);
  CHECK(!dsIntegrationRunnerRemove(runtime));
  CHECK(dsModeOwnerRequestExit(runtime.owner));
  for (int i = 0; i < 300000 && runtime.owner.status != DS_OWNER_IDLE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i) {
    host::advanceMicros(100);
    loop();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_IDLE);
  CHECK(!dsSurfaceActive());
  changeMidiIO(1);
  CHECK_EQ(Global.midiIO, 1);
  changeMidiIO(0);
  switchSerialMode(true);
  CHECK(Device.serialMode);
  switchSerialMode(false);
  changeUserFirmwareMode(true);
  CHECK(userFirmwareActive);
  changeUserFirmwareMode(false);
  CHECK(!dsModeOwnerRemove(runtime.owner));
  CHECK(dsIntegrationRunnerRemove(runtime));
  CHECK_EQ(runtime.status, DS_INTEGRATION_IDLE);
  CHECK(!dsModeSelectorAvailable());
  DsIntegration incomplete = {};
  incomplete.status = DS_INTEGRATION_SCANNING;
  CHECK(dsIntegrationRunnerInstall(incomplete));
  incomplete.status = DS_INTEGRATION_INCOMPLETE;
  CHECK(dsIntegrationRunnerRemove(incomplete));
  CHECK_EQ(incomplete.status, DS_INTEGRATION_INCOMPLETE);
  setupDone = previousSetupDone;
  Global.midiIO = previousMidiIo;
}

TEST(ds_memory_integration_persists_and_reopens_song) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  const DsStoreDevice device = dsEventStoreTestBacking(fake);
  DsIntegration runtime = {};
  linn::reset(128);
  CHECK(!dsIntegrationBegin(runtime, device));
  CHECK_EQ(fake.accesses, 0u);
  linn::reset();
  CHECK(dsIntegrationBegin(runtime, device));
  CHECK(!dsIntegrationBegin(runtime, device));
  fake.blocked = true;
  dsIntegrationService(runtime, micros(), 512, true, true);
  dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.status, DS_INTEGRATION_SCANNING);
  fake.blocked = false;
  for (int i = 0; i < 1000 && runtime.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.status, DS_INTEGRATION_READY);
  CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK_EQ(fake.writes, 0u);
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_ACTIVE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK(dsSurfaceActive());
  runtime.mode.engine->chord.steps[0][0] = 3;
  CHECK_EQ(dsEngineParamSet(runtime.mode.engine, DS_TARGET_TEMPO, false, 130.5), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(runtime.mode.engine, DS_TARGET_CHORD_ALGORITHM, false, 3), DS_PARAM_READY);
  DsEventStoreTestDevice checkpointFlash = {std::vector<byte>(DS_NOR_LIBRARY_BYTES, 0xff), false};
  DsStoreDevice checkpointDevice = {&checkpointFlash, dsEventStoreTestRead, NULL, 0, (uint32_t)checkpointFlash.data.size()};
  DsNorIo checkpointIo = {&checkpointFlash, dsEventStoreTestRead, dsEventStoreNorErase, dsEventStoreNorProgram, dsEventStoreNorPoll};
  {
    DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval clockSlots[1] = {}; DsTouchEvent touchSlots[4] = {};
    bool attached = dsSurfaceOrderedOwnerAttach(ordered, runtime.mode, clockSlots, 1, touchSlots, 4, 1, 8);
    CHECK(attached); if (!attached) return;
    DsSlotCheckpointTask orderedSlot = {}; DsOrderedCheckpoint orderedSave = {};
    dsSlotCheckpointInit(orderedSlot);
    CHECK(!dsSlotCheckpointBegin(orderedSlot, runtime, checkpointDevice, checkpointIo, 15));
    CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
    DsVirtualCvBank* pendingBank = runtime.mode.engine->virtualCv; CHECK(pendingBank); if (!pendingBank) return;
    DsVirtualCvCcRoute savedRoute = pendingBank->ccRoutes[0];
    pendingBank->buses[0].voltage = 65536; pendingBank->ccRoutes[0].enabled = true;
    pendingBank->ccRoutes[0].minimum = 0; pendingBank->ccRoutes[0].maximum = 65536;
    pendingBank->ccRoutes[0].channel = 2; pendingBank->ccRoutes[0].control = 77;
    pendingBank->ccRoutes[0].sent = true; pendingBank->ccRoutes[0].lastValue = 127;
    host::clearSerialOutput();
    linn::press(1, 7, 2000, 2000, 600); linn::release(1, 7);
    linn::press(23, 0, 2000, 2000, 600); linn::release(23, 0);
    CHECK(ordered.queue.count > 0);
    bool began = dsSlotCheckpointBeginOrdered(orderedSlot, runtime, checkpointDevice, checkpointIo, 15, orderedSave, ordered);
    CHECK(began); if (!began) return;
    bool observedStart = false;
    for (int i = 0; i < 200000 && orderedSlot.status != DS_SLOT_CHECKPOINT_DONE && orderedSlot.status != DS_SLOT_CHECKPOINT_FAILED; ++i) {
      if (ordered.active && dsSurfaceActive()) { host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner()); }
      for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
      if (orderedSave.status == DS_ORDERED_CHECKPOINT_WAIT) dsOrderedCheckpointService(orderedSave, micros(), 512, true, true);
      if (dsSurfacePlayback == DS_SURFACE_START_REQUESTED || dsSurfacePlayback == DS_SURFACE_PLAYING) observedStart = true;
      dsSlotCheckpointService(orderedSlot);
      if (orderedSave.status != DS_ORDERED_CHECKPOINT_DONE) CHECK(orderedSlot.status != DS_SLOT_CHECKPOINT_ARCHIVING);
    }
    CHECK(observedStart);
    CHECK_EQ(orderedSave.status, DS_ORDERED_CHECKPOINT_DONE); CHECK_EQ(orderedSlot.status, DS_SLOT_CHECKPOINT_DONE);
    CHECK(ordered.active); CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
    CHECK_EQ(pendingBank->buses[0].voltage, 0);
    const std::vector<uint8_t>& pendingOutput = host::serialOutput(); bool lowSent = false;
    for (size_t i = 0; i + 2 < pendingOutput.size(); ++i)
      if (pendingOutput[i] == 0xb1 && pendingOutput[i + 1] == 77 && pendingOutput[i + 2] == 0) lowSent = true;
    CHECK(lowSent); pendingBank->ccRoutes[0] = savedRoute;
    CHECK(checkpointFlash.data[15u * DS_NOR_SONG_SLOT_BYTES] != 0xff);
    if (orderedSave.status != DS_ORDERED_CHECKPOINT_DONE || orderedSlot.status != DS_SLOT_CHECKPOINT_DONE) return;
    CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 1);
    uint32_t pendingStep = 15u * DS_NOR_SONG_SLOT_BYTES + DS_NOR_HEADER_BYTES +
      DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES + 4;
    CHECK_EQ(checkpointFlash.data[pendingStep], 1);
    runtime.mode.engine->chord.steps[0][0] = 3;
    CHECK(dsSurfaceOrderedOwnerClose(ordered));
  }
  DsSlotCheckpointTask checkpoint;
  dsSlotCheckpointInit(checkpoint);
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  bool saveWhilePlaying = dsSlotCheckpointBegin(checkpoint, runtime, checkpointDevice, checkpointIo, 5);
  CHECK(!saveWhilePlaying);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  if (saveWhilePlaying) return;
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  DsStoreDevice overlapping = checkpointDevice;
  overlapping.context = runtime.boot.stores[0].device.context;
  overlapping.read = runtime.boot.stores[0].device.read;
  DsNorIo overlappingIo = checkpointIo;
  overlappingIo.context = overlapping.context;
  overlappingIo.read = overlapping.read;
  CHECK(!dsSlotCheckpointBegin(checkpoint, runtime, overlapping, overlappingIo, 0));
  CHECK(!dsSlotCheckpointBegin(checkpoint, runtime, checkpointDevice, checkpointIo, 16));
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  CHECK(dsSlotCheckpointBegin(checkpoint, runtime, checkpointDevice, checkpointIo, 5));
  CHECK(dsSlotCheckpointCancel(checkpoint));
  for (int i = 0; i < 200000 && checkpoint.status == DS_SLOT_CHECKPOINT_SAVING; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotCheckpointService(checkpoint);
  }
  CHECK_EQ(checkpoint.status, DS_SLOT_CHECKPOINT_CANCELLED);
  CHECK_EQ(checkpointFlash.data[5u * DS_NOR_SONG_SLOT_BYTES], 0xff);
  dsSlotCheckpointInit(checkpoint);
  CHECK(dsSlotCheckpointBegin(checkpoint, runtime, checkpointDevice, checkpointIo, 5));
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_ACTIVE &&
       runtime.owner.status != DS_OWNER_SAVE_FAILED; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  ++runtime.boot.recovery.record.references[3].generation;
  DsSlotCheckpointStatus invalidCheckpoint = dsSlotCheckpointService(checkpoint);
  CHECK_EQ(invalidCheckpoint, DS_SLOT_CHECKPOINT_FAILED);
  --runtime.boot.recovery.record.references[3].generation;
  if (invalidCheckpoint == DS_SLOT_CHECKPOINT_ARCHIVING) CHECK(dsSlotCheckpointCancel(checkpoint));
  CHECK_EQ(checkpointFlash.data[5u * DS_NOR_SONG_SLOT_BYTES], 0xff);
  dsSlotCheckpointInit(checkpoint);
  CHECK(dsSlotCheckpointBegin(checkpoint, runtime, checkpointDevice, checkpointIo, 5));
  for (int i = 0; i < 300000 && (checkpoint.status == DS_SLOT_CHECKPOINT_SAVING ||
       checkpoint.status == DS_SLOT_CHECKPOINT_ARCHIVING); ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotCheckpointService(checkpoint);
  }
  CHECK_EQ(checkpoint.status, DS_SLOT_CHECKPOINT_DONE);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  CHECK_EQ(checkpointFlash.data[5u * DS_NOR_SONG_SLOT_BYTES], 0xa5);
  uint32_t checkpointStep = 5u * DS_NOR_SONG_SLOT_BYTES + DS_NOR_HEADER_BYTES +
    DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES + 4;
  CHECK_EQ(checkpointFlash.data[checkpointStep], 3);
  runtime.mode.engine->chord.steps[0][0] = 7;
  DsSlotLoadTask workflowLoad;
  DsSongUpload workflowUpload;
  DsSongHandoff workflowHandoff;
  DsSlotWorkflow workflow;
  dsSlotLoadInit(workflowLoad);
  dsSongUploadInit(workflowUpload);
  dsSongHandoffInit(workflowHandoff);
  dsSlotWorkflowInit(workflow);
  CHECK(dsSlotWorkflowBegin(workflow, runtime, workflowLoad, workflowUpload, workflowHandoff, checkpointDevice, 5));
  CHECK(dsSlotWorkflowCancel(workflow));
  for (int i = 0; i < 300000 && workflow.status < DS_SLOT_WORKFLOW_DONE; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotWorkflowService(workflow, micros(), 512, true, true);
  }
  CHECK_EQ(workflow.status, DS_SLOT_WORKFLOW_CANCELLED);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 7);
  dsSlotWorkflowInit(workflow);
  dsSlotLoadInit(workflowLoad);
  dsSongUploadInit(workflowUpload);
  dsSongHandoffInit(workflowHandoff);
  CHECK(dsSlotWorkflowBegin(workflow, runtime, workflowLoad, workflowUpload, workflowHandoff, checkpointDevice, 6));
  for (int i = 0; i < 300000 && workflow.status < DS_SLOT_WORKFLOW_DONE; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotWorkflowService(workflow, micros(), 512, true, true);
  }
  CHECK_EQ(workflow.status, DS_SLOT_WORKFLOW_FAILED);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 7);
  dsSlotWorkflowInit(workflow);
  dsSlotLoadInit(workflowLoad);
  dsSongUploadInit(workflowUpload);
  dsSongHandoffInit(workflowHandoff);
  CHECK(dsSlotWorkflowBegin(workflow, runtime, workflowLoad, workflowUpload, workflowHandoff, checkpointDevice, 5));
  bool workflowFenceChecked = false;
  for (int i = 0; i < 500000 && workflow.status < DS_SLOT_WORKFLOW_DONE; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    if (!workflowFenceChecked && workflow.status == DS_SLOT_WORKFLOW_HANDOFF &&
        workflowHandoff.status == DS_SONG_HANDOFF_WAIT_OUTPUT) {
      CHECK_EQ(dsSlotWorkflowService(workflow, micros(), 512, false, true), DS_SLOT_WORKFLOW_HANDOFF);
      CHECK_EQ(workflowHandoff.status, DS_SONG_HANDOFF_WAIT_OUTPUT);
      workflowFenceChecked = true;
    }
    dsSlotWorkflowService(workflow, micros(), 512, true, true);
  }
  CHECK(workflowFenceChecked);
  CHECK_EQ(workflow.status, DS_SLOT_WORKFLOW_DONE);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 3);
  DsSlotDeleteTask deletion;
  dsSlotDeleteInit(deletion);
  CHECK(!dsSlotDeleteBegin(deletion, runtime, overlapping, overlappingIo, 0));
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  CHECK(!dsSlotDeleteBegin(deletion, runtime, checkpointDevice, checkpointIo, 5));
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  CHECK(dsSlotDeleteBegin(deletion, runtime, checkpointDevice, checkpointIo, 5));
  for (int i = 0; i < 20000 && deletion.status == DS_SLOT_DELETE_SCANNING; ++i) dsSlotDeleteService(deletion);
  CHECK_EQ(deletion.status, DS_SLOT_DELETE_WRITING);
  dsSlotDeleteService(deletion);
  CHECK(dsSlotDeleteCancel(deletion));
  for (int i = 0; i < 10 && deletion.status == DS_SLOT_DELETE_WRITING; ++i) dsSlotDeleteService(deletion);
  CHECK_EQ(deletion.status, DS_SLOT_DELETE_CANCELLED);
  CHECK_EQ(checkpointFlash.data[5u * DS_NOR_SONG_SLOT_BYTES], 0xa5);
  dsSlotDeleteInit(deletion);
  CHECK(dsSlotDeleteBegin(deletion, runtime, checkpointDevice, checkpointIo, 5));
  bool deleteFenceChecked = false;
  for (int i = 0; i < 100000 && (deletion.status == DS_SLOT_DELETE_SCANNING ||
       deletion.status == DS_SLOT_DELETE_WRITING); ++i) {
    dsSlotDeleteService(deletion);
    if (!deleteFenceChecked && deletion.write.commitAttempted) {
      CHECK(!dsSlotDeleteCancel(deletion));
      deleteFenceChecked = true;
    }
  }
  CHECK(deleteFenceChecked);
  CHECK_EQ(deletion.status, DS_SLOT_DELETE_DONE);
  CHECK_EQ(deletion.scan.latest.generation, 1u);
  CHECK_EQ(deletion.scan.latest.length, 0u);
  CHECK_EQ(checkpointFlash.data[5u * DS_NOR_SONG_SLOT_BYTES], 0xa5);
  // A damaged newer tombstone must not silently resurrect the older song.
  uint32_t tombstoneMagic = 5u * DS_NOR_SONG_SLOT_BYTES + DS_NOR_SONG_SLOT_BYTES / 2 + 1;
  checkpointFlash.data[tombstoneMagic] ^= 1;
  dsSlotWorkflowInit(workflow);
  dsSlotLoadInit(workflowLoad);
  dsSongUploadInit(workflowUpload);
  dsSongHandoffInit(workflowHandoff);
  CHECK(dsSlotWorkflowBegin(workflow, runtime, workflowLoad, workflowUpload, workflowHandoff, checkpointDevice, 5));
  for (int i = 0; i < 300000 && workflow.status < DS_SLOT_WORKFLOW_DONE; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotWorkflowService(workflow, micros(), 512, true, true);
  }
  CHECK_EQ(workflow.status, DS_SLOT_WORKFLOW_FAILED);
  CHECK(workflowLoad.scan.degraded);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 3);
  checkpointFlash.data[tombstoneMagic] ^= 1;
  dsSlotWorkflowInit(workflow);
  dsSlotLoadInit(workflowLoad);
  dsSongUploadInit(workflowUpload);
  dsSongHandoffInit(workflowHandoff);
  CHECK(dsSlotWorkflowBegin(workflow, runtime, workflowLoad, workflowUpload, workflowHandoff, checkpointDevice, 5));
  for (int i = 0; i < 300000 && workflow.status < DS_SLOT_WORKFLOW_DONE; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
    dsSlotWorkflowService(workflow, micros(), 512, true, true);
  }
  CHECK_EQ(workflow.status, DS_SLOT_WORKFLOW_FAILED);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 3);
  DsFileStorage fileStorage;
  dsFileStorageInit(fileStorage);
  deletion.write.commandPending = true;
  CHECK(!dsFileStorageInstall(fileStorage, runtime, checkpoint, deletion, workflowLoad,
                              workflowUpload, workflowHandoff, workflow, checkpointDevice, checkpointIo));
  deletion.write.commandPending = false;
  CHECK(dsFileStorageInstall(fileStorage, runtime, checkpoint, deletion, workflowLoad,
                             workflowUpload, workflowHandoff, workflow, checkpointDevice, checkpointIo));
  DsSurfaceOrderedOwner exitOrdered = {}; DsPulseTimeInterval exitClockSlots[1] = {}; DsTouchEvent exitTouchSlots[4] = {};
  bool exitAttached = dsSurfaceOrderedOwnerAttach(exitOrdered, runtime.mode, exitClockSlots, 1, exitTouchSlots, 4, 1, 8);
  CHECK(exitAttached); if (!exitAttached) return;
  DsOrderedExit exitTask = {};
  bool fileOldSetupDone = setupDone; byte fileOldMidiIo = Global.midiIO;
  setupDone = true; Global.midiIO = 0;
  CHECK(dsIntegrationRunnerInstall(runtime));
  CHECK(dsIntegrationRunnerBindOrderedExit(runtime, exitTask, exitOrdered));
  DsMode& exitMode = runtime.mode; byte previousPage = exitMode.panel->page;
  uint16_t previousMask = exitMode.engine->scaleMasks[0][0];
  exitMode.engine->scaleMasks[0][0] ^= 1u; CHECK(dsModeMasksDirty(exitMode));
  linn::press(0, 7, 2000, 2000, 600); CHECK_EQ(displayMode, displayPerSplit);
  linn::press(14, 3, 2000, 2000, 600); linn::release(14, 3); linn::release(0, 7);
  CHECK_EQ(displayMode, displayNormal); CHECK(exitTask.prompted); CHECK(!exitOrdered.fault);
  CHECK_EQ(exitMode.panel->page, DS_PAGE_FILE); CHECK_EQ(exitMode.panel->fileResult, DS_PANEL_PARTIAL);
  CHECK(exitOrdered.active); CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  exitMode.engine->scaleMasks[0][0] = previousMask; exitMode.panel->page = previousPage;
  CHECK(!dsModeMasksDirty(exitMode));
  linn::press(23, 0, 2000, 2000, 600); linn::release(23, 0); CHECK(exitOrdered.queue.count > 0);
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !exitOrdered.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    DsTimelineResult result = DS_TIMELINE_MORE; uint32_t horizon = exitOrdered.capture.scannerWatermark;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(exitOrdered, horizon, true);
      for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!exitOrdered.fault);
  linn::press(0, 7, 2000, 2000, 600); CHECK_EQ(displayMode, displayPerSplit);
  unsigned long droppedBeforeBackpressure = midiMessagesDropped;
  while (midiQueueHasRoom(4)) queueMidiMessage(MIDIControlChange, 7, 1, 0);
  CHECK(!midiQueueHasRoom(4));
  for (int i = 0; i < 10; ++i) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner()); dsIntegrationRunnerService();
  }
  CHECK(!exitOrdered.fault); CHECK_EQ(midiMessagesDropped, droppedBeforeBackpressure);
  for (int i = 0; i < 20000 && !midiQueueIsEmpty(); ++i) {
    host::advanceMicros(100); handlePendingMidi(micros()); dsIntegrationRunnerService();
  }
  CHECK(midiQueueIsEmpty()); CHECK(!exitOrdered.fault);
  uint64_t transportBeforeSettings = exitMode.engine->runtime.lattice.transport;
  uint32_t heldSettingsStart = micros();
  for (int i = 0; i < 500; ++i) { host::advanceMicros(10000); handlePendingMidi(micros()); loop(); }
  CHECK((uint32_t)(micros() - heldSettingsStart) >= 5000000u);
  CHECK(exitMode.engine->runtime.lattice.transport - transportBeforeSettings >= 400u);
  linn::press(14, 3, 2000, 2000, 600); linn::release(14, 3); linn::release(0, 7);
  bool exitBegan = exitTask.status == DS_ORDERED_EXIT_WAIT;
  CHECK_EQ(displayMode, displayNormal); CHECK(!exitOrdered.fault);
  CHECK(exitBegan); if (!exitBegan) return;
  CHECK(!dsOrderedExitBegin(exitTask, runtime.owner, exitOrdered));
  CHECK_EQ(dsOrderedExitService(exitTask, micros(), 512, false, true), DS_ORDERED_EXIT_WAIT); CHECK(exitOrdered.active);
  CHECK_EQ(dsOrderedExitService(exitTask, micros(), 512, true, false), DS_ORDERED_EXIT_WAIT); CHECK(exitOrdered.active);
  bool exitObservedStart = true;
  for (int i = 0; i < 200000 && exitTask.status == DS_ORDERED_EXIT_WAIT; ++i) {
    if (exitOrdered.active && dsSurfaceActive()) { host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner()); }
    for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
    dsIntegrationRunnerService();
    if (dsSurfacePlayback == DS_SURFACE_START_REQUESTED || dsSurfacePlayback == DS_SURFACE_PLAYING) exitObservedStart = true;
  }
  CHECK(exitObservedStart);
  CHECK_EQ(exitTask.status, DS_ORDERED_EXIT_DONE); CHECK(!exitOrdered.active);
  CHECK(dsIntegrationRunnerUnbindOrderedExit(runtime));
  CHECK_EQ(runtime.owner.status, DS_OWNER_IDLE);
  if (exitTask.status != DS_ORDERED_EXIT_DONE || runtime.owner.status != DS_OWNER_IDLE) return;
  CHECK(!dsModeOwnerRemove(runtime.owner));
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_ACTIVE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK(!dsFileActionsAvailable(runtime.mode, 0));

  CHECK(dsFileRunnerInstall(fileStorage));
  CHECK(dsFileActionsAvailable(runtime.mode, 0));
  applyMidiIo();
  CHECK_EQ(host::pinState(36), LOW);
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  CHECK_EQ(dsPanelSelectPage(*runtime.mode.panel, *runtime.mode.grid, DS_PAGE_FILE), DS_PANEL_APPLIED);
  runtime.mode.panel->selection[DS_PAGE_FILE] = 3;
  runtime.mode.panel->fileSlot = 6;
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_PENDING);
  CHECK(!dsFileRunnerRemove(fileStorage));
  // In the pending phase only the route guard holds the UART on DIN.
  CHECK(!dsFileRunnerBlocksExternal());
  CHECK(!dsIntegrationRunnerBlocksExternal());
  CHECK_EQ(host::pinState(36), LOW);
  Global.midiIO = 1;
  applyMidiIo();
  CHECK_EQ(host::pinState(36), LOW);
  Global.midiIO = 0;
  applyMidiIo();
  changeMidiIO(1);
  CHECK_EQ(Global.midiIO, 0);
  if (Global.midiIO != 0) Global.midiIO = 0;
  switchSerialMode(true);
  CHECK(!Device.serialMode);
  if (Device.serialMode) switchSerialMode(false);
  CHECK_EQ(dsFileStorageService(fileStorage, micros(), 512, true, true), DS_FILE_STORAGE_PENDING);
  CHECK_EQ(checkpointFlash.data[6u * DS_NOR_SONG_SLOT_BYTES], 0xff);
  DsPanelReadout fileReadout;
  CHECK(dsPanelDescribe(*runtime.mode.panel, *runtime.mode.engine, fileReadout));
  CHECK(!strcmp(fileReadout.value, "WAIT FOR STOP"));
  linn::press(23, 2, 2000, 2000, 600);
  linn::release(23, 2);
  CHECK_EQ(runtime.mode.panel->selection[DS_PAGE_FILE], 3);
  linn::press(20, 0, 2000, 2000, 600);
  linn::release(20, 0);
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_CANCELLED);
  CHECK_EQ(dsFileActionsStart(runtime.mode, 0, 6), DS_PANEL_APPLIED);
  dsFileRunnerService();
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_PENDING);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  // The touch helpers do not run the performance loop between simulated scans.
  runtime.mode.engine->runtime.clock.lastMicros = micros();
  runtime.mode.engine->serviceMicros = micros();
  for (byte i = 0; i < 4; ++i) runtime.mode.engine->lfos[i].lastMicros = micros();
  runtime.mode.grid->owner[0] = 1;
  CHECK_EQ(dsFileStorageService(fileStorage, micros(), 512, true, true), DS_FILE_STORAGE_PENDING);
  runtime.mode.grid->owner[0] = 0;
  DsSurfaceOrderedOwner fileOrdered = {}; DsPulseTimeInterval fileClockSlots[1] = {}; DsTouchEvent fileTouchSlots[4] = {};
  DsOrderedCheckpoint fileOrderedCheckpoint = {};
  bool fileAttached = dsSurfaceOrderedOwnerAttach(fileOrdered, runtime.mode, fileClockSlots, 1, fileTouchSlots, 4, 1, 8);
  CHECK(fileAttached); if (!fileAttached) return;
  byte fileClockMemory[16] = {}; DsVirtualClockRamStore fileClockStore = {}; DsStoreDevice fileClockDevice = {};
  CHECK(dsVirtualClockRamStoreInit(fileClockStore, fileClockMemory, sizeof(fileClockMemory), fileClockDevice));
  DsVirtualClockQueue fileVirtualQueue = {}; CHECK(dsVirtualClockQueueInit(fileVirtualQueue, fileClockDevice, fileOrdered.timeline.last));
  DsVirtualClockBus fileVirtualClock = {}; DsVirtualDeadlineSource fileDeadline = {};
  CHECK(dsVirtualDeadlineInit(fileDeadline, fileVirtualQueue, 3, dsVirtualClockBusLow, &fileVirtualClock));
  CHECK(dsVirtualClockBusInit(fileVirtualClock, runtime.mode.engine->virtualCv->buses[3], fileDeadline));
  DsClockCcSink fileClockSink = {}; CHECK(dsClockCcInit(fileClockSink, 2, 77, 0, 127));
  CHECK(dsVirtualClockBusBindCc(fileVirtualClock, fileClockSink));
  DsVirtualCvCcRoute fileSharedRoute = runtime.mode.engine->virtualCv->ccRoutes[3];
  fileSharedRoute.enabled = true; fileSharedRoute.channel = 2; fileSharedRoute.control = 77;
  CHECK(dsVirtualCvBankSetCcRoute(*runtime.mode.engine->virtualCv, 3, fileSharedRoute));
  CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(fileOrdered, fileVirtualClock, true));
  DsVirtualPulseSource filePulse = {}; DsEngineEventAdapter& fileAdapter = dsWorkspaceArena.dreamsequence.eventAdapter;
  CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(fileOrdered, filePulse, fileAdapter, true));
  DsSlotCheckpointTask* originalSaveTask = fileStorage.save;
  fileStorage.save = reinterpret_cast<DsSlotCheckpointTask*>(&fileOrderedCheckpoint);
  CHECK(!dsFileStorageBindOrdered(fileStorage, fileOrderedCheckpoint, fileOrdered));
  fileStorage.save = originalSaveTask;
  void* originalDeviceContext = fileStorage.device.context; void* originalIoContext = fileStorage.io.context;
  fileStorage.device.context = &fileOrderedCheckpoint;
  CHECK(!dsFileStorageBindOrdered(fileStorage, fileOrderedCheckpoint, fileOrdered));
  fileStorage.device.context = originalDeviceContext; fileStorage.io.context = &fileOrdered;
  CHECK(!dsFileStorageBindOrdered(fileStorage, fileOrderedCheckpoint, fileOrdered));
  fileStorage.device.context = originalDeviceContext; fileStorage.io.context = originalIoContext;
  CHECK(dsFileStorageBindOrdered(fileStorage, fileOrderedCheckpoint, fileOrdered));
  linn::press(22, 2, 2000, 2000, 600); linn::release(22, 2);
  CHECK(fileOrdered.queue.count > 0);
  loop();
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_SAVING);
  bool fileInputFenceChecked = false;
  bool sharedOwnerFenceChecked = false;
  for (int i = 0; i < 300000 && fileStorage.status >= DS_FILE_STORAGE_PENDING &&
       fileStorage.status <= DS_FILE_STORAGE_DELETING; ++i) {
    host::advanceMicros(100);
    handlePendingMidi(micros());
    loop();
    if (!sharedOwnerFenceChecked && fileStorage.status == DS_FILE_STORAGE_SAVING &&
        runtime.owner.status == DS_OWNER_SAVING) {
      uint32_t beforeAccesses = fake.accesses;
      for (int n = 0; n < 100; ++n) dsIntegrationRunnerService();
      CHECK_EQ(fake.accesses, beforeAccesses);
      sharedOwnerFenceChecked = true;
    }
    if (!fileInputFenceChecked && fileStorage.status == DS_FILE_STORAGE_SAVING &&
        checkpoint.status == DS_SLOT_CHECKPOINT_ARCHIVING && dsSurfaceActive()) {
      CHECK(dsFileRunnerBlocksExternal());
      byte savedSensorCol = sensorCol, savedSensorRow = sensorRow;
      sensorCol = 0; sensorRow = 0;
      CHECK(dsFileRunnerBlocksOrdinaryInput());
      sensorCol = 20; sensorRow = 0;
      CHECK(!dsFileRunnerBlocksOrdinaryInput());
      sensorCol = savedSensorCol; sensorRow = savedSensorRow;
      changeMidiIO(1);
      CHECK_EQ(Global.midiIO, 0);
      switchSerialMode(true);
      CHECK(!Device.serialMode);
      if (Device.serialMode) switchSerialMode(false);
      byte before = runtime.mode.engine->chord.steps[0][0];
      linn::press(1, 7, 2000, 2000, 600);
      linn::release(1, 7);
      CHECK_EQ(runtime.mode.engine->chord.steps[0][0], before);
      CHECK(!dsSurfaceOwns(1, 7));
      linn::press(22, 2, 2000, 2000, 600); linn::release(22, 2);
      CHECK(fileOrdered.queue.count > 0);
      fileInputFenceChecked = true;
    }
  }
  if (!fileInputFenceChecked) {
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    CHECK(!dsSurfaceRuntimeBusy());
    CHECK_EQ(runtime.mode.panel->held[0], 0);
    CHECK_EQ(runtime.mode.panel->held[1], 0);
    CHECK_EQ(runtime.mode.panel->held[2], 0);
    CHECK_EQ(runtime.mode.panel->held[3], 0);
    CHECK(!runtime.mode.storageFence);
  }
  CHECK(fileInputFenceChecked);
  CHECK(sharedOwnerFenceChecked);
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_DONE);
  CHECK_EQ(fileOrderedCheckpoint.status, DS_ORDERED_CHECKPOINT_DONE); CHECK(fileOrdered.active);
  CHECK_EQ(fileOrdered.queue.count, 0);
  CHECK_EQ(dsFileActionsStart(runtime.mode, 0, 7), DS_PANEL_APPLIED);
  for (int i = 0; i < 300000 && fileStorage.status >= DS_FILE_STORAGE_PENDING &&
       fileStorage.status <= DS_FILE_STORAGE_DELETING; ++i) {
    host::advanceMicros(100); handlePendingMidi(micros()); loop();
  }
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_DONE); CHECK_EQ(fileOrderedCheckpoint.status, DS_ORDERED_CHECKPOINT_DONE);
  CHECK(fileOrdered.active); CHECK_EQ(checkpointFlash.data[7u * DS_NOR_SONG_SLOT_BYTES], 0xa5);
  DsOrderedExit fileExit = {};
  CHECK(dsIntegrationRunnerBindOrderedExit(runtime, fileExit, fileOrdered));
  CHECK_EQ(checkpointFlash.data[6u * DS_NOR_SONG_SLOT_BYTES], 0xa5);
  runtime.mode.engine->chord.steps[0][0] = 9;
  runtime.mode.grid->owner[0] = 1;
  CHECK_EQ(dsFileActionsStart(runtime.mode, 1, 6), DS_PANEL_APPLIED);
  CHECK(dsIntegrationRunnerBlocksExternal());
  byte fileSensorCol = sensorCol, fileSensorRow = sensorRow;
  sensorCol = 20; sensorRow = 0;
  CHECK(!dsIntegrationRunnerBlocksTouch());
  CHECK(!dsFileRunnerBlocksOrdinaryInput());
  sensorCol = fileSensorCol; sensorRow = fileSensorRow;
  runtime.mode.grid->owner[0] = 0;
  bool ordinaryFenceChecked = false;
  bool dinFenceChecked = false;
  for (int i = 0; i < 500000 && fileStorage.status >= DS_FILE_STORAGE_PENDING &&
       fileStorage.status <= DS_FILE_STORAGE_DELETING; ++i) {
    host::advanceMicros(100);
    handlePendingMidi(micros());
    loop();
    if (!ordinaryFenceChecked && !dsSurfaceActive()) {
      CHECK(dsFileRunnerBlocksOrdinaryInput());
      ordinaryFenceChecked = true;
    }
    if (!dinFenceChecked && workflow.status == DS_SLOT_WORKFLOW_HANDOFF &&
        workflowHandoff.status == DS_SONG_HANDOFF_WAIT_OUTPUT) {
      queueMidiMessage(MIDIControlChange, 1, 1, 1);
      CHECK(!midiOutQueue.empty());
      dsFileRunnerService();
      CHECK_EQ(workflowHandoff.status, DS_SONG_HANDOFF_WAIT_OUTPUT);
      dinFenceChecked = true;
    }
  }
  CHECK(ordinaryFenceChecked);
  CHECK(dinFenceChecked);
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_DONE);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(runtime.mode.engine->chord.steps[0][0], 3);
  CHECK(fileOrdered.active); CHECK_EQ(fileExit.status, DS_ORDERED_EXIT_IDLE);
  CHECK(filePulse.active); CHECK(fileAdapter.pulseSource == &filePulse);
  CHECK(runtime.mode.asyncEngine->virtualClock == &fileVirtualClock);
  DsMode& loadedMode = runtime.mode;
  loadedMode.engine->serviceMicros = fileOrdered.timeline.last;
  CHECK(dsSurfaceOrderedResumeBegin(fileOrdered.start, loadedMode, fileOrdered.quarter, 2, fileOrdered.timeline.last));
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !fileOrdered.fault; ++tick) {
    host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = fileOrdered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(fileOrdered, horizon, true);
      for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!fileOrdered.fault);
  for (int i = 0; i < 10000 && fileOrdered.run.active && !fileOrdered.fault; ++i) {
    dsSurfaceOrderedOwnerService(fileOrdered, fileOrdered.run.target, true);
    for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
  }
  CHECK(!fileOrdered.run.active); CHECK_EQ(dsVirtualClockBusAdvance(fileVirtualClock, fileOrdered.timeline.last), DS_VCLOCK_BUS_READY);
  host::clearSerialOutput(); CHECK_EQ(dsVirtualClockBusBeginHigh(fileVirtualClock, fileOrdered.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
  DsVirtualClockBusResult fileHigh = DS_VCLOCK_BUS_PENDING;
  for (int i = 0; i < 40 && fileHigh == DS_VCLOCK_BUS_PENDING; ++i) {
    fileHigh = dsVirtualClockBusPoll(fileVirtualClock);
    for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
  }
  CHECK_EQ(fileHigh, DS_VCLOCK_BUS_READY); CHECK(fileClockSink.high);
  loadedMode.engine->serviceMicros = fileOrdered.timeline.last + 1u;
  DsEventAsyncOps loadedOps = dsEngineEventOperations(fileAdapter); DsEventRecord loadedPulse = {};
  loadedPulse.target = 144; loadedPulse.operation = DS_PARAM_TRIGGER;
  CHECK_EQ(loadedOps.begin(loadedOps.context, *loadedMode.engine, loadedPulse), DS_EVENT_OP_ACCEPTED);
  DsEventOperationProgress loadedProgress = DS_EVENT_OP_PENDING;
  for (int i = 0; i < 40 && loadedProgress == DS_EVENT_OP_PENDING; ++i) {
    loadedProgress = loadedOps.poll(loadedOps.context, *loadedMode.engine);
    for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
  }
  CHECK_EQ(loadedProgress, DS_EVENT_OP_DONE); CHECK(filePulse.bank->buses[3].pulseActive);
  CHECK(dsSurfaceRequestStop());
  for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_STOPPED && !fileOrdered.fault; ++tick) {
    host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner());
    uint32_t horizon = fileOrdered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
    for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
      result = dsSurfaceOrderedOwnerService(fileOrdered, horizon, true);
      for (int drain = 0; drain < 64 && !midiQueueIsEmpty(); ++drain) { host::advanceMicros(100); handlePendingMidi(micros()); }
    }
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED); CHECK(!fileOrdered.fault); CHECK(!fileClockSink.high);
  if (dsSurfacePlayback != DS_SURFACE_STOPPED || fileOrdered.fault) return;
  CHECK_EQ(loadedMode.engine->virtualCv->buses[3].voltage, 0);
  const std::vector<uint8_t>& loadedOutput = host::serialOutput(); size_t loadedHighAt = loadedOutput.size(), loadedLowAt = loadedOutput.size();
  for (size_t i = 0; i + 2 < loadedOutput.size(); ++i) if (loadedOutput[i] == 0xb1 && loadedOutput[i + 1] == 77) {
    if (loadedOutput[i + 2] == 127 && loadedHighAt == loadedOutput.size()) loadedHighAt = i;
    if (loadedOutput[i + 2] == 0 && loadedLowAt == loadedOutput.size()) loadedLowAt = i;
  }
  CHECK(loadedHighAt < loadedLowAt); CHECK(loadedLowAt < loadedOutput.size());
  CHECK(dsIntegrationRunnerUnbindOrderedExit(runtime));
  CHECK(dsFileStorageUnbindOrdered(fileStorage)); CHECK(dsSurfaceOrderedOwnerClose(fileOrdered));
  CHECK(dsVirtualClockBusClose(fileVirtualClock)); CHECK(dsClockCcClose(fileClockSink));
  CHECK(dsVirtualDeadlineClose(fileDeadline)); CHECK(dsVirtualClockQueueClose(fileVirtualQueue));
  CHECK_EQ(dsFileActionsStart(runtime.mode, 2, 6), DS_PANEL_APPLIED);
  for (int i = 0; i < 100000 && fileStorage.status >= DS_FILE_STORAGE_PENDING &&
       fileStorage.status <= DS_FILE_STORAGE_DELETING; ++i) {
    host::advanceMicros(100);
    handlePendingMidi(micros());
    loop();
  }
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_DONE);
  CHECK_EQ(deletion.scan.latest.length, 0u);
  fileStorage.status = DS_FILE_STORAGE_RECOVERY_FAILED;
  fileStorage.action = 2;
  deletion.write.commandPending = true;
  CHECK(!dsFileStorageAcknowledgeRecovery(fileStorage));
  deletion.write.commandPending = false;
  fileStorage.action = 1;
  workflowLoad.source.active = true;
  CHECK(!dsFileStorageAcknowledgeRecovery(fileStorage));
  workflowLoad.source.active = false;
  CHECK(dsFileStorageAcknowledgeRecovery(fileStorage));
  CHECK_EQ(fileStorage.status, DS_FILE_STORAGE_FAILED);
  CHECK(dsModeOwnerRequestExit(runtime.owner));
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_IDLE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i) {
    dsIntegrationService(runtime, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_IDLE);
  CHECK(!dsModeOwnerRemove(runtime.owner));
  CHECK(!dsIntegrationRunnerRemove(runtime));
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_ACTIVE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.owner.status, DS_OWNER_ACTIVE);
  if (runtime.owner.status != DS_OWNER_ACTIVE) return;
  CHECK(!dsFileStorageRemove(fileStorage));
  CHECK(dsFileRunnerRemove(fileStorage));
  CHECK(dsFileStorageRemove(fileStorage));
  CHECK(dsModeOwnerRequestExit(runtime.owner));
  for (int i = 0; i < 200000 && runtime.owner.status != DS_OWNER_IDLE &&
       runtime.owner.status != DS_OWNER_FAILED; ++i) {
    host::advanceMicros(100);
    handlePendingMidi(micros());
    loop();
  }
  CHECK_EQ(runtime.owner.status, DS_OWNER_IDLE);
  CHECK(dsIntegrationRunnerRemove(runtime));
  // Re-entry follows a save, so the task union need not contain a load task.
  std::memset(&runtime.tasks, 0x5a, sizeof(runtime.tasks));
  CHECK(dsIntegrationBegin(runtime, device));
  CHECK_EQ(runtime.tasks.load.status, DS_BOOT_LOAD_IDLE);
  for (int i = 0; i < 200000 && runtime.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(runtime, micros(), 512, true, true);
  CHECK_EQ(runtime.status, DS_INTEGRATION_READY);
  setupDone = fileOldSetupDone;
  Global.midiIO = fileOldMidiIo;
  CHECK(dsModeSelectorAvailable());
  DsSongExport exportTask = {};
  DsSnapshot& stage = runtime.boot.stores[3];
  ++runtime.boot.recovery.record.references[3].generation;
  CHECK(!dsSongExportBegin(exportTask, runtime));
  --runtime.boot.recovery.record.references[3].generation;
  ++stage.latestGeneration;
  boolean staleAccepted = dsSongExportBegin(exportTask, runtime);
  CHECK(!staleAccepted);
  --stage.latestGeneration;
  if (staleAccepted) { dsSongExportClose(exportTask); return; }
  CHECK(dsSongExportBegin(exportTask, runtime));
  CHECK(!dsModeSelectorAvailable());
  boolean removedDuringExport = dsModeOwnerRemove(runtime.owner);
  CHECK(!removedDuringExport);
  if (removedDuringExport) { dsSongExportClose(exportTask); return; }
  boolean leaseReleased = dsSnapshotSliceLeaseRelease(exportTask.lease);
  CHECK(!leaseReleased);
  if (leaseReleased) return;
  byte chunk[64], duplicate[64];
  memset(chunk, 0xcc, sizeof(chunk));
  uint16_t count = 99;
  fake.blocked = true;
  CHECK(!dsSongExportRead(exportTask, 0, chunk, sizeof(chunk), count));
  CHECK_EQ(count, 99);
  CHECK_EQ(chunk[0], 0xcc);
  fake.blocked = false;
  CHECK(!dsSongExportRead(exportTask, 1, chunk, sizeof(chunk), count));
  CHECK(dsSongExportRead(exportTask, 0, chunk, sizeof(chunk), count));
  uint16_t firstCount = count, duplicateCount = 0;
  boolean wrongAckAccepted = dsSongExportAck(exportTask, 1, count);
  CHECK(!wrongAckAccepted);
  if (wrongAckAccepted) { dsSongExportClose(exportTask); return; }
  CHECK(!dsSongExportAck(exportTask, 0, count - 1));
  CHECK(dsSongExportRead(exportTask, 0, duplicate, sizeof(duplicate), duplicateCount));
  CHECK_EQ(duplicateCount, firstCount);
  CHECK(!memcmp(chunk, duplicate, firstCount));
  CHECK(dsSongExportAck(exportTask, 0, firstCount));
  std::vector<byte> exported(chunk, chunk + firstCount);
  for (int i = 0; i < 20000 && exportTask.status == DS_SONG_EXPORT_READING; ++i) {
    uint32_t offset = exportTask.cursor;
    if (!dsSongExportRead(exportTask, offset, chunk, sizeof(chunk), count)) { CHECK(false); break; }
    exported.insert(exported.end(), chunk, chunk + count);
    if (!dsSongExportAck(exportTask, offset, count)) { CHECK(false); break; }
  }
  CHECK_EQ(exportTask.status, DS_SONG_EXPORT_DONE);
  CHECK_EQ(exported.size(), (size_t)DS_SONG_SOURCE_BYTES);
  uint32_t songAddress = stage.device.base + stage.latestBank * stage.bankSize + 24;
  CHECK(songAddress + exported.size() <= fake.data.size());
  if (songAddress + exported.size() <= fake.data.size())
    CHECK(!memcmp(exported.data(), fake.data.data() + songAddress, exported.size()));
  CHECK(dsSongExportClose(exportTask));
  CHECK(dsModeSelectorAvailable());
  CHECK(dsSongExportBegin(exportTask, runtime));
  byte original = fake.data[songAddress + 100];
  fake.data[songAddress + 100] ^= 1;
  for (int i = 0; i < 20000 && exportTask.status == DS_SONG_EXPORT_READING; ++i) {
    uint32_t offset = exportTask.cursor;
    if (!dsSongExportRead(exportTask, offset, chunk, sizeof(chunk), count)) { CHECK(false); break; }
    if (!dsSongExportAck(exportTask, offset, count) && exportTask.status != DS_SONG_EXPORT_CORRUPT) { CHECK(false); break; }
  }
  CHECK_EQ(exportTask.status, DS_SONG_EXPORT_CORRUPT);
  fake.data[songAddress + 100] = original;
  CHECK(dsSongExportClose(exportTask));

  DsSongUpload upload = {};
  ++stage.latestGeneration;
  CHECK(!dsSongUploadBegin(upload, runtime, exported.size(), stage.latestCrc));
  --stage.latestGeneration;
  uint32_t exportedCrc = ~dsStoreCrc(0xffffffffu, exported.data(), 64);
  for (size_t pos = 64; pos < exported.size(); pos += 64) {
    uint16_t size = exported.size() - pos < 64 ? exported.size() - pos : 64;
    exportedCrc = ~dsStoreCrc(~exportedCrc, exported.data() + pos, size);
  }
  CHECK_EQ(exportedCrc, stage.latestCrc);
  // Staging a slot load must leave the authoritative root unchanged.
  DsEventStoreTestDevice slotFlash = {std::vector<byte>(DS_NOR_LIBRARY_BYTES, 0xff), false};
  DsStoreDevice slotDevice = {&slotFlash, dsEventStoreTestRead, NULL, 0, (uint32_t)slotFlash.data.size()};
  uint32_t slotAddress = 3u * DS_NOR_SONG_SLOT_BYTES;
  DsNorHeader slotHeader = {7, (uint32_t)exported.size(), exportedCrc};
  byte slotBytes[DS_NOR_HEADER_BYTES];
  CHECK(dsNorHeaderEncode(slotHeader, DS_NOR_SONG_SLOT_BYTES / 2, slotBytes, sizeof(slotBytes)));
  slotBytes[0] = 0xa5;
  memcpy(slotFlash.data.data() + slotAddress, slotBytes, sizeof(slotBytes));
  memcpy(slotFlash.data.data() + slotAddress + sizeof(slotBytes), exported.data(), exported.size());
  DsSlotLoadTask slotLoad;
  dsSlotLoadInit(slotLoad);
  CHECK(!dsSlotLoadBegin(slotLoad, upload, runtime, overlapping, 0));
  CHECK(dsSlotLoadBegin(slotLoad, upload, runtime, slotDevice, 2));
  for (int i = 0; i < 10 && slotLoad.status == DS_SLOT_LOAD_SCANNING; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_FAILED);
  CHECK_EQ(upload.status, DS_SONG_UPLOAD_IDLE);
  dsSlotLoadInit(slotLoad);
  CHECK(dsSlotLoadBegin(slotLoad, upload, runtime, slotDevice, 3));
  for (int i = 0; i < 20000 && slotLoad.status == DS_SLOT_LOAD_SCANNING; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_STAGING);
  CHECK(!dsModeSelectorAvailable());
  slotFlash.blocked = true;
  for (int i = 0; i < 5; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(upload.upload.cursor, 0u);
  CHECK_EQ(slotLoad.source.status, DS_CANONICAL_WAIT);
  slotFlash.blocked = false;
  for (int i = 0; i < 100000 && slotLoad.status == DS_SLOT_LOAD_STAGING; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_STAGED);
  CHECK_EQ(upload.status, DS_SONG_UPLOAD_STAGED);
  CHECK_EQ(stage.latestCrc, exportedCrc);
  CHECK_EQ(slotLoad.scan.pins, 0);
  CHECK(dsSlotLoadCancel(slotLoad));
  for (int i = 0; i < 100000 && slotLoad.status == DS_SLOT_LOAD_RECOVERING; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_CANCELLED);
  CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsModeSelectorAvailable());
  dsSongUploadInit(upload);
  byte originalBank = stage.latestBank;
  uint32_t originalRoot = runtime.boot.stores[4].latestGeneration;
  dsSlotLoadInit(slotLoad);
  CHECK(dsSlotLoadBegin(slotLoad, upload, runtime, slotDevice, 3));
  for (int i = 0; i < 20000 && slotLoad.status == DS_SLOT_LOAD_SCANNING; ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_STAGING);
  slotFlash.data[slotAddress + DS_NOR_HEADER_BYTES + 100] ^= 1;
  for (int i = 0; i < 120000 && (slotLoad.status == DS_SLOT_LOAD_STAGING ||
       slotLoad.status == DS_SLOT_LOAD_RECOVERING); ++i) dsSlotLoadService(slotLoad);
  CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_FAILED);
  CHECK_EQ(stage.latestBank, originalBank);
  CHECK_EQ(runtime.boot.stores[4].latestGeneration, originalRoot);
  CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
  slotFlash.data[slotAddress + DS_NOR_HEADER_BYTES + 100] ^= 1;
  dsSongUploadInit(upload);
  byte committedBank = stage.latestBank;
  CHECK(dsSongUploadBegin(upload, runtime, exported.size(), exportedCrc));
  CHECK(!dsModeSelectorAvailable());
  CHECK(!dsSongExportBegin(exportTask, runtime));
  CHECK(dsSongUploadOffer(upload, 0, exported.data(), 64));
  CHECK(dsSongUploadDiscard(upload));
  for (int i = 0; i < 100000 && upload.status != DS_SONG_UPLOAD_DISCARDED &&
       upload.status != DS_SONG_UPLOAD_RECOVERY_FAILED; ++i) dsSongUploadService(upload);
  CHECK_EQ(upload.status, DS_SONG_UPLOAD_DISCARDED);
  CHECK_EQ(stage.latestBank, committedBank);
  CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsModeSelectorAvailable());

  for (int attempt = 0; attempt < 3; ++attempt) {
    dsSongUploadInit(upload);
    CHECK(dsSongUploadBegin(upload, runtime, exported.size(), exportedCrc ^ (attempt == 0 ? 1u : 0u)));
    for (int i = 0; i < 100000 && upload.status == DS_SONG_UPLOAD_RECEIVING; ++i) {
      if (attempt == 1 && upload.upload.status == DS_UPLOAD_PUBLISHING) {
        fake.ambiguousCommit = true;
        dsSongUploadService(upload);
        CHECK(upload.upload.commitAttempted);
        CHECK_EQ(upload.upload.status, DS_UPLOAD_PUBLISHING);
        CHECK(dsSongUploadDiscard(upload));
        break;
      }
      if (!upload.upload.pending && upload.upload.cursor < exported.size()) {
        uint32_t offset = upload.upload.cursor;
        uint16_t size = exported.size() - offset < 64 ? exported.size() - offset : 64;
        if (!dsSongUploadOffer(upload, offset, exported.data() + offset, size)) { CHECK(false); break; }
      }
      dsSongUploadService(upload);
    }
    if (attempt == 0) {
      for (int i = 0; i < 100000 && upload.status == DS_SONG_UPLOAD_RECOVERING; ++i) dsSongUploadService(upload);
      CHECK_EQ(upload.status, DS_SONG_UPLOAD_FAILED);
    }
    else if (attempt == 1) {
      for (int i = 0; i < 100000 && upload.status != DS_SONG_UPLOAD_DISCARDED &&
           upload.status != DS_SONG_UPLOAD_RECOVERY_FAILED; ++i) dsSongUploadService(upload);
      CHECK_EQ(upload.status, DS_SONG_UPLOAD_DISCARDED);
    }
    else {
      CHECK_EQ(upload.status, DS_SONG_UPLOAD_STAGED);
      CHECK_EQ(stage.protectedBank, committedBank);
      CHECK(stage.latestBank != committedBank);
      CHECK(dsSongUploadDiscard(upload));
      for (int i = 0; i < 100000 && upload.status != DS_SONG_UPLOAD_DISCARDED &&
           upload.status != DS_SONG_UPLOAD_RECOVERY_FAILED; ++i) dsSongUploadService(upload);
      CHECK_EQ(upload.status, DS_SONG_UPLOAD_DISCARDED);
    }
    CHECK_EQ(stage.latestBank, committedBank);
    CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
    CHECK(dsModeSelectorAvailable());
  }
  const size_t chordStepOffset = DS_SONG_SOURCE_HEADER_BYTES + DS_EVENT_STORE_BYTES + DS_CHORD_STORE_BYTES + 4;
  CHECK_EQ(exported[chordStepOffset], 3);
  uint32_t oldRootGeneration = runtime.boot.stores[4].latestGeneration;
  for (int attempt = 0; attempt < 4; ++attempt) {
    exported[chordStepOffset] = attempt == 0 ? 255 : 5;
    uint32_t crc = 0xffffffffu;
    for (size_t pos = 0; pos < exported.size(); pos += 64) {
      uint16_t size = exported.size() - pos < 64 ? exported.size() - pos : 64;
      crc = dsStoreCrc(crc, exported.data() + pos, size);
    }
    dsSongUploadInit(upload);
    CHECK(dsSongUploadBegin(upload, runtime, exported.size(), ~crc));
    for (int i = 0; i < 100000 && upload.status == DS_SONG_UPLOAD_RECEIVING; ++i) {
      if (!upload.upload.pending && upload.upload.cursor < exported.size()) {
        uint32_t pos = upload.upload.cursor;
        uint16_t size = exported.size() - pos < 64 ? exported.size() - pos : 64;
        if (!dsSongUploadOffer(upload, pos, exported.data() + pos, size)) { CHECK(false); break; }
      }
      dsSongUploadService(upload);
    }
    CHECK_EQ(upload.status, DS_SONG_UPLOAD_STAGED);
    DsEngine candidate;
    DsTestRandom random = {};
    CHECK(dsTestEngineInit(candidate, random));
    candidate.runtime.lattice.enabled = false;
    DsVirtualCvBank virtualBank;
    CHECK(dsVirtualCvBankInit(virtualBank, 0));
    CHECK(dsEngineAttachVirtualCv(candidate, virtualBank));
    DsGeneratorSong generatorSong = {};
    DsGeneratorEvent generator = {};
    generator.bound = true;
    generator.song = &generatorSong;
    candidate.generator = &generator;
    DsSongSettingsImage image;
    dsSongSettingsImageInit(image);
    DsSongSettingsScratch scratch;
    DsSongRestoreTask restore;
    dsSongRestoreInit(restore);
    CHECK(!dsSongRestoreBeginWorkspace(restore, upload));
    CHECK(!dsSongRestoreBegin(restore, upload, candidate, image, scratch, false));
    upload.upload.expectedCrc ^= 1;
    CHECK(!dsSongRestoreBegin(restore, upload, candidate, image, scratch, true));
    upload.upload.expectedCrc ^= 1;
    if (attempt == 3) {
      CHECK(dsModeRequestEnter(runtime.mode, 200, true));
      lastValueMidiNotesOn[LEFT][60][0] = 1;
      CHECK(dsModeBeginOrdinaryCleanup(runtime.mode, true));
      for (int i = 0; i < 10000 && (runtime.mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE ||
           runtime.mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE); ++i) {
        dsModeServiceOrdinaryCleanup(runtime.mode, 512);
        linn::drainMidi();
      }
      CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 0);
      CHECK_EQ(runtime.mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
      CHECK(!dsWorkspaceBeginTakeover(runtime.transfer, runtime.mode, false));
      CHECK(dsWorkspaceBeginTakeover(runtime.transfer, runtime.mode, true));
      for (int i = 0; i < 100 && runtime.transfer.phase == DS_TRANSFER_INITIALIZING; ++i)
        CHECK(dsWorkspaceServiceTakeover(runtime.transfer, 512));
      CHECK_EQ(runtime.transfer.phase, DS_TRANSFER_READY);
      Device.serialMode = true;
      CHECK(!dsWorkspacePrepareRestoreCandidate(upload, micros()));
      Device.serialMode = false;
      CHECK(dsWorkspacePrepareRestoreCandidate(upload, micros()));
      CHECK(!dsWorkspacePrepareRestoreCandidate(upload, micros()));
      CHECK(!dsWorkspaceArena.dreamsequence.engine.randomDraw);
      CHECK(!dsWorkspaceArena.dreamsequence.eventAdapter.engine);
      CHECK(!dsWorkspaceActivate(runtime.transfer, runtime.mode));
      dsSongSettingsImageInit(runtime.images.image);
      CHECK(dsSongRestoreBeginWorkspace(restore, upload));
    }
    else CHECK(dsSongRestoreBegin(restore, upload, candidate, image, scratch, true));
    CHECK(!dsModeSelectorAvailable());
    bool cancelled = false, ambiguous = false, failed = false;
    for (int i = 0; i < 200000 && restore.status >= DS_SONG_RESTORE_INSPECTING &&
         restore.status <= DS_SONG_RESTORE_ROLLING_BACK; ++i) {
      if (attempt == 1 && !cancelled && restore.status == DS_SONG_RESTORE_TRANSACTION &&
          restore.transaction.status == DS_SONG_TX_EVENTS && restore.transaction.started) {
        CHECK(dsSongRestoreCancel(restore));
        cancelled = true;
      }
      if (attempt == 2 && !failed && restore.status == DS_SONG_RESTORE_TRANSACTION &&
          restore.transaction.status == DS_SONG_TX_APPLY && !restore.transaction.started) {
        candidate.runtime.lattice.enabled = true;
        dsSongRestoreService(restore);
        candidate.runtime.lattice.enabled = false;
        failed = true;
      }
      if (attempt == 3 && !ambiguous && restore.status == DS_SONG_RESTORE_TRANSACTION &&
          restore.transaction.status == DS_SONG_TX_ROOT && restore.transaction.started &&
          restore.transaction.job.root.stream.status == DS_STREAM_PUBLISHING) {
        fake.ambiguousCommit = true;
        dsSongRestoreService(restore);
        CHECK(restore.transaction.job.root.stream.commitAttempted);
        CHECK(!dsSongRestoreCancel(restore));
        ambiguous = true;
      }
      dsSongRestoreService(restore);
    }
    CHECK_EQ(restore.status, attempt == 0 ? DS_SONG_RESTORE_REJECTED :
      attempt == 1 ? DS_SONG_RESTORE_CANCELLED : attempt == 2 ? DS_SONG_RESTORE_FAILED : DS_SONG_RESTORE_DONE);
    if (attempt == 1) CHECK(cancelled);
    if (attempt == 2) CHECK(failed);
    if (attempt == 3) {
      CHECK(ambiguous);
      CHECK_EQ(dsWorkspaceArena.dreamsequence.engine.chord.steps[0][0], 5);
      double restoredTempo = 0;
      CHECK_EQ(dsEngineParamGet(&dsWorkspaceArena.dreamsequence.engine, DS_TARGET_TEMPO, false, restoredTempo), DS_PARAM_READY);
      CHECK_NEAR(restoredTempo, 130.5, 0.01);
      double restoredAlgorithm = 0;
      CHECK_EQ(dsEngineParamGet(&dsWorkspaceArena.dreamsequence.engine, DS_TARGET_CHORD_ALGORITHM, false, restoredAlgorithm), DS_PARAM_READY);
      CHECK_EQ(restoredAlgorithm, 3);
      CHECK_EQ(runtime.boot.stores[4].latestGeneration, oldRootGeneration + 1);
      CHECK_EQ(runtime.boot.recovery.record.requestLow, 0u);
      CHECK_EQ(runtime.boot.recovery.record.requestHigh, 0u);
      CHECK(dsWorkspaceCancelTakeover(runtime.transfer, runtime.mode));
      for (int i = 0; i < 100 && runtime.transfer.phase == DS_TRANSFER_RESTORING; ++i)
        CHECK(dsWorkspaceServiceRestore(runtime.transfer, 512));
      CHECK_EQ(runtime.transfer.phase, DS_TRANSFER_RESTORED);
      CHECK(dsModeRequestExit(runtime.mode));
      CHECK(dsWorkspaceTransferInit(runtime.transfer));
      CHECK(dsOrdinaryMappingsAvailable());
    }
    else CHECK_EQ(runtime.boot.stores[4].latestGeneration, oldRootGeneration);
    CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
    CHECK(dsModeSelectorAvailable());
  }

  // Exercise the complete non-serial handoff, including the physical-output
  // fence and an explicit cancellation before taking over the shared arena.
  exported[chordStepOffset] = 7;
  uint32_t handoffCrc = 0xffffffffu;
  for (size_t pos = 0; pos < exported.size(); pos += 64) {
    uint16_t size = exported.size() - pos < 64 ? exported.size() - pos : 64;
    handoffCrc = dsStoreCrc(handoffCrc, exported.data() + pos, size);
  }
  slotHeader.payloadCrc = ~handoffCrc;
  CHECK(dsNorHeaderEncode(slotHeader, DS_NOR_SONG_SLOT_BYTES / 2, slotBytes, sizeof(slotBytes)));
  slotBytes[0] = 0xa5;
  memcpy(slotFlash.data.data() + slotAddress, slotBytes, sizeof(slotBytes));
  memcpy(slotFlash.data.data() + slotAddress + sizeof(slotBytes), exported.data(), exported.size());
  for (int attempt = 0; attempt < 2; ++attempt) {
    dsSongUploadInit(upload);
    if (attempt == 1) {
      dsSlotLoadInit(slotLoad);
      CHECK(dsSlotLoadBegin(slotLoad, upload, runtime, slotDevice, 3));
      for (int i = 0; i < 120000 && (slotLoad.status == DS_SLOT_LOAD_SCANNING ||
           slotLoad.status == DS_SLOT_LOAD_STAGING); ++i) dsSlotLoadService(slotLoad);
      CHECK_EQ(slotLoad.status, DS_SLOT_LOAD_STAGED);
    }
    else {
      CHECK(dsSongUploadBegin(upload, runtime, exported.size(), ~handoffCrc));
      for (int i = 0; i < 100000 && upload.status == DS_SONG_UPLOAD_RECEIVING; ++i) {
        if (!upload.upload.pending && upload.upload.cursor < exported.size()) {
          uint32_t pos = upload.upload.cursor;
          uint16_t size = exported.size() - pos < 64 ? exported.size() - pos : 64;
          if (!dsSongUploadOffer(upload, pos, exported.data() + pos, size)) { CHECK(false); break; }
        }
        dsSongUploadService(upload);
      }
    }
    CHECK_EQ(upload.status, DS_SONG_UPLOAD_STAGED);
    DsSongHandoff handoff;
    dsSongHandoffInit(handoff);
    CHECK(!dsSongHandoffBegin(handoff, upload, false));
    lastValueMidiNotesOn[LEFT][61][0] = 1;
    CHECK(dsSongHandoffBegin(handoff, upload, true));
    CHECK_EQ(dsSongHandoffService(handoff, micros(), 512, false, false), DS_SONG_HANDOFF_CLEANUP);
    for (int i = 0; i < 10000 && handoff.status == DS_SONG_HANDOFF_CLEANUP; ++i) {
      dsSongHandoffService(handoff, micros(), 512, false, true);
      linn::drainMidi();
    }
    CHECK_EQ(handoff.status, DS_SONG_HANDOFF_WAIT_OUTPUT);
    CHECK_EQ(lastValueMidiNotesOn[LEFT][61][0], 0);
    CHECK_EQ(dsSongHandoffService(handoff, micros(), 512, false, true), DS_SONG_HANDOFF_WAIT_OUTPUT);
    CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESERVED);
    if (attempt == 0) CHECK(dsSongHandoffCancel(handoff));
    bool ambiguous = false;
    for (int i = 0; i < 250000 && handoff.status >= DS_SONG_HANDOFF_CLEANUP &&
         handoff.status <= DS_SONG_HANDOFF_DISCARD; ++i) {
      if (attempt == 1 && !ambiguous && handoff.status == DS_SONG_HANDOFF_RESTORE &&
          handoff.restore.status == DS_SONG_RESTORE_TRANSACTION &&
          handoff.restore.transaction.status == DS_SONG_TX_ROOT && handoff.restore.transaction.started &&
          handoff.restore.transaction.job.root.stream.status == DS_STREAM_PUBLISHING) {
        fake.ambiguousCommit = true;
        dsSongHandoffService(handoff, micros(), 512, true, true);
        CHECK(handoff.restore.transaction.job.root.stream.commitAttempted);
        CHECK(dsSongHandoffCancel(handoff));
        ambiguous = true;
      }
      dsSongHandoffService(handoff, micros(), 512, true, true);
    }
    CHECK_EQ(handoff.status, attempt == 0 ? DS_SONG_HANDOFF_CANCELLED : DS_SONG_HANDOFF_DONE);
    if (attempt == 1) CHECK(ambiguous);
    CHECK_EQ(runtime.boot.status, DS_STORAGE_BOOT_READY);
    CHECK_EQ(runtime.boot.stores[4].latestGeneration, oldRootGeneration + 1 + attempt);
    CHECK(dsOrdinaryMappingsAvailable());
    CHECK(dsModeSelectorAvailable());
  }
  CHECK(dsModeOwnerRemove(runtime.owner));
  DsIntegration reopened = {};
  CHECK(dsIntegrationBegin(reopened, device));
  for (int i = 0; i < 200000 && reopened.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(reopened, micros(), 512, true, true);
  CHECK_EQ(reopened.status, DS_INTEGRATION_READY);
  CHECK_EQ(reopened.boot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && reopened.owner.status != DS_OWNER_ACTIVE &&
       reopened.owner.status != DS_OWNER_FAILED; ++i)
    dsIntegrationService(reopened, micros(), 512, true, true);
  CHECK_EQ(reopened.owner.status, DS_OWNER_ACTIVE);
  if (reopened.owner.status != DS_OWNER_ACTIVE) return;
  CHECK_EQ(reopened.mode.engine->chord.steps[0][0], 7);
  CHECK(dsModeOwnerRequestExit(reopened.owner));
  for (int i = 0; i < 200000 && reopened.owner.status != DS_OWNER_IDLE &&
       reopened.owner.status != DS_OWNER_FAILED; ++i) {
    dsIntegrationService(reopened, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(reopened.owner.status, DS_OWNER_IDLE);
  CHECK(dsModeOwnerRemove(reopened.owner));
}

TEST(ds_integration_rejects_unsupported_model_and_retries_store_reads) {
  linn::reset(128);
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsIntegration integration = {};
  CHECK(!dsIntegrationBegin(integration, device));
  CHECK_EQ(integration.status, DS_INTEGRATION_IDLE);
  linn::reset();
  DsBootFilteredDevice filter = {&fake, 0, DS_TEST_SNAPSHOT_STORE_BYTES, 0};
  DsStoreDevice unreadable = {&filter, dsBootFilteredRead, dsBootFilteredWrite, 0, (uint32_t)fake.data.size()};
  CHECK(dsIntegrationBegin(integration, unreadable));
  for (int i = 0; i < 1000 && integration.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.status, DS_INTEGRATION_SCANNING);
  CHECK(filter.blockedReads > 0);
  CHECK(!dsModeSelectorAvailable());
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
  filter.blockedEnd = 0;
  Device.serialMode = true;
  for (int i = 0; i < 1000; ++i) dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK_EQ(integration.status, DS_INTEGRATION_SCANNING);
  CHECK(!dsModeSelectorAvailable());
  Device.serialMode = false;
  for (int i = 0; i < 1000 && integration.status == DS_INTEGRATION_SCANNING; ++i)
    dsIntegrationService(integration, micros(), 512, true, true);
  CHECK_EQ(integration.status, DS_INTEGRATION_READY);
  CHECK(dsModeOwnerRemove(integration.owner));
}

TEST(ds_storage_startup_does_not_initialize_without_explicit_blank_policy) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsStorageBootTask boot;
  DsBlankInitTask blank;
  DsBlankFinishTask finish;
  DsSongSettingsImage image;
  DsSongSettingsScratch scratch;
  dsSongSettingsImageInit(image);
  DsStorageStartupTask startup;
  dsStorageStartupInit(startup);
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, false));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_EMPTY);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsGeneratorSong song = {};
  song.chordAlgorithm = song.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &song;
  engine.generator = &generator;
  engine.runtime.lattice.enabled = true;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_FAILED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
  engine.runtime.lattice.enabled = false;
  generator.bound = false;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_FAILED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  engine.generator = NULL;
  image.valid = true;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_FAILED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK(!image.valid);
  engine.generator = &generator;
  generator.bound = true;
  engine.chord.lengths[0] = 0;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_FAILED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK(!image.valid);
  engine.chord.lengths[0] = 16;
  engine.lfos[0].wave = 255;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_FAILED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK(!image.valid);
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
  DsStorageLayout layout;
  CHECK(dsStorageLayoutInit(layout, device));
  DsSnapshot event;
  CHECK(dsSnapshotInit(event, layout.events));
  dsBootTestScan(event);
  std::vector<byte> contents(1, 7);
  CHECK(dsEventStoreTestSave(event, contents));
  std::vector<byte> before = fake.data;
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_INCOMPLETE);
  CHECK(fake.data == before);
}

TEST(ds_storage_startup_publishes_blank_song_then_verifies_fresh_root) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsGeneratorSong song = {};
  song.chordAlgorithm = song.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &song;
  engine.generator = &generator;
  DsStorageBootTask boot;
  DsBlankInitTask blank;
  DsBlankFinishTask finish;
  DsSongSettingsImage image;
  DsSongSettingsScratch scratch;
  dsSongSettingsImageInit(image);
  DsStorageStartupTask startup;
  dsStorageStartupInit(startup);
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  bool rescan = false;
  for (int i = 0; i < 120000 && startup.status >= DS_STARTUP_SCANNING && startup.status <= DS_STARTUP_RESCANNING; ++i) {
    dsStorageStartupService(startup);
    if (startup.status == DS_STARTUP_RESCANNING) rescan = true;
  }
  CHECK(rescan);
  CHECK_EQ(startup.status, DS_STARTUP_READY);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_READY);
  CHECK_EQ(boot.recovery.status, DS_ROOT_RECOVERY_DONE);
  CHECK(boot.stores[4].found);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(boot.stores[i].pins, 0);
  CHECK(!image.inUse);
}

TEST(ds_storage_startup_cancels_scanning_and_blank_preparation) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsGeneratorSong song = {};
  song.chordAlgorithm = song.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &song;
  engine.generator = &generator;
  DsStorageBootTask boot;
  DsBlankInitTask blank;
  DsBlankFinishTask finish;
  DsSongSettingsImage image;
  DsSongSettingsScratch scratch;
  dsSongSettingsImageInit(image);
  DsStorageStartupTask startup;
  dsStorageStartupInit(startup);
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  CHECK(dsStorageStartupCancel(startup));
  CHECK_EQ(startup.status, DS_STARTUP_CANCELLED);
  CHECK(!dsStorageStartupCancel(startup));
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, engine, image, scratch, device, true));
  for (int i = 0; i < 100 && startup.status == DS_STARTUP_SCANNING; ++i) dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_PREPARING);
  CHECK(dsStorageStartupCancel(startup));
  CHECK_EQ(dsStorageStartupService(startup), DS_STARTUP_CANCELLED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_INCOMPLETE);
  for (byte value : fake.data) if (value != 0xff) { CHECK(false); break; }
}

TEST(ds_workspace_blank_bootstrap_loads_before_exposing_surface) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  DsMode mode;
  DsWorkspaceTransfer transfer;
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  DsMappedEventPhase phase = {};
  DsChordSnapshotReader chords = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  boot.status = DS_STORAGE_BOOT_INCOMPLETE;
  bool invalidAccepted = dsWorkspacePrepareBlankCandidate(transfer, mode, boot, phase, chords,
                                                             micros(), 120, divisions, swings, 1, 4096, 32);
  CHECK(!invalidAccepted);
  if (invalidAccepted) return;
  boot.status = DS_STORAGE_BOOT_EMPTY;
  CHECK(dsWorkspacePrepareBlankCandidate(transfer, mode, boot, phase, chords,
                                         micros(), 120, divisions, swings, 1, 4096, 32));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(!dsSurfaceActive());
  CHECK(!workspace.engine.chordLookup);
  DsBlankInitTask blank;
  DsBlankFinishTask finish;
  DsSongSettingsImage image;
  DsSongSettingsScratch scratch;
  dsSongSettingsImageInit(image);
  DsStorageStartupTask startup;
  dsStorageStartupInit(startup);
  CHECK(dsStorageStartupBegin(startup, boot, blank, finish, workspace.engine, image, scratch, device, true));
  for (int i = 0; i < 120000 && startup.status >= DS_STARTUP_SCANNING && startup.status <= DS_STARTUP_RESCANNING; ++i)
    dsStorageStartupService(startup);
  CHECK_EQ(startup.status, DS_STARTUP_READY);
  CHECK(!dsSurfaceActive());
  boot.recovery.status = DS_ROOT_RECOVERY_IDLE;
  invalidAccepted = dsWorkspaceBindFreshBoot(transfer, mode, boot, phase, chords);
  CHECK(!invalidAccepted);
  if (invalidAccepted) return;
  boot.recovery.status = DS_ROOT_RECOVERY_DONE;
  CHECK(dsWorkspaceBindFreshBoot(transfer, mode, boot, phase, chords));
  DsBootLoadTask load;
  dsBootLoadInit(load);
  dsSongSettingsImageInit(image);
  CHECK(dsBootLoadBegin(load, boot, workspace.engine, image, scratch, true));
  for (int i = 0; i < 100000 && load.status >= DS_BOOT_LOAD_INSPECT && load.status <= DS_BOOT_LOAD_APPLY; ++i)
    dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_DONE);
  chords.snapshot = NULL;
  invalidAccepted = dsWorkspaceActivateBootSong(transfer, mode, load, phase, chords, 4);
  CHECK(!invalidAccepted);
  if (invalidAccepted) return;
  CHECK(!dsSurfaceActive());
  chords.snapshot = &boot.stores[1];
  workspace.engine.chordLookup = NULL;
  invalidAccepted = dsWorkspaceActivateBootSong(transfer, mode, load, phase, chords, 4);
  CHECK(!invalidAccepted);
  if (invalidAccepted) return;
  CHECK(!dsSurfaceActive());
  workspace.engine.chordLookup = dsChordSnapshotLookup;
  CHECK(dsWorkspaceActivateBootSong(transfer, mode, load, phase, chords, 4));
  CHECK(dsSurfaceActive());
  CHECK(dsModeRequestExit(mode));
  for (int i = 0; i < 20 && mode.phase == DS_MODE_LEAVING; ++i) {
    dsModeServiceExit(mode, 2048);
    linn::drainMidi();
  }
  CHECK_EQ(mode.phase, DS_MODE_RESTORE_READY);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
}

TEST(ds_mode_owner_initializes_blank_store_and_restores_on_cancel) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  DsMode mode;
  dsModeInit(mode);
  DsWorkspaceTransfer transfer;
  CHECK(dsWorkspaceTransferInit(transfer));
  DsModeOwner owner;
  dsModeOwnerInit(owner);
  DsOwnerTaskWorkspace tasks = {};
  DsOwnerImageWorkspace images = {};
  DsOwnerFreshWorkspace fresh = {};
  DsSongSettingsScratch scratch;
  DsMappedEventPhase phase = {};
  DsChordSnapshotReader chords = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsModeOwnerInstall(owner, mode, transfer, boot, tasks, images, scratch, phase, chords,
                           120, divisions, swings, 1, 4096, 32, 4));
  CHECK(!dsModeSelectorAvailable());
  boot.panelScratchOwner = &owner;
  CHECK(!dsModeOwnerConfigureFresh(owner, fresh));
  boot.panelScratchOwner = NULL;
  CHECK(dsModeOwnerConfigureFresh(owner, fresh));
  CHECK(!dsModeOwnerConfigureFresh(owner, fresh));
  CHECK(dsModeOwnerConfigureArenaEventEditor(owner));
  CHECK(dsModeOwnerConfigureArenaDeferredScratch(owner));
  CHECK(dsModeSelectorAvailable());
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200 && owner.status != DS_OWNER_BOOTSTRAPPING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_BOOTSTRAPPING);
  CHECK(!dsSurfaceActive());
  CHECK(dsModeOwnerRequestExit(owner));
  bool rescanned = false;
  for (int i = 0; i < 200 && owner.status != DS_OWNER_IDLE; ++i) {
    dsModeOwnerService(owner, micros(), 512, true, true);
    if (owner.status == DS_OWNER_RESCANNING) rescanned = true;
  }
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  if (owner.status != DS_OWNER_IDLE) return;
  CHECK(rescanned);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(!dsSurfaceActive());
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  CHECK(!dsModeSelectorAvailable());
  CHECK(dsModeOwnerConfigureFresh(owner, fresh));
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 200000 && owner.status != DS_OWNER_ACTIVE && owner.status != DS_OWNER_FAILED; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  if (owner.status != DS_OWNER_ACTIVE) return;
  CHECK(owner.fresh == NULL);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsSurfaceActive());
  CHECK(dsWorkspaceArena.dreamsequence.engine.chordLookup == dsChordSnapshotLookup);
  CHECK(mode.mappedEventGrid != NULL);
  CHECK(mode.deferredPanel != NULL);
  CHECK(dsModeOwnerRequestExit(owner));
  for (int i = 0; i < 200000 && owner.status != DS_OWNER_IDLE && owner.status != DS_OWNER_FAILED; ++i) {
    dsModeOwnerService(owner, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(!dsSurfaceActive());
  CHECK(dsModeOwnerRemove(owner));
}

TEST(ds_mode_owner_cancelled_partial_initialization_rescans_without_reformatting) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  DsMode mode;
  dsModeInit(mode);
  DsWorkspaceTransfer transfer;
  CHECK(dsWorkspaceTransferInit(transfer));
  DsModeOwner owner;
  dsModeOwnerInit(owner);
  DsOwnerTaskWorkspace tasks = {};
  DsOwnerImageWorkspace images = {};
  DsOwnerFreshWorkspace fresh = {};
  DsSongSettingsScratch scratch;
  DsMappedEventPhase phase = {};
  DsChordSnapshotReader chords = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsModeOwnerInstall(owner, mode, transfer, boot, tasks, images, scratch, phase, chords,
                           120, divisions, swings, 1, 4096, 32, 4));
  CHECK(dsModeOwnerConfigureFresh(owner, fresh));
  CHECK(dsModeSelectorRequest());
  for (int i = 0; i < 100000 && !(owner.status == DS_OWNER_BOOTSTRAPPING && fresh.blank.status == DS_BLANK_CHORDS); ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_BOOTSTRAPPING);
  CHECK_EQ(fresh.blank.status, DS_BLANK_CHORDS);
  if (owner.status != DS_OWNER_BOOTSTRAPPING || fresh.blank.status != DS_BLANK_CHORDS) return;
  std::vector<byte> before = fake.data;
  CHECK(dsModeOwnerRequestExit(owner));
  bool rescanned = false;
  for (int i = 0; i < 30000 && owner.status != DS_OWNER_IDLE && owner.status != DS_OWNER_FAILED; ++i) {
    dsModeOwnerService(owner, micros(), 512, true, true);
    if (owner.status == DS_OWNER_RESCANNING) rescanned = true;
  }
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  CHECK(rescanned);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(!dsSurfaceActive());
  CHECK(!dsModeSelectorAvailable());
  CHECK(!dsModeOwnerConfigureFresh(owner, fresh));
  CHECK(fake.data == before);
  CHECK(dsModeOwnerRemove(owner));
}

TEST(ds_storage_boot_distinguishes_empty_from_uncommitted_data) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  CHECK_EQ(dsStorageBootService(boot), DS_STORAGE_BOOT_SCANNING);
  fake.blocked = true;
  CHECK_EQ(dsStorageBootService(boot), DS_STORAGE_BOOT_SCANNING);
  fake.blocked = false;
  for (byte i = 0; i < 40 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  DsStorageLayout layout;
  CHECK(dsStorageLayoutInit(layout, device));
  DsSnapshot event;
  CHECK(dsSnapshotInit(event, layout.events));
  dsBootTestScan(event);
  std::vector<byte> data(1, 7);
  CHECK(dsEventStoreTestSave(event, data));
  DsStorageBootTask incomplete;
  CHECK(dsStorageBootInit(incomplete, device));
  CHECK(dsStorageBootBegin(incomplete));
  for (byte i = 0; i < 40 && incomplete.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(incomplete);
  CHECK_EQ(incomplete.status, DS_STORAGE_BOOT_INCOMPLETE);
}

TEST(ds_storage_boot_selects_one_complete_root_before_ready) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageLayout layout;
  CHECK(dsStorageLayoutInit(layout, device));
  DsStoreDevice* regions[] = {&layout.events, &layout.chords, &layout.manifest, &layout.staging, &layout.root};
  DsSnapshot stores[5];
  for (byte i = 0; i < 5; ++i) {
    CHECK(dsSnapshotInit(stores[i], *regions[i]));
    dsBootTestScan(stores[i]);
    if (i < 4) {
      std::vector<byte> data(1, i + 1);
      CHECK(dsEventStoreTestSave(stores[i], data));
    }
  }
  DsSnapshot* pointers[] = {&stores[0], &stores[1], &stores[2], &stores[3]};
  DsRootPublishTask publish;
  dsRootPublishInit(publish);
  CHECK(dsRootPublishBegin(publish, stores[4], pointers));
  for (byte i = 0; i < 30 && publish.active; ++i) dsRootPublishService(publish);
  CHECK_EQ(publish.stream.status, DS_STREAM_DONE);
  for (byte i = 0; i < 4; ++i) {
    std::vector<byte> data(1, i + 11);
    CHECK(dsEventStoreTestSave(stores[i], data));
  }
  // The newer event bank is not named by the root and cannot be read.
  DsBootFilteredDevice filter = {&fake, layout.events.base + layout.events.size / 2,
    layout.events.base + layout.events.size, 0};
  DsStoreDevice bootDevice = {&filter, dsBootFilteredRead, dsBootFilteredWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, bootDevice));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 120 && (boot.status == DS_STORAGE_BOOT_SCANNING || boot.status == DS_STORAGE_BOOT_RECOVERING); ++i)
    dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_READY);
  CHECK_EQ(filter.blockedReads, 0u);
  for (byte i = 0; i < 4; ++i) {
    byte value = 0;
    CHECK_EQ(boot.stores[i].latestGeneration, 0u);
    CHECK_EQ(boot.stores[i].protectedBank, boot.stores[i].latestBank);
    CHECK(dsSnapshotRead(boot.stores[i], 0, &value, 1));
    CHECK_EQ(value, i + 1);
  }
  fake.data[layout.events.base + 24] ^= 1;
  DsStorageBootTask damaged;
  CHECK(dsStorageBootInit(damaged, bootDevice));
  CHECK(dsStorageBootBegin(damaged));
  for (int i = 0; i < 120 && (damaged.status == DS_STORAGE_BOOT_SCANNING ||
       damaged.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(damaged);
  CHECK_EQ(damaged.status, DS_STORAGE_BOOT_FAILED);
}

TEST(ds_blank_init_prepares_empty_banks_without_publishing_a_root) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  byte arranger[64] = {1, 0, 3};
  DsBlankInitTask init, other;
  dsBlankInitInit(init);
  dsBlankInitInit(other);
  arranger[0] = 5;
  CHECK(!dsBlankInitBegin(init, boot, arranger));
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  arranger[0] = 1;
  CHECK(dsBlankInitBegin(init, boot, arranger));
  arranger[0] = 4;
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(!dsBlankInitBegin(other, boot, arranger));
  for (int i = 0; i < 40000 && init.status == DS_BLANK_EVENTS; ++i) dsBlankInitService(init);
  CHECK_EQ(init.status, DS_BLANK_CHORDS);
  DsStorageBootTask interrupted;
  CHECK(dsStorageBootInit(interrupted, device));
  CHECK(dsStorageBootBegin(interrupted));
  for (int i = 0; i < 100000 && interrupted.status == DS_STORAGE_BOOT_SCANNING; ++i)
    dsStorageBootService(interrupted);
  CHECK_EQ(interrupted.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(!dsBlankInitBegin(other, interrupted, arranger));
  for (int i = 0; i < 40000 && init.status >= DS_BLANK_CHORDS && init.status <= DS_BLANK_MANIFEST; ++i)
    dsBlankInitService(init);
  CHECK_EQ(init.status, DS_BLANK_DONE);
  CHECK_EQ(boot.stores[2].status, DS_SNAPSHOT_READY);
  byte manifestBytes[DS_MAPPED_MANIFEST_BYTES];
  for (uint16_t offset = 0; offset < sizeof(manifestBytes); offset += 64) {
    uint16_t count = sizeof(manifestBytes) - offset < 64 ? sizeof(manifestBytes) - offset : 64;
    CHECK(dsSnapshotRead(boot.stores[2], offset, manifestBytes + offset, count));
  }
  DsMappedManifest manifest;
  CHECK(dsMappedManifestDecode(manifest, manifestBytes, sizeof(manifestBytes), boot.stores[0]));
  CHECK_EQ(manifest.arranger[0], 1);
  CHECK_EQ(manifest.arranger[2], 3);
  for (byte i = 0; i < 64; ++i) CHECK_EQ(manifest.map.segment[i], i);
  CHECK_EQ(boot.stores[3].status, DS_SNAPSHOT_EMPTY);
  CHECK_EQ(boot.stores[4].status, DS_SNAPSHOT_EMPTY);
  byte zero[64] = {}, actual[64];
  for (byte i = 0; i < 2; ++i) {
    uint32_t length = i ? DS_CHORD_STORE_BYTES : DS_EVENT_STORE_BYTES;
    CHECK_EQ(boot.stores[i].latestLength, length);
    for (uint32_t offset = 0; offset < length; offset += sizeof(actual)) {
      uint16_t count = length - offset < sizeof(actual) ? length - offset : sizeof(actual);
      CHECK(dsSnapshotRead(boot.stores[i], offset, actual, count));
      CHECK(!memcmp(actual, zero, count));
    }
  }
}

TEST(ds_blank_init_cancellation_does_not_reauthorize_initialization) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff), false};
  DsStoreDevice device = {&fake, dsEventStoreTestRead, dsEventStoreTestWrite, 0, (uint32_t)fake.data.size()};
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  byte arranger[64] = {1};
  DsBlankInitTask init;
  dsBlankInitInit(init);
  CHECK(dsBlankInitBegin(init, boot, arranger));
  CHECK_EQ(dsBlankInitService(init), DS_BLANK_EVENTS);
  CHECK_EQ(dsBlankInitService(init), DS_BLANK_EVENTS);
  CHECK(dsBlankInitCancel(init));
  for (int i = 0; i < 10 && init.status == DS_BLANK_EVENTS; ++i) dsBlankInitService(init);
  CHECK_EQ(init.status, DS_BLANK_CANCELLED);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(!dsBlankInitBegin(init, boot, arranger));
  CHECK_EQ(boot.stores[0].status, DS_SNAPSHOT_EMPTY);
}

static void dsScratchCheckpointDrainMidi() {
  for (int i = 0; i < 5000 && !midiQueueIsEmpty(); ++i) { host::advanceMicros(100); handlePendingMidi(micros()); }
  CHECK(midiQueueIsEmpty()); host::advanceMicros(1000);
}

TEST(ds_blank_finish_stages_and_recovers_a_default_song) {
  linn::reset();
  DsEventStoreTestDevice fake = {std::vector<byte>(DS_TEST_SNAPSHOT_STORE_BYTES, 0xff)};
  DsStoreDevice device = dsEventStoreTestBacking(fake);
  DsStorageBootTask boot;
  CHECK(dsStorageBootInit(boot, device));
  CHECK(dsStorageBootBegin(boot));
  for (int i = 0; i < 100 && boot.status == DS_STORAGE_BOOT_SCANNING; ++i) dsStorageBootService(boot);
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_EMPTY);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank virtualBank;
  CHECK(dsVirtualCvBankInit(virtualBank, 0));
  CHECK(dsEngineAttachVirtualCv(engine, virtualBank));
  DsGeneratorSong generatorSong = {};
  generatorSong.chordAlgorithm = 1;
  generatorSong.sequenceAlgorithm = 1;
  DsGeneratorEvent generator = {};
  generator.bound = true;
  generator.song = &generatorSong;
  engine.generator = &generator;
  DsBlankInitTask blank;
  dsBlankInitInit(blank);
  CHECK(dsBlankInitBegin(blank, boot, engine.arranger.raw));
  for (int i = 0; i < 50000 && blank.status >= DS_BLANK_EVENTS && blank.status <= DS_BLANK_MANIFEST; ++i)
    dsBlankInitService(blank);
  CHECK_EQ(blank.status, DS_BLANK_DONE);
  DsSongSettingsImage image;
  dsSongSettingsImageInit(image);
  DsSongSettingsScratch scratch;
  DsBlankFinishTask finish;
  dsBlankFinishInit(finish);
  engine.arranger.raw[0] = 2;
  CHECK(!dsBlankFinishBegin(finish, blank, engine, image, scratch));
  engine.arranger.raw[0] = 1;
  engine.runtime.lattice.enabled = true;
  CHECK(!dsBlankFinishBegin(finish, blank, engine, image, scratch));
  engine.runtime.lattice.enabled = false;
  generator.bound = false;
  CHECK(!dsBlankFinishBegin(finish, blank, engine, image, scratch));
  CHECK_EQ(finish.status, DS_BLANK_FINISH_FAILED);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(boot.stores[i].pins, 0);
  CHECK(!image.inUse);
  generator.bound = true;
  CHECK(dsBlankFinishBegin(finish, blank, engine, image, scratch));
  CHECK_EQ(dsBlankFinishService(finish), DS_BLANK_FINISH_SAVING);
  CHECK(dsBlankFinishCancel(finish));
  for (int i = 0; i < 10 && finish.status == DS_BLANK_FINISH_SAVING; ++i) dsBlankFinishService(finish);
  CHECK_EQ(finish.status, DS_BLANK_FINISH_CANCELLED);
  CHECK_EQ(boot.stores[3].status, DS_SNAPSHOT_EMPTY);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(boot.stores[i].pins, 0);
  CHECK(!image.inUse);
  linn::drainMidi();
  CHECK(dsBlankFinishBegin(finish, blank, engine, image, scratch));
  for (int i = 0; i < 100000 && finish.status == DS_BLANK_FINISH_SAVING; ++i) dsBlankFinishService(finish);
  CHECK_EQ(finish.status, DS_BLANK_FINISH_ROOT);
  CHECK_EQ(boot.stores[4].status, DS_SNAPSHOT_EMPTY);
  DsBlankFinishTask rejected = finish;
  engine.runtime.lattice.enabled = true;
  DsBlankFinishStatus rejectedStatus = dsBlankFinishService(rejected);
  CHECK_EQ(rejectedStatus, DS_BLANK_FINISH_FAILED);
  if (rejectedStatus != DS_BLANK_FINISH_FAILED) return;
  CHECK_EQ(boot.stores[4].status, DS_SNAPSHOT_EMPTY);
  engine.runtime.lattice.enabled = false;
  memset(&finish.job, 0xff, sizeof(finish.job));
  CHECK_EQ(dsBlankFinishService(finish), DS_BLANK_FINISH_ROOT);
  for (int i = 0; i < 30 && finish.job.root.stream.status != DS_STREAM_PUBLISHING; ++i) dsBlankFinishService(finish);
  CHECK_EQ(finish.job.root.stream.status, DS_STREAM_PUBLISHING);
  fake.ambiguousCommit = true;
  CHECK_EQ(dsBlankFinishService(finish), DS_BLANK_FINISH_ROOT);
  CHECK(finish.job.root.stream.commitAttempted);
  CHECK(!dsBlankFinishCancel(finish));
  for (int i = 0; i < 30 && finish.status == DS_BLANK_FINISH_ROOT; ++i) dsBlankFinishService(finish);
  CHECK_EQ(finish.status, DS_BLANK_FINISH_DONE);
  if (finish.status != DS_BLANK_FINISH_DONE) return;
  CHECK_EQ(boot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(midiOutQueue.empty());
  for (byte i = 0; i < 5; ++i) CHECK_EQ(boot.stores[i].pins, 0);
  DsStorageBootTask reboot;
  CHECK(dsStorageBootInit(reboot, device));
  CHECK(dsStorageBootBegin(reboot));
  for (int i = 0; i < 100000 && (reboot.status == DS_STORAGE_BOOT_SCANNING ||
       reboot.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(reboot);
  CHECK_EQ(reboot.status, DS_STORAGE_BOOT_READY);
  if (reboot.status != DS_STORAGE_BOOT_READY) return;
  DsSnapshotSliceLease lease;
  dsSnapshotSliceLeaseInit(lease);
  CHECK(dsSnapshotSliceLeaseBegin(lease, reboot.stores[3], 0, DS_SONG_SOURCE_BYTES));
  DsSongInspectTask inspection;
  dsSongInspectInit(inspection);
  dsSongSettingsImageInit(image);
  CHECK(dsSongInspectBegin(inspection, lease, engine, image, scratch));
  for (int i = 0; i < 100000 && dsSongInspectActive(inspection.status); ++i) dsSongInspectService(inspection);
  CHECK_EQ(inspection.status, DS_INSPECT_DONE);
  CHECK(dsPatternBankDecode(scratch.pattern, image.pattern, sizeof(image.pattern)));
  CHECK(!memcmp(scratch.pattern.arranger, engine.arranger.raw, 64));
  CHECK(dsSnapshotSliceLeaseRelease(lease));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TEMPO, false, 130.5), DS_PARAM_READY);
  DsBootLoadTask load;
  dsBootLoadInit(load);
  CHECK(!dsBootLoadBegin(load, reboot, engine, image, scratch, false));
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  CHECK(dsBootLoadCancel(load));
  CHECK_EQ(load.status, DS_BOOT_LOAD_CANCELLED);
  CHECK(!image.inUse);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  CHECK_EQ(dsBootLoadService(load), DS_BOOT_LOAD_INSPECT);
  ++reboot.stores[2].latestGeneration;
  CHECK_EQ(dsBootLoadService(load), DS_BOOT_LOAD_FAILED);
  --reboot.stores[2].latestGeneration;
  CHECK(!image.inUse);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  reboot.stores[1].latestCrc ^= 1;
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  for (int i = 0; i < 100000 && load.status == DS_BOOT_LOAD_INSPECT; ++i) dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_FAILED);
  reboot.stores[1].latestCrc ^= 1;
  CHECK_EQ(engine.harmony.tonic, 2);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  for (int i = 0; i < 100000 && load.status < DS_BOOT_LOAD_EVENTS; ++i) dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_EVENTS);
  fake.blocked = true;
  uint32_t before = load.cursor;
  CHECK_EQ(dsBootLoadService(load), DS_BOOT_LOAD_EVENTS);
  CHECK_EQ(load.cursor, before);
  fake.blocked = false;
  load.inspection.eventCrc ^= 1;
  for (int i = 0; i < 100000 && load.status == DS_BOOT_LOAD_EVENTS; ++i) dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_FAILED);
  CHECK_EQ(engine.harmony.tonic, 2);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  linn::drainMidi();
  for (int i = 0; i < 100000 && load.status >= DS_BOOT_LOAD_INSPECT && load.status <= DS_BOOT_LOAD_APPLY; ++i)
    dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_DONE);
  if (load.status != DS_BOOT_LOAD_DONE) return;
  CHECK_EQ(engine.harmony.tonic, 0);
  CHECK_EQ(engine.runtime.clock.tempo, 120.0);
  CHECK(midiOutQueue.empty());
  CHECK(!memcmp(load.manifest.arranger, engine.arranger.raw, 64));
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  DsMode mode;
  DsWorkspaceTransfer transfer;
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  DsMappedEventPhase playbackPhase = {};
  DsChordSnapshotReader chordReader = {};
  const uint16_t divisions[] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
  const byte swings[] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};
  CHECK(dsWorkspacePrepareBootCandidate(transfer, mode, reboot, playbackPhase, chordReader,
                                        micros(), 120, divisions, swings, 12345, 4096, 32));
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  CHECK(workspace.engine.virtualNotes == &workspace.virtualNotes);
  CHECK(workspace.engine.chordLookup == dsChordSnapshotLookup);
  DsSongSettingsImage workspaceImage;
  dsSongSettingsImageInit(workspaceImage);
  DsSongSettingsScratch workspaceScratch;
  DsBootLoadTask workspaceLoad;
  dsBootLoadInit(workspaceLoad);
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK(dsBootLoadBegin(workspaceLoad, reboot, workspace.engine, workspaceImage, workspaceScratch, true));
  for (int i = 0; i < 100000 && workspaceLoad.status >= DS_BOOT_LOAD_INSPECT &&
       workspaceLoad.status <= DS_BOOT_LOAD_APPLY; ++i) dsBootLoadService(workspaceLoad);
  CHECK_EQ(workspaceLoad.status, DS_BOOT_LOAD_DONE);
  ++reboot.stores[1].latestGeneration;
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  CHECK(!playbackPhase.metadata);
  --reboot.stores[1].latestGeneration;
  reboot.stores[4].latestCrc ^= 1;
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  CHECK(!playbackPhase.metadata);
  reboot.stores[4].latestCrc ^= 1;
  byte mapFirst = workspaceLoad.manifest.map.segment[0];
  workspaceLoad.manifest.map.segment[0] = workspaceLoad.manifest.map.segment[1];
  workspaceLoad.manifest.map.segment[1] = mapFirst;
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  CHECK(!playbackPhase.metadata);
  workspaceLoad.manifest.map.segment[1] = workspaceLoad.manifest.map.segment[0];
  workspaceLoad.manifest.map.segment[0] = mapFirst;
  linn::drainMidi();
  host::clearSerialOutput();
  CHECK(dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK(dsSurfaceActive());
  if (!dsSurfaceActive()) return;
  CHECK(workspace.asyncEngine.eventOps.lease == dsMappedEventPhaseLease);
  CHECK(workspace.asyncEngine.eventOps.context == &playbackPhase);
  CHECK(midiOutQueue.empty());
  linn::press(3, 7, 2000, 2000, 600);
  CHECK_EQ(workspace.engine.chord.steps[0][0], 3);
  linn::release(3, 7);
  CHECK_EQ(workspace.engine.chord.steps[0][0], 3);
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 200; ++i) {
    host::advanceMicros(10000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  linn::drainMidi();
  bool noteOn = false;
  for (byte b : host::serialOutput()) if ((b & 0xf0) == 0x90) noteOn = true;
  CHECK(noteOn);
  CHECK(dsModeRequestExit(mode));
  for (int i = 0; i < 20 && mode.phase == DS_MODE_LEAVING; ++i) {
    dsModeServiceExit(mode, 2048);
    linn::drainMidi();
  }
  CHECK_EQ(mode.phase, DS_MODE_RESTORE_READY);
  CHECK(!playbackPhase.owner);
  CHECK(!playbackPhase.reader.backing.snapshot);
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  memset(&playbackPhase, 0, sizeof(playbackPhase));
  memset(&chordReader, 0, sizeof(chordReader));
  dsTransferPrepare(mode, transfer);
  CHECK(dsWorkspaceBeginTakeover(transfer, mode, true));
  while (transfer.phase == DS_TRANSFER_INITIALIZING) CHECK(dsWorkspaceServiceTakeover(transfer, 512));
  CHECK(dsWorkspacePrepareBootCandidate(transfer, mode, reboot, playbackPhase, chordReader,
                                        micros(), 120, divisions, swings, 12345, 4096, 32));
  dsBootLoadInit(workspaceLoad);
  dsSongSettingsImageInit(workspaceImage);
  CHECK(dsBootLoadBegin(workspaceLoad, reboot, workspace.engine, workspaceImage, workspaceScratch, true));
  for (int i = 0; i < 100000 && workspaceLoad.status >= DS_BOOT_LOAD_INSPECT &&
       workspaceLoad.status <= DS_BOOT_LOAD_APPLY; ++i) dsBootLoadService(workspaceLoad);
  CHECK_EQ(workspaceLoad.status, DS_BOOT_LOAD_DONE);
  displayMode = displayGlobal;
  CHECK(!dsWorkspaceActivateBootSong(transfer, mode, workspaceLoad, playbackPhase, chordReader, 4));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK(!dsSurfaceActive());
  displayMode = displayNormal;
  for (int i = 0; i < 20 && mode.phase == DS_MODE_LEAVING; ++i) {
    dsModeServiceExit(mode, 2048);
    linn::drainMidi();
  }
  CHECK_EQ(mode.phase, DS_MODE_RESTORE_READY);
  if (mode.phase != DS_MODE_RESTORE_READY) return;
  CHECK(dsWorkspaceBeginRestore(transfer, mode, true, true));
  while (transfer.phase == DS_TRANSFER_RESTORING) CHECK(dsWorkspaceServiceRestore(transfer, 512));
  CHECK(dsWorkspaceFinishExit(transfer, mode));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  memset(&playbackPhase, 0, sizeof(playbackPhase));
  memset(&chordReader, 0, sizeof(chordReader));
  CHECK(dsWorkspaceTransferInit(transfer));
  dsBootLoadInit(workspaceLoad);
  dsSongSettingsImageInit(workspaceImage);
  DsModeOwner owner;
  DsOwnerImageWorkspace ownerImages = {};
  DsOwnerTaskWorkspace ownerTasks = {};
  dsModeOwnerInit(owner);
  CHECK(dsModeOwnerInstall(owner, mode, transfer, reboot, ownerTasks, ownerImages, workspaceScratch,
                           playbackPhase, chordReader, 120, divisions, swings, 12345, 4096, 32, 4));
  uint32_t panelRegionSize = reboot.layout.panelScratch.size;
  reboot.layout.panelScratch.size = 0;
  CHECK(!dsModeOwnerConfigureArenaDeferredScratch(owner));
  reboot.layout.panelScratch.size = panelRegionSize;
  reboot.liveReserved = true;
  CHECK(!dsModeOwnerConfigureArenaDeferredScratch(owner));
  reboot.liveReserved = false;
  CHECK(dsModeOwnerConfigureArenaDeferredScratch(owner));
  CHECK(!dsModeOwnerConfigureArenaDeferredScratch(owner));
  CHECK(dsModeOwnerConfigureArenaEventEditor(owner));
  CHECK(!dsModeOwnerConfigureArenaEventEditor(owner));
  linn::press(4, 4, 2000, 2000, 600);
  linn::drainMidi();
  setDisplayMode(displayPerSplit);
  paintPerSplitDisplay(LEFT);
  CHECK_EQ(getLedColor(14, 3, LED_LAYER_MAIN), COLOR_CYAN);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  CHECK_EQ(owner.status, DS_OWNER_REQUESTED);
  CHECK_EQ(displayMode, displayNormal);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, false, false), DS_OWNER_REQUESTED);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, false, true), DS_OWNER_CLEANUP);
  uint16_t cleanupCursor = mode.ordinaryCleanup.cursor;
  uint16_t sequencerCursor = mode.sequencerCleanup.cursor;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_CLEANUP);
  CHECK_EQ(mode.ordinaryCleanup.cursor, cleanupCursor);
  CHECK_EQ(mode.sequencerCleanup.cursor, sequencerCursor);
  if (mode.ordinaryCleanup.cursor != cleanupCursor || mode.sequencerCleanup.cursor != sequencerCursor) return;
  for (int i = 0; i < 100 && owner.status != DS_OWNER_WAIT_OUTPUT; ++i)
    dsModeOwnerService(owner, micros(), 512, false, true);
  CHECK_EQ(owner.status, DS_OWNER_WAIT_OUTPUT);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESERVED);
  CHECK(dsModeOwnerRequestExit(owner));
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, false, true), DS_OWNER_WAIT_OUTPUT);
  linn::drainMidi();
  host::advanceMicros(1000);
  byte previousMidiIo = Global.midiIO;
  Global.midiIO = 0;
  host::setSerialTransmitterBusy(true);
  CHECK_EQ(dsModeOwnerServiceDin(owner, micros(), 512, true), DS_OWNER_WAIT_OUTPUT);
  host::setSerialTransmitterBusy(false);
  CHECK_EQ(dsModeOwnerServiceDin(owner, micros(), 512, false), DS_OWNER_WAIT_OUTPUT);
  CHECK_EQ(dsModeOwnerServiceDin(owner, micros(), 512, true), DS_OWNER_IDLE);
  Global.midiIO = previousMidiIo;
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  linn::release(4, 4);
  setDisplayMode(displayPerSplit);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_TAKEOVER; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_TAKEOVER);
  uint16_t transferCursor = transfer.cursor;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_TAKEOVER);
  CHECK_EQ(transfer.cursor, transferCursor);
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_PREPARE; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_PREPARE);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_PREPARE);
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_LOADING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_LOADING);
  if (owner.status != DS_OWNER_LOADING) return;
  DsBootLoadStatus loadStatus = owner.load->status;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_LOADING);
  CHECK_EQ(owner.load->status, loadStatus);
  CHECK(dsModeOwnerRequestExit(owner));
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_IDLE; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  CHECK(reboot.panelScratchOwner == NULL);
  CHECK(owner.arenaPanelScratch);
  CHECK(!ownerImages.image.inUse);
  for (byte i = 0; i < 5; ++i) CHECK_EQ(reboot.stores[i].pins, 0);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  setDisplayMode(displayPerSplit);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  for (int i = 0; i < 100000 && owner.status != DS_OWNER_ACTIVE && owner.status != DS_OWNER_FAILED; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(dsSurfaceActive());
  bool retainedManifest = owner.phase->manifest == &owner.manifest && owner.manifest.arranger[0] == 1;
  CHECK(retainedManifest);
  if (!retainedManifest) return;
  CHECK(!dsModeOwnerRemove(owner));
  DsPanelScratch& ownerPanelScratch = dsWorkspaceArena.dreamsequence.panelScratch;
  DsPanelDeferredSession& ownerPanelSession = dsWorkspaceArena.dreamsequence.deferredPanel;
  CHECK(dsWorkspacePanelObject(mode, &ownerPanelScratch, sizeof(ownerPanelScratch)));
  CHECK(dsWorkspacePanelObject(mode, &ownerPanelSession, sizeof(ownerPanelSession)));
  CHECK(!dsWorkspacePanelObject(mode, &ownerPanelScratch, sizeof(ownerPanelScratch) - 1));
  CHECK(owner.panelSession == &ownerPanelSession);
  CHECK(owner.panelScratch == &ownerPanelScratch);
  CHECK(mode.deferredPanel == &ownerPanelSession);
  CHECK(reboot.panelScratchOwner == &owner);
  if (owner.panelSession != &ownerPanelSession || owner.panelScratch != &ownerPanelScratch ||
      mode.deferredPanel != &ownerPanelSession || reboot.panelScratchOwner != &owner) return;
  mode.panel->page = DS_PAGE_SONG;
  mode.panel->selection[DS_PAGE_SONG] = 0;
  int oldTonic = mode.engine->harmony.tonic;
  CHECK_EQ(dsPanelDeferredSessionBegin(ownerPanelSession, *mode.panel, *mode.engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(ownerPanelSession, *mode.panel, 1), DS_PANEL_APPLIED);
  CHECK_EQ(mode.engine->harmony.tonic, oldTonic);
  CHECK_EQ(ownerPanelScratch.count, 1);
  CHECK(dsPanelDeferredSessionCancel(ownerPanelSession));
  linn::press(3, 7, 2000, 2000, 600);
  linn::release(3, 7);
  CHECK_EQ(dsWorkspaceArena.dreamsequence.engine.chord.steps[0][0], 3);
  DsVirtualCvCcRoute route = mode.engine->virtualCv->ccRoutes[0];
  route.enabled = true;
  route.channel = 6;
  route.control = 77;
  CHECK(dsVirtualCvBankSetCcRoute(*mode.engine->virtualCv, 0, route));
  DsMappedShift& checkpointShift = dsWorkspaceArena.dreamsequence.mappedShift;
  DsMappedEventEdit& checkpointEdit = dsWorkspaceArena.dreamsequence.mappedEvent;
  DsMappedEventGrid& checkpointGrid = dsWorkspaceArena.dreamsequence.mappedEventGrid;
  CHECK(dsWorkspaceEventObject(mode, &checkpointShift, sizeof(checkpointShift)));
  CHECK(!dsWorkspaceEventObject(mode, &checkpointShift, sizeof(checkpointShift) - 1));
  DsMode otherMode = mode;
  CHECK(!dsWorkspaceEventObject(otherMode, &checkpointShift, sizeof(checkpointShift)));
  CHECK(!dsWorkspacePanelObject(otherMode, &ownerPanelScratch, sizeof(ownerPanelScratch)));
  CHECK(mode.mappedShift == &checkpointShift);
  CHECK(mode.mappedEvent == &checkpointEdit);
  CHECK(mode.mappedEventGrid == &checkpointGrid);
  if (mode.mappedShift != &checkpointShift || mode.mappedEvent != &checkpointEdit || mode.mappedEventGrid != &checkpointGrid) return;
  CHECK(dsEventViewBegin(mode, 1));
  CHECK(!dsModeFreezeForCheckpoint(mode));
  if (!dsSurfaceActive()) return;
  for (int i = 0; i < 10000 && checkpointGrid.status == DS_MAPPED_GRID_SCANNING; ++i)
    dsMappedEventGridService(checkpointGrid);
  CHECK_EQ(checkpointGrid.status, DS_MAPPED_GRID_READY);
  CHECK(dsMappedEventEditorOpen(checkpointGrid.editor, mode, 1, 1, 1));
  CHECK(!dsModeFreezeForCheckpoint(mode));
  if (!dsSurfaceActive()) return;
  for (int i = 0; i < 100 && checkpointGrid.editor.status == DS_MAPPED_EDITOR_LOADING; ++i)
    dsMappedEventEditorService(checkpointGrid.editor);
  CHECK_EQ(checkpointGrid.editor.status, DS_MAPPED_EDITOR_CLEAN);
  DsEventRecord checkpointDraft = {};
  CHECK(dsEventDraftDefault(*mode.engine, DS_TARGET_TONIC, true, checkpointDraft));
  CHECK(dsMappedEventEditorSet(checkpointGrid.editor, &checkpointDraft));
  CHECK_EQ(checkpointGrid.editor.status, DS_MAPPED_EDITOR_DIRTY);
  CHECK(!dsModeFreezeForSave(mode));
  if (!dsSurfaceActive()) return;
  checkpointGrid.copyRunning = true;
  CHECK(!dsModeFreezeForCheckpoint(mode));
  if (!dsSurfaceActive()) return;
  checkpointGrid.copyRunning = false;
  uint32_t checkpointGeneration = reboot.stores[4].latestGeneration;
  for (int checkpoint = 0; checkpoint < 2; ++checkpoint) {
    checkpointDraft.value = checkpoint + 1;
    CHECK(dsMappedEventEditorSet(checkpointGrid.editor, &checkpointDraft));
    CHECK_EQ(dsMappedEventEditorSave(checkpointGrid.editor), DS_PANEL_APPLIED);
    for (int i = 0; i < 100000 && checkpointGrid.editor.status == DS_MAPPED_EDITOR_SAVING; ++i) {
      host::advanceMicros(1000);
      dsModeServiceLiveShift(mode, micros());
    }
    CHECK_EQ(checkpointGrid.editor.status, DS_MAPPED_EDITOR_CLEAN);
    if (checkpointGrid.editor.status != DS_MAPPED_EDITOR_CLEAN) return;
    CHECK(reboot.stores[0].latestBank != reboot.stores[0].protectedBank);
    CHECK(dsModeStoragePending(mode));
    DsPanelResult unpublishedEdit = dsModeRequestMappedEventEdit(mode, 1, 1, 1, &checkpointDraft);
    CHECK_EQ(unpublishedEdit, DS_PANEL_BUSY);
    if (unpublishedEdit != DS_PANEL_BUSY) return;
    checkpointDraft.value = checkpoint + 2;
    CHECK(dsMappedEventEditorSet(checkpointGrid.editor, &checkpointDraft));
    if (!checkpoint) {
      CHECK(dsSurfaceRequestStart(micros()));
      for (int i = 0; i < 100 && dsSurfacePlayback != DS_SURFACE_PLAYING; ++i) {
        host::advanceMicros(10000);
        dsSurfaceRuntimeService(micros());
        linn::drainMidi();
      }
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
      if (dsSurfacePlayback != DS_SURFACE_PLAYING) return;
      checkpointGrid.copyRunning = true;
      dsModeOwnerService(owner, micros(), 512, true, true);
      CHECK(!owner.backgroundSaving);
      checkpointGrid.copyRunning = false;
      CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_ACTIVE);
      CHECK(!owner.backgroundSaving);
      for (int i = 0; i < 1000 && !owner.backgroundSaving; ++i) {
        dsModeOwnerService(owner, micros(), 512, true, true);
        if (!owner.backgroundSaving) {
          host::advanceMicros(1000);
          dsSurfaceRuntimeService(micros());
          handlePendingMidi(micros());
        }
      }
      CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
      CHECK(owner.backgroundSaving);
      CHECK(mode.storageFence == owner.save);
      if (!owner.backgroundSaving || mode.storageFence != owner.save) return;
      CHECK(!dsModeBeginStorageFence(mode, *owner.save));
      bool fencedExit = dsModeOwnerRequestExit(owner);
      CHECK(!fencedExit);
      if (fencedExit) return;
      DsBlankFinishTask wrongFence;
      dsBlankFinishInit(wrongFence);
      bool wrongFenceReleased = dsModeEndStorageFence(mode, wrongFence);
      CHECK(!wrongFenceReleased);
      if (wrongFenceReleased) return;
      DsStorageBootTask* fencedBoot = mode.storageBoot;
      mode.storageBoot = NULL;
      DsPanelResult fencedEdit = dsModeRequestMappedEventEdit(mode, 1, 1, 1, &checkpointDraft);
      CHECK_EQ(fencedEdit, DS_PANEL_BUSY);
      if (fencedEdit != DS_PANEL_BUSY) { mode.storageBoot = fencedBoot; return; }
      CHECK_EQ(dsModeRequestMappedSegmentCopy(mode, 1, 2), DS_PANEL_BUSY);
      CHECK_EQ(dsModeRequestArrangerShift(mode, 1, 1), DS_PANEL_BUSY);
      CHECK_EQ(dsModeRequestMappedArrangerPattern(mode, 1, 1), DS_PANEL_BUSY);
      checkpointGrid.copyReady = true;
      checkpointGrid.copyCount = 1;
      dsEventViewAfterService(mode);
      CHECK_EQ(checkpointGrid.copyCount, 1);
      mode.storageBoot = fencedBoot;
      if (checkpointGrid.copyCount != 1) return;
      checkpointGrid.copyReady = false;
      checkpointGrid.copyCount = 0;
      CHECK(!dsModeEndStorageFence(mode, *owner.save));
      CHECK(dsBlankFinishCancel(*owner.save));
      for (int i = 0; i < 100 && owner.backgroundSaving; ++i)
        dsModeOwnerService(owner, micros(), 512, true, true);
      CHECK(!owner.backgroundSaving);
      CHECK(owner.backgroundFailed);
      if (!owner.backgroundFailed) return;
      CHECK(mode.storageFence == owner.save);
      CHECK(!dsModeOwnerRequestExit(owner));
      CHECK(!dsModeOwnerRetryBackground(owner, false));
      bool prematureRecovery = dsModeOwnerPrepareBackgroundRecovery(owner, true);
      CHECK(!prematureRecovery);
      if (prematureRecovery) return;
      owner.save->liveRootAttempted = true;
      bool ambiguousRetry = dsModeOwnerRetryBackground(owner, true);
      CHECK(!ambiguousRetry);
      if (ambiguousRetry) return;
      owner.save->liveRootAttempted = false;
      CHECK(dsModeOwnerRetryBackground(owner, true));
      for (int i = 0; i < 100000 && owner.backgroundSaving; ++i) {
        dsModeOwnerService(owner, micros(), 512, true, true);
        if (!(i % 16)) {
          host::advanceMicros(1000);
          dsSurfaceRuntimeService(micros());
          handlePendingMidi(micros());
        }
        if (dsSurfacePlayback == DS_SURFACE_FAULT) break;
      }
      CHECK_EQ(owner.save->status, DS_BLANK_FINISH_DONE);
      CHECK(!owner.backgroundFailed);
      if (owner.save->status != DS_BLANK_FINISH_DONE) return;
      CHECK(!owner.backgroundSaving);
      CHECK(mode.storageFence == NULL);
      if (mode.storageFence) return;
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
      CHECK(dsSurfaceRequestStop());
      for (int i = 0; i < 200 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
        host::advanceMicros(10000);
        dsSurfaceRuntimeService(micros());
        linn::drainMidi();
      }
    }
    else {
      DsSurfaceOrderedOwner ordered = {}; DsPulseTimeInterval orderedClocks[1] = {}; DsTouchEvent orderedTouches[2] = {};
      CHECK(dsSurfaceOrderedOwnerAttach(ordered, mode, orderedClocks, 1, orderedTouches, 2, 1, 8));
      byte clockMemory[16] = {}; DsVirtualClockRamStore clockStore = {}; DsStoreDevice clockDevice = {};
      CHECK(dsVirtualClockRamStoreInit(clockStore, clockMemory, sizeof(clockMemory), clockDevice));
      DsVirtualClockQueue virtualQueue = {}; CHECK(dsVirtualClockQueueInit(virtualQueue, clockDevice, ordered.timeline.last));
      DsVirtualClockBus virtualClock = {}; DsVirtualDeadlineSource deadline = {};
      CHECK(dsVirtualDeadlineInit(deadline, virtualQueue, 3, dsVirtualClockBusLow, &virtualClock));
      CHECK(dsVirtualClockBusInit(virtualClock, mode.engine->virtualCv->buses[3], deadline));
      DsClockCcSink clockSink = {}; CHECK(dsClockCcInit(clockSink, 2, 77, 0, 127));
      CHECK(dsVirtualClockBusBindCc(virtualClock, clockSink));
      DsVirtualCvCcRoute sharedRoute = mode.engine->virtualCv->ccRoutes[3];
      sharedRoute.enabled = true; sharedRoute.channel = 2; sharedRoute.control = 77;
      CHECK(dsVirtualCvBankSetCcRoute(*mode.engine->virtualCv, 3, sharedRoute));
      CHECK(dsSurfaceOrderedOwnerAttachVirtualClock(ordered, virtualClock, true));
      DsVirtualPulseSource orderedPulse = {}; DsEngineEventAdapter& orderedAdapter = dsWorkspaceArena.dreamsequence.eventAdapter;
      CHECK(dsSurfaceOrderedOwnerAttachVirtualPulse(ordered, orderedPulse, orderedAdapter, true));
      CHECK(virtualClock.scratchSharedRoute == &mode.engine->virtualCv->ccRoutes[3]);
      mode.engine->serviceMicros = ordered.timeline.last;
      CHECK(dsSurfaceOrderedResumeBegin(ordered.start, mode, ordered.quarter, 2, ordered.timeline.last));
      for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PLAYING && !ordered.fault; ++tick) {
        host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
        uint32_t horizon = ordered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
        for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
          result = dsSurfaceOrderedOwnerService(ordered, horizon, true); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
        }
      }
      CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING); CHECK(!ordered.fault);
      for (int i = 0; i < 10000 && ordered.run.active && !ordered.fault; ++i) {
        dsSurfaceOrderedOwnerService(ordered, ordered.run.target, true); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
      }
      CHECK(!ordered.run.active); CHECK_EQ(dsVirtualClockBusAdvance(virtualClock, ordered.timeline.last), DS_VCLOCK_BUS_READY);
      if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi(); host::clearSerialOutput();
      CHECK_EQ(dsVirtualClockBusBeginHigh(virtualClock, ordered.timeline.last, 1000000000u), DS_VCLOCK_BUS_PENDING);
      DsVirtualClockBusResult high = DS_VCLOCK_BUS_PENDING;
      for (int i = 0; i < 40 && high == DS_VCLOCK_BUS_PENDING; ++i) {
        high = dsVirtualClockBusPoll(virtualClock); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
      }
      CHECK_EQ(high, DS_VCLOCK_BUS_READY); CHECK(clockSink.high); CHECK_EQ(virtualQueue.count, 1u); CHECK_EQ(virtualClock.bus->voltage, 655360);
      mode.engine->serviceMicros = ordered.timeline.last + 1u;
      DsEventAsyncOps orderedOps = dsEngineEventOperations(orderedAdapter); DsEventRecord pulseEvent = {};
      pulseEvent.target = 144; pulseEvent.operation = DS_PARAM_TRIGGER;
      CHECK_EQ(orderedOps.begin(orderedOps.context, *mode.engine, pulseEvent), DS_EVENT_OP_ACCEPTED);
      DsEventOperationProgress pulseProgress = DS_EVENT_OP_PENDING;
      for (int i = 0; i < 40 && pulseProgress == DS_EVENT_OP_PENDING; ++i) {
        pulseProgress = orderedOps.poll(orderedOps.context, *mode.engine); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
      }
      CHECK_EQ(pulseProgress, DS_EVENT_OP_DONE); CHECK(orderedPulse.bank->buses[3].pulseActive);
      for (int i = 0; i < 10000 && ordered.run.active && !ordered.fault; ++i) {
        dsSurfaceOrderedOwnerService(ordered, ordered.run.target, true); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
      }
      mode.engine->serviceMicros = ordered.timeline.last;
      DsSurfaceOrderedPause pauseTask = {}; bool pauseStarted = dsSurfaceOrderedPauseBegin(pauseTask, mode, ordered.timeline.last);
      CHECK(pauseStarted); if (!pauseStarted) return;
      DsTimelineDispatch pauseResult = dsSurfaceOrderedPauseService(pauseTask, false);
      CHECK_EQ(pauseResult, DS_TIMELINE_ACCEPTED); if (pauseResult != DS_TIMELINE_ACCEPTED) return;
      for (int tick = 0; tick < 300 && dsSurfacePlayback != DS_SURFACE_PAUSED && !ordered.fault; ++tick) {
        host::advanceMicros(10000); CHECK(dsTouchCaptureSealScanner());
        uint32_t horizon = ordered.capture.scannerWatermark; DsTimelineResult result = DS_TIMELINE_MORE;
        for (int i = 0; i < 500 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i) {
          result = dsSurfaceOrderedOwnerService(ordered, horizon, true); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
        }
      }
      for (int i = 0; i < 10000 && ordered.run.active && !ordered.fault; ++i) {
        dsSurfaceOrderedOwnerService(ordered, ordered.run.target, true); if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
      }
      CHECK(!ordered.fault); CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PAUSED); CHECK(!ordered.run.active);
      DsOrderedCheckpoint task = {}; bool checkpointStarted = dsOrderedCheckpointBegin(task, owner, ordered);
      CHECK(checkpointStarted); if (!checkpointStarted) return;
      CHECK(!dsOrderedCheckpointBegin(task, owner, ordered));
      CHECK_EQ(dsOrderedCheckpointService(task, micros(), 512, true, false), DS_ORDERED_CHECKPOINT_WAIT);
      CHECK(dsSurfaceActive()); CHECK(ordered.active);
      CHECK_EQ(dsOrderedCheckpointService(task, micros(), 512, false, true), DS_ORDERED_CHECKPOINT_WAIT);
      CHECK(ordered.active); CHECK(!task.detached);
      bool injectedFailure = false, cancelledFailure = false, retriedFailure = false; int blockedTurns = 0;
      bool injectedOld = false, recoveredOld = false, retriedAfterOld = false, injectedNew = false, recoveredNew = false; bool rejectedMismatch = false;
      for (int i = 0; i < 100000 && task.status == DS_ORDERED_CHECKPOINT_WAIT; ++i) {
        if (ordered.active && dsSurfaceActive()) { host::advanceMicros(1000); CHECK(dsTouchCaptureSealScanner()); }
        if (!midiQueueIsEmpty()) dsScratchCheckpointDrainMidi();
        dsOrderedCheckpointService(task, micros(), 512, true, true);
        if (!injectedFailure && task.detached && owner.status == DS_OWNER_SAVING) { fake.failWrite = true; injectedFailure = true; }
        else if (injectedFailure && !cancelledFailure && ++blockedTurns == 4) {
          CHECK_EQ(task.status, DS_ORDERED_CHECKPOINT_WAIT); CHECK(!owner.save->liveRootAttempted);
          fake.failWrite = false; CHECK(dsBlankFinishCancel(*owner.save)); cancelledFailure = true;
        }
        if (recoveredOld && !rejectedMismatch && task.recovering && owner.status == DS_OWNER_SAVE_FAILED && owner.recoveryVerified && owner.recoveryScan) {
          owner.recoveryScan->recovery.record.references[0].generation ^= 1u;
          CHECK_EQ(dsOrderedCheckpointService(task, micros(), 512, true, true), DS_ORDERED_CHECKPOINT_FAILED);
          CHECK(!task.recovering); CHECK(owner.save->liveRootAttempted); CHECK(!owner.boot->liveReserved); CHECK(!owner.boot->liveWriter);
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, true, true));
          CHECK(dsModeOwnerCancelRecovery(owner)); CHECK(dsOrderedCheckpointBeginRecovery(task, true, true)); rejectedMismatch = true;
        }
        if (retriedFailure && recoveredOld && !injectedNew && owner.status == DS_OWNER_SAVING && !owner.save->liveRootAttempted) retriedAfterOld = true;
        if (retriedFailure && owner.status == DS_OWNER_SAVING && owner.save->status == DS_BLANK_FINISH_ROOT && owner.save->started && owner.save->job.root.stream.status == DS_STREAM_PUBLISHING) {
          if (!injectedOld) { owner.save->job.root.stream.commitAttempted = true; owner.save->liveRootAttempted = true; owner.save->job.root.stream.status = DS_STREAM_FAILED; injectedOld = true; }
          else if (recoveredOld && !injectedNew) { fake.ambiguousCommit = true; dsOrderedCheckpointService(task, micros(), 512, true, true); CHECK(owner.save->liveRootAttempted); owner.save->job.root.stream.status = DS_STREAM_FAILED; injectedNew = true; }
        }
        if (task.status == DS_ORDERED_CHECKPOINT_FAILED && injectedOld && !recoveredOld) {
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, true, true)); CHECK(!dsOrderedCheckpointBeginRecovery(task, false, true)); CHECK(!dsOrderedCheckpointBeginRecovery(task, true, false)); CHECK(dsOrderedCheckpointBeginRecovery(task, true, true));
          if (!owner.recoveryScan) return;
          owner.recoveryScan->status = DS_STORAGE_BOOT_EMPTY;
          CHECK_EQ(dsOrderedCheckpointService(task, micros(), 512, true, true), DS_ORDERED_CHECKPOINT_WAIT);
          CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED); CHECK(!owner.recoveryVerified); CHECK(!owner.recoveryScan);
          CHECK_EQ(dsOrderedCheckpointService(task, micros(), 512, true, true), DS_ORDERED_CHECKPOINT_FAILED);
          CHECK(!task.recovering); CHECK(owner.save->liveRootAttempted);
          CHECK(dsOrderedCheckpointBeginRecovery(task, true, true)); recoveredOld = true;
        } else if (task.status == DS_ORDERED_CHECKPOINT_FAILED && injectedNew && !recoveredNew) {
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, true, true)); CHECK(dsOrderedCheckpointBeginRecovery(task, true, true)); recoveredNew = true;
        }
        if (task.status == DS_ORDERED_CHECKPOINT_FAILED && injectedFailure && !retriedFailure) {
          fake.failWrite = false; CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED); CHECK(!owner.save->liveRootAttempted);
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, false, true));
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, true, false));
          owner.save->liveRootAttempted = true;
          CHECK(!dsOrderedCheckpointRetryBeforePublication(task, true, true)); CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
          owner.save->liveRootAttempted = false;
          CHECK(dsOrderedCheckpointRetryBeforePublication(task, true, true)); retriedFailure = true;
        }
      }
      CHECK(injectedFailure); CHECK(cancelledFailure); CHECK(retriedFailure); CHECK(injectedOld); CHECK(recoveredOld); CHECK(rejectedMismatch); CHECK(retriedAfterOld); CHECK(injectedNew); CHECK(recoveredNew); CHECK(!task.recovering);
      CHECK_EQ(task.status, DS_ORDERED_CHECKPOINT_DONE); CHECK(ordered.active);
      CHECK(mode.asyncEngine->virtualClock == &virtualClock);
      CHECK(orderedPulse.active); CHECK(orderedAdapter.pulseSource == &orderedPulse);
      CHECK(virtualClock.scratchSharedRoute == &mode.engine->virtualCv->ccRoutes[3]);
      CHECK_EQ(virtualQueue.count, 0u); CHECK_EQ(virtualClock.bus->voltage, 0); CHECK(!clockSink.high);
      CHECK_EQ(virtualClock.last, ordered.timeline.last); CHECK_EQ(virtualQueue.now, ordered.timeline.last);
      const std::vector<uint8_t>& clockOutput = host::serialOutput();
      size_t highAt = clockOutput.size(), lowAt = clockOutput.size();
      for (size_t i = 0; i + 2 < clockOutput.size(); ++i) if (clockOutput[i] == 0xb1 && clockOutput[i + 1] == 77) {
        if (clockOutput[i + 2] == 127 && highAt == clockOutput.size()) highAt = i;
        if (clockOutput[i + 2] == 0 && lowAt == clockOutput.size()) lowAt = i;
      }
      CHECK(highAt < lowAt); CHECK(lowAt < clockOutput.size());
      CHECK(dsSurfaceOrderedOwnerClose(ordered));
      CHECK(dsVirtualClockBusClose(virtualClock)); CHECK(dsClockCcClose(clockSink)); CHECK(dsVirtualDeadlineClose(deadline)); CHECK(dsVirtualClockQueueClose(virtualQueue));
    }
    CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
    CHECK(dsSurfaceActive());
    if (owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive()) return;
    CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
    CHECK_EQ(reboot.stores[4].latestGeneration, checkpointGeneration + checkpoint + 1);
    CHECK_EQ(reboot.status, DS_STORAGE_BOOT_READY);
    CHECK_EQ(reboot.stores[0].latestBank, reboot.stores[0].protectedBank);
    CHECK(owner.panelSession == &ownerPanelSession);
    CHECK(reboot.panelScratchOwner == &owner);
    CHECK(mode.mappedEditor == &checkpointGrid.editor);
    CHECK_EQ(checkpointGrid.editor.status, DS_MAPPED_EDITOR_DIRTY);
    CHECK_EQ(checkpointGrid.editor.draft.target, checkpointDraft.target);
    CHECK_EQ(checkpointGrid.editor.draft.value, checkpointDraft.value);
    if (owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive()) return;
  }
  DsMappedEventReader checkpointReader;
  dsMappedEventReaderInit(checkpointReader);
  CHECK(dsMappedEventReaderBind(checkpointReader, reboot.stores[0], owner.manifest.eventOffset, owner.manifest.map));
  DsEventRecord persistedCheckpointEvent = {};
  DsEventRead checkpointRead = DS_EVENT_BUSY;
  for (int i = 0; i < 100 && checkpointRead == DS_EVENT_BUSY; ++i)
    checkpointRead = dsMappedEventReaderRead(&checkpointReader, 1, 1, 1, persistedCheckpointEvent);
  CHECK_EQ(checkpointRead, DS_EVENT_READY);
  CHECK_EQ(persistedCheckpointEvent.target, DS_TARGET_TONIC);
  CHECK_EQ(persistedCheckpointEvent.value, 2);
  CHECK(dsMappedEventReaderUnbind(checkpointReader));
  DsEventStoreTestDevice checkpointCopy = fake;
  DsStoreDevice checkpointDevice = dsEventStoreTestBacking(checkpointCopy);
  DsStorageBootTask checkpointBoot;
  CHECK(dsStorageBootInit(checkpointBoot, checkpointDevice));
  CHECK(dsStorageBootBegin(checkpointBoot));
  for (int i = 0; i < 100000 && (checkpointBoot.status == DS_STORAGE_BOOT_SCANNING ||
       checkpointBoot.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(checkpointBoot);
  CHECK_EQ(checkpointBoot.status, DS_STORAGE_BOOT_READY);
  if (checkpointBoot.status != DS_STORAGE_BOOT_READY) return;
  byte checkpointManifestBytes[DS_MAPPED_MANIFEST_BYTES];
  for (uint16_t offset = 0; offset < DS_MAPPED_MANIFEST_BYTES; offset += 64) {
    uint16_t count = DS_MAPPED_MANIFEST_BYTES - offset;
    if (count > 64) count = 64;
    CHECK(dsSnapshotRead(checkpointBoot.stores[2], offset, checkpointManifestBytes + offset, count));
  }
  DsMappedManifest checkpointManifest;
  CHECK(dsMappedManifestDecode(checkpointManifest, checkpointManifestBytes, sizeof(checkpointManifestBytes), checkpointBoot.stores[0]));
  dsMappedEventReaderInit(checkpointReader);
  CHECK(dsMappedEventReaderBind(checkpointReader, checkpointBoot.stores[0], checkpointManifest.eventOffset, checkpointManifest.map));
  checkpointRead = DS_EVENT_BUSY;
  for (int i = 0; i < 100 && checkpointRead == DS_EVENT_BUSY; ++i)
    checkpointRead = dsMappedEventReaderRead(&checkpointReader, 1, 1, 1, persistedCheckpointEvent);
  CHECK_EQ(checkpointRead, DS_EVENT_READY);
  CHECK_EQ(persistedCheckpointEvent.value, 2);
  CHECK(dsMappedEventReaderUnbind(checkpointReader));
  CHECK(dsMappedEventEditorClose(checkpointGrid.editor, false));
  CHECK(dsMappedEventGridClose(checkpointGrid));
  DsLiveChordRotation chordEdit;
  dsLiveChordRotationInit(chordEdit);
  CHECK(dsModeAttachLiveChord(mode, chordEdit));
  CHECK_EQ(dsModeRequestCustomChord(mode, 1, 0, 1, 0, 2, 145), DS_PANEL_APPLIED);
  for (int i = 0; i < 400000 && (chordEdit.status == DS_LIVE_CHORD_RUNNING ||
       owner.backgroundSaving || dsModeStoragePending(mode)); ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
    dsModeOwnerService(owner, micros(), 512, true, true);
    if (owner.backgroundFailed) break;
  }
  CHECK_EQ(chordEdit.status, DS_LIVE_CHORD_DONE);
  CHECK(!owner.backgroundFailed);
  CHECK(!owner.backgroundSaving);
  CHECK(!dsModeStoragePending(mode));
  CHECK(dsModeReleaseFinishedEdit(mode));
  checkpointCopy = fake;
  CHECK(dsStorageBootInit(checkpointBoot, checkpointDevice));
  CHECK(dsStorageBootBegin(checkpointBoot));
  for (int i = 0; i < 100000 && (checkpointBoot.status == DS_STORAGE_BOOT_SCANNING ||
       checkpointBoot.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(checkpointBoot);
  CHECK_EQ(checkpointBoot.status, DS_STORAGE_BOOT_READY);
  DsChordSnapshotReader checkpointChords = {};
  CHECK(dsChordSnapshotInit(checkpointChords, checkpointBoot.stores[1], 0));
  byte savedChordName = 0;
  uint32_t savedChordIntervals = 0;
  CHECK_EQ(dsChordSnapshotGet(checkpointChords, 1, 0, 1, 0, savedChordName, savedChordIntervals), DS_CUSTOM_PRESENT);
  CHECK_EQ(savedChordName, 2);
  CHECK_EQ(savedChordIntervals, 145u);
  CHECK(dsGridSetView(*mode.grid, DS_GRID_CHORD, 0, 0));
  mode.panel->page = DS_PAGE_CHORD;
  mode.engine->chord.activePattern = 0;
  CHECK_EQ(mode.engine->chord.steps[0][0], 3);
  linn::press(3, 7, 2000, 2000, 600);
  linn::press(23, 0, 2000, 2000, 600);
  linn::release(23, 0);
  linn::release(3, 7);
  CHECK(mode.chordEditor != NULL);
  host::advanceMicros(1000);
  CHECK(dsModeServiceLiveShift(mode, micros()));
  if (mode.chordEditor) {
    CHECK_EQ(mode.chordEditor->status, DS_CHORD_EDITOR_READY);
    CHECK_EQ(mode.chordEditor->draftMask, 137u);
    linn::press(3, 0, 2000, 2000, 600);
    linn::release(3, 0);
    linn::press(23, 0, 2000, 2000, 600);
    linn::release(23, 0);
  }
  for (int i = 0; i < 400000 && (mode.chordEditor || owner.backgroundSaving || dsModeStoragePending(mode)); ++i) {
    host::advanceMicros(1000);
    CHECK(dsModeServiceLiveShift(mode, micros()));
    dsModeOwnerService(owner, micros(), 512, true, true);
    if (owner.backgroundFailed) break;
  }
  CHECK(mode.chordEditor == NULL);
  CHECK(!owner.backgroundFailed);
  CHECK(!dsModeStoragePending(mode));
  checkpointCopy = fake;
  CHECK(dsStorageBootInit(checkpointBoot, checkpointDevice));
  CHECK(dsStorageBootBegin(checkpointBoot));
  for (int i = 0; i < 100000 && (checkpointBoot.status == DS_STORAGE_BOOT_SCANNING ||
       checkpointBoot.status == DS_STORAGE_BOOT_RECOVERING); ++i) dsStorageBootService(checkpointBoot);
  CHECK_EQ(checkpointBoot.status, DS_STORAGE_BOOT_READY);
  CHECK(dsChordSnapshotInit(checkpointChords, checkpointBoot.stores[1], 0));
  CHECK_EQ(dsChordSnapshotGet(checkpointChords, 1, 0, 3, 0, savedChordName, savedChordIntervals), DS_CUSTOM_PRESENT);
  CHECK_EQ(savedChordName, 1);
  CHECK_EQ(savedChordIntervals, 141u);
  CHECK_EQ(dsModeRequestMappedSegmentCopy(mode, 1, 2), DS_PANEL_APPLIED);
  CHECK_EQ(dsModeRequestMappedSegmentCopy(mode, 1, 3), DS_PANEL_APPLIED);
  CHECK_EQ(mode.copyQueueCount, 1);
  bool exitWithCopies = dsModeOwnerRequestExit(owner);
  CHECK(!exitWithCopies);
  if (exitWithCopies) return;
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  bool copyWaited = false, copySavedWhileQueued = false, copyQueuedDuringSave = false;
  for (int i = 0; i < 400000 && (mode.copySource || mode.copyQueueCount || owner.backgroundSaving ||
       dsModeStoragePending(mode)); ++i) {
    host::advanceMicros(1000);
    dsModeServiceLiveShift(mode, micros());
    if (mode.copyQueueCount && dsModeStoragePending(mode)) copyWaited = true;
    dsModeOwnerService(owner, micros(), 512, true, true);
    if (owner.backgroundSaving && mode.copyQueueCount) copySavedWhileQueued = true;
    if (owner.backgroundSaving && !copyQueuedDuringSave) {
      DsPanelResult queued = dsModeRequestMappedSegmentCopy(mode, 1, 4);
      CHECK_EQ(queued, DS_PANEL_APPLIED);
      if (queued != DS_PANEL_APPLIED) return;
      copyQueuedDuringSave = true;
    }
    if (mode.copyQueueFailed || owner.backgroundFailed) break;
  }
  CHECK(!mode.copyQueueFailed);
  CHECK(!owner.backgroundFailed);
  CHECK(copyWaited);
  CHECK(copySavedWhileQueued);
  CHECK(copyQueuedDuringSave);
  CHECK_EQ(mode.copyQueueCount, 0);
  CHECK_EQ(mode.copySource, 0);
  CHECK(!owner.backgroundSaving);
  CHECK(!dsModeStoragePending(mode));
  if (mode.copyQueueFailed || owner.backgroundFailed || mode.copySource || dsModeStoragePending(mode)) return;
  for (byte segment = 2; segment <= 4; ++segment) {
    dsMappedEventReaderInit(checkpointReader);
    CHECK(dsMappedEventReaderBind(checkpointReader, reboot.stores[0], owner.manifest.eventOffset, owner.manifest.map));
    checkpointRead = DS_EVENT_BUSY;
    for (int i = 0; i < 100 && checkpointRead == DS_EVENT_BUSY; ++i)
      checkpointRead = dsMappedEventReaderRead(&checkpointReader, segment, 1, 1, persistedCheckpointEvent);
    CHECK_EQ(checkpointRead, DS_EVENT_READY);
    CHECK_EQ(persistedCheckpointEvent.value, 2);
    CHECK(dsMappedEventReaderUnbind(checkpointReader));
  }
  checkpointDraft.value = 3;
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 2, 1, &checkpointDraft), DS_PANEL_APPLIED);
  for (int i = 0; i < 100000 && !owner.backgroundSaving; ++i) {
    host::advanceMicros(1000);
    dsModeServiceLiveShift(mode, micros());
    dsModeOwnerService(owner, micros(), 512, true, true);
  }
  CHECK(owner.backgroundSaving);
  if (!owner.backgroundSaving) return;
  for (int i = 0; i < 100000 && owner.backgroundSaving &&
       (owner.save->status != DS_BLANK_FINISH_ROOT || !owner.save->started ||
        owner.save->job.root.stream.status != DS_STREAM_PUBLISHING); ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.save->status, DS_BLANK_FINISH_ROOT);
  CHECK_EQ(owner.save->job.root.stream.status, DS_STREAM_PUBLISHING);
  if (owner.save->status != DS_BLANK_FINISH_ROOT || owner.save->job.root.stream.status != DS_STREAM_PUBLISHING) return;
  fake.ambiguousCommit = true;
  dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK(owner.save->liveRootAttempted);
  owner.save->job.root.stream.status = DS_STREAM_FAILED;
  dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK(owner.backgroundFailed);
  CHECK(!owner.backgroundSaving);
  CHECK(!dsModeOwnerRetryBackground(owner, true));
  CHECK(!dsModeOwnerPrepareBackgroundRecovery(owner, false));
  owner.save->liveRootAttempted = false;
  bool unattemptedRecovery = dsModeOwnerPrepareBackgroundRecovery(owner, true);
  CHECK(!unattemptedRecovery);
  owner.save->liveRootAttempted = true;
  if (unattemptedRecovery) return;
  dsSurfacePlayback = DS_SURFACE_PLAYING;
  bool playingRecovery = dsModeOwnerPrepareBackgroundRecovery(owner, true);
  CHECK(!playingRecovery);
  if (playingRecovery) return;
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  ++reboot.stores[0].pins;
  bool pinnedRecovery = dsModeOwnerPrepareBackgroundRecovery(owner, true);
  CHECK(!pinnedRecovery);
  if (pinnedRecovery) return;
  --reboot.stores[0].pins;
  CHECK(mode.asyncEngine != NULL);
  if (!mode.asyncEngine) return;
  mode.asyncEngine->runtime.timelineOwned = true;
  bool orderedRecovery = dsModeOwnerPrepareBackgroundRecovery(owner, true);
  mode.asyncEngine->runtime.timelineOwned = false;
  CHECK(!orderedRecovery); CHECK(dsSurfaceActive());
  if (orderedRecovery) return;
  CHECK(dsModeOwnerPrepareBackgroundRecovery(owner, true));
  CHECK(!dsSurfaceActive());
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_RECOVERING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
  CHECK(owner.recoveryScan != NULL);
  if (!owner.recoveryScan) return;
  CHECK(dsModeOwnerAdoptVerifiedSave(owner, *owner.recoveryScan, true));
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(!owner.backgroundFailed);
  CHECK(mode.storageFence == NULL);
  CHECK(dsSurfaceActive());
  if (owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive() || mode.storageFence) return;
  dsMappedEventReaderInit(checkpointReader);
  CHECK(dsMappedEventReaderBind(checkpointReader, reboot.stores[0], owner.manifest.eventOffset, owner.manifest.map));
  checkpointRead = DS_EVENT_BUSY;
  for (int i = 0; i < 100 && checkpointRead == DS_EVENT_BUSY; ++i)
    checkpointRead = dsMappedEventReaderRead(&checkpointReader, 1, 2, 1, persistedCheckpointEvent);
  CHECK_EQ(checkpointRead, DS_EVENT_READY);
  CHECK_EQ(persistedCheckpointEvent.value, 3);
  CHECK(dsMappedEventReaderUnbind(checkpointReader));
  checkpointDraft.value = 4;
  CHECK_EQ(dsModeRequestMappedEventEdit(mode, 1, 3, 1, &checkpointDraft), DS_PANEL_APPLIED);
  for (int i = 0; i < 100000 && !owner.backgroundSaving; ++i) {
    host::advanceMicros(1000);
    dsModeServiceLiveShift(mode, micros());
    dsModeOwnerService(owner, micros(), 512, true, true);
  }
  CHECK(owner.backgroundSaving);
  if (!owner.backgroundSaving) return;
  for (int i = 0; i < 100000 && owner.backgroundSaving &&
       (owner.save->status != DS_BLANK_FINISH_ROOT || !owner.save->started ||
        owner.save->job.root.stream.status != DS_STREAM_PUBLISHING); ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.save->status, DS_BLANK_FINISH_ROOT);
  CHECK_EQ(owner.save->job.root.stream.status, DS_STREAM_PUBLISHING);
  if (owner.save->status != DS_BLANK_FINISH_ROOT || owner.save->job.root.stream.status != DS_STREAM_PUBLISHING) return;
  fake.failWrite = true;
  dsModeOwnerService(owner, micros(), 512, true, true);
  fake.failWrite = false;
  CHECK(owner.save->liveRootAttempted);
  owner.save->job.root.stream.status = DS_STREAM_FAILED;
  dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK(owner.backgroundFailed);
  CHECK(dsModeOwnerPrepareBackgroundRecovery(owner, true));
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_RECOVERING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
  CHECK(owner.recoveryScan != NULL);
  if (!owner.recoveryScan) return;
  CHECK(dsModeOwnerRestorePreviousRoot(owner, *owner.recoveryScan, true));
  CHECK(reboot.liveReserved);
  CHECK(mode.storageFence == owner.save);
  CHECK(dsModeOwnerRetrySave(owner, true));
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_SAVING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(!owner.backgroundFailed);
  CHECK(mode.storageFence == NULL);
  CHECK(dsSurfaceActive());
  if (owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive() || mode.storageFence) return;
  dsMappedEventReaderInit(checkpointReader);
  CHECK(dsMappedEventReaderBind(checkpointReader, reboot.stores[0], owner.manifest.eventOffset, owner.manifest.map));
  checkpointRead = DS_EVENT_BUSY;
  for (int i = 0; i < 100 && checkpointRead == DS_EVENT_BUSY; ++i)
    checkpointRead = dsMappedEventReaderRead(&checkpointReader, 1, 3, 1, persistedCheckpointEvent);
  CHECK_EQ(checkpointRead, DS_EVENT_READY);
  CHECK_EQ(persistedCheckpointEvent.value, 4);
  CHECK(dsMappedEventReaderUnbind(checkpointReader));
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 50; ++i) {
    host::advanceMicros(10000);
    dsSurfaceRuntimeService(micros());
    handlePendingMidi(micros());
  }
  CHECK(!dsModeFreezeForSave(mode));
  CHECK(dsSurfaceRequestStop());
  for (int i = 0; i < 200 && dsSurfacePlayback != DS_SURFACE_STOPPED; ++i) {
    host::advanceMicros(10000);
    dsSurfaceRuntimeService(micros());
    linn::drainMidi();
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_STOPPED);
  mode.grid->owner[0] = 1;
  CHECK(!dsModeFreezeForSave(mode));
  mode.grid->owner[0] = 0;
  mode.panel->held[0] = 1;
  CHECK(!dsModeFreezeForSave(mode));
  mode.panel->held[0] = 0;
  byte protectedBank = reboot.stores[0].protectedBank;
  reboot.stores[0].protectedBank = 2;
  CHECK(dsModeOwnerRequestCheckpoint(owner));
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_STOPPING);
  if (owner.status != DS_OWNER_STOPPING) return;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVE_FAILED);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  CHECK(mode.engine->virtualCv != NULL);
  CHECK(!dsModeOwnerRemove(owner));
  reboot.status = DS_STORAGE_BOOT_INCOMPLETE;
  CHECK(!dsModeOwnerResumeAfterSaveFailure(owner));
  reboot.status = DS_STORAGE_BOOT_READY;
  reboot.stores[0].protectedBank = protectedBank;
  CHECK(dsModeOwnerResumeAfterSaveFailure(owner));
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(!owner.checkpoint);
  CHECK(dsSurfaceRequestStart(micros()));
  for (int i = 0; i < 20 && dsSurfacePlayback != DS_SURFACE_PLAYING; ++i) {
    host::advanceMicros(10000);
    dsSurfaceRuntimeService(micros());
    linn::drainMidi();
  }
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_PLAYING);
  setDisplayMode(displayPerSplit);
  paintPerSplitDisplay(LEFT);
  CHECK_EQ(getLedColor(14, 3, LED_LAYER_MAIN), COLOR_CYAN);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  CHECK_EQ(owner.status, DS_OWNER_STOPPING);
  CHECK_EQ(displayMode, displayNormal);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_STOPPING);
  for (int i = 0; i < 200 && owner.status == DS_OWNER_STOPPING; ++i) {
    host::advanceMicros(10000);
    dsSurfaceRuntimeService(micros());
    linn::drainMidi();
    dsModeOwnerService(owner, micros(), 512, true, true);
  }
  CHECK_EQ(owner.status, DS_OWNER_SAVING);
  CHECK(!dsSurfaceActive());
  CHECK(mode.engine->virtualCv != NULL);
  uint32_t saveCursor = reboot.stores[3].cursor;
  byte savePhase = reboot.stores[3].phase;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_SAVING);
  CHECK_EQ(reboot.stores[3].cursor, saveCursor);
  CHECK_EQ(reboot.stores[3].phase, savePhase);
  fake.blocked = true;
  for (int i = 0; i < 4; ++i) CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVING);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  fake.blocked = false;
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_SAVING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.save->status, DS_BLANK_FINISH_DONE);
  CHECK_EQ(fake.maxWrite, 64u);
  CHECK_EQ(reboot.status, DS_STORAGE_BOOT_READY);
  CHECK_EQ(owner.status, DS_OWNER_LEAVING);
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  if (mode.phase != DS_MODE_LEAVING) return;
  for (int i = 0; i < 100 && owner.status != DS_OWNER_WAIT_EXIT; ++i) {
    dsModeOwnerService(owner, micros(), 512, false, true);
    linn::drainMidi();
  }
  CHECK_EQ(owner.status, DS_OWNER_WAIT_EXIT);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, false, true), DS_OWNER_WAIT_EXIT);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  linn::drainMidi();
  host::advanceMicros(1000);
  previousMidiIo = Global.midiIO;
  Global.midiIO = 0;
  host::setSerialTransmitterBusy(true);
  CHECK_EQ(dsModeOwnerServiceDin(owner, micros(), 512, true), DS_OWNER_WAIT_EXIT);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  host::setSerialTransmitterBusy(false);
  CHECK_EQ(dsModeOwnerServiceDin(owner, micros(), 512, true), DS_OWNER_RESTORE_EXIT);
  Global.midiIO = previousMidiIo;
  transferCursor = transfer.cursor;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_RESTORE_EXIT);
  CHECK_EQ(transfer.cursor, transferCursor);
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_IDLE; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(mode.storageBoot == NULL);
  CHECK(!dsWorkspaceEventObject(mode, &checkpointShift, sizeof(checkpointShift)));
  dsSurfaceMode = &otherMode;
  CHECK(!dsWorkspaceEventObject(otherMode, &checkpointShift, sizeof(checkpointShift)));
  CHECK(!dsWorkspacePanelObject(otherMode, &ownerPanelScratch, sizeof(ownerPanelScratch)));
  dsSurfaceMode = NULL;
  CHECK(reboot.panelScratchOwner == NULL);
  CHECK(owner.panelSession == NULL);
  if (reboot.panelScratchOwner || owner.panelSession) return;
  setDisplayMode(displayPerSplit);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  for (int i = 0; i < 100000 && owner.status != DS_OWNER_ACTIVE && owner.status != DS_OWNER_FAILED; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_ACTIVE);
  CHECK(owner.panelSession == &ownerPanelSession);
  CHECK(reboot.panelScratchOwner == &owner);
  CHECK(mode.mappedShift == &checkpointShift);
  CHECK(mode.mappedEvent == &checkpointEdit);
  CHECK(mode.mappedEventGrid == &checkpointGrid);
  byte arrangerFirst = owner.manifest.arranger[0];
  owner.manifest.arranger[0] ^= 1;
  CHECK(dsModeOwnerRequestExit(owner));
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVE_FAILED);
  CHECK_EQ(reboot.status, DS_STORAGE_BOOT_INCOMPLETE);
  CHECK(reboot.liveReserved);
  CHECK(!dsModeOwnerResumeAfterSaveFailure(owner));
  owner.manifest.arranger[0] = arrangerFirst;
  CHECK(!dsModeOwnerRetrySave(owner, false));
  owner.save->liveRootAttempted = true;
  CHECK(!dsModeOwnerRetrySave(owner, true));
  owner.save->liveRootAttempted = false;
  ++reboot.stores[3].pins;
  CHECK(!dsModeOwnerRetrySave(owner, true));
  --reboot.stores[3].pins;
  CHECK(dsModeOwnerRetrySave(owner, true));
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_SAVING &&
       (owner.save->status != DS_BLANK_FINISH_ROOT || !owner.save->started ||
        owner.save->job.root.stream.status != DS_STREAM_PUBLISHING); ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.save->job.root.stream.status, DS_STREAM_PUBLISHING);
  owner.save->job.root.stream.commitAttempted = true;
  owner.save->liveRootAttempted = true;
  owner.save->job.root.stream.status = DS_STREAM_FAILED;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVE_FAILED);
  DsStorageBootTask* verified = NULL;
  CHECK(!dsModeOwnerBeginRecovery(owner, false));
  ownerImages.image.inUse = true;
  CHECK(!dsModeOwnerBeginRecovery(owner, true));
  if (owner.recoveryScan) return;
  ownerImages.image.inUse = false;
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  verified = owner.recoveryScan;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, false), DS_OWNER_RECOVERING);
  CHECK(!verified->started);
  fake.blocked = true;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_RECOVERING);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_RECOVERING);
  CHECK(dsModeOwnerCancelRecovery(owner));
  CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
  CHECK(owner.recoveryScan == NULL);
  if (owner.recoveryScan) return;
  CHECK(!ownerImages.image.valid);
  CHECK(ownerImages.image.eventLease == NULL);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  fake.blocked = false;
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  verified = owner.recoveryScan;
  for (int i = 0; i < 1000 && verified->status == DS_STORAGE_BOOT_SCANNING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(verified->status, DS_STORAGE_BOOT_RECOVERING);
  CHECK(verified->recovery.lease.active);
  bool cancelledPinnedScan = dsModeOwnerCancelRecovery(owner);
  CHECK(cancelledPinnedScan);
  if (!cancelledPinnedScan) return;
  CHECK(owner.recoveryScan == NULL);
  CHECK(!ownerImages.image.inUse);
  CHECK(!ownerImages.image.valid);
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  verified = owner.recoveryScan;
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_RECOVERING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
  CHECK_EQ(verified->status, DS_STORAGE_BOOT_READY);
  DsStorageBootTask staleScan = *verified;
  CHECK(dsModeOwnerCancelRecovery(owner));
  CHECK(!owner.recoveryVerified);
  CHECK(!dsModeOwnerRestorePreviousRoot(owner, staleScan, true));
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  verified = owner.recoveryScan;
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_RECOVERING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(verified->status, DS_STORAGE_BOOT_READY);
  DsStorageBootTask wrongScan = *verified;
  bool acceptedWrongScan = dsModeOwnerRestorePreviousRoot(owner, wrongScan, true);
  CHECK(!acceptedWrongScan);
  if (acceptedWrongScan) return;
  owner.recoveryVerified = false;
  CHECK(!dsModeOwnerRestorePreviousRoot(owner, *verified, true));
  owner.recoveryVerified = true;
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  CHECK(!dsModeOwnerRestorePreviousRoot(owner, *verified, false));
  ++reboot.stores[0].latestGeneration;
  CHECK(!dsModeOwnerRestorePreviousRoot(owner, *verified, true));
  --reboot.stores[0].latestGeneration;
  uint32_t pendingEventGeneration = reboot.stores[0].latestGeneration;
  byte oldStageBank = verified->stores[3].latestBank;
  CHECK(dsModeOwnerRestorePreviousRoot(owner, *verified, true));
  CHECK(reboot.liveReserved);
  CHECK(!owner.save->liveRootAttempted);
  CHECK_EQ(reboot.stores[0].latestGeneration, pendingEventGeneration);
  CHECK_EQ(reboot.stores[3].latestBank, oldStageBank);
  CHECK(dsModeOwnerRetrySave(owner, true));
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_SAVING &&
       (owner.save->status != DS_BLANK_FINISH_ROOT || !owner.save->started ||
        owner.save->job.root.stream.status != DS_STREAM_PUBLISHING); ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.save->job.root.stream.status, DS_STREAM_PUBLISHING);
  fake.ambiguousCommit = true;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVING);
  CHECK(owner.save->liveRootAttempted);
  owner.save->job.root.stream.status = DS_STREAM_FAILED;
  CHECK_EQ(dsModeOwnerService(owner, micros(), 512, true, true), DS_OWNER_SAVE_FAILED);
  CHECK(!reboot.liveReserved);
  CHECK(!dsModeOwnerRestorePreviousRoot(owner, staleScan, true));
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, staleScan, true));
  CHECK(dsModeOwnerBeginRecovery(owner, true));
  verified = owner.recoveryScan;
  for (int i = 0; i < 100000 && owner.status == DS_OWNER_RECOVERING; ++i)
    dsModeOwnerService(owner, micros(), 512, true, true);
  CHECK_EQ(owner.status, DS_OWNER_SAVE_FAILED);
  CHECK_EQ(verified->status, DS_STORAGE_BOOT_READY);
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, false));
  ++verified->recovery.record.references[0].generation;
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  --verified->recovery.record.references[0].generation;
  ++owner.save->job.root.record.references[0].generation;
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  --owner.save->job.root.record.references[0].generation;
  verified->stores[4].latestCrc ^= 1;
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  verified->stores[4].latestCrc ^= 1;
  void* deviceContext = verified->stores[2].device.context;
  verified->stores[2].device.context = NULL;
  bool adoptedWrongDevice = dsModeOwnerAdoptVerifiedSave(owner, *verified, true);
  CHECK(!adoptedWrongDevice);
  if (adoptedWrongDevice) return;
  verified->stores[2].device.context = deviceContext;
  ++reboot.stores[0].pins;
  CHECK(!dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  --reboot.stores[0].pins;
  CHECK(dsModeOwnerAdoptVerifiedSave(owner, *verified, true));
  CHECK_EQ(owner.status, DS_OWNER_LEAVING);
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  if (mode.phase != DS_MODE_LEAVING) return;
  for (int i = 0; i < 1000 && owner.status != DS_OWNER_IDLE; ++i) {
    dsModeOwnerService(owner, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(owner.status, DS_OWNER_IDLE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(reboot.panelScratchOwner == NULL);
  CHECK(owner.panelSession == NULL);
  CHECK(owner.panelScratch == NULL);
  reboot.layout.panelScratch.size = 0;
  setDisplayMode(displayPerSplit);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  for (int i = 0; i < 100000 && owner.status != DS_OWNER_FAILED; ++i) {
    dsModeOwnerService(owner, micros(), 512, true, true);
    linn::drainMidi();
  }
  CHECK_EQ(owner.status, DS_OWNER_FAILED);
  CHECK_EQ(mode.phase, DS_MODE_INACTIVE);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(!dsSurfaceActive());
  CHECK(reboot.panelScratchOwner == NULL);
  CHECK(owner.panelSession == NULL);
  reboot.layout.panelScratch.size = panelRegionSize;
  CHECK(dsModeOwnerRemove(owner));
  CHECK(owner.configuredPanelSession == NULL);
  CHECK(owner.configuredPanelScratch == NULL);
  CHECK(!owner.arenaPanelScratch);
  CHECK(owner.configuredMappedShift == NULL);
  CHECK(owner.configuredMappedEvent == NULL);
  CHECK(owner.configuredEventGrid == NULL);
  CHECK(!owner.arenaEventEditor);
  CHECK(!dsModeSelectorAvailable());
  CHECK(dsBootLoadBegin(load, reboot, engine, image, scratch, true));
  for (int i = 0; i < 100000 && load.status >= DS_BOOT_LOAD_INSPECT && load.status <= DS_BOOT_LOAD_APPLY; ++i)
    dsBootLoadService(load);
  CHECK_EQ(load.status, DS_BOOT_LOAD_DONE);
  CHECK_EQ(engine.chord.steps[0][0], 3);
  CHECK(virtualBank.ccRoutes[0].enabled);
  CHECK_EQ(virtualBank.ccRoutes[0].channel, 6);
  CHECK_EQ(virtualBank.ccRoutes[0].control, 77);
  byte oldBank = reboot.stores[0].protectedBank;
  std::vector<byte> discarded(1, 7);
  CHECK(dsEventStoreTestSave(reboot.stores[0], discarded));
  CHECK(reboot.stores[0].latestBank != oldBank);
  reboot.stores[0].protectedBank = reboot.stores[0].latestBank;
  CHECK(!dsLiveEditReserve(reboot));
  reboot.stores[0].protectedBank = oldBank;
  reboot.recovery.record.references[0].generation++;
  CHECK(!dsLiveEditReserve(reboot));
  reboot.recovery.record.references[0].generation--;
  CHECK(dsLiveEditReserve(reboot));
  DsRootRecoveryTask rollback;
  dsRootRecoveryInit(rollback);
  CHECK(dsLiveEditRollbackBegin(rollback, reboot));
  for (int i = 0; i < 100000 && dsRootRecoveryActive(rollback.status); ++i) dsRootRecoveryService(rollback);
  CHECK_EQ(rollback.status, DS_ROOT_RECOVERY_DONE);
  CHECK_EQ(reboot.stores[0].latestBank, oldBank);
  CHECK_EQ(reboot.stores[0].latestLength, DS_EVENT_STORE_BYTES);
  CHECK_EQ(reboot.status, DS_STORAGE_BOOT_INCOMPLETE);
}

TEST(ds_owner_stopping_fault_does_not_hang_or_save) {
  linn::reset();
  DsMode mode = {};
  DsWorkspaceTransfer transfer = {};
  DsModeOwner owner = {};
  mode.phase = DS_MODE_ACTIVE;
  owner.mode = &mode;
  owner.transfer = &transfer;
  owner.installed = true;
  owner.status = DS_OWNER_STOPPING;
  owner.checkpoint = true;
  dsSurfacePlayback = DS_SURFACE_FAULT;
  DsModeOwnerStatus result = dsModeOwnerService(owner, micros(), 64, true, true);
  CHECK_EQ(result, DS_OWNER_FAULTED);
  CHECK_EQ(dsModeOwnerService(owner, micros(), 64, true, true), DS_OWNER_FAULTED);
  CHECK(result != DS_OWNER_SAVING);
  CHECK(owner.checkpoint);
  CHECK_EQ(mode.phase, DS_MODE_ACTIVE);
  CHECK_EQ(dsSurfacePlayback, DS_SURFACE_FAULT);
  dsSurfacePlayback = DS_SURFACE_STOPPED;
}

