/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsFileStorage* dsFileRunnerBinding = NULL;
static boolean dsFileRunnerServicing = false;

// The caller owns the integration and devices until the runner is removed.
// Only the outer performance loop services this runner. Its caller services
// the integration outside File operations under the owner's separate fence.
boolean dsFileRunnerInstall(DsFileStorage& task) {
#if defined(LINN_DESKTOP) || defined(DS_FILE_RUNNER_ENABLED)
  if (dsFileRunnerBinding || !task.installed || !task.integration || task.status != DS_FILE_STORAGE_IDLE ||
      !dsWorkspaceOutsideArena(&task, sizeof(task))) return false;
  dsFileRunnerBinding = &task;
  return true;
#else
  (void)task;
  return false;
#endif
}

boolean dsFileRunnerBlocksExternal() {
  return dsFileRunnerBinding && ((dsFileRunnerBinding->status >= DS_FILE_STORAGE_SAVING &&
    dsFileRunnerBinding->status <= DS_FILE_STORAGE_DELETING) ||
    dsFileRunnerBinding->status == DS_FILE_STORAGE_RECOVERY_FAILED || dsFileRunnerBinding->orderedFault);
}

boolean dsFileRunnerHasPending() {
  return dsFileRunnerBinding && dsFileRunnerBinding->status == DS_FILE_STORAGE_PENDING;
}

boolean dsFileRunnerLocksRoute() { return dsFileRunnerHasPending() || dsFileRunnerBlocksExternal(); }

boolean dsFileRunnerBlocksOrdinaryInput() {
  if (!dsFileRunnerBlocksExternal()) return false;
  if (!dsSurfaceActive()) return true;
  DsPanelKey key = dsPanelKeyAt(LINNMODEL, sensorCol, sensorRow);
  return key != DS_PANEL_INFO && !(key == DS_PANEL_K2 && dsSurfaceMode->panel &&
                                  dsSurfaceMode->panel->page == DS_PAGE_FILE);
}
boolean dsFileRunnerOwnsStorage(const DsFileStorage& task) { return dsFileRunnerBinding == &task; }
boolean dsFileRunnerServicesOrdered(const DsSurfaceOrderedOwner& owner) {
  return dsFileRunnerBinding && dsFileRunnerBinding->orderedOwner == &owner &&
    dsFileRunnerBinding->orderedCheckpoint &&
    dsFileRunnerBinding->orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_DONE &&
    !dsFileRunnerBinding->orderedFault && dsFileRunnerCanStart(*dsFileRunnerBinding);
}

boolean dsFileRunnerRemove(DsFileStorage& task) {
  if (dsFileRunnerBinding != &task || dsFileRunnerServicing || dsFileRunnerBlocksExternal() ||
      task.status == DS_FILE_STORAGE_PENDING) return false;
  dsFileRunnerBinding = NULL;
  return true;
}

boolean dsFileRunnerCanStart(const DsFileStorage& task) {
#if defined(LINN_DESKTOP) || defined(DS_FILE_RUNNER_ENABLED)
  return dsFileRunnerBinding == &task && task.installed && task.integration && !task.integration->owner.generationScratchActive && setupDone && !Device.serialMode &&
    isMidiUsingDIN() && operatingMode == modePerformance && displayMode == displayNormal &&
    !userFirmwareActive && !controlModeActive && !dsOrdinarySequencerServicing;
#else
  (void)task;
  return false;
#endif
}

void dsFileRunnerService() {
#if defined(LINN_DESKTOP) || defined(DS_FILE_RUNNER_ENABLED)
  if (!dsFileRunnerBinding || dsFileRunnerServicing || !dsFileRunnerCanStart(*dsFileRunnerBinding)) return;
  DsFileStorage& task = *dsFileRunnerBinding;
  dsFileRunnerServicing = true;
  if (task.orderedFault && task.integration && task.integration->mode.engine) {
    if (task.orderedOwner && task.orderedOwner->active && task.orderedOwner->fault)
      dsSurfaceOrderedOwnerAbort(*task.orderedOwner, true);
    DsEngine& engine = *task.integration->mode.engine;
    if (engine.runtime.notes.panic) dsMidiServiceNotes(engine.runtime.notes, 64);
    if (engine.virtualNotes && engine.virtualCv && engine.virtualNotes->panic)
      dsVirtualCvNotesService(*engine.virtualNotes, *engine.virtualCv, 64, micros());
    if (task.orderedOwner && !task.orderedOwner->active && !task.orderedBankCleared && engine.virtualCv &&
        (!engine.virtualNotes || !engine.virtualNotes->activeCount) &&
        (!engine.asyncEngine || !engine.asyncEngine->virtualClock)) {
      DsVirtualBankClearTask& clear = task.orderedOwner->endBank;
      if (!clear.active && !clear.fault)
        dsVirtualBankClearAbortBegin(clear, *engine.virtualCv, NULL, micros(), true);
      if (clear.active && dsVirtualBankClearAbortPoll(clear, true) == DS_TIMELINE_ACCEPTED)
        task.orderedBankCleared = true;
    }
  }
  if (task.status == DS_FILE_STORAGE_PENDING)
    dsFileStorageService(task, micros(), 64, false, dsSurfacePlayback == DS_SURFACE_STOPPED);
  if (task.orderedOwner && task.orderedCheckpoint && !task.orderedFault &&
      task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_DONE &&
      !dsIntegrationRunnerOrderedExitTransition(*task.integration)) {
    DsTimelineResult ordered = (!task.orderedOwner->active || task.orderedOwner->fault) ? DS_TIMELINE_FAULT : DS_TIMELINE_WAIT;
    if (task.orderedOwner->active && !task.orderedOwner->fault && task.orderedOwner->capture.scannerSealed)
      ordered = dsSurfaceOrderedOwnerService(*task.orderedOwner,
        task.orderedOwner->capture.scannerWatermark, true);
    if (ordered == DS_TIMELINE_FAULT || ordered == DS_TIMELINE_INVALID) {
      if (!task.orderedOwner->active && task.integration && task.integration->mode.engine) {
        DsMode& mode = task.integration->mode;
        mode.phase = DS_MODE_FAULT; mode.engine->runtime.fault = true;
        dsRuntimeBeginPanic(mode.engine->runtime);
        if (mode.engine->virtualNotes) dsMidiBeginPanic(*mode.engine->virtualNotes);
      }
      task.orderedFault = true;
      if (task.status == DS_FILE_STORAGE_SAVING) dsSlotCheckpointCancel(*task.save);
      else task.status = DS_FILE_STORAGE_FAILED;
    }
  }
  if (task.status >= DS_FILE_STORAGE_SAVING && task.status <= DS_FILE_STORAGE_DELETING) {
    boolean delivered = dsMidiDinOutputDrained();
    if (task.status == DS_FILE_STORAGE_LOADING &&
        dsIntegrationRunnerServiceOrderedExitForFile(*task.integration, micros(), 64, delivered, true)) {
      // The ordered exit owns mode service until the workspace is restored.
    } else if (task.status == DS_FILE_STORAGE_SAVING && task.orderedCheckpoint &&
        task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_WAIT)
      dsOrderedCheckpointService(*task.orderedCheckpoint, micros(), 64, delivered, true);
    else if (!task.orderedFault && !(task.status == DS_FILE_STORAGE_SAVING && task.orderedCheckpoint &&
               task.orderedCheckpoint->status == DS_ORDERED_CHECKPOINT_FAILED))
      dsIntegrationService(*task.integration, micros(), 64, delivered, true);
    delivered = dsMidiDinOutputDrained();
    dsFileStorageService(task, micros(), 64, delivered, true);
  }
  dsFileRunnerServicing = false;
#endif
}
