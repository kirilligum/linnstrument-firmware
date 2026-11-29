// Link-only fixture. The bus is deliberately unconfigured. Never flash or run.
volatile bool dsBoundProbeEnabled;
volatile DsFramBus dsBoundProbeBus;
DsMramIntegration dsBoundProbeRuntime = {};
DsSerialSong dsBoundProbeLink = {};
DsSongExport dsBoundProbeExport = {};
DsSongRunner dsBoundProbeRunner = {};
void dsBoundProbe() {
  if (!dsBoundProbeEnabled) return;
  DsFramBus bus;
  memcpy(&bus, (const void*)&dsBoundProbeBus, sizeof(bus));
  if (!bus.context || !bus.acquire || !bus.release || !bus.frame) return;
  if (dsBoundProbeRuntime.integration.status == DS_INTEGRATION_IDLE)
    dsMramIntegrationBegin(dsBoundProbeRuntime, bus);
  dsIntegrationService(dsBoundProbeRuntime.integration, micros(), 64, false, true);
  if (dsBoundProbeRuntime.integration.status == DS_INTEGRATION_READY &&
      !dsSerialSongOwnsOwner(dsBoundProbeRuntime.integration.owner))
    dsSerialSongInstall(dsBoundProbeLink, dsBoundProbeRuntime.integration, dsBoundProbeExport);
  if (dsSerialSongOwnsOwner(dsBoundProbeRuntime.integration.owner))
    dsSongRunnerInstall(dsBoundProbeRunner, dsBoundProbeLink);
}
