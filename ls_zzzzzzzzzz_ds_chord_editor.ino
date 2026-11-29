/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static boolean dsChordEditorHeld(DsMode& mode, byte column, byte row, byte& pattern, byte& step, byte& kind) {
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || !mode.engine || !mode.grid ||
      mode.chordEditor || mode.liveChord || mode.grid->view != DS_GRID_CHORD || mode.grid->viewHeld ||
      mode.grid->maskEditing || mode.grid->timelineHeld || (mode.mappedEventGrid && mode.mappedEventGrid->active) ||
      column < 1 || column > 14 || row > 7 || mode.storageFence || dsModeStoragePending(mode) ||
      dsStockFileSongLocked(mode)) return false;
  uint16_t held = mode.grid->owner[(column - 1) * 8 + row];
  kind = held & 7u;
  pattern = (held >> 3) & 3u;
  step = (held >> 5) & 15u;
  return (kind == 1 || kind == 2) && mode.engine->chord.steps[pattern][step] == column &&
    mode.engine->harmony.scale >= 1 && mode.engine->harmony.scale <= 9;
}

boolean dsChordEditorBegin(DsMode& mode, byte column, byte row) {
  byte pattern, step, kind;
  if (!dsChordEditorHeld(mode, column, row, pattern, step, kind)) return false;
  DsChordEditor& editor = dsWorkspaceArena.dreamsequence.chordEditor;
  memset(&editor, 0, sizeof(editor));
  if (!mode.stockRecords) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (!mode.storageBoot || mode.engine->chordLookup != dsChordSnapshotLookup || !mode.engine->chordLookupContext)
      return false;
    DsChordSnapshotReader& reader = *(DsChordSnapshotReader*)mode.engine->chordLookupContext;
    if (reader.snapshot != &mode.storageBoot->stores[1] || reader.chordOffset != 0 ||
        reader.snapshot->status != DS_SNAPSHOT_READY) return false;
    dsLiveChordRotationInit(editor.task);
    if (!dsModeAttachLiveChord(mode, editor.task)) return false;
    editor.reader = reader;
#else
    return false;
#endif
  }
  editor.scale = mode.engine->harmony.scale;
  editor.pattern = pattern;
  editor.degree = column;
  editor.step = step;
  editor.status = DS_CHORD_EDITOR_LOADING;
  mode.chordEditor = &editor;
  if (kind == 2) dsGridKeepChord(*mode.grid, column, row);
  return true;
}

boolean dsChordQuickBegin(DsMode& mode, byte column, byte row) {
  if (!mode.engine || !mode.engine->chordLookup || !mode.engine->chordLookupContext) return false;
  if (!dsChordEditorBegin(mode, column, row)) return false;
  DsChordEditor& editor = *mode.chordEditor;
  editor.originalLookup = mode.engine->chordLookup;
  editor.originalLookupContext = mode.engine->chordLookupContext;
  editor.quickColumn = column;
  editor.quickRow = row;
  editor.quick = true;
  mode.engine->chordLookupContext = &editor;
  mode.engine->chordLookup = dsChordQuickLookup;
  return true;
}

static DsPanelResult dsChordQuickEnqueue(DsChordEditor* editor, int16_t action, byte scale) {
  if (editor->quickCount >= sizeof(editor->quickDeltas) / sizeof(editor->quickDeltas[0])) return DS_PANEL_BUSY;
  editor->quickDeltas[editor->quickCount] = action;
  editor->quickScales[editor->quickCount++] = scale;
  return DS_PANEL_APPLIED;
}

static boolean dsChordQuickAccepting(const DsChordEditor* editor) {
  return editor && editor->quick && !editor->quickReleased &&
    (editor->status == DS_CHORD_EDITOR_LOADING || editor->status == DS_CHORD_EDITOR_READY ||
     (editor->status == DS_CHORD_EDITOR_SAVING && editor->quickPropagating));
}

DsPanelResult dsChordQuickDelta(DsMode& mode, int16_t delta) {
  DsChordEditor* editor = mode.chordEditor;
  if (!dsChordQuickAccepting(editor)) return DS_PANEL_BUSY;
  if (!delta) return DS_PANEL_IGNORED;
  if (editor->status == DS_CHORD_EDITOR_LOADING || editor->quickCount)
    return dsChordQuickEnqueue(editor, delta, 0);
  return dsChordEditorDelta(mode, delta);
}

void dsChordQuickRelease(DsMode& mode, byte column, byte row) {
  DsChordEditor* editor = mode.chordEditor;
  if (editor && editor->quick && editor->quickColumn == column && editor->quickRow == row) {
    editor->quickReleased = true;
    if (mode.panel && mode.panel->stripActive) dsPanelStripEnd(*mode.panel, mode.panel->stripOwner);
  }
}

void dsChordQuickUnbind(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !editor->quick || !mode.engine) return;
  if (mode.panel && mode.panel->stripActive) dsPanelStripEnd(*mode.panel, mode.panel->stripOwner);
  if (mode.engine->chordLookup == dsChordQuickLookup && mode.engine->chordLookupContext == editor) {
    mode.engine->chordLookup = editor->originalLookup;
    mode.engine->chordLookupContext = editor->originalLookupContext;
  }
  editor->quick = false;
  editor->originalLookup = NULL;
  editor->originalLookupContext = NULL;
}

DsCustomChordStatus dsChordQuickLookup(void* context, byte scale, byte pattern,
                                       byte degree, byte step, uint32_t& intervals) {
  uint32_t index;
  if (!dsChordStoreIndex(scale, pattern, degree, step, index)) return DS_CUSTOM_CORRUPT;
  if (!context || !dsSurfaceActive() || !dsSurfaceMode || !dsSurfaceMode->engine ||
      dsSurfaceMode->chordEditor != context || !dsSurfaceMode->chordEditor->quick ||
      dsSurfaceMode->engine->chordLookupContext != context) return DS_CUSTOM_CORRUPT;
  DsChordEditor& editor = *(DsChordEditor*)context;
  if (editor.quickLoaded && editor.scale == scale && editor.degree == degree) {
    if (editor.pattern == pattern && editor.step == step) {
      if (editor.draftMask == dsChordEditorDefaultMask(scale, degree)) return DS_CUSTOM_DEFAULT;
      intervals = editor.draftMask;
      return DS_CUSTOM_PRESENT;
    }
  }
  if (editor.quickPropagating && editor.propagationScale == scale && editor.degree == degree) {
    if (!editor.propagationTag) return DS_CUSTOM_DEFAULT;
    intervals = editor.propagationMask;
    return DS_CUSTOM_PRESENT;
  }
  return editor.originalLookup(editor.originalLookupContext, scale, pattern, degree, step, intervals);
}

DsPanelResult dsChordPropagationStart(DsMode& mode, byte column, byte row) {
  byte pattern, step, kind;
  if (!dsChordEditorHeld(mode, column, row, pattern, step, kind)) return DS_PANEL_BUSY;
  if (mode.stockRecords) {
    if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
    byte scale = mode.engine->harmony.scale, tag = 0;
    uint32_t mask = 0;
    if (dsStockSongReadChord(*mode.stockRecords, scale, pattern, column, step, tag, mask) == DS_CUSTOM_CORRUPT)
      return DS_PANEL_ERROR;
    DsStockEditResult result = dsStockSongPropagateChord(*mode.stockRecords, scale, column, tag, mask);
    if (result == DS_STOCK_EDIT_CHANGED || result == DS_STOCK_EDIT_UNCHANGED) {
      if (kind == 2) dsGridKeepChord(*mode.grid, column, row);
      return DS_PANEL_APPLIED;
    }
    return dsStockEditPanelResult(result, DS_PANEL_CHORD_POOL_FULL);
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!mode.storageBoot) return DS_PANEL_BUSY;
  DsChordEditor& editor = dsWorkspaceArena.dreamsequence.chordEditor;
  memset(&editor, 0, sizeof(editor));
  dsLiveChordRotationInit(editor.task);
  if (!dsModeAttachLiveChord(mode, editor.task)) return DS_PANEL_BUSY;
  DsPanelResult result = dsModeRequestChordPropagation(mode, mode.engine->harmony.scale, pattern, column, step);
  if (result != DS_PANEL_APPLIED) {
    dsModeReleaseFinishedChord(mode);
    return result;
  }
  editor.status = DS_CHORD_EDITOR_SAVING;
  mode.chordEditor = &editor;
  if (kind == 2) dsGridKeepChord(*mode.grid, column, row);
  return DS_PANEL_APPLIED;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

boolean dsChordEditorClose(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || editor->status == DS_CHORD_EDITOR_SAVING) return false;
  if (mode.stockRecords) {
    dsChordQuickUnbind(mode);
    mode.chordEditor = NULL;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  else if (mode.liveChord != &editor->task || !dsModeReleaseFinishedChord(mode)) return false;
#else
  else return false;
#endif
  editor->status = DS_CHORD_EDITOR_IDLE;
  return true;
}

static uint32_t dsChordEditorDefaultMask(byte scale, byte degree) {
  short root = dsTriadInterval(scale, degree, 0);
  uint32_t mask = 0;
  for (byte i = 0; i < 3; ++i) mask |= 1ul << (dsTriadInterval(scale, degree, i) - root);
  return mask;
}

static DsCustomChordStatus dsChordEditorReadStored(const DsMode& mode, DsChordEditor& editor, byte scale,
                                                    byte& tag, uint32_t& mask) {
  if (mode.stockRecords)
    return dsStockSongReadChord(*mode.stockRecords, scale, editor.pattern, editor.degree, editor.step, tag, mask);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return dsChordSnapshotGet(editor.reader, scale, editor.pattern, editor.degree, editor.step, tag, mask);
#else
  return DS_CUSTOM_CORRUPT;
#endif
}

static DsPanelResult dsChordQuickStartPropagation(DsMode& mode, byte scale) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !editor->quick || editor->status != DS_CHORD_EDITOR_READY ||
      !editor->quickLoaded) return DS_PANEL_BUSY;
  if (mode.stockRecords) {
    if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
  }
  else {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (!editor->reader.snapshot) return DS_PANEL_BUSY;
    DsSnapshot& store = *editor->reader.snapshot;
    if (mode.storageFence || store.status != DS_SNAPSHOT_READY || dsModeStoragePending(mode)) return DS_PANEL_BUSY;
    if (store.latestBank != editor->bank || store.latestGeneration != editor->generation || store.latestCrc != editor->crc) {
      editor->status = DS_CHORD_EDITOR_CONFLICT;
      return DS_PANEL_ERROR;
    }
#else
    return DS_PANEL_UNSUPPORTED;
#endif
  }
  byte tag = 0;
  uint32_t mask = 0;
  if (scale == editor->scale) {
    tag = editor->draftTag;
    mask = editor->draftMask;
    if (mask == dsChordEditorDefaultMask(scale, editor->degree)) { tag = 0; mask = 0; }
  }
  else {
    DsCustomChordStatus source = dsChordEditorReadStored(mode, *editor, scale, tag, mask);
    if (source == DS_CUSTOM_BUSY) return DS_PANEL_BUSY;
    if (source == DS_CUSTOM_CORRUPT) return DS_PANEL_ERROR;
  }
  if (mode.stockRecords) {
    DsStockEditResult result = dsStockSongPropagateChord(*mode.stockRecords, scale, editor->degree, tag, mask);
    if (result != DS_STOCK_EDIT_CHANGED && result != DS_STOCK_EDIT_UNCHANGED)
      return dsStockEditPanelResult(result, DS_PANEL_CHORD_POOL_FULL);
    if (scale == editor->scale) {
      editor->savedTag = tag;
      editor->savedMask = tag ? mask : dsChordEditorDefaultMask(scale, editor->degree);
    }
    if (dsSurfacePlayback == DS_SURFACE_STOPPED) editor->quickPreloadPending = true;
    dsSurfaceDirty = true;
    return DS_PANEL_APPLIED;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  DsPanelResult result = dsModeRequestChordPropagationValue(mode, scale, editor->degree, tag, mask);
  if (result == DS_PANEL_APPLIED) {
    editor->propagationScale = scale;
    editor->propagationTag = tag;
    editor->propagationMask = mask;
    editor->quickPropagating = true;
    editor->status = DS_CHORD_EDITOR_SAVING;
    if (dsSurfacePlayback == DS_SURFACE_STOPPED) editor->quickPreloadPending = true;
    dsSurfaceDirty = true;
  }
  return result;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

DsPanelResult dsChordQuickPropagate(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!dsChordQuickAccepting(editor) || !mode.engine) return DS_PANEL_BUSY;
  byte scale = mode.engine->harmony.scale;
  if (scale < 1 || scale > 9) return DS_PANEL_ERROR;
  if (scale != editor->scale || editor->status == DS_CHORD_EDITOR_LOADING || editor->quickCount ||
      (editor->status == DS_CHORD_EDITOR_SAVING && editor->quickPropagating))
    return dsChordQuickEnqueue(editor, 0, scale);
  DsPanelResult result = dsChordQuickStartPropagation(mode, scale);
  return result == DS_PANEL_BUSY ? dsChordQuickEnqueue(editor, 0, scale) : result;
}

static void dsChordQuickServiceQueue(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !editor->quick) return;
  while (editor->quickCount) {
    int16_t action = editor->quickDeltas[0];
    DsPanelResult result = action ? dsChordEditorDelta(mode, action) : dsChordQuickStartPropagation(mode, editor->quickScales[0]);
    if (result == DS_PANEL_BUSY) return;
    if (result != DS_PANEL_APPLIED) {
      if (editor->status != DS_CHORD_EDITOR_CONFLICT) editor->status = DS_CHORD_EDITOR_FAILED;
      dsSurfaceDirty = true;
      return;
    }
    for (byte i = 1; i < editor->quickCount; ++i) {
      editor->quickDeltas[i - 1] = editor->quickDeltas[i];
      editor->quickScales[i - 1] = editor->quickScales[i];
    }
    --editor->quickCount;
  }
}

DsPanelResult dsChordQuickRestorePreload(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !editor->quick || !mode.engine) return DS_PANEL_UNSUPPORTED;
  if (!editor->quickPreloadApplied || dsSurfacePlayback != DS_SURFACE_STOPPED) return DS_PANEL_APPLIED;
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || Device.serialMode || dsSurfaceRuntimeBusy() || mode.liveShiftServicing)
    return DS_PANEL_BUSY;
  if (!editor->originalLookup || !editor->originalLookupContext) return DS_PANEL_ERROR;
  DsParamCall result = dsEnginePreloadFirstChord(*mode.engine, editor->originalLookup, editor->originalLookupContext);
  if (result == DS_PARAM_BUSY) return DS_PANEL_BUSY;
  if (result != DS_PARAM_READY) return DS_PANEL_ERROR;
  editor->quickPreloadApplied = false;
  editor->quickPreloadPending = false;
  return DS_PANEL_APPLIED;
}

static void dsChordQuickServicePreload(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !editor->quick || !editor->quickPreloadPending || !mode.engine) return;
  if (dsSurfacePlayback != DS_SURFACE_STOPPED) { editor->quickPreloadPending = false; return; }
  if (!dsSurfaceActive() || dsSurfaceMode != &mode || Device.serialMode || dsSurfaceRuntimeBusy() || mode.liveShiftServicing) return;
  DsParamCall result = dsEnginePreloadFirstChord(*mode.engine, mode.engine->chordLookup, mode.engine->chordLookupContext);
  if (result == DS_PARAM_BUSY) return;
  editor->quickPreloadPending = false;
  if (result == DS_PARAM_READY) editor->quickPreloadApplied = true;
  else editor->status = DS_CHORD_EDITOR_FAILED;
  dsSurfaceDirty = true;
}

void dsChordEditorService(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !mode.engine || (!mode.stockRecords && mode.liveChord != &editor->task)) return;
  if (editor->status == DS_CHORD_EDITOR_READY && editor->auditionPending) {
    DsPanelResult result = dsChordEditorAudition(mode);
    if (result != DS_PANEL_BUSY) {
      editor->auditionPending = false;
      mode.rotationFeedback = result;
      dsSurfaceDirty = true;
    }
  }
  else if (editor->status == DS_CHORD_EDITOR_LOADING) {
    if (!mode.stockRecords) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
      if (editor->reader.snapshot->status != DS_SNAPSHOT_READY || dsModeStoragePending(mode)) return;
#else
      return;
#endif
    }
    byte tag = 0;
    uint32_t mask = 0;
    DsCustomChordStatus result = dsChordEditorReadStored(mode, *editor, editor->scale, tag, mask);
    if (result == DS_CUSTOM_BUSY) return;
    if (result == DS_CUSTOM_CORRUPT) { editor->status = DS_CHORD_EDITOR_FAILED; dsSurfaceDirty = true; return; }
    if (result == DS_CUSTOM_DEFAULT) mask = dsChordEditorDefaultMask(editor->scale, editor->degree);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (!mode.stockRecords) {
      const DsSnapshot& store = *editor->reader.snapshot;
      editor->generation = store.latestGeneration;
      editor->crc = store.latestCrc;
      editor->bank = store.latestBank;
    }
#endif
    editor->savedTag = editor->draftTag = tag;
    editor->savedMask = editor->draftMask = mask;
    editor->quickLoaded = editor->quick;
    editor->status = DS_CHORD_EDITOR_READY;
    dsSurfaceDirty = true;
  }
  else if (editor->quick && editor->quickReleased && !editor->quickCount && !editor->quickPreloadPending &&
           editor->status == DS_CHORD_EDITOR_READY) {
    DsPanelResult result = dsChordEditorKey(mode, DS_PANEL_K3);
    if (result != DS_PANEL_APPLIED && result != DS_PANEL_BUSY) {
      if (mode.stockRecords) mode.rotationFeedback = result;
      if (mode.chordEditor && mode.chordEditor->status == DS_CHORD_EDITOR_READY)
        mode.chordEditor->status = DS_CHORD_EDITOR_FAILED;
      dsSurfaceDirty = true;
    }
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  else if (editor->status == DS_CHORD_EDITOR_SAVING) {
    if (editor->task.status == DS_LIVE_CHORD_DONE) {
      editor->status = DS_CHORD_EDITOR_READY;
      if (editor->quick && editor->quickPropagating) {
        DsSnapshot& store = *editor->reader.snapshot;
        if (editor->propagationScale == editor->scale) {
          editor->savedTag = editor->propagationTag;
          editor->savedMask = editor->propagationTag ? editor->propagationMask : dsChordEditorDefaultMask(editor->scale, editor->degree);
        }
        editor->generation = store.latestGeneration;
        editor->crc = store.latestCrc;
        editor->bank = store.latestBank;
        editor->quickPropagating = false;
      }
      else if (!dsChordEditorClose(mode)) editor->status = DS_CHORD_EDITOR_FAILED;
      dsSurfaceDirty = true;
    }
    else if (editor->task.status == DS_LIVE_CHORD_FAILED || editor->task.status == DS_LIVE_CHORD_CANCELLED ||
             editor->task.status == DS_LIVE_CHORD_CONFLICT) {
      editor->quickPropagating = false;
      if (editor->quick && dsSurfacePlayback == DS_SURFACE_STOPPED) editor->quickPreloadPending = true;
      editor->status = DS_CHORD_EDITOR_FAILED;
      dsSurfaceDirty = true;
    }
  }
#endif
  dsChordQuickServiceQueue(mode);
  dsChordQuickServicePreload(mode);
}

void dsChordEditorGridDown(DsMode& mode, byte column, byte row) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || editor->status != DS_CHORD_EDITOR_READY || !mode.grid || column < 1 || column > 12 || row > 1) return;
  uint16_t& owner = mode.grid->owner[(column - 1) * 8 + row];
  if (owner) return;
  editor->draftMask ^= 1ul << (column - 1 + (row ? 12 : 0));
  editor->draftTag = dsRecognizeCustomChord(editor->draftMask);
  owner = 1;
}

DsPanelResult dsChordEditorDelta(DsMode& mode, int16_t delta) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || (editor->status != DS_CHORD_EDITOR_READY &&
      !(editor->quick && editor->quickPropagating && editor->status == DS_CHORD_EDITOR_SAVING))) return DS_PANEL_BUSY;
  if (!delta) return DS_PANEL_IGNORED;
  byte tags[33];
  byte count = dsChordPresetMenu(editor->scale, editor->degree, tags, sizeof(tags));
  if (!count) return DS_PANEL_ERROR;
  byte position = 0;
  for (byte i = 0; i < count; ++i) {
    uint32_t pattern;
    if (dsCustomChordPattern(tags[i], pattern) && pattern == editor->draftMask) { position = i + 1; break; }
  }
  int selected = (int)position + delta;
  if (selected < 1) selected = 1;
  if (selected > count) selected = count;
  uint32_t mask;
  byte tag = tags[selected - 1];
  if (!dsCustomChordPattern(tag, mask)) return DS_PANEL_ERROR;
  editor->draftMask = mask;
  editor->draftTag = tag;
  if (editor->quick && dsSurfacePlayback == DS_SURFACE_STOPPED) editor->quickPreloadPending = true;
  return DS_PANEL_APPLIED;
}

DsPanelResult dsChordEditorAudition(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !mode.engine || !dsSurfaceActive() || dsSurfaceMode != &mode) return DS_PANEL_UNSUPPORTED;
  if (editor->status != DS_CHORD_EDITOR_READY || dsSurfaceRuntimeBusy() || mode.liveShiftServicing ||
      dsEngineMidiClockOnsetsBlocked(*mode.engine) ||
      mode.engine->runtime.lattice.pulsing || mode.engine->runtime.fault || mode.engine->runtime.notes.panic ||
      (mode.engine->virtualNotes && mode.engine->virtualNotes->panic) ||
      (mode.asyncEngine && (mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.active)) ||
      (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PAUSED &&
       dsSurfacePlayback != DS_SURFACE_PLAYING))
    return DS_PANEL_BUSY;
  if (mode.engine->harmony.scale != editor->scale) return DS_PANEL_ERROR;
  DsEngine& engine = *mode.engine;
  DsEngineChord& chord = engine.chord;
  if (chord.pendingCount && !chord.strum.active) return DS_PANEL_BUSY;
  byte pattern = 0, position = 0;
  boolean queued = false;
  if (!dsEngineChordTarget(engine, pattern, position, queued) || chord.voice < 1 || chord.voice > DS_VOICE_SILENT ||
      (chord.voice > 1 && chord.voice < DS_VOICE_SILENT &&
       (!engine.virtualCv || engine.virtualCv->owner != &engine || !engine.virtualNotes)))
    return DS_PANEL_ERROR;
  if (!dsSetChord(engine.harmony, editor->scale, editor->degree, true, editor->auditionMask)) return DS_PANEL_ERROR;
  chord.lastPattern = editor->pattern;
  chord.lastStep = editor->step;
  chord.hasCurrentChord = true;
  engine.serviceMicros = micros();
  return dsEngineScheduleChord(engine) == DS_SEQ_INVALID ? DS_PANEL_ERROR : DS_PANEL_APPLIED;
}

DsPanelResult dsChordEditorKey(DsMode& mode, DsPanelKey key) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor) return DS_PANEL_UNSUPPORTED;
  if (key == DS_PANEL_K1) {
    if (editor->status == DS_CHORD_EDITOR_SAVING) return DS_PANEL_BUSY;
    if (editor->quick) {
      DsPanelResult result = dsChordQuickRestorePreload(mode);
      if (result != DS_PANEL_APPLIED) return result;
    }
    return dsChordEditorClose(mode) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
  }
  if (key == DS_PANEL_K2) {
    if (!dsSurfaceActive() || dsSurfaceMode != &mode) return DS_PANEL_UNSUPPORTED;
    if (editor->status != DS_CHORD_EDITOR_READY || editor->auditionPending || !mode.engine ||
        dsEngineMidiClockOnsetsBlocked(*mode.engine) ||
        dsSurfaceRuntimeBusy() || mode.liveShiftServicing || mode.engine->runtime.lattice.pulsing ||
        mode.engine->runtime.fault || mode.engine->runtime.notes.panic ||
        (mode.engine->virtualNotes && mode.engine->virtualNotes->panic) ||
        (dsSurfacePlayback != DS_SURFACE_STOPPED && dsSurfacePlayback != DS_SURFACE_PAUSED &&
         dsSurfacePlayback != DS_SURFACE_PLAYING) || mode.engine->harmony.scale != editor->scale ||
        (mode.engine->chord.pendingCount && !mode.engine->chord.strum.active) ||
        (mode.asyncEngine && (mode.asyncEngine->runtime.servicing || mode.asyncEngine->runtime.continuation.active)))
      return DS_PANEL_BUSY;
    editor->auditionMask = editor->draftMask;
    editor->auditionPending = true;
    return DS_PANEL_APPLIED;
  }
  if (key == DS_PANEL_MINUS || key == DS_PANEL_PLUS)
    return dsChordEditorDelta(mode, key == DS_PANEL_MINUS ? -1 : 1);
  if (key != DS_PANEL_K3) return DS_PANEL_UNSUPPORTED;
  if (editor->status != DS_CHORD_EDITOR_READY || editor->auditionPending) return DS_PANEL_BUSY;
  byte tag = editor->draftTag;
  uint32_t mask = editor->draftMask;
  if (mask == dsChordEditorDefaultMask(editor->scale, editor->degree)) { tag = 0; mask = 0; }
  if (tag == editor->savedTag && (!tag || mask == editor->savedMask))
    return dsChordEditorClose(mode) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
  if (mode.stockRecords) {
    if (!dsStockSongEditReady(mode)) return DS_PANEL_BUSY;
    DsStockEditResult result = dsStockSongEditChord(*mode.stockRecords, editor->scale, editor->pattern, editor->degree,
                                                    editor->step, tag, mask);
    if (result == DS_STOCK_EDIT_CHANGED || result == DS_STOCK_EDIT_UNCHANGED)
      return dsChordEditorClose(mode) ? DS_PANEL_APPLIED : DS_PANEL_BUSY;
    return dsStockEditPanelResult(result, DS_PANEL_CHORD_POOL_FULL);
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  DsSnapshot& store = *editor->reader.snapshot;
  if (store.status != DS_SNAPSHOT_READY || dsModeStoragePending(mode)) return DS_PANEL_BUSY;
  if (store.latestBank != editor->bank || store.latestGeneration != editor->generation || store.latestCrc != editor->crc) {
    editor->status = DS_CHORD_EDITOR_CONFLICT;
    return DS_PANEL_ERROR;
  }
  DsPanelResult result = dsModeRequestCustomChord(mode, editor->scale, editor->pattern, editor->degree,
                                                   editor->step, tag, mask);
  if (result == DS_PANEL_APPLIED) editor->status = DS_CHORD_EDITOR_SAVING;
  return result;
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

boolean dsChordEditorDescribe(DsMode& mode, DsPanelReadout& readout) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || !mode.engine) return false;
  if (mode.stockRecords && mode.rotationFeedback == DS_PANEL_CHORD_POOL_FULL)
    return dsPanelMessage(readout, "CHORD POOL", "FULL");
  lsFormat(readout.label, sizeof(readout.label), "CHORD EDIT");
  if (editor->status == DS_CHORD_EDITOR_READY) {
    if (!dsCustomChordLabel(editor->scale, mode.engine->harmony.tonic, editor->degree,
                            editor->draftTag, readout.value, sizeof(readout.value))) return false;
  }
  else lsFormat(readout.value, sizeof(readout.value), "%s", editor->status == DS_CHORD_EDITOR_LOADING ? "LOADING" :
                editor->status == DS_CHORD_EDITOR_SAVING ? "SAVING" :
                editor->status == DS_CHORD_EDITOR_CONFLICT ? "CONFLICT" : "ERROR");
  readout.supported = true;
  return true;
}

void dsChordEditorPaint(DsMode& mode) {
  DsChordEditor* editor = mode.chordEditor;
  if (!editor || editor->quick || !mode.panel || mode.panel->infoHeld) return;
  for (byte row = 0; row < 8; ++row) for (byte column = 1; column <= 16; ++column) {
    byte color = COLOR_OFF;
    if (row < 2 && column <= 12 && editor->status == DS_CHORD_EDITOR_READY)
      color = editor->draftMask & (1ul << (column - 1 + (row ? 12 : 0))) ? COLOR_GREEN : COLOR_BLUE;
    setLed(column, row, color, cellOn, LED_LAYER_MAIN);
  }
}
