/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static DsStockFileSurface* dsStockFileSurfaceFor(const DsMode& mode) {
  return dsFileActionBinding.stockManaged && dsFileActionBinding.mode == &mode ?
    (DsStockFileSurface*)dsFileActionBinding.context : NULL;
}

static DsSongSettingsImage& dsStockFileBeginImage(DsStockFileSurface& files) {
  files.image.inUse = false;
  return files.image;
}

static void dsStockFileBeginDeferred(const DsMode& mode) {
  DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  if (files) files->deferredValues[0] = 0;
}

bool dsStockFileSurfaceAttached(const DsMode& mode) {
  return dsStockFileSurfaceFor(mode) != NULL;
}

bool dsStockFileSurfaceBusy(const DsMode& mode) {
  const DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  return files && files->library->busy;
}

bool dsStockFileSongLocked(const DsMode& mode) {
  const DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  return files && (files->library->busy || files->file.status == DS_STOCK_FILE_APPLY_FAILED);
}

static bool dsStockFileSurfaceAvailable(void* context, byte action) {
  const DsStockFileSurface& files = *(DsStockFileSurface*)context;
  return (action <= DS_FILE_NEW || dsPanelFileIsPreference(action + DS_FILE_ACTION_START)) &&
    files.library->status == DS_STOCK_LIBRARY_READY;
}

static byte& dsStockFilePreference(DsStockLibraryPreferences& preferences, byte selected) {
  if (selected >= DS_FILE_DASHBOARD_FIRST) return preferences.dashboards[selected - DS_FILE_DASHBOARD_FIRST];
  if (selected >= DS_FILE_ENCODER_FIRST) return preferences.encoders[selected - DS_FILE_ENCODER_FIRST];
  if (selected == DS_FILE_STARTUP_SELECTION) return preferences.startup;
  if (selected == DS_FILE_NOTIFICATION_SELECTION) return preferences.notifications;
  return selected == DS_FILE_SYNC_SELECTION ? preferences.syncViews : preferences.preview;
}

static byte dsStockFileCommittedChoice(const DsStockLibrary& library, byte selected) {
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  return dsStockLibraryGlobals(library, preferences, masks) ? dsStockFilePreference(preferences, selected) : 0;
}

static byte dsStockFileChoice(const DsMode& mode, byte selected) {
  const DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  return mode.panel->fileChoice ? mode.panel->fileChoice :
    files ? dsStockFileCommittedChoice(*files->library, selected) : 0;
}

static DsFileProgress dsStockFileSurfaceProgress(void* context) {
  const DsStockFileSurface& files = *(DsStockFileSurface*)context;
  if (files.library->busy) return DS_FILE_WORKING;
  switch (files.file.status) {
    case DS_STOCK_FILE_DONE: return DS_FILE_DONE;
    case DS_STOCK_FILE_EMPTY: return DS_FILE_EMPTY;
    case DS_STOCK_FILE_IO: return DS_FILE_FAILED;
    case DS_STOCK_FILE_INVALID: return DS_FILE_INVALID;
    case DS_STOCK_FILE_UNSUPPORTED: return DS_FILE_UNSUPPORTED;
    case DS_STOCK_FILE_APPLY_FAILED: return DS_FILE_RECOVERY;
    case DS_STOCK_FILE_CANCELLED: return DS_FILE_CANCELLED;
    default: return DS_FILE_READY;
  }
}

static void dsStockFileSurfaceFinish(const DsStockFileSurface& files) {
  // Time spent stopped in a file operation produces no transport pulses.
  dsSurfaceRebaseStoppedClock(*files.mode->engine, micros());
  dsSurfaceDirty = true;
}

static bool dsStockFileSurfaceCancel(void* context) {
  DsStockFileSurface& files = *(DsStockFileSurface*)context;
  if (!dsStockFileCancel(files.file)) return false;
  files.preferencePending = 0;
  if (files.mode->panel->songExit) files.mode->panel->songExit = DS_SONG_EXIT_CHOOSE;
  dsStockFileSurfaceFinish(files);
  return true;
}

static DsPanelResult dsStockFileSurfaceAdmit(const DsStockFileSurface& files) {
  DsMode& mode = *files.mode;
  if (!dsSurfaceActive() || dsSurfaceMode != &mode) return DS_PANEL_INVALID;
  DsEngine& engine = *mode.engine;
  if (dsSurfacePlayback != DS_SURFACE_STOPPED) return DS_PANEL_STOP_REQUIRED;
  if (dsStockFileSongLocked(mode) || dsSurfaceRuntimeBusy() || mode.directGeneratorPending || mode.chordEditor ||
      mode.grid->timelinePending ||
      mode.panel->stripActive || mode.midiStopPending || mode.midiTransportActive || mode.midiResumePending ||
      (mode.asyncEngine && (mode.asyncEngine->runtime.midiClock || mode.asyncEngine->runtime.midiSyncLost)) ||
      (mode.deferredPanel && (mode.deferredPanel->state == DS_DEFER_SESSION_EDITING ||
       mode.deferredPanel->state == DS_DEFER_SESSION_COMMITTING))) return DS_PANEL_BUSY;
  for (uint16_t owner : mode.grid->owner) if (owner) return DS_PANEL_BUSY;
  return dsSurfaceEndPreview(mode, micros()) && dsSongStateQuiescent(engine, false, true) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
}

static bool dsStockFileRequestExit(DsStockFileSurface& files, bool newSong);

static DsPanelResult dsStockFileSurfaceStart(void* context, byte action, byte slot) {
  byte selected = action + DS_FILE_ACTION_START;
  bool preferenceSelected = dsPanelFileIsPreference(selected);
  if (preferenceSelected ? !slot || slot > dsPanelFileChoiceLimit(selected) : slot >= DS_STOCK_LIBRARY_SLOTS)
    return DS_PANEL_INVALID;
  DsStockFileSurface& files = *(DsStockFileSurface*)context;
  DsPanelResult admission = dsStockFileSurfaceAdmit(files);
  if (admission != DS_PANEL_APPLIED) return admission;
  if (action == DS_FILE_NEW) return dsStockFileRequestExit(files, true) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
  DsMode& mode = *files.mode;
  DsEngine& engine = *mode.engine;
  if (preferenceSelected) {
    DsStockLibraryPreferences preferences;
    DsMemorySource masks;
    if (!dsStockLibraryGlobals(*files.library, preferences, masks)) return DS_PANEL_ERROR;
    byte& preference = dsStockFilePreference(preferences, selected);
    if (preference == slot) return DS_PANEL_IGNORED;
    preference = slot;
    if (!dsStockLibraryGlobalsBegin(*files.library, files.file, preferences, masks, engine)) return DS_PANEL_ERROR;
    files.preferencePending = selected;
    return DS_PANEL_APPLIED;
  }
  bool began = action == DS_FILE_SAVE ? dsStockLibrarySaveBegin(*files.library, files.file, slot, engine, *mode.stockRecords,
                   dsStockFileBeginImage(files), files.scratch) :
    action == DS_FILE_LOAD ? dsStockLibraryLoadBegin(*files.library, files.file, slot, engine, dsStockFileBeginImage(files)) :
      dsStockLibraryDeleteBegin(*files.library, files.file, slot, engine);
  return began ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

static bool dsStockFileRequestExit(DsStockFileSurface& files, bool newSong) {
  DsMode& mode = *files.mode;
  DsPanelState& panel = *mode.panel;
  if (panel.songExit) return true;
  if (mode.midiInputQueue.servicing || mode.midiTimelineServicing || dsStockFileSurfaceBusy(mode) ||
      mode.chordEditor || panel.stripActive || !dsSurfaceRequestStop()) return false;
  files.newSong = newSong;
  panel.fileConfirm = false;
  panel.fileResult = DS_PANEL_IGNORED;
  panel.songExit = DS_SONG_EXIT_STOP;
  panel.infoStartMillis = millis();
  dsSurfaceDirty = true;
  return true;
}

static void dsStockFileExitKey(DsMode& mode, DsPanelKey key) {
  DsPanelState& panel = *mode.panel;
  if (key == DS_PANEL_K1) {
    DsStockFileSurface& files = *dsStockFileSurfaceFor(mode);
    if (files.newSong && files.file.status != DS_STOCK_FILE_APPLY_FAILED)
      files.file.status = DS_STOCK_FILE_CANCELLED;
    files.newSong = false;
    panel.songExit = DS_SONG_EXIT_IDLE;
    panel.fileConfirm = false;
  }
  else if (panel.songExit != DS_SONG_EXIT_CHOOSE) return;
  else if (key == DS_PANEL_K2) panel.songExit = DS_SONG_EXIT_LEAVE;
  else if (key == DS_PANEL_K3) {
    if (panel.fileConfirm) {
      panel.fileResult = dsFileActionsStart(mode, DS_FILE_SAVE, panel.fileSlot);
      if (panel.fileResult == DS_PANEL_APPLIED) panel.songExit = DS_SONG_EXIT_SAVE;
      panel.fileConfirm = false;
    }
    else panel.fileConfirm = true;
    panel.infoStartMillis = millis();
  }
  else if (key == DS_PANEL_MINUS || key == DS_PANEL_PLUS) {
    panel.fileSlot = constrain((int)panel.fileSlot + (key == DS_PANEL_PLUS ? 1 : -1), 0, DS_STOCK_TEMPLATE_SLOT);
    panel.fileConfirm = false;
    panel.fileResult = DS_PANEL_IGNORED;
  }
  dsSurfaceDirty = true;
}

static DsPanelResult dsStockFileSurfaceMasks(DsMode& mode, bool load) {
  DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  if (!files) return DS_PANEL_UNSUPPORTED;
  DsPanelResult admission = dsStockFileSurfaceAdmit(*files);
  if (admission != DS_PANEL_APPLIED) return admission;
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  if (!dsStockLibraryGlobals(*files->library, preferences, masks)) return DS_PANEL_ERROR;
  if (load) {
    if (!masks.bytes) return DS_PANEL_UNSUPPORTED;
    if (!dsMaskBankDecode(*mode.engine, masks.bytes, masks.length)) return DS_PANEL_ERROR;
    dsModeRememberMasks(mode);
    return DS_PANEL_APPLIED;
  }
  DsSongSettingsImage& image = dsStockFileBeginImage(*files);
  if (!dsMaskBankEncode(*mode.engine, image.masks, sizeof(image.masks))) return DS_PANEL_ERROR;
  masks = {files->image.masks, sizeof(files->image.masks)};
  return dsStockLibraryGlobalsBegin(*files->library, files->file, preferences, masks, *mode.engine) ?
    DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

static DsFileProgress dsStockFileSurfaceMaskSaveProgress(const DsMode& mode) {
  DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  if (!files || files->file.replacementMasks != files->image.masks) return DS_FILE_READY;
  return dsStockFileSurfaceProgress(files);
}

static void dsStockFileSurfaceService(void* context);

static bool dsStockFileSurfaceAttach(DsStockFileSurface& files, DsMode& mode, DsStockLibrary& library,
                                     DsStockSongRecords& records) {
  DsStockLibraryPreferences preferences;
  DsMemorySource masks;
  if (files.mode || mode.stockRecords || mode.mappedEventGrid || library.busy || !dsSurfaceActive() || dsSurfaceMode != &mode ||
      !dsStockLibraryGlobals(library, preferences, masks) ||
      !dsFileActionsInstall(mode, &files, dsStockFileSurfaceAvailable, dsStockFileSurfaceStart,
                            dsStockFileSurfaceProgress, dsStockFileSurfaceCancel, dsStockFileSurfaceService)) return false;
  files.mode = &mode;
  files.library = &library;
  mode.stockRecords = &records;
  mode.mappedEventGrid = &dsWorkspaceArena.dreamsequence.mappedEventGrid;
  files.file = {};
  files.preferencePending = 0;
  mode.panel->syncViews = preferences.syncViews == 2;
  mode.panel->previewNotes = preferences.preview == 2;
  mode.panel->notifications = preferences.notifications;
  memcpy(mode.panel->encoders, preferences.encoders, sizeof(preferences.encoders));
  memcpy(mode.panel->dashboards, preferences.dashboards, sizeof(preferences.dashboards));
  dsFileActionBinding.stockManaged = true;
  return true;
}

bool dsStockFileSurfaceDetach(DsMode& mode) {
  DsStockFileSurface* files = dsStockFileSurfaceFor(mode);
  if (!files) return true;
  if (files->library->busy || !dsFileActionsRemove(mode, files)) return false;
  files->mode = NULL;
  dsChordQuickUnbind(mode);
  mode.chordEditor = NULL;
  mode.mappedEditor = NULL;
  mode.mappedEventGrid = NULL;
  mode.stockRecords = NULL;
  return true;
}

static void dsStockFileSurfaceService(void* context) {
  DsStockFileSurface& files = *(DsStockFileSurface*)context;
  DsMode& mode = *files.mode;
  DsPanelState& panel = *mode.panel;
  if (!files.library->busy) {
    if (panel.songExit == DS_SONG_EXIT_LEAVE) {
      dsModeRequestExit(mode);
      return;
    }
    if (panel.songExit != DS_SONG_EXIT_STOP) return;
    if (dsSurfacePlayback != DS_SURFACE_FAULT && !dsStockFileSongLocked(mode) &&
        dsStockFileSurfaceAdmit(files) != DS_PANEL_APPLIED) return;
    panel.songExit = !dsStockFileSongLocked(mode) && dsStockLibraryCaptureBegin(*files.library, files.file, DS_STOCK_NO_EXTENT,
      *mode.engine, *mode.stockRecords, dsStockFileBeginImage(files), files.scratch) ? DS_SONG_EXIT_CHECK : DS_SONG_EXIT_CHOOSE;
    dsSurfaceDirty = true;
    return;
  }
  const bool applying = files.file.status == DS_STOCK_FILE_APPLY;
  const bool saving = files.file.status == DS_STOCK_FILE_PUBLISH && files.file.writer.write;
  const bool savingMasks = files.file.replacementMasks == files.image.masks;
  DsEngine& engine = *mode.engine;
  DsStockFileStatus status = dsStockFileService(files.file, engine, *mode.stockRecords, files.image, files.scratch);
  if (status < DS_STOCK_FILE_DONE) return;
  if (status == DS_STOCK_FILE_DONE) {
    if (applying) {
      dsGridCancel(*mode.grid);
      files.savedCrc = files.file.reader.cursor.crc;
    }
    if (saving) files.savedCrc = files.file.writer.cursor.crc;
    if (applying || saving || savingMasks) dsModeRememberMasks(mode);
    if (files.preferencePending == DS_FILE_SYNC_SELECTION) panel.syncViews = files.file.preferences.syncViews == 2;
    if (files.preferencePending == DS_FILE_PREVIEW_SELECTION) panel.previewNotes = files.file.preferences.preview == 2;
    if (files.preferencePending == DS_FILE_NOTIFICATION_SELECTION) {
      panel.notifications = files.file.preferences.notifications;
      panel.noticeKind = DS_NOTICE_NONE;
    }
    if (files.preferencePending >= DS_FILE_DASHBOARD_FIRST)
      memcpy(panel.dashboards, files.file.preferences.dashboards, sizeof(panel.dashboards));
    else if (files.preferencePending >= DS_FILE_ENCODER_FIRST)
      memcpy(panel.encoders, files.file.preferences.encoders, sizeof(panel.encoders));
  }
  files.preferencePending = 0;
  if (panel.songExit == DS_SONG_EXIT_CHECK || panel.songExit == DS_SONG_EXIT_SAVE)
    panel.songExit = status == DS_STOCK_FILE_DONE && files.file.writer.cursor.crc == files.savedCrc ?
      DS_SONG_EXIT_LEAVE : DS_SONG_EXIT_CHOOSE;
  dsStockFileSurfaceFinish(files);
}
