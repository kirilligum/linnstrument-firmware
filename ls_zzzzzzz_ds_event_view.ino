/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsEventViewGeneratorAvailable(const DsMode& mode) {
  if (mode.stockRecords) return dsStockEventGeneratorAvailable(*mode.engine);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (!mode.mappedPhase || mode.mappedPhase->delegate.begin != dsEngineEventBegin || !mode.mappedPhase->delegate.context)
    return false;
  DsEngineEventAdapter& adapter = *(DsEngineEventAdapter*)mode.mappedPhase->delegate.context;
  return adapter.engine == mode.engine && adapter.generator && adapter.generator->bound;
#else
  return false;
#endif
}

boolean dsEventViewBegin(DsMode& mode, byte segment) {
  if (!mode.mappedEventGrid || !mode.panel || !mode.grid || mode.mappedEventGrid->active || mode.mappedEditor ||
      segment < 1 || segment > 64) return false;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (mode.stockRecords) {
    view.segment = segment;
    view.status = DS_MAPPED_GRID_READY;
    mode.rotationFeedback = DS_PANEL_IGNORED;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  else if (!dsMappedEventGridBegin(view, mode, segment)) return false;
#else
  else return false;
#endif
  view.previousPage = mode.panel->page;
  view.stepOffset = 0;
  view.fieldReady = false;
  view.closeAfterSave = false;
  view.copyHead = view.copyCount = view.copyHeld = 0;
  view.copyReady = view.copyPresent = view.copyRunning = view.copyFailed = false;
  view.quickState = DS_EVENT_QUICK_OFF;
  view.quickClear = view.quickCancel = false;
  view.active = true;
  mode.panel->page = DS_PAGE_EVENTS;
  return true;
}

static boolean dsEventViewCloseEditor(DsMode& mode, DsMappedEventEditor& editor) {
  if (mode.stockRecords) {
    mode.mappedEditor = NULL;
    editor.status = DS_MAPPED_EDITOR_IDLE;
    mode.rotationFeedback = DS_PANEL_IGNORED;
    return true;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return dsMappedEventEditorClose(editor, false);
#else
  return false;
#endif
}

static boolean dsEventViewOpenEditor(DsMode& mode, DsMappedEventGrid& view, byte step, byte lane) {
  if (mode.stockRecords) {
    DsMappedEventEditor& editor = view.editor;
    DsEventRecord loaded = {};
    DsEventRead result = dsStockSongReadEvent(mode.stockRecords, view.segment, step, lane, loaded);
    if (result != DS_EVENT_READY && result != DS_EVENT_ABSENT) return false;
    editor.step = step;
    editor.lane = lane;
    editor.savedPresent = editor.draftPresent = result == DS_EVENT_READY;
    editor.saved = editor.draft = loaded;
    editor.status = DS_MAPPED_EDITOR_CLEAN;
    mode.mappedEditor = &editor;
    mode.rotationFeedback = DS_PANEL_IGNORED;
    return true;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  if (view.status == DS_MAPPED_GRID_SCANNING && !dsMappedEventGridPause(view)) return false;
  return dsMappedEventEditorOpen(view.editor, mode, view.segment, step, lane);
#else
  return false;
#endif
}

static DsPanelResult dsEventViewSaveEditor(DsMode& mode, DsMappedEventEditor& editor) {
  if (mode.stockRecords) {
    editor.status = DS_MAPPED_EDITOR_SAVING;
    mode.rotationFeedback = DS_PANEL_IGNORED;
    return DS_PANEL_APPLIED;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  return dsMappedEventEditorSave(editor);
#else
  return DS_PANEL_UNSUPPORTED;
#endif
}

void dsEventViewGridDown(DsMode& mode, byte column, byte row) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active || !mode.grid || !mode.panel || mode.panel->infoHeld ||
      column < 1 || column > 15 || row > 7) return;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (view.quickState != DS_EVENT_QUICK_OFF) return;
  uint16_t& owner = mode.grid->owner[(column - 1) * 8 + row];
  if (owner) return;
  byte step = 8 - row + view.stepOffset;
  if (view.copyHeld) {
    if (view.copyCount == 128 || view.copyFailed) return;
    view.copySlots[(view.copyHead + view.copyCount) & 127] = (step - 1) * 15 + column - 1;
    ++view.copyCount;
    ++view.copyHeld;
    owner = 9;
    return;
  }
  if (view.copyRunning || view.copyCount) return;
  view.copyReady = view.copyPresent = view.copyFailed = false;
  if (mode.mappedEditor) {
    if (mode.mappedEditor != &view.editor || view.editor.status == DS_MAPPED_EDITOR_LOADING ||
        view.editor.status == DS_MAPPED_EDITOR_SAVING) return;
    if (view.editor.step == step && view.editor.lane == column) {
      if (dsMappedEventEditorUndo(view.editor)) {
        view.selectedTarget = view.editor.draftPresent ? view.editor.draft.target : 1;
        view.field = DS_EVENT_FIELD_CATEGORY;
        owner = 9;
        view.copyHeld = 1;
      }
      return;
    }
    if (!dsEventViewCloseEditor(mode, view.editor)) return;
  }
  if (dsEventViewOpenEditor(mode, view, step, column)) {
    view.fieldReady = false;
    view.copyHeld = 1;
    owner = 9;
  }
}

void dsEventViewGridUp(DsMode& mode, byte column, byte row) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active || !mode.grid || column < 1 || column > 15 || row > 7)
    return;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (mode.grid->owner[(column - 1) * 8 + row] == 9 && view.copyHeld) --view.copyHeld;
}

static boolean dsEventViewFieldAvailable(DsMode& mode, byte field) {
  if (!mode.mappedEventGrid || mode.mappedEditor != &mode.mappedEventGrid->editor || field >= DS_EVENT_FIELD_COUNT) return false;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (field == DS_EVENT_FIELD_CATEGORY) return true;
  if (field == DS_EVENT_FIELD_SUBCATEGORY || field == DS_EVENT_FIELD_TARGET) {
    byte group = 0;
    return dsEventGroupForTarget(view.selectedTarget, group);
  }
  if (!view.editor.draftPresent || view.selectedTarget != view.editor.draft.target) return false;
  const DsEventRecord& event = view.editor.draft;
  DsEventDraftSpec spec = dsEventDraftTarget(*mode.engine, event.target, dsEventViewGeneratorAvailable(mode));
  if (field == DS_EVENT_FIELD_PROBABILITY) return spec.kind != DS_EVENT_DRAFT_UNAVAILABLE;
  if (spec.kind != DS_EVENT_DRAFT_NUMBER && spec.kind != DS_EVENT_DRAFT_OPTION) return false;
  if (field == DS_EVENT_FIELD_OPERATION) return true;
  if (field == DS_EVENT_FIELD_VALUE) return event.operation <= DS_PARAM_WANDER;
  if (field == DS_EVENT_FIELD_LIMIT) return event.operation == DS_PARAM_INCREMENT || event.operation == DS_PARAM_WANDER || event.operation == DS_PARAM_RANDOM;
  if (field == DS_EVENT_FIELD_MINIMUM || field == DS_EVENT_FIELD_MAXIMUM)
    return (event.operation == DS_PARAM_INCREMENT || event.operation == DS_PARAM_WANDER || event.operation == DS_PARAM_RANDOM) &&
      (event.flags & DS_EVENT_PARAM_LIMIT_MASK);
  return false;
}

DsPanelResult dsEventViewDelta(DsMode& mode, int16_t delta) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active || !mode.engine || !delta) return DS_PANEL_UNSUPPORTED;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (view.quickState == DS_EVENT_QUICK_MENU) {
    view.quickClear = delta > 0;
    return DS_PANEL_APPLIED;
  }
  if (view.quickState != DS_EVENT_QUICK_OFF) return DS_PANEL_BUSY;
  if (mode.mappedEditor != &view.editor) return DS_PANEL_UNSUPPORTED;
  DsMappedEventEditor& editor = view.editor;
  if (!view.fieldReady || (editor.status != DS_MAPPED_EDITOR_CLEAN && editor.status != DS_MAPPED_EDITOR_DIRTY)) return DS_PANEL_BUSY;
  if (!dsEventViewFieldAvailable(mode, view.field)) return DS_PANEL_UNSUPPORTED;
  if (view.field <= DS_EVENT_FIELD_TARGET) {
    uint16_t target = 0;
    if (!dsEventGroupNavigate(view.selectedTarget, view.field, delta, target)) return DS_PANEL_UNSUPPORTED;
    if (target == view.selectedTarget) return DS_PANEL_IGNORED;
    view.selectedTarget = target;
    DsEventRecord next;
    if (dsEventDraftDefault(*mode.engine, target, dsEventViewGeneratorAvailable(mode), next) &&
        !dsMappedEventEditorSet(editor, &next)) return DS_PANEL_ERROR;
    return DS_PANEL_APPLIED;
  }
  DsEventRecord next = editor.draft;
  DsEventDraftSpec spec = dsEventDraftTarget(*mode.engine, next.target, dsEventViewGeneratorAvailable(mode));
  double amount = spec.fractional && mode.panel ? delta * dsPanelDecimalStep(mode.panel->decimalPlaces) : delta;
  if (view.field == DS_EVENT_FIELD_OPERATION) {
    const byte options[] = {DS_PARAM_SET, DS_PARAM_INCREMENT, DS_PARAM_WANDER, DS_PARAM_RANDOM};
    byte index = 0;
    while (index < 4 && options[index] != next.operation) ++index;
    if (index == 4) return DS_PANEL_UNSUPPORTED;
    byte selected = constrain((int)index + delta, 0, 3);
    if (selected == index) return DS_PANEL_IGNORED;
    next.operation = options[selected];
    if (next.operation == DS_PARAM_SET) {
      if (dsEngineParamGet(mode.engine, next.target, false, next.value) != DS_PARAM_READY) return DS_PANEL_ERROR;
    }
    else if (next.operation == DS_PARAM_INCREMENT) next.value = 0;
    else if (next.operation == DS_PARAM_WANDER) next.value = 1;
    if (next.operation == DS_PARAM_RANDOM && ((next.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1) == DS_PARAM_LIMIT_WRAP)
      next.flags &= ~DS_EVENT_PARAM_LIMIT_MASK;
  }
  else if (view.field == DS_EVENT_FIELD_VALUE) {
    double value = next.value + amount;
    if (!dsEventDraftFinite(value)) return DS_PANEL_ERROR;
    if (next.operation == DS_PARAM_SET) value = value < spec.minimum ? spec.minimum : value > spec.maximum ? spec.maximum : value;
    next.value = value;
  }
  else if (view.field == DS_EVENT_FIELD_PROBABILITY)
    next.probability = constrain((int)next.probability + delta, 0, 100);
  else if (view.field == DS_EVENT_FIELD_LIMIT) {
    byte current = (next.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1;
    byte maximum = next.operation == DS_PARAM_RANDOM ? DS_PARAM_LIMIT_CLAMP : DS_PARAM_LIMIT_WRAP;
    byte limit = constrain((int)current + delta, 0, maximum);
    next.flags = (next.flags & ~DS_EVENT_PARAM_LIMIT_MASK) | (limit << 1);
  }
  else if (view.field == DS_EVENT_FIELD_MINIMUM) {
    double value = next.minimum + amount;
    next.minimum = value < spec.minimum ? spec.minimum : value > next.maximum ? next.maximum : value;
  }
  else if (view.field == DS_EVENT_FIELD_MAXIMUM) {
    double value = next.maximum + amount;
    next.maximum = value > spec.maximum ? spec.maximum : value < next.minimum ? next.minimum : value;
  }
  else return DS_PANEL_UNSUPPORTED;
  return dsMappedEventEditorSet(editor, &next) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

DsPanelResult dsEventViewKey(DsMode& mode, DsPanelKey key) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active) return DS_PANEL_UNSUPPORTED;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (view.quickState == DS_EVENT_QUICK_MENU) {
    if (key == DS_PANEL_PREVIOUS || key == DS_PANEL_MINUS) return dsEventViewDelta(mode, -1);
    if (key == DS_PANEL_NEXT || key == DS_PANEL_PLUS) return dsEventViewDelta(mode, 1);
    if (key == DS_PANEL_K2 || key == DS_PANEL_K3) return DS_PANEL_IGNORED;
  }
  else if (view.quickState != DS_EVENT_QUICK_OFF) {
    if (key != DS_PANEL_K2) return DS_PANEL_BUSY;
    if (view.quickState == DS_EVENT_QUICK_RUNNING) {
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
      if (!mode.mappedEvent || !dsMappedEventEditCancel(*mode.mappedEvent)) return DS_PANEL_BUSY;
      view.quickCancel = true;
#endif
    }
    else view.quickState = DS_EVENT_QUICK_OFF;
    return DS_PANEL_APPLIED;
  }
  if (view.copyRunning || view.copyCount) return DS_PANEL_BUSY;
  if (key == DS_PANEL_GRID_UP || key == DS_PANEL_GRID_DOWN) {
    if (key == DS_PANEL_GRID_UP && view.stepOffset) --view.stepOffset;
    else if (key == DS_PANEL_GRID_DOWN && view.stepOffset < 8) ++view.stepOffset;
    return DS_PANEL_APPLIED;
  }
  if (key == DS_PANEL_MINUS || key == DS_PANEL_PLUS) return dsEventViewDelta(mode, key == DS_PANEL_MINUS ? -1 : 1);
  if (key == DS_PANEL_PREVIOUS || key == DS_PANEL_NEXT) {
    if (!mode.mappedEditor || !view.fieldReady) return DS_PANEL_UNSUPPORTED;
    int direction = key == DS_PANEL_PREVIOUS ? -1 : 1;
    for (int field = (int)view.field + direction; field >= 0 && field < DS_EVENT_FIELD_COUNT; field += direction)
      if (dsEventViewFieldAvailable(mode, field)) { view.field = field; return DS_PANEL_APPLIED; }
    return DS_PANEL_IGNORED;
  }
  if (key != DS_PANEL_K2 && key != DS_PANEL_K3) return DS_PANEL_UNSUPPORTED;
  if (!mode.mappedEditor) {
    if (key == DS_PANEL_K2) return DS_PANEL_IGNORED;
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    if (!mode.stockRecords && !dsMappedEventGridPause(view)) return DS_PANEL_ERROR;
#endif
    view.active = false;
    mode.panel->page = view.previousPage;
    return DS_PANEL_APPLIED;
  }
  if (mode.mappedEditor != &view.editor) return DS_PANEL_ERROR;
  DsMappedEventEditor& editor = view.editor;
  if (editor.status == DS_MAPPED_EDITOR_LOADING || editor.status == DS_MAPPED_EDITOR_SAVING) return DS_PANEL_BUSY;
  if (editor.status == DS_MAPPED_EDITOR_FAILED || editor.status == DS_MAPPED_EDITOR_CONFLICT) {
    if (key == DS_PANEL_K2) return DS_PANEL_ERROR;
    return dsEventViewCloseEditor(mode, editor) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
  }
  if (key == DS_PANEL_K2) {
    if (!dsMappedEventEditorSet(editor, NULL)) return DS_PANEL_ERROR;
    if (editor.status == DS_MAPPED_EDITOR_DIRTY) {
      DsPanelResult result = dsEventViewSaveEditor(mode, editor);
      if (result == DS_PANEL_APPLIED) { view.closeAfterSave = true; view.copyReady = false; }
      return result;
    }
  }
  else if (view.fieldReady && view.selectedTarget != (editor.draftPresent ? editor.draft.target : 1))
    return DS_PANEL_UNSUPPORTED;
  else if (editor.status == DS_MAPPED_EDITOR_DIRTY) {
    if (editor.draftPresent && (view.selectedTarget != editor.draft.target ||
        !dsEventDraftValidate(*mode.engine, editor.draft, dsEventViewGeneratorAvailable(mode))))
      return DS_PANEL_UNSUPPORTED;
    DsPanelResult result = dsEventViewSaveEditor(mode, editor);
    if (result == DS_PANEL_APPLIED) { view.closeAfterSave = true; view.copyReady = false; }
    return result;
  }
  if (view.copyHeld) { view.closeAfterSave = true; return DS_PANEL_APPLIED; }
  return dsEventViewCloseEditor(mode, editor) ? DS_PANEL_APPLIED : DS_PANEL_ERROR;
}

static bool dsEventViewCopyMask(const DsMappedEventGrid& view, byte* mask) {
  bool any = false;
  byte source = (view.editor.step - 1) * 15 + view.editor.lane - 1;
  for (byte i = 0; i < view.copyCount; ++i) {
    byte slot = view.copySlots[(view.copyHead + i) & 127];
    if (slot != source) { mask[slot / 8] |= 1u << (slot % 8); any = true; }
  }
  return any;
}

static void dsStockEventViewServiceSave(DsMode& mode, DsMappedEventGrid& view) {
  DsMappedEventEditor& editor = view.editor;
  if (editor.status != DS_MAPPED_EDITOR_SAVING || !dsStockSongEditReady(mode)) return;
  DsStockEditResult result = dsStockSongEditEvent(*mode.stockRecords, *mode.engine, view.segment,
                                                  editor.step, editor.lane, editor.draftPresent ? &editor.draft : NULL);
  mode.rotationFeedback = dsStockEventEditResult(result);
  if (result == DS_STOCK_EDIT_CHANGED || result == DS_STOCK_EDIT_UNCHANGED) {
    editor.saved = editor.draft;
    editor.savedPresent = editor.draftPresent;
    editor.status = DS_MAPPED_EDITOR_CLEAN;
  }
  else {
    editor.status = DS_MAPPED_EDITOR_DIRTY;
    view.closeAfterSave = false;
  }
  dsSurfaceDirty = true;
}

static void dsStockEventViewServiceCopy(DsMode& mode, DsMappedEventGrid& view) {
  if (!view.copyReady || !view.copyCount || view.editor.status == DS_MAPPED_EDITOR_SAVING ||
      !dsStockSongEditReady(mode)) return;
  byte mask[30] = {};
  if (dsEventViewCopyMask(view, mask)) {
    DsStockEditResult result = dsStockSongEditEventBatch(*mode.stockRecords, *mode.engine, view.segment,
                                                         mask, view.copyPresent ? &view.copyRecord : NULL);
    mode.rotationFeedback = dsStockEventEditResult(result);
    view.copyFailed = result == DS_STOCK_EDIT_FULL || result == DS_STOCK_EDIT_INVALID;
  }
  view.copyHead = (view.copyHead + view.copyCount) & 127;
  view.copyCount = 0;
  dsSurfaceDirty = true;
}

static void dsEventViewQuickService(DsMode& mode) {
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (mode.stockRecords) {
    if (view.quickState != DS_EVENT_QUICK_WAIT || view.copyHeld || view.copyCount ||
        view.editor.status == DS_MAPPED_EDITOR_SAVING || !dsStockSongEditReady(mode)) return;
    byte mask[30];
    memset(mask, 0xff, sizeof(mask));
    DsStockEditResult result = dsStockSongEditEventBatch(*mode.stockRecords, *mode.engine, view.segment, mask, NULL);
    if (result == DS_STOCK_EDIT_INVALID) view.quickState = DS_EVENT_QUICK_FAILED;
    else {
      if (mode.mappedEditor) dsEventViewCloseEditor(mode, view.editor);
      view.fieldReady = view.closeAfterSave = view.copyReady = false;
      view.quickState = DS_EVENT_QUICK_OFF;
    }
    dsSurfaceDirty = true;
    return;
  }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  // The prototype publishes against the snapshot selected by the view.
  if (view.quickState == DS_EVENT_QUICK_RUNNING) {
    if (!mode.mappedEvent) view.quickState = DS_EVENT_QUICK_FAILED;
    else if (mode.mappedEvent->status == DS_MAPPED_EVENT_DONE || mode.mappedEvent->status == DS_MAPPED_EVENT_CANCELLED ||
             mode.mappedEvent->status == DS_MAPPED_EVENT_FAILED) {
      boolean done = mode.mappedEvent->status == DS_MAPPED_EVENT_DONE;
      if (done && mode.mappedEditor && (mode.mappedEditor != &view.editor ||
          !dsMappedEventEditorClose(view.editor, false))) view.quickState = DS_EVENT_QUICK_FAILED;
      else view.quickState = done || (view.quickCancel && mode.mappedEvent->status == DS_MAPPED_EVENT_CANCELLED) ?
        DS_EVENT_QUICK_OFF : DS_EVENT_QUICK_FAILED;
      if (done && view.quickState == DS_EVENT_QUICK_OFF)
        view.fieldReady = view.closeAfterSave = view.copyReady = false;
      view.quickCancel = false;
      view.status = DS_MAPPED_GRID_IDLE;
      dsSurfaceDirty = true;
    }
    return;
  }
  if (view.quickState != DS_EVENT_QUICK_WAIT || !mode.mappedPhase || !mode.mappedPhase->manifest || !mode.mappedEvent ||
      mode.storageFence || dsModeStoragePending(mode) || view.copyHeld || view.copyCount || view.copyRunning ||
      dsModeMappedEventBusy(mode) || dsModeMappedBusy(mode) || dsModeChordBusy(mode) ||
      mode.engine->runtime.lattice.pulsing || mode.mappedPhase->publishBarrier) return;
  DsMappedEventEditor* editor = mode.mappedEditor;
  if (editor && editor != &view.editor) { view.quickState = DS_EVENT_QUICK_FAILED; dsSurfaceDirty = true; return; }
  if (editor && (editor->status == DS_MAPPED_EDITOR_LOADING || editor->status == DS_MAPPED_EDITOR_SAVING)) return;
  DsSnapshot* metadata = mode.mappedPhase->metadata;
  if (!metadata || metadata->status != DS_SNAPSHOT_READY ||
      (editor && editor->status != DS_MAPPED_EDITOR_CLEAN && editor->status != DS_MAPPED_EDITOR_DIRTY) ||
      (editor ? (editor->metadata != metadata || editor->bank != metadata->latestBank ||
                 editor->generation != metadata->latestGeneration || editor->crc != metadata->latestCrc) :
                (view.metadata != metadata || view.bank != metadata->latestBank ||
                 view.generation != metadata->latestGeneration || view.crc != metadata->latestCrc))) {
    view.quickState = DS_EVENT_QUICK_FAILED;
    dsSurfaceDirty = true;
    return;
  }
  if (!dsMappedEventGridPause(view)) {
    view.quickState = DS_EVENT_QUICK_FAILED;
    dsSurfaceDirty = true;
    return;
  }
  if (mode.mappedPhase->manifest->map.segment[view.segment - 1] == 255) {
    if (editor && !dsMappedEventEditorClose(*editor, false)) view.quickState = DS_EVENT_QUICK_FAILED;
    else {
      view.fieldReady = view.closeAfterSave = view.copyReady = false;
      view.quickState = DS_EVENT_QUICK_OFF;
    }
  }
  else {
    byte mask[30];
    memset(mask, 0xff, sizeof(mask));
    view.quickState = dsMappedEventBatchBegin(*mode.mappedEvent, *mode.mappedPhase, *mode.engine,
                                               view.segment, mask, NULL) ? DS_EVENT_QUICK_RUNNING : DS_EVENT_QUICK_FAILED;
  }
  dsSurfaceDirty = true;
#endif
}

#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
static void dsMappedEventViewServiceCopy(DsMode& mode, DsMappedEventGrid& view) {
  if (view.copyCount && (view.editor.status == DS_MAPPED_EDITOR_FAILED || view.editor.status == DS_MAPPED_EDITOR_CONFLICT)) {
    view.copyCount = 0;
    view.copyFailed = true;
  }
  if (view.copyRunning && mode.mappedEvent && mode.mappedEvent->status == DS_MAPPED_EVENT_DONE) {
    view.copyRunning = false;
    view.editor.bank = view.editor.metadata->latestBank;
    view.editor.generation = view.editor.metadata->latestGeneration;
    view.editor.crc = view.editor.metadata->latestCrc;
    view.status = DS_MAPPED_GRID_IDLE;
    dsSurfaceDirty = true;
  }
  else if (view.copyRunning && mode.mappedEvent &&
           (mode.mappedEvent->status == DS_MAPPED_EVENT_FAILED || mode.mappedEvent->status == DS_MAPPED_EVENT_CANCELLED)) {
    view.copyRunning = false;
    view.copyCount = 0;
    view.copyFailed = true;
    dsSurfaceDirty = true;
  }
  if (!mode.storageFence && !dsModeStoragePending(mode) && view.copyReady && !view.copyRunning && view.copyCount && !view.copyFailed && mode.mappedEvent &&
      (view.editor.status == DS_MAPPED_EDITOR_CLEAN || view.editor.status == DS_MAPPED_EDITOR_DIRTY) &&
      !dsModeMappedEventBusy(mode) && !dsModeMappedBusy(mode) && !dsModeChordBusy(mode) &&
      !mode.engine->runtime.lattice.pulsing && !mode.mappedPhase->publishBarrier &&
      view.editor.metadata->status == DS_SNAPSHOT_READY) {
    DsSnapshot& metadata = *view.editor.metadata;
    if (metadata.latestBank != view.editor.bank ||
        metadata.latestGeneration != view.editor.generation || metadata.latestCrc != view.editor.crc) {
      view.copyCount = 0;
      view.copyFailed = true;
      view.editor.status = DS_MAPPED_EDITOR_CONFLICT;
    }
    else {
      byte mask[30] = {};
      if (dsEventViewCopyMask(view, mask) &&
          (view.copyPresent || mode.mappedPhase->manifest->map.segment[view.segment - 1] != 255)) {
        if (dsMappedEventBatchBegin(*mode.mappedEvent, *mode.mappedPhase, *mode.engine, view.segment, mask,
                                    view.copyPresent ? &view.copyRecord : NULL)) view.copyRunning = true;
        else view.copyFailed = true;
      }
      view.copyHead = (view.copyHead + view.copyCount) & 127;
      view.copyCount = 0;
    }
    dsSurfaceDirty = true;
  }
}
#endif

void dsEventViewAfterService(DsMode& mode) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active) return;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (mode.mappedEditor != &view.editor) { dsEventViewQuickService(mode); return; }
  if (mode.stockRecords) dsStockEventViewServiceSave(mode, view);
  if (!view.fieldReady && view.editor.status == DS_MAPPED_EDITOR_CLEAN) {
    view.selectedTarget = view.editor.draftPresent ? view.editor.draft.target : 1;
    view.field = DS_EVENT_FIELD_CATEGORY;
    if (!view.editor.draftPresent) {
      DsEventRecord initial;
      if (dsEventDraftDefault(*mode.engine, view.selectedTarget, dsEventViewGeneratorAvailable(mode), initial))
        dsMappedEventEditorSet(view.editor, &initial);
    }
    view.fieldReady = true;
    dsSurfaceDirty = true;
  }
  if (!view.copyReady && (view.copyHeld || view.copyCount) &&
      (view.editor.status == DS_MAPPED_EDITOR_CLEAN || view.editor.status == DS_MAPPED_EDITOR_DIRTY)) {
    view.copyRecord = view.editor.saved;
    view.copyPresent = view.editor.savedPresent;
    view.copyReady = true;
  }
  if (mode.stockRecords) dsStockEventViewServiceCopy(mode, view);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  else dsMappedEventViewServiceCopy(mode, view);
#endif
  if (!view.copyHeld && !view.copyRunning && !view.copyCount) view.copyReady = false;
  dsEventViewQuickService(mode);
  if (view.quickState != DS_EVENT_QUICK_OFF || mode.mappedEditor != &view.editor) return;
  if (!view.closeAfterSave) return;
  if (view.editor.status == DS_MAPPED_EDITOR_CLEAN && !view.copyHeld && !view.copyCount && !view.copyRunning &&
      dsEventViewCloseEditor(mode, view.editor)) {
    view.closeAfterSave = false;
    if (!mode.stockRecords) view.status = DS_MAPPED_GRID_IDLE;
    dsSurfaceDirty = true;
  }
  else if (view.editor.status == DS_MAPPED_EDITOR_FAILED || view.editor.status == DS_MAPPED_EDITOR_CONFLICT)
    view.closeAfterSave = false;
}

boolean dsEventViewDescribe(DsMode& mode, DsPanelReadout& readout) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active || !mode.engine) return false;
  memset(&readout, 0, sizeof(readout));
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  if (mode.stockRecords && mode.rotationFeedback == DS_PANEL_EVENT_POOL_FULL)
    return dsPanelMessage(readout, "EVENT POOL", "FULL");
  if (view.quickState != DS_EVENT_QUICK_OFF) {
    strcpy(readout.label, "EVENT ACTION");
    const char* value = view.quickState == DS_EVENT_QUICK_MENU ? (view.quickClear ? "CLEAR SEGMENT" : "QUICK ACTIONS") :
      view.quickState == DS_EVENT_QUICK_FAILED ? "CLEAR FAILED" : "CLEARING";
    lsFormat(readout.value, sizeof(readout.value), "%s", value);
    readout.supported = view.quickState != DS_EVENT_QUICK_FAILED;
    readout.compact = readout.option = true;
    readout.integer = view.quickState == DS_EVENT_QUICK_MENU && view.quickClear ? 1 : 0;
    return true;
  }
  if (mode.mappedEditor != &view.editor || !view.fieldReady) {
    strcpy(readout.label, "EVENTS");
    strcpy(readout.value, "SELECT SLOT");
    return true;
  }
  if (view.field == DS_EVENT_FIELD_CATEGORY || view.field == DS_EVENT_FIELD_SUBCATEGORY) {
    byte group = 0;
    DsEventGroup info;
    const char *category = NULL, *subcategory = NULL;
    if (!dsEventGroupForTarget(view.selectedTarget, group) || !dsEventGroupInfo(group, info, category, subcategory)) {
      strcpy(readout.label, "DYNAMIC EVENT");
      strcpy(readout.value, "UNAVAILABLE");
      return true;
    }
    lsFormat(readout.label, sizeof(readout.label), "%s", view.field == DS_EVENT_FIELD_CATEGORY ? "CATEGORY" : "SUBCATEGORY");
    lsFormat(readout.value, sizeof(readout.value), "%s", view.field == DS_EVENT_FIELD_CATEGORY ? category : subcategory);
    byte first = group;
    while (first) {
      DsEventGroup previous;
      const char *ignoredCategory = NULL, *ignoredSubcategory = NULL;
      if (!dsEventGroupInfo(first - 1, previous, ignoredCategory, ignoredSubcategory) || previous.category != info.category) break;
      --first;
    }
    readout.integer = view.field == DS_EVENT_FIELD_CATEGORY ? info.category + 1 : group - first + 1;
    readout.supported = readout.compact = readout.option = true;
    return true;
  }
  if (view.field == DS_EVENT_FIELD_TARGET) {
    if (!dsPanelTargetLabel(view.selectedTarget, readout.label, sizeof(readout.label)))
      lsFormat(readout.label, sizeof(readout.label), "EVENT %u", view.selectedTarget);
    DsEventDraftSpec spec = dsEventDraftTarget(*mode.engine, view.selectedTarget, dsEventViewGeneratorAvailable(mode));
    readout.supported = spec.kind != DS_EVENT_DRAFT_UNAVAILABLE;
    readout.integer = view.selectedTarget;
    readout.compact = view.selectedTarget <= 99;
    lsFormat(readout.value, sizeof(readout.value), "%s", readout.supported ? "AVAILABLE" : "UNAVAILABLE");
    return true;
  }
  if (!view.editor.draftPresent || !dsEventViewFieldAvailable(mode, view.field)) return false;
  const DsEventRecord& event = view.editor.draft;
  const char* label = view.field == DS_EVENT_FIELD_OPERATION ? "OPERATION" : view.field == DS_EVENT_FIELD_VALUE ? "VALUE" :
    view.field == DS_EVENT_FIELD_LIMIT ? "LIMIT" : view.field == DS_EVENT_FIELD_MINIMUM ? "MINIMUM" :
    view.field == DS_EVENT_FIELD_MAXIMUM ? "MAXIMUM" : "PROBABILITY";
  lsFormat(readout.label, sizeof(readout.label), "%s", label);
  if (mode.panel && mode.panel->decimalPlaces &&
      (view.field == DS_EVENT_FIELD_VALUE || view.field == DS_EVENT_FIELD_MINIMUM || view.field == DS_EVENT_FIELD_MAXIMUM) &&
      dsEventDraftTarget(*mode.engine, event.target, dsEventViewGeneratorAvailable(mode)).fractional)
    lsFormat(readout.label, sizeof(readout.label), "%s STEP %s", label, dsPanelDecimalStepText(mode.panel->decimalPlaces));
  double value = view.field == DS_EVENT_FIELD_VALUE ? event.value : view.field == DS_EVENT_FIELD_MINIMUM ? event.minimum :
    view.field == DS_EVENT_FIELD_MAXIMUM ? event.maximum : view.field == DS_EVENT_FIELD_PROBABILITY ? event.probability :
    view.field == DS_EVENT_FIELD_LIMIT ? (event.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1 : event.operation;
  if (!dsEventDraftFinite(value) || value < -32768 || value > 32767) {
    strcpy(readout.value, "VALUE UNAVAILABLE");
    return true;
  }
  if (!dsEventDraftInteger(value)) {
    readout.supported = dsPanelFormatNumber(value, readout.value, sizeof(readout.value));
    readout.compact = false;
    return true;
  }
  readout.integer = (int)value;
  readout.compact = value >= -99 && value <= 99;
  readout.supported = true;
  readout.option = view.field == DS_EVENT_FIELD_OPERATION || view.field == DS_EVENT_FIELD_LIMIT;
  readout.percent = view.field == DS_EVENT_FIELD_PROBABILITY;
  const char* option = NULL;
  if (view.field == DS_EVENT_FIELD_OPERATION) {
    if (event.operation == DS_PARAM_SET) option = "SET";
    else if (event.operation == DS_PARAM_INCREMENT) option = "INCREMENT";
    else if (event.operation == DS_PARAM_WANDER) option = "WANDER";
    else if (event.operation == DS_PARAM_RANDOM) option = "RANDOM";
  }
  else if (view.field == DS_EVENT_FIELD_LIMIT) {
    byte limit = (event.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1;
    option = limit == DS_PARAM_LIMIT_OFF ? "OFF" : limit == DS_PARAM_LIMIT_CLAMP ? "CLAMP" : "WRAP";
  }
  if (option) lsFormat(readout.value, sizeof(readout.value), "%s", option);
  else lsFormat(readout.value, sizeof(readout.value), readout.percent ? "%d%%" : "%d", readout.integer);
  return true;
}

void dsEventViewPaint(DsMode& mode) {
  if (!mode.mappedEventGrid || !mode.mappedEventGrid->active || !mode.engine || !mode.panel || mode.panel->infoHeld) return;
  DsMappedEventGrid& view = *mode.mappedEventGrid;
  boolean fresh = false;
  if (mode.stockRecords)
    fresh = dsStockEventSlots(*mode.stockRecords, view.segment, view.slots);
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
  else fresh = dsMappedEventGridFresh(view);
#endif
  byte pattern = mode.engine->arranger.padded[view.segment - 1];
  byte length = pattern >= 1 && pattern <= 4 ? mode.engine->chord.lengths[pattern - 1] : 0;
  for (byte row = 0; row < 8; ++row) {
    byte step = 8 - row + view.stepOffset;
    for (byte column = 1; column <= 15; ++column) {
      byte color = fresh && (view.slots[step - 1] & (1u << (column - 1))) ? COLOR_GREEN : COLOR_OFF;
      CellDisplay state = cellOn;
      if (mode.mappedEditor == &view.editor && view.editor.step == step && view.editor.lane == column) {
        color = view.copyFailed || view.editor.status == DS_MAPPED_EDITOR_FAILED || view.editor.status == DS_MAPPED_EDITOR_CONFLICT ? COLOR_RED :
          view.editor.status == DS_MAPPED_EDITOR_LOADING || view.editor.status == DS_MAPPED_EDITOR_SAVING ||
          view.editor.status == DS_MAPPED_EDITOR_DIRTY ? COLOR_YELLOW : COLOR_WHITE;
        if (color == COLOR_YELLOW) state = cellSlowPulse;
      }
      for (byte i = 0; i < view.copyCount; ++i) {
        byte slot = view.copySlots[(view.copyHead + i) & 127];
        if (slot == (step - 1) * 15 + column - 1) { color = COLOR_YELLOW; state = cellSlowPulse; break; }
      }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
      if (view.copyRunning && mode.mappedEvent) {
        byte slot = (step - 1) * 15 + column - 1;
        if (mode.mappedEvent->batch && (mode.mappedEvent->batchMask[slot / 8] & (1u << (slot % 8)))) {
          color = COLOR_YELLOW;
          state = cellSlowPulse;
        }
      }
#endif
      setLed(column, row, color, state, LED_LAYER_MAIN);
    }
    byte color = view.status == DS_MAPPED_GRID_FAILED ? COLOR_RED :
      view.status == DS_MAPPED_GRID_SCANNING ? COLOR_YELLOW : step <= length ? COLOR_GREEN : COLOR_BLUE;
    setLed(16, row, color, view.status == DS_MAPPED_GRID_SCANNING ? cellSlowPulse : cellOn, LED_LAYER_MAIN);
  }
}
