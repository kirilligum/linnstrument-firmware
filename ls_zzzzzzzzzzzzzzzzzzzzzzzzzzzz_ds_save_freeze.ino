/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// The caller owns mode and its storage until the surface is rebound or exited.
static boolean dsModeCheckpointEditorsIdle(const DsMode& mode) {
  if (mode.liveShift || mode.liveChord || mode.maskTransfer || mode.copyQueueCount || mode.copySource) return false;
  if (mode.mappedShift && mode.mappedShift->status != DS_MAPPED_SHIFT_IDLE &&
      mode.mappedShift->status != DS_MAPPED_SHIFT_DONE) return false;
  if (mode.mappedEvent && mode.mappedEvent->status != DS_MAPPED_EVENT_IDLE &&
      mode.mappedEvent->status != DS_MAPPED_EVENT_DONE) return false;
  if ((mode.mappedShift || mode.mappedEvent || mode.mappedEventGrid || mode.mappedEditor) &&
      (!mode.mappedPhase || mode.mappedPhase->publishBarrier || mode.mappedPhase->owner)) return false;
  if (mode.mappedEventGrid) {
    const DsMappedEventGrid& grid = *mode.mappedEventGrid;
    if (grid.mode != &mode || (grid.status != DS_MAPPED_GRID_IDLE && grid.status != DS_MAPPED_GRID_READY) ||
        grid.metadataPinned || grid.reader.backing.snapshot || grid.copyHeld || grid.copyCount || grid.copyRunning ||
        (mode.mappedEditor && mode.mappedEditor != &grid.editor)) return false;
  }
  if (mode.mappedEditor) {
    const DsMappedEventEditor& editor = *mode.mappedEditor;
    if (editor.mode != &mode || (editor.status != DS_MAPPED_EDITOR_CLEAN && editor.status != DS_MAPPED_EDITOR_DIRTY) ||
        editor.metadataPinned || editor.reader.backing.snapshot) return false;
  }
  return true;
}

static boolean dsModeFreeze(DsMode& mode, boolean checkpoint) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE ||
      dsSurfacePlayback != DS_SURFACE_STOPPED || !mode.engine || !mode.grid || !mode.panel ||
      dsSurfaceRuntimeBusy() || (mode.asyncEngine && mode.asyncEngine->runtime.timelineOwned) ||
      mode.midiInputSelected || mode.liveShiftServicing || mode.directGeneratorPending || mode.storageFence ||
      mode.midiStopPending || mode.midiTransportActive || mode.midiResumePending ||
      !dsModeCheckpointEditorsIdle(mode) ||
      (!checkpoint && mode.mappedEditor && mode.mappedEditor->status == DS_MAPPED_EDITOR_DIRTY) ||
      (mode.deferredPanel && (mode.deferredPanel->state == DS_DEFER_SESSION_EDITING ||
        mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING || mode.deferredPanel->pending.owner)) ||
      dsModeMasksDirty(mode) || !dsSongStateQuiescent(*mode.engine, false, true)) return false;
  for (byte i = 0; i < 4; ++i) if (mode.panel->held[i]) return false;
  for (uint16_t i = 0; i < 128; ++i) if (mode.grid->owner[i]) return false;
  dsSurfaceUnbind(mode);
  return true;
}

boolean dsModeFreezeForSave(DsMode& mode) { return dsModeFreeze(mode, false); }
boolean dsModeFreezeForCheckpoint(DsMode& mode) { return dsModeFreeze(mode, true); }
