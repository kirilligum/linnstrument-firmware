/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsMappedEventEditorInit(DsMappedEventEditor& editor) { memset(&editor, 0, sizeof(editor)); }

static boolean dsMappedEditorReleaseReader(DsMappedEventEditor& editor) {
  boolean ok = true;
  if (editor.reader.backing.snapshot && !dsMappedEventReaderUnbind(editor.reader)) ok = false;
  if (editor.metadataPinned) {
    if (!editor.metadata || !editor.metadata->pins) ok = false;
    else --editor.metadata->pins;
    editor.metadataPinned = false;
  }
  return ok;
}

// Target-specific defaults and value validation belong to the UI registry.
boolean dsMappedEventEditorOpen(DsMappedEventEditor& editor, DsMode& mode, byte segment, byte step, byte lane) {
  if (editor.status != DS_MAPPED_EDITOR_IDLE || mode.phase != DS_MODE_ACTIVE || !mode.engine ||
      !mode.mappedPhase || !mode.mappedEvent || mode.mappedEditor || mode.liveShiftServicing ||
      (!dsWorkspaceOutsideArena(&editor, sizeof(editor)) && !dsWorkspaceEventObject(mode, &editor, sizeof(editor))) || dsModeArrangerShiftBusy(mode) ||
      segment < 1 || segment > 64 || step < 1 || step > 16 || lane < 1 || lane > 15) return false;
  DsMappedEventPhase& phase = *mode.mappedPhase;
  if (!phase.metadata || !phase.backing || !phase.manifest || phase.publishBarrier ||
      phase.metadata->status != DS_SNAPSHOT_READY || phase.metadata->pins == 255 ||
      !dsMappedManifestMatches(*phase.manifest, *phase.backing)) return false;
  ++phase.metadata->pins;
  dsMappedEventReaderInit(editor.reader);
  if (!dsMappedEventReaderBind(editor.reader, *phase.backing, phase.manifest->eventOffset, phase.manifest->map)) {
    --phase.metadata->pins;
    return false;
  }
  editor.mode = &mode;
  editor.metadata = phase.metadata;
  editor.metadataPinned = true;
  editor.generation = phase.metadata->latestGeneration;
  editor.crc = phase.metadata->latestCrc;
  editor.bank = phase.metadata->latestBank;
  editor.segment = segment;
  editor.step = step;
  editor.lane = lane;
  editor.status = DS_MAPPED_EDITOR_LOADING;
  mode.mappedEditor = &editor;
  return true;
}

void dsMappedEventEditorService(DsMappedEventEditor& editor) {
  if (!editor.mode || editor.mode->mappedEditor != &editor) return;
  if (editor.status == DS_MAPPED_EDITOR_LOADING) {
    DsEventRecord loaded = {};
    DsEventRead result = dsMappedEventReaderRead(&editor.reader, editor.segment, editor.step, editor.lane, loaded);
    if (result == DS_EVENT_BUSY) return;
    if (!dsMappedEditorReleaseReader(editor) || (result != DS_EVENT_READY && result != DS_EVENT_ABSENT)) {
      editor.status = DS_MAPPED_EDITOR_FAILED;
      return;
    }
    editor.savedPresent = editor.draftPresent = result == DS_EVENT_READY;
    editor.saved = editor.draft = loaded;
    editor.status = DS_MAPPED_EDITOR_CLEAN;
  }
  else if (editor.status == DS_MAPPED_EDITOR_SAVING) {
    DsMappedEventEdit* task = editor.mode->mappedEvent;
    if (!task || task->status == DS_MAPPED_EVENT_FAILED || task->status == DS_MAPPED_EVENT_CANCELLED) {
      editor.status = DS_MAPPED_EDITOR_FAILED;
      return;
    }
    if (task->status == DS_MAPPED_EVENT_DONE) {
      editor.saved = editor.draft;
      editor.savedPresent = editor.draftPresent;
      editor.generation = editor.metadata->latestGeneration;
      editor.crc = editor.metadata->latestCrc;
      editor.bank = editor.metadata->latestBank;
      editor.status = DS_MAPPED_EDITOR_CLEAN;
    }
  }
}

boolean dsMappedEventEditorSet(DsMappedEventEditor& editor, const DsEventRecord* event) {
  if (editor.status != DS_MAPPED_EDITOR_CLEAN && editor.status != DS_MAPPED_EDITOR_DIRTY) return false;
  byte next[DS_EVENT_STORE_RECORD_SIZE], saved[DS_EVENT_STORE_RECORD_SIZE];
  if (!dsEventStoreEncode(event, next, sizeof(next)) ||
      !dsEventStoreEncode(editor.savedPresent ? &editor.saved : NULL, saved, sizeof(saved))) return false;
  if (event) editor.draft = *event;
  else memset(&editor.draft, 0, sizeof(editor.draft));
  editor.draftPresent = event != NULL;
  editor.status = memcmp(next, saved, sizeof(next)) ? DS_MAPPED_EDITOR_DIRTY : DS_MAPPED_EDITOR_CLEAN;
  return true;
}

boolean dsMappedEventEditorUndo(DsMappedEventEditor& editor) {
  if (editor.status != DS_MAPPED_EDITOR_CLEAN && editor.status != DS_MAPPED_EDITOR_DIRTY) return false;
  editor.draft = editor.saved;
  editor.draftPresent = editor.savedPresent;
  editor.status = DS_MAPPED_EDITOR_CLEAN;
  return true;
}

// The caller validates target-specific event semantics before saving.
DsPanelResult dsMappedEventEditorSave(DsMappedEventEditor& editor) {
  if (editor.status == DS_MAPPED_EDITOR_CLEAN) return DS_PANEL_IGNORED;
  if (editor.status != DS_MAPPED_EDITOR_DIRTY || !editor.mode || editor.mode->mappedEditor != &editor ||
      editor.mode->phase != DS_MODE_ACTIVE || !editor.metadata) return DS_PANEL_INVALID;
  if (editor.metadata->status != DS_SNAPSHOT_READY) return DS_PANEL_BUSY;
  if (editor.metadata->latestBank != editor.bank || editor.metadata->latestGeneration != editor.generation ||
      editor.metadata->latestCrc != editor.crc) {
    editor.status = DS_MAPPED_EDITOR_CONFLICT;
    return DS_PANEL_ERROR;
  }
  DsPanelResult result = dsModeRequestMappedEventEdit(*editor.mode, editor.segment, editor.step, editor.lane,
                                                       editor.draftPresent ? &editor.draft : NULL);
  if (result == DS_PANEL_APPLIED) editor.status = DS_MAPPED_EDITOR_SAVING;
  return result;
}

boolean dsMappedEventEditorClose(DsMappedEventEditor& editor, boolean exiting) {
  if (!editor.mode || editor.mode->mappedEditor != &editor || (editor.status == DS_MAPPED_EDITOR_SAVING && !exiting)) return false;
  if (!dsMappedEditorReleaseReader(editor)) return false;
  editor.mode->mappedEditor = NULL;
  editor.mode = NULL;
  editor.metadata = NULL;
  editor.status = DS_MAPPED_EDITOR_IDLE;
  return true;
}
