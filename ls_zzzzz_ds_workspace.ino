/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#include <new>
#include <stdint.h>

// Do not dereference coordinators until their entire object is known to be
// outside the union: changing the active member would end their lifetime.
boolean dsWorkspaceOutsideArena(const void* object, size_t length) {
  uintptr_t start = (uintptr_t)object;
  uintptr_t arena = (uintptr_t)&dsWorkspaceArena;
  if (!object || length > UINTPTR_MAX - start) return false;
  return start + length <= arena || start >= arena + sizeof(dsWorkspaceArena);
}

boolean dsWorkspaceEventObject(const DsMode& mode, const void* object, size_t length) {
  if (dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE || mode.engine != &workspace.engine ||
      mode.grid != &workspace.grid || mode.panel != &workspace.panel) return false;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if ((object == &workspace.mappedShift && length == sizeof(workspace.mappedShift)) ||
      (object == &workspace.mappedEvent && length == sizeof(workspace.mappedEvent))) return true;
#endif
  return (object == &workspace.mappedEventGrid && length == sizeof(workspace.mappedEventGrid)) ||
    (object == &workspace.mappedEventGrid.editor && length == sizeof(workspace.mappedEventGrid.editor)) ||
    (object == &workspace.chordEditor.task && length == sizeof(workspace.chordEditor.task));
}

boolean dsWorkspacePanelObject(const DsMode& mode, const void* object, size_t length) {
  if (dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE || dsSurfaceMode != &mode || mode.phase != DS_MODE_ACTIVE)
    return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (mode.engine != &workspace.engine || mode.grid != &workspace.grid || mode.panel != &workspace.panel) return false;
  return (object == &workspace.panelScratch && length == sizeof(workspace.panelScratch)) ||
    (object == &workspace.deferredPanel && length == sizeof(workspace.deferredPanel));
}

boolean dsWorkspaceTransferInit(DsWorkspaceTransfer& transfer) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      (dsWorkspaceOwner != DS_WORKSPACE_ORDINARY && dsWorkspaceOwner != DS_WORKSPACE_RESERVED)) return false;
  transfer.phase = DS_TRANSFER_IDLE;
  transfer.cursor = 0;
  transfer.mode = NULL;
  return true;
}

static void dsWorkspaceInitialize(DsWorkspaceTransfer& transfer, DsMode* mode) {
  new (&dsWorkspaceArena.dreamsequence) DsWorkspace;
  transfer.mode = mode;
  transfer.cursor = 0;
  transfer.phase = DS_TRANSFER_INITIALIZING;
  dsWorkspaceOwner = DS_WORKSPACE_INITIALIZING;
}

// The caller must have stopped all ordinary mapping consumers and confirmed
// that the cleanup's note-offs have physically left the unchanged MIDI route.
boolean dsWorkspaceBeginTakeover(DsWorkspaceTransfer& transfer, DsMode& mode,
                                 boolean ordinaryReleased) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      !dsWorkspaceOutsideArena(&mode, sizeof(mode)) || transfer.phase != DS_TRANSFER_IDLE ||
      mode.phase != DS_MODE_ENTERING || mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE ||
      mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE ||
      dsWorkspaceOwner != DS_WORKSPACE_RESERVED || !ordinaryReleased || Device.serialMode) return false;
  dsWorkspaceInitialize(transfer, &mode);
  return true;
}

// A unit is one byte, capped so callers can schedule the work around scanning.
boolean dsWorkspaceServiceTakeover(DsWorkspaceTransfer& transfer, uint16_t budget) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      transfer.phase != DS_TRANSFER_INITIALIZING || dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      !budget || budget > 512) return false;
  size_t remaining = sizeof(DsWorkspace) - transfer.cursor;
  uint16_t work = remaining < budget ? remaining : budget;
  memset((byte*)&dsWorkspaceArena.dreamsequence + transfer.cursor, 0, work);
  transfer.cursor += work;
  if (transfer.cursor == sizeof(DsWorkspace)) {
    transfer.phase = DS_TRANSFER_READY;
  }
  return true;
}

// The caller prepares the engine and any initial song state while all surface
// and scheduler dispatch is stopped. Only this publishes the arena to DS.
boolean dsWorkspaceActivate(DsWorkspaceTransfer& transfer, DsMode& mode) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      !dsWorkspaceOutsideArena(&mode, sizeof(mode)) || transfer.mode != &mode ||
      transfer.phase != DS_TRANSFER_READY || dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      mode.phase != DS_MODE_ENTERING || mode.ordinaryCleanup.phase != DS_ORDINARY_CLEANUP_DONE ||
      mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE ||
      Device.serialMode) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (!workspace.engine.randomDraw || workspace.engine.runtime.fault || workspace.engine.runtime.asyncOwned ||
      workspace.engine.runtime.notes.panic || workspace.engine.runtime.notes.activeCount ||
      workspace.engine.randomOwner) return false;
  dsModeQuarantineSurfaceTouches();
  dsGridCancel(workspace.grid);
  dsPanelInit(workspace.panel);
  mode.engine = &workspace.engine;
  mode.grid = &workspace.grid;
  mode.panel = &workspace.panel;
  memcpy(mode.maskBaseline, workspace.engine.scaleMasks, sizeof(mode.maskBaseline));
  memcpy(mode.maskPresetBaseline, workspace.engine.scaleMaskPresets, sizeof(mode.maskPresetBaseline));
  mode.phase = DS_MODE_ACTIVE;
  transfer.phase = DS_TRANSFER_ACTIVE;
  dsWorkspaceOwner = DS_WORKSPACE_DREAMSEQUENCE;
  return true;
}

static void dsWorkspaceBeginOrdinaryRestore(DsWorkspaceTransfer& transfer) {
  new (&dsWorkspaceArena.ordinary) DsOrdinaryWorkspace;
  transfer.cursor = 0;
  transfer.phase = DS_TRANSFER_RESTORING;
  dsWorkspaceOwner = DS_WORKSPACE_RESTORING;
}

// Cancel before publishing the workspace. No DS producer may have run.
boolean dsWorkspaceCancelTakeover(DsWorkspaceTransfer& transfer, DsMode& mode) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      !dsWorkspaceOutsideArena(&mode, sizeof(mode)) || transfer.mode != &mode ||
      mode.phase != DS_MODE_ENTERING ||
      dsWorkspaceOwner != DS_WORKSPACE_INITIALIZING ||
      (transfer.phase != DS_TRANSFER_INITIALIZING && transfer.phase != DS_TRANSFER_READY)) return false;
  dsWorkspaceBeginOrdinaryRestore(transfer);
  return true;
}

// Exit has two separate barriers: note-offs must leave the unchanged MIDI
// route, and every non-mode producer or callback must be stopped by its owner.
boolean dsWorkspaceBeginRestore(DsWorkspaceTransfer& transfer, DsMode& mode,
                                boolean outputDelivered, boolean producersStopped) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      !dsWorkspaceOutsideArena(&mode, sizeof(mode)) || transfer.mode != &mode ||
      transfer.phase != DS_TRANSFER_ACTIVE || dsWorkspaceOwner != DS_WORKSPACE_DREAMSEQUENCE ||
      mode.phase != DS_MODE_RESTORE_READY || mode.storageFence || mode.liveShift || mode.liveChord || mode.chordEditor || mode.mappedShift || mode.mappedEvent || mode.mappedEditor || mode.mappedEventGrid || dsSurfaceRuntimeBusy() || !outputDelivered || !producersStopped) return false;
  DsWorkspace& workspace = dsWorkspaceArena.dreamsequence;
  if (mode.engine != &workspace.engine || mode.grid != &workspace.grid || mode.panel != &workspace.panel ||
      workspace.engine.runtime.notes.activeCount || workspace.engine.runtime.asyncOwned ||
      workspace.engine.runtime.lattice.enabled || workspace.engine.randomOwner ||
      workspace.engine.chord.pendingCount || workspace.engine.cvPending.active ||
      workspace.generatorEvent.pending || workspace.eventAdapter.triggerPending ||
      workspace.eventAdapter.pulseSource || workspace.eventAdapter.pulseResume ||
      workspace.eventAdapter.randomPending || workspace.eventAdapter.shufflePending ||
      workspace.eventAdapter.standaloneLease ||
      workspace.eventAdapter.parameter.task.status == DS_PARAM_EVENT_RUNNING)
    return false;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (workspace.rotation.status >= DS_CHORD_ROTATION_BEGIN && workspace.rotation.status <= DS_CHORD_ROTATION_COMMIT)
    return false;
#endif
  for (byte i = 0; i < 3; ++i) if (workspace.engine.tracks[i].pending.count) return false;
  mode.engine = NULL;
  mode.grid = NULL;
  mode.panel = NULL;
  mode.asyncEngine = NULL;
  mode.storageBoot = NULL;
  dsWorkspaceBeginOrdinaryRestore(transfer);
  return true;
}

// One unit restores one mapping and, on the first split, one expression index.
// Publish ordinary ownership only after all entries are initialized.
boolean dsWorkspaceServiceRestore(DsWorkspaceTransfer& transfer, uint16_t budget) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      transfer.phase != DS_TRANSFER_RESTORING || dsWorkspaceOwner != DS_WORKSPACE_RESTORING ||
      !budget || budget > 512) return false;
  for (uint16_t work = 0; work < budget && transfer.cursor < 4096; ++work, ++transfer.cursor) {
    byte split = transfer.cursor / 2048;
    byte note = (transfer.cursor % 2048) / 16;
    byte channel = transfer.cursor % 16;
    NoteTouchMapping& mapping = noteTouchMapping[split];
    if (transfer.cursor % 2048 == 0) {
      mapping.split = split;
      mapping.noteCount = 0;
      memset(mapping.musicalTouchCount, 0, sizeof(mapping.musicalTouchCount));
      mapping.firstNote = mapping.firstChannel = -1;
      mapping.lastNote = mapping.lastChannel = -1;
      resetArpeggiatorState(split);
    }
    NoteEntry& entry = mapping.mapping[note][channel];
    entry.colRow = 0;
    entry.nextNote = entry.previousNote = -1;
    entry.nextPreviousChannel = 0;
    if (split == LEFT) resetMidiExpressionEntry(dsWorkspaceArena.ordinary.expression, channel, note);
  }
  if (transfer.cursor == 4096) {
    transfer.phase = DS_TRANSFER_RESTORED;
    dsWorkspaceOwner = DS_WORKSPACE_RESERVED;
  }
  return true;
}

boolean dsWorkspaceFinishExit(DsWorkspaceTransfer& transfer, DsMode& mode) {
  if (!dsWorkspaceOutsideArena(&transfer, sizeof(transfer)) ||
      !dsWorkspaceOutsideArena(&mode, sizeof(mode)) || transfer.mode != &mode ||
      transfer.phase != DS_TRANSFER_RESTORED || dsWorkspaceOwner != DS_WORKSPACE_RESERVED ||
      mode.phase != DS_MODE_RESTORE_READY || mode.sequencerCleanup.phase != DS_SEQ_CLEANUP_DONE ||
      mode.engine || mode.grid || mode.panel || mode.asyncEngine || mode.liveShift || mode.liveChord || mode.chordEditor || mode.mappedShift || mode.mappedEvent || mode.mappedEditor || mode.mappedEventGrid)
    return false;
  dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
  dsSequencerCleanupRestore(mode.sequencerCleanup);
  dsModeInit(mode);
  transfer.mode = NULL;
  return true;
}
