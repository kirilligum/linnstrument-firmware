// Link-only fixture. Both buses are unconfigured. Never flash or run.
volatile bool dsBoundSlotProbeEnabled;
volatile byte dsBoundSlotProbeAction;
volatile DsFramBus dsBoundSlotProbeBus;
DsWinbondNor dsBoundSlotNor = {};
DsStoreDevice dsBoundSlotDevice = {};
DsNorIo dsBoundSlotIo = {};
DsSlotCheckpointTask dsBoundSlotCheckpoint = {};
DsSlotLoadTask dsBoundSlotLoad = {};
DsSlotWorkflow dsBoundSlotWorkflow = {};
DsSlotDeleteTask dsBoundSlotDelete = {};
DsFileStorage dsBoundSlotFile = {};
void dsBoundSlotProbe() {
  if (!dsBoundSlotProbeEnabled) return;
  memcpy(&dsBoundSlotNor.bus, (const void*)&dsBoundSlotProbeBus, sizeof(dsBoundSlotNor.bus));
  dsBoundSlotNor.identified = dsBoundSlotProbeEnabled;
  if (!dsWinbondDevices(dsBoundSlotNor, dsBoundSlotDevice, dsBoundSlotIo)) return;
  DsIntegration& integration = dsBoundProbeRuntime.integration;
  if (dsBoundSlotProbeAction == 5) dsIntegrationRunnerInstall(integration);
  if (dsBoundSlotProbeAction == 1 && dsBoundSlotCheckpoint.status == DS_SLOT_CHECKPOINT_IDLE)
    dsSlotCheckpointBegin(dsBoundSlotCheckpoint, integration, dsBoundSlotDevice, dsBoundSlotIo, 0);
  if (dsBoundSlotProbeAction == 2 && dsBoundSlotWorkflow.status == DS_SLOT_WORKFLOW_IDLE)
    dsSlotWorkflowBegin(dsBoundSlotWorkflow, integration, dsBoundSlotLoad, dsBoundProbeRunner.upload,
                        dsBoundProbeRunner.handoff, dsBoundSlotDevice, 0);
  if (dsBoundSlotProbeAction == 3 && dsBoundSlotDelete.status == DS_SLOT_DELETE_IDLE)
    dsSlotDeleteBegin(dsBoundSlotDelete, integration, dsBoundSlotDevice, dsBoundSlotIo, 0);
  if (dsBoundSlotProbeAction == 4 && !dsBoundSlotFile.installed)
    dsFileStorageInstall(dsBoundSlotFile, integration, dsBoundSlotCheckpoint, dsBoundSlotDelete, dsBoundSlotLoad,
                         dsBoundProbeRunner.upload, dsBoundProbeRunner.handoff, dsBoundSlotWorkflow,
                         dsBoundSlotDevice, dsBoundSlotIo);
  if (dsBoundSlotProbeAction == 4 && dsBoundSlotFile.installed) dsFileRunnerInstall(dsBoundSlotFile);
  dsSlotCheckpointService(dsBoundSlotCheckpoint);
  dsSlotWorkflowService(dsBoundSlotWorkflow, micros(), 64, false, true);
  dsSlotDeleteService(dsBoundSlotDelete);
  dsFileStorageService(dsBoundSlotFile, micros(), 64, false, true);
}
