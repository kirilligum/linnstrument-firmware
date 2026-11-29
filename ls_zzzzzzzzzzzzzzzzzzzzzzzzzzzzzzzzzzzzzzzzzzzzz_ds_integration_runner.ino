/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsIntegration* dsIntegrationRunnerBinding = NULL;
static boolean dsIntegrationRunnerServicing = false;
static DsOrderedExit* dsIntegrationOrderedExit = NULL;
static DsSurfaceOrderedOwner* dsIntegrationOrderedOwner = NULL;
static boolean dsIntegrationOrderedFault = false;

boolean dsIntegrationRunnerBindOrderedExit(DsIntegration& integration, DsOrderedExit& task, DsSurfaceOrderedOwner& owner) {
  if (dsIntegrationRunnerBinding != &integration || dsIntegrationRunnerServicing || dsIntegrationOrderedExit ||
      dsIntegrationOrderedOwner || dsIntegrationOrderedFault || integration.status != DS_INTEGRATION_READY || integration.owner.status != DS_OWNER_ACTIVE ||
      !owner.active || owner.fault || owner.servicing || owner.mode != &integration.mode || task.status != DS_ORDERED_EXIT_IDLE ||
      task.servicing || !dsWorkspaceOutsideArena(&task, sizeof(task)) || !dsWorkspaceOutsideArena(&owner, sizeof(owner)) ||
      dsStoreOverlaps(&task, sizeof(task), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&owner, sizeof(owner), &integration, sizeof(integration)) ||
      dsStoreOverlaps(&task, sizeof(task), &owner, sizeof(owner)) || !owner.clock.queue.slots || !owner.queue.slots ||
      dsStoreOverlaps(&task, sizeof(task), owner.clock.queue.slots, (size_t)owner.clock.queue.capacity * sizeof(*owner.clock.queue.slots)) ||
      dsStoreOverlaps(&task, sizeof(task), owner.queue.slots, (size_t)owner.queue.capacity * sizeof(*owner.queue.slots))) return false;
  dsIntegrationOrderedExit = &task; dsIntegrationOrderedOwner = &owner; return true;
}
boolean dsIntegrationRunnerUnbindOrderedExit(DsIntegration& integration) {
  if (dsIntegrationRunnerBinding != &integration || dsIntegrationRunnerServicing || dsIntegrationOrderedFault || !dsIntegrationOrderedExit ||
      !dsIntegrationOrderedOwner || dsIntegrationOrderedExit->servicing ||
      dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_WAIT) return false;
  dsIntegrationOrderedExit = NULL; dsIntegrationOrderedOwner = NULL; return true;
}
boolean dsIntegrationRunnerHasOrderedExit(const DsModeOwner& owner) {
  return dsIntegrationRunnerBinding && &dsIntegrationRunnerBinding->owner == &owner &&
    dsIntegrationOrderedExit && dsIntegrationOrderedOwner;
}
boolean dsIntegrationRunnerRequestOrderedExit(DsModeOwner& owner) {
  if (!dsIntegrationRunnerHasOrderedExit(owner) || dsIntegrationRunnerServicing || dsFileRunnerLocksRoute() ||
      !owner.mode) return false;
  if (dsOrderedExitBegin(*dsIntegrationOrderedExit, owner, *dsIntegrationOrderedOwner)) return true;
  return dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_IDLE && dsIntegrationOrderedExit->prompted;
}


boolean dsIntegrationRunnerOrderedExitTransition(const DsIntegration& integration) {
  return dsIntegrationRunnerBinding == &integration && dsIntegrationOrderedExit && dsIntegrationOrderedOwner &&
    (dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_WAIT || dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_DONE);
}
boolean dsIntegrationRunnerServiceOrderedExitForFile(DsIntegration& integration, uint32_t now, uint16_t budget,
                                                      boolean outputDelivered, boolean producersStopped) {
  if (dsIntegrationRunnerBinding != &integration || !dsIntegrationOrderedExit || !dsIntegrationOrderedOwner ||
      dsIntegrationOrderedExit->status != DS_ORDERED_EXIT_WAIT) return false;
  if (dsIntegrationRunnerServicing) return true;
  dsIntegrationRunnerServicing = true;
  dsOrderedExitService(*dsIntegrationOrderedExit, now, budget, outputDelivered, producersStopped);
  dsIntegrationRunnerServicing = false; return true;
}
void dsIntegrationRunnerQuarantineOrderedLoad(DsIntegration& integration) {
  if (dsIntegrationRunnerBinding != &integration || !dsIntegrationOrderedExit || !dsIntegrationOrderedOwner) return;
  dsIntegrationOrderedFault = true;
  if (dsIntegrationOrderedOwner->active) dsIntegrationOrderedOwner->fault = true;
  integration.mode.phase = DS_MODE_FAULT;
  if (integration.mode.engine) {
    integration.mode.engine->runtime.fault = true; dsRuntimeBeginPanic(integration.mode.engine->runtime);
    if (integration.mode.engine->virtualNotes) dsMidiBeginPanic(*integration.mode.engine->virtualNotes);
  }
}

boolean dsIntegrationRunnerReattachOrderedAfterLoad(DsIntegration& integration) {
  if (dsIntegrationRunnerBinding != &integration || dsIntegrationRunnerServicing || dsIntegrationOrderedFault ||
      !dsIntegrationOrderedExit || !dsIntegrationOrderedOwner || dsIntegrationOrderedExit->servicing ||
      dsIntegrationOrderedExit->status != DS_ORDERED_EXIT_DONE || dsIntegrationOrderedOwner->active ||
      integration.owner.status != DS_OWNER_ACTIVE || !dsSurfaceActive() || dsSurfaceMode != &integration.mode ||
      dsSurfacePlayback != DS_SURFACE_STOPPED) return false;
  DsOrderedExit& task = *dsIntegrationOrderedExit; DsSurfaceOrderedOwner& owner = *dsIntegrationOrderedOwner;
  if (!dsSurfaceOrderedOwnerAttach(owner, integration.mode, task.clockSlots, task.clockCapacity,
      task.touchSlots, task.touchCapacity, task.maxBacklog, task.stageBudget)) {
    dsIntegrationOrderedFault = true; integration.mode.phase = DS_MODE_FAULT;
    integration.mode.engine->runtime.fault = true; dsRuntimeBeginPanic(integration.mode.engine->runtime);
    if (integration.mode.engine->virtualNotes) dsMidiBeginPanic(*integration.mode.engine->virtualNotes);
    return false;
  }
  if ((task.virtualClock && (!dsVirtualClockBusRebaseDetached(*task.virtualClock, owner.timeline.last, true) ||
       !dsSurfaceOrderedOwnerAttachVirtualClock(owner, *task.virtualClock, true))) ||
      (task.pulse && !dsSurfaceOrderedOwnerAttachVirtualPulse(owner, *task.pulse, *task.pulseAdapter, true))) {
    dsIntegrationOrderedFault = true;
    owner.fault = true; integration.mode.phase = DS_MODE_FAULT;
    integration.mode.engine->runtime.fault = true; dsRuntimeBeginPanic(integration.mode.engine->runtime);
    if (integration.mode.engine->virtualNotes) dsMidiBeginPanic(*integration.mode.engine->virtualNotes);
    return false;
  }
  memset(&task, 0, sizeof(task)); return true;
}

// The caller keeps the already-probed storage and integration alive, reserves
// the device, and calls service only from the outermost performance loop.
boolean dsIntegrationRunnerInstall(DsIntegration& integration) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (dsIntegrationRunnerBinding || !dsWorkspaceOutsideArena(&integration, sizeof(integration)) ||
      (integration.status != DS_INTEGRATION_SCANNING && integration.status != DS_INTEGRATION_READY)) return false;
  dsIntegrationRunnerBinding = &integration;
  return true;
#else
  (void)integration;
  return false;
#endif
}

boolean dsIntegrationRunnerOwnsOwner(const DsModeOwner& owner) {
  return dsIntegrationRunnerBinding && &dsIntegrationRunnerBinding->owner == &owner;
}

DsModeOwner* dsIntegrationRunnerOwnerForMode(const DsMode& mode) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (dsIntegrationRunnerBinding && dsIntegrationRunnerBinding->status == DS_INTEGRATION_READY &&
      dsIntegrationRunnerBinding->owner.mode == &mode) return &dsIntegrationRunnerBinding->owner;
#else
  (void)mode;
#endif
  return NULL;
}

boolean dsIntegrationRunnerGenerationScratchActive(const DsMode& mode) {
  DsModeOwner* owner = dsIntegrationRunnerOwnerForMode(mode);
  return owner && owner->generationScratchActive;
}

boolean dsIntegrationRunnerAllows(const DsModeOwner& owner) {
  if (!dsIntegrationRunnerOwnsOwner(owner)) return true;
  return setupDone && !Device.serialMode && isMidiUsingDIN() && operatingMode == modePerformance &&
    !userFirmwareActive && !controlModeActive;
}

boolean dsIntegrationRunnerBlocksExternal() {
  if (dsIntegrationOrderedFault) return true;
  if (!dsIntegrationRunnerBinding || dsIntegrationRunnerBinding->status != DS_INTEGRATION_READY) return false;
  const DsModeOwner& owner = dsIntegrationRunnerBinding->owner;
  return owner.generationScratchActive || (owner.status >= DS_OWNER_REQUESTED && owner.status < DS_OWNER_ACTIVE) ||
    (owner.status >= DS_OWNER_STOPPING && owner.status < DS_OWNER_FAILED) ||
    (owner.status == DS_OWNER_FAILED && !dsOrdinaryMappingsAvailable());
}

boolean dsIntegrationRunnerFaulted(const DsMode& mode) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return dsIntegrationRunnerBinding && dsIntegrationRunnerBinding->status == DS_INTEGRATION_READY &&
    dsIntegrationRunnerBinding->owner.status == DS_OWNER_FAULTED &&
    dsIntegrationRunnerBinding->owner.mode == &mode && dsSurfaceActive() && dsSurfaceMode == &mode &&
    dsSurfacePlayback == DS_SURFACE_FAULT;
#else
  (void)mode;
  return false;
#endif
}

boolean dsIntegrationRunnerDiscardFault(DsMode& mode) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return dsIntegrationRunnerFaulted(mode) && !dsIntegrationRunnerServicing &&
    dsModeOwnerDiscardFault(dsIntegrationRunnerBinding->owner);
#else
  (void)mode;
  return false;
#endif
}

boolean dsIntegrationRunnerBlocksTouch() {
  if (dsSurfaceActive() && dsIntegrationRunnerGenerationScratchActive(*dsSurfaceMode)) return true;
  if (!dsIntegrationRunnerBlocksExternal()) return false;
  if (dsSurfaceActive() && dsIntegrationRunnerFaulted(*dsSurfaceMode) && !dsFileRunnerBlocksExternal() &&
      !dsFileRunnerHasPending()) {
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow);
    if (key == DS_PANEL_INFO || key == DS_PANEL_K2 || key == DS_PANEL_K3) return false;
  }
  if (dsFileRunnerBlocksExternal() && dsSurfaceActive()) {
    DsPanelKey key = dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow);
    if (key == DS_PANEL_INFO || (key == DS_PANEL_K2 && dsSurfaceMode->panel &&
                                 dsSurfaceMode->panel->page == DS_PAGE_FILE)) return false;
  }
  // Let an existing Dreamsequence touch release so the owner can freeze safely.
  if (dsSurfaceActive() && sensorCell && sensorCell->touched == touchedCell && !sensorCell->isActiveTouch()) return false;
  return true;
}

boolean dsIntegrationRunnerRemove(DsIntegration& integration) {
  if (dsIntegrationRunnerBinding != &integration || dsIntegrationRunnerServicing || dsIntegrationOrderedExit ||
      dsIntegrationOrderedOwner || dsFileRunnerBlocksExternal() ||
      dsFileRunnerHasPending()) return false;
  if ((integration.status == DS_INTEGRATION_FAILED || integration.status == DS_INTEGRATION_INCOMPLETE) &&
      !integration.owner.installed && dsOrdinaryMappingsAvailable()) {
    dsIntegrationRunnerBinding = NULL;
    return true;
  }
  if (integration.status != DS_INTEGRATION_READY || integration.owner.status != DS_OWNER_IDLE) return false;
  dsIntegrationRunnerBinding = NULL;
  if (!dsModeOwnerRemove(integration.owner)) { dsIntegrationRunnerBinding = &integration; return false; }
  integration.status = DS_INTEGRATION_IDLE;
  return true;
}

void dsIntegrationRunnerService() {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!dsIntegrationRunnerBinding || dsIntegrationRunnerServicing || !setupDone || Device.serialMode ||
      !isMidiUsingDIN() || operatingMode != modePerformance ||
      (displayMode != displayNormal && !(displayMode == displayPerSplit && dsIntegrationOrderedExit && dsIntegrationOrderedOwner)) ||
      userFirmwareActive || controlModeActive || dsOrdinarySequencerServicing || dsFileRunnerBlocksExternal()) return;
  DsIntegration& integration = *dsIntegrationRunnerBinding;
  if (dsFileRunnerHasPending() && integration.status == DS_INTEGRATION_READY &&
      integration.owner.status == DS_OWNER_ACTIVE && !integration.owner.backgroundSaving) return;
  dsIntegrationRunnerServicing = true;
  boolean delivered = dsMidiDinOutputDrained();
  // The product owns recovery of an ordered surface fault. Do not advance
  // either the timeline or a pending exit while its abort is in progress.
  if (dsIntegrationOrderedOwner && dsSurfaceActive() &&
      dsSurfaceMode == &integration.mode && dsSurfacePlayback == DS_SURFACE_FAULT) {
    dsIntegrationRunnerServicing = false;
    return;
  }
  if (dsIntegrationOrderedFault && dsIntegrationOrderedOwner && dsIntegrationOrderedOwner->active) {
    dsSurfaceOrderedOwnerAbort(*dsIntegrationOrderedOwner, true);
  } else if (!dsIntegrationOrderedFault && dsIntegrationOrderedExit &&
             dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_WAIT && displayMode == displayNormal) {
    dsOrderedExitService(*dsIntegrationOrderedExit, micros(), 64, delivered, true);
  } else if (!dsIntegrationOrderedFault && dsIntegrationOrderedExit && dsIntegrationOrderedOwner &&
             dsIntegrationOrderedExit->status == DS_ORDERED_EXIT_IDLE && dsIntegrationOrderedOwner->active &&
             integration.owner.status == DS_OWNER_ACTIVE) {
    if (dsIntegrationOrderedOwner->fault || dsIntegrationOrderedOwner->capture.fault)
      dsIntegrationOrderedFault = true;
    else if (dsIntegrationOrderedOwner->capture.scannerSealed && !dsFileRunnerServicesOrdered(*dsIntegrationOrderedOwner)) {
      for (byte step = 0; step < 8; ++step) {
        DsTimelineResult result = dsSurfaceOrderedOwnerService(*dsIntegrationOrderedOwner,
          dsIntegrationOrderedOwner->capture.scannerWatermark, true);
        if (result == DS_TIMELINE_FAULT || result == DS_TIMELINE_INVALID) { dsIntegrationOrderedFault = true; break; }
        if (result != DS_TIMELINE_MORE && result != DS_TIMELINE_WAIT) break;
      }
    }
    if (!dsIntegrationOrderedFault && displayMode == displayNormal)
      dsIntegrationService(integration, micros(), 64, delivered, true);
  } else if (!dsIntegrationOrderedFault && displayMode == displayNormal)
    dsIntegrationService(integration, micros(), 64, delivered, true);
  dsIntegrationRunnerServicing = false;
#endif
}
