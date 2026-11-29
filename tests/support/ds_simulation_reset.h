/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Included after the sketch by hosts that reboot an instance in place.
static void dsResetSimulationState() {
  dsStockSerial = {};
  dsDiagnostics = {};
  dsModeSelector = {};
  dsFileActionBinding = {};
  dsSurfaceMode = NULL;
  dsTouchCaptureBinding = NULL;
  dsVirtualPulseBinding = NULL;
  dsVirtualPulseBoundBank = NULL;
  dsSurfaceDirty = false;
  dsSurfaceLastPaint = 0;
  dsSurfacePlayback = DS_SURFACE_STOPPED;
  dsSurfaceRuntimeServicing = false;
  dsSurfaceLastService = 0;
  dsOrdinarySequencerServicing = false;
  dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
  new (&dsWorkspaceArena.ordinary) DsOrdinaryWorkspace;
}
