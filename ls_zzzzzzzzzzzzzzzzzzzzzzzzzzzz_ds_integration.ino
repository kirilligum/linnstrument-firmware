/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>

// The caller zero-initializes and exclusively owns the integration object and
// the identified storage device for their entire lifetime. Scanning is read-only.
boolean dsIntegrationBegin(DsIntegration& integration, const DsStoreDevice& device) {
  if (integration.status != DS_INTEGRATION_IDLE || integration.owner.installed ||
      !dsWorkspaceOutsideArena(&integration, sizeof(integration)) ||
      dsStoreOverlaps(&integration, sizeof(integration), &device, sizeof(device)) ||
      dsStoreOverlaps(&integration, sizeof(integration), device.context, 1) ||
      LINNMODEL != 200 || !dsOrdinaryMappingsAvailable()) return false;
  dsModeInit(integration.mode);
  dsModeOwnerInit(integration.owner);
  // A removed owner may have left the save member active. Reestablish the
  // load member before the installation guard inspects its status.
  new (&integration.tasks.load) DsBootLoadTask();
  if (!dsWorkspaceTransferInit(integration.transfer) ||
      !dsStorageBootInit(integration.boot, device) || !dsStorageBootBegin(integration.boot)) {
    integration.status = DS_INTEGRATION_FAILED;
    return false;
  }
  integration.status = DS_INTEGRATION_SCANNING;
  return true;
}

// Each call performs at most one bounded storage operation or owner service.
// The two output arguments have the same physical-delivery contract as the owner.
DsIntegrationStatus dsIntegrationService(DsIntegration& integration, uint32_t now,
                                         uint16_t budget, boolean outputDelivered,
                                         boolean producersStopped) {
  if (!budget || budget > 512) return integration.status;
  if (integration.status == DS_INTEGRATION_SCANNING) {
    DsStorageBootStatus boot = dsStorageBootService(integration.boot);
    if (boot == DS_STORAGE_BOOT_INCOMPLETE) integration.status = DS_INTEGRATION_INCOMPLETE;
    else if (boot == DS_STORAGE_BOOT_FAILED || boot == DS_STORAGE_BOOT_CANCELLED)
      integration.status = DS_INTEGRATION_FAILED;
    else if (boot == DS_STORAGE_BOOT_READY || boot == DS_STORAGE_BOOT_EMPTY) {
      if (Device.serialMode || !dsOrdinaryMappingsAvailable()) return integration.status;
      if (!dsModeOwnerInstall(integration.owner, integration.mode, integration.transfer,
            integration.boot, integration.tasks, integration.images, integration.scratch,
            integration.phase, integration.chords, 120, DS_DEFAULT_DIVISIONS, DS_DEFAULT_SWINGS, 1, 4096, 32, 4)) {
        integration.status = DS_INTEGRATION_FAILED;
      }
      else if ((boot == DS_STORAGE_BOOT_EMPTY && !dsModeOwnerConfigureFresh(integration.owner, integration.fresh)) ||
               !dsModeOwnerConfigureArenaEventEditor(integration.owner) ||
               !dsModeOwnerConfigureArenaDeferredScratch(integration.owner)) {
        dsModeOwnerRemove(integration.owner);
        integration.status = DS_INTEGRATION_FAILED;
      }
      else integration.status = DS_INTEGRATION_READY;
    }
  }
  else if (integration.status == DS_INTEGRATION_READY) {
    dsModeOwnerService(integration.owner, now, budget, outputDelivered, producersStopped);
    if (integration.owner.status == DS_OWNER_IDLE && integration.boot.status == DS_STORAGE_BOOT_EMPTY &&
        !integration.owner.fresh && !dsModeOwnerConfigureFresh(integration.owner, integration.fresh))
      integration.status = DS_INTEGRATION_FAILED;
  }
  return integration.status;
}
