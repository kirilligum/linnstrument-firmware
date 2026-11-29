/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */
#include <limits>

static DsEventRead dsDraftTestRead(void*, byte, byte, byte, DsEventRecord&) { return DS_EVENT_ABSENT; }

static bool dsDraftEqualIgnoringCase(const char* a, const char* b) {
  while (*a && *b) {
    char left = *a >= 'a' && *a <= 'z' ? *a - 'a' + 'A' : *a;
    char right = *b >= 'a' && *b <= 'z' ? *b - 'a' + 'A' : *b;
    if (left != right) return false;
    ++a;
    ++b;
  }
  return !*a && !*b;
}

TEST(ds_event_groups_match_upstream_and_navigate_within_boundaries) {
  linn::reset();
  FILE* file = std::fopen("tests/fixtures/dreamsequence/event_groups.csv", "r");
  CHECK(file != NULL);
  if (!file) return;
  char line[160];
  CHECK(std::fgets(line, sizeof(line), file) != NULL);
  int rows = 0;
  while (std::fgets(line, sizeof(line), file)) {
    int target = 0;
    char expectedCategory[40] = {}, expectedSubcategory[40] = {};
    CHECK_EQ(std::sscanf(line, "%d,%39[^,],%39[^\n]", &target, expectedCategory, expectedSubcategory), 3);
    byte group = 0;
    CHECK(dsEventGroupForTarget(target, group));
    DsEventGroup info;
    const char *category = NULL, *subcategory = NULL;
    CHECK(dsEventGroupInfo(group, info, category, subcategory));
    CHECK(target >= info.first && target <= info.last);
    CHECK(dsDraftEqualIgnoringCase(category, expectedCategory));
    CHECK(dsDraftEqualIgnoringCase(subcategory, expectedSubcategory));
    ++rows;
  }
  std::fclose(file);
  CHECK_EQ(rows, 150);
  uint16_t target = 0;
  CHECK(dsEventGroupNavigate(9, DS_EVENT_FIELD_CATEGORY, 1, target));
  CHECK_EQ(target, 16);
  CHECK(dsEventGroupNavigate(4, DS_EVENT_FIELD_SUBCATEGORY, 1, target));
  CHECK_EQ(target, 10);
  CHECK(dsEventGroupNavigate(1, DS_EVENT_FIELD_SUBCATEGORY, 1, target));
  CHECK_EQ(target, 4);
  CHECK(dsEventGroupNavigate(4, DS_EVENT_FIELD_TARGET, 999, target));
  CHECK_EQ(target, 9);
  CHECK(dsEventGroupNavigate(4, DS_EVENT_FIELD_SUBCATEGORY, -999, target));
  CHECK_EQ(target, 1);
  CHECK(dsEventGroupNavigate(1, DS_EVENT_FIELD_CATEGORY, 999, target));
  CHECK_EQ(target, DS_TARGET_MIDI_EVENT_BASE);
  CHECK(dsEventGroupNavigate(65000, DS_EVENT_FIELD_CATEGORY, -1, target));
  CHECK_EQ(target, 1);
  CHECK(!dsEventGroupNavigate(65000, DS_EVENT_FIELD_TARGET, -1, target));
}

TEST(ds_event_draft_defaults_are_playable_and_reject_invalid_fields) {
  linn::reset();
  unsigned supported = 0, actions = 0, triggers = 0;
  for (uint16_t target = 1; target <= 122; ++target) {
    DsTestRandom random = {};
    DsEngine engine;
    CHECK(dsTestEngineInit(engine, random));
    DsEventDraftSpec spec = dsEventDraftTarget(engine, target, false);
    DsEventRecord record = {};
    bool available = dsEventDraftDefault(engine, target, false, record);
    CHECK_EQ(available, spec.kind != DS_EVENT_DRAFT_UNAVAILABLE);
    if (!available) continue;
    ++supported;
    if (spec.kind == DS_EVENT_DRAFT_ACTION) ++actions;
    if (spec.kind == DS_EVENT_DRAFT_TRIGGER) ++triggers;
    CHECK_EQ(record.target, target);
    CHECK_EQ(record.order, target == DS_TARGET_CHORD_DIVISION ? 1 : 2);
    CHECK_EQ(record.probability, 100);
    CHECK(dsEventDraftValidate(engine, record, false));
    DsEngineEventAdapter adapter;
    dsEngineEventAdapterInitState(adapter);
    CHECK(dsEngineEventAdapterInit(adapter, engine, dsDraftTestRead, NULL));
    CHECK_EQ(dsEngineEventBegin(&adapter, engine, record), DS_EVENT_OP_ACCEPTED);
    DsEventOperationProgress progress = DS_EVENT_OP_PENDING;
    for (int i = 0; i < 1000 && progress == DS_EVENT_OP_PENDING; ++i)
      progress = dsEngineEventPoll(&adapter, engine);
    CHECK_EQ(progress, DS_EVENT_OP_DONE);
  }
  CHECK(supported > 60);
  CHECK_EQ(actions, 6u);
  CHECK_EQ(triggers, 6u);
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsEventRecord record = {};
  CHECK(dsEventDraftDefault(engine, DS_TARGET_TONIC, false, record));
  CHECK(!dsEventDraftDefault(engine, DS_TARGET_CHORD_GENERATE, false, record));
  CHECK(dsEventDraftDefault(engine, DS_TARGET_CHORD_GENERATE, true, record));
  CHECK_EQ(record.operation, DS_EVENT_INVOKE);
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.operation = DS_PARAM_SET;
  CHECK(!dsEventDraftValidate(engine, record, false));
  CHECK(dsEventDraftDefault(engine, DS_TARGET_CHORD_CHANNEL, false, record));
  record.value = 17;
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.value = 2.5;
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.value = 2;
  record.operation = DS_PARAM_RANDOM;
  record.flags = DS_PARAM_LIMIT_WRAP << 1;
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.flags = DS_PARAM_LIMIT_CLAMP << 1;
  record.minimum = 4;
  record.maximum = 2;
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.minimum = 1;
  record.maximum = 16;
  CHECK(dsEventDraftValidate(engine, record, false));
  record.flags |= DS_EVENT_PARAM_RAW;
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.flags = 0;
  record.value = std::numeric_limits<double>::quiet_NaN();
  CHECK(!dsEventDraftValidate(engine, record, false));
  record.value = std::numeric_limits<double>::infinity();
  CHECK(!dsEventDraftValidate(engine, record, false));
}

TEST(ds_event_view_requires_playable_draft_before_save) {
  linn::reset();
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMode mode;
  dsModeInit(mode);
  mode.phase = DS_MODE_ACTIVE;
  mode.engine = &engine;
  DsMappedEventGrid view = {};
  DsSnapshot metadata = {};
  view.active = true;
  view.mode = &mode;
  mode.mappedEventGrid = &view;
  mode.mappedEditor = &view.editor;
  view.editor.mode = &mode;
  view.editor.metadata = &metadata;
  view.editor.status = DS_MAPPED_EDITOR_DIRTY;
  view.editor.draftPresent = true;
  view.editor.draft.target = 4;
  view.selectedTarget = 4;
  view.editor.draft.order = 2;
  view.editor.draft.probability = 100;
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_K3), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
  CHECK(dsEventDraftDefault(engine, DS_TARGET_CHORD_CHANNEL, false, view.editor.draft));
  view.selectedTarget = DS_TARGET_CHORD_CHANNEL;
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_K3), DS_PANEL_BUSY);
  CHECK_EQ(view.editor.status, DS_MAPPED_EDITOR_DIRTY);
}

TEST(ds_event_view_edits_legal_fields_without_changing_the_live_parameter) {
  linn::reset();
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMode mode;
  dsModeInit(mode);
  mode.phase = DS_MODE_ACTIVE;
  mode.engine = &engine;
  DsMappedEventGrid view = {};
  view.active = true;
  view.mode = &mode;
  view.fieldReady = true;
  view.selectedTarget = DS_TARGET_CHORD_CHANNEL;
  mode.mappedEventGrid = &view;
  mode.mappedEditor = &view.editor;
  view.editor.mode = &mode;
  CHECK(dsEventDraftDefault(engine, DS_TARGET_CHORD_CHANNEL, false, view.editor.saved));
  view.editor.draft = view.editor.saved;
  view.editor.savedPresent = view.editor.draftPresent = true;
  view.editor.status = DS_MAPPED_EDITOR_CLEAN;
  view.field = DS_EVENT_FIELD_TARGET;
  byte channel = engine.chord.channel;
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_OPERATION);
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.operation, DS_PARAM_INCREMENT);
  CHECK_EQ(view.editor.draft.value, 0);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_VALUE);
  CHECK_EQ(dsEventViewDelta(mode, 3), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.value, 3);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_LIMIT);
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_MINIMUM);
  CHECK_EQ(dsEventViewDelta(mode, 2), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.minimum, 3);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_MAXIMUM);
  CHECK_EQ(dsEventViewDelta(mode, -2), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.maximum, 14);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_PROBABILITY);
  CHECK_EQ(dsEventViewDelta(mode, -1), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.probability, 99);
  CHECK(dsEventDraftValidate(engine, view.editor.draft, false));
  CHECK_EQ(engine.chord.channel, channel);
  DsPanelReadout readout;
  CHECK(dsEventViewDescribe(mode, readout));
  CHECK_EQ(readout.integer, 99);
  CHECK(readout.percent);
  view.field = DS_EVENT_FIELD_OPERATION;
  CHECK_EQ(dsEventViewDelta(mode, 2), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.operation, DS_PARAM_RANDOM);
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_NEXT), DS_PANEL_APPLIED);
  CHECK_EQ(view.field, DS_EVENT_FIELD_LIMIT);
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ((view.editor.draft.flags & DS_EVENT_PARAM_LIMIT_MASK) >> 1, DS_PARAM_LIMIT_CLAMP);
  view.field = DS_EVENT_FIELD_OPERATION;
  CHECK_EQ(dsEventViewDelta(mode, -3), DS_PANEL_APPLIED);
  CHECK_EQ(view.editor.draft.operation, DS_PARAM_SET);
  CHECK_EQ(view.editor.draft.value, channel);
  view.field = DS_EVENT_FIELD_CATEGORY;
  CHECK_EQ(dsEventViewDelta(mode, -1), DS_PANEL_APPLIED);
  CHECK_EQ(view.selectedTarget, 1);
  CHECK_EQ(view.editor.draft.target, DS_TARGET_TONIC);
  view.field = DS_EVENT_FIELD_SUBCATEGORY;
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK_EQ(view.selectedTarget, 4);
  CHECK(dsEventDraftValidate(engine, view.editor.draft, false));
  CHECK_EQ(dsEventViewKey(mode, DS_PANEL_K3), DS_PANEL_INVALID);
}

TEST(ds_event_view_displays_fractional_tempo_without_modifying_draft) {
  linn::reset();
  DsTestRandom random = {};
  DsEngine engine;
  CHECK(dsTestEngineInit(engine, random));
  DsMode mode;
  dsModeInit(mode);
  mode.phase = DS_MODE_ACTIVE;
  mode.engine = &engine;
  DsPanelState panel;
  dsPanelInit(panel);
  panel.decimalPlaces = 2;
  mode.panel = &panel;
  DsMappedEventGrid view = {};
  view.active = view.fieldReady = true;
  view.field = DS_EVENT_FIELD_VALUE;
  view.selectedTarget = DS_TARGET_TEMPO;
  mode.mappedEventGrid = &view;
  mode.mappedEditor = &view.editor;
  view.editor.mode = &mode;
  CHECK(dsEventDraftDefault(engine, DS_TARGET_TEMPO, false, view.editor.draft));
  view.editor.draftPresent = true;
  view.editor.draft.value = 123.125;
  DsPanelReadout readout;
  CHECK(dsEventViewDescribe(mode, readout));
  CHECK(readout.supported);
  CHECK(!readout.compact);
  CHECK(!strcmp(readout.value, "123.125"));
  CHECK(!strcmp(readout.label, "VALUE STEP 0.01"));
  CHECK_EQ(view.editor.draft.value, 123.125);
  view.editor.saved = view.editor.draft;
  view.editor.savedPresent = true;
  view.editor.status = DS_MAPPED_EDITOR_CLEAN;
  CHECK_EQ(dsEventViewDelta(mode, 1), DS_PANEL_APPLIED);
  CHECK(fabs(view.editor.draft.value - 123.135) < 0.000000001);
}
