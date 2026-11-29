/* LinnStrument Dreamsequence tests, GPL-3.0. See licenses/README.md. */

TEST(ds_panel_division_readout_preserves_all_labels) {
  linn::reset();
  static const char* const expected[] = {
    "1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T",
    "1/4", "1/3", "1/2", "2/3", "3/4", "1", "1 1/4", "1 1/3", "1 1/2", "1 2/3", "1 3/4",
    "2", "2 1/4", "2 1/3", "2 1/2", "2 2/3", "2 3/4",
    "3", "3 1/4", "3 1/3", "3 1/2", "3 2/3", "3 3/4",
    "4", "4 1/4", "4 1/3", "4 1/2", "4 2/3", "4 3/4",
    "5", "5 1/4", "5 1/3", "5 1/2", "5 2/3", "5 3/4",
    "6", "6 1/4", "6 1/3", "6 1/2", "6 2/3", "6 3/4",
    "7", "7 1/4", "7 1/3", "7 1/2", "7 2/3", "7 3/4", "8"
  };
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelState panel;
  dsPanelInit(panel);
  DsPanelReadout readout;
  struct PageTarget { byte page; uint16_t target; };
  const PageTarget targets[] = {
    {DS_PAGE_CHORD, DS_TARGET_CHORD_DIVISION},
    {DS_PAGE_SONG, DS_TARGET_CROW_CLOCK_DIVISION},
    {DS_PAGE_MOD, DS_PANEL_LFO_TARGET_BASE + 2},
  };
  for (const auto& setting : targets) {
    const bool crow = setting.target == DS_TARGET_CROW_CLOCK_DIVISION;
    panel.page = setting.page;
    byte selection = 0;
    uint16_t visible = 0;
    while (dsPanelTargetAt(panel.page, selection, visible) && visible != setting.target) ++selection;
    CHECK_EQ(visible, setting.target);
    panel.selection[panel.page] = selection;
    for (byte i = crow ? 10 : 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
      uint16_t value = i + 1 + crow;
      if (panel.page == DS_PAGE_MOD) CHECK(dsDivisionLookup(i + 1, value));
      const double readoutValue = value;
      CHECK(dsPanelDescribeValue(panel, engine, readout, &readoutValue));
      CHECK(std::strcmp(readout.value, expected[i]) == 0);
    }
    if (crow) {
      const double index = 11;
      CHECK(dsPanelDescribeValue(panel, engine, readout, &index));
      CHECK(std::strcmp(readout.value, "1/4 (1)") == 0);
    }
  }
}

TEST(ds_panel_deferred_store_covers_every_route_without_aliasing) {
  linn::reset();
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  memset(&pending, 0xff, sizeof(pending));
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  CHECK_EQ(pending.count, 0);
  uint16_t ordinal = 0;
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) {
    for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
      uint16_t slot = 999;
      CHECK(dsPanelDeferredSlot(page, index, slot));
      CHECK_EQ(slot, ordinal);
      double value = ordinal + 0.125;
      CHECK(dsPanelDeferredPut(pending, page, index, value));
      ++ordinal;
    }
  }
  CHECK_EQ(ordinal, DS_PANEL_DEFERRED_SLOTS);
  CHECK_EQ(pending.count, DS_PANEL_DEFERRED_SLOTS);
  ordinal = 0;
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) {
    for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
      double value = -1;
      CHECK(dsPanelDeferredGet(pending, page, index, value));
      CHECK(value == ordinal + 0.125);
      ++ordinal;
    }
  }
  const double exact = 1.0000000001;
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, exact));
  CHECK_EQ(pending.count, DS_PANEL_DEFERRED_SLOTS);
  double value = 0;
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK(value == exact);
  CHECK(dsPanelDeferredRemove(pending, DS_PAGE_SONG, 0));
  CHECK_EQ(pending.count, DS_PANEL_DEFERRED_SLOTS - 1);
  CHECK(!dsPanelDeferredRemove(pending, DS_PAGE_SONG, 0));
  value = 42;
  CHECK(!dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK_EQ(value, 42);
  CHECK(!dsPanelDeferredPut(pending, DS_PAGE_FILE, 0, 1));
  CHECK(!dsPanelDeferredPut(pending, 255, 0, 1));
  uint64_t bits = UINT64_C(0x7ff0000000000000);
  double nonfinite;
  memcpy(&nonfinite, &bits, sizeof(nonfinite));
  CHECK(!dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, nonfinite));
  bits = UINT64_C(0x7ff8000000000000);
  memcpy(&nonfinite, &bits, sizeof(nonfinite));
  CHECK(!dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, nonfinite));
  CHECK_EQ(pending.count, DS_PANEL_DEFERRED_SLOTS - 1);
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  CHECK_EQ(pending.count, 0);
  CHECK(!dsPanelDeferredGet(pending, DS_PAGE_MOD, 0, value));
}

TEST(ds_panel_deferred_core_edits_accumulate_across_pages_without_actions) {
  linn::reset();
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  DsPanelState panel;
  dsPanelInit(panel);
  DsPanelCorePreview preview = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  byte before[sizeof(engine)];
  memcpy(before, &engine, sizeof(engine));
  panel.page = DS_PAGE_SONG;
  panel.selection[panel.page] = 0;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 2), DS_PANEL_APPLIED);
  CHECK(!memcmp(before, &engine, sizeof(engine)));
  double value = 0;
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK(value == 2);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_TONIC, false, 5), DS_PARAM_READY);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, -1), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK(value == 1);
  CHECK_EQ(engine.harmony.tonic, 5);
  panel.selection[panel.page] = 2;
  panel.decimalPlaces = 2;
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 25), DS_PANEL_INVALID);
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 25), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 2, value));
  CHECK(value == 120.25);
  CHECK(engine.runtime.clock.tempo == 120);
  panel.selection[panel.page] = 1;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 2), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 1, value));
  CHECK(value == 3);
  CHECK_EQ(engine.harmony.scale, 1);
  panel.page = DS_PAGE_CHORD;
  byte muteIndex = 0;
  uint16_t target = 0;
  while (muteIndex < dsPanelTargetCount(panel.page) &&
         (!dsPanelTargetAt(panel.page, muteIndex, target) || target != DS_TARGET_CHORD_MUTE)) ++muteIndex;
  CHECK(muteIndex < dsPanelTargetCount(panel.page));
  panel.selection[panel.page] = muteIndex;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_CHORD, muteIndex, value));
  CHECK(value == 2);
  CHECK(!engine.chord.muted);
  CHECK_EQ(pending.count, 4);
  engine.randomOwner = &pending;
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 1), DS_PANEL_BUSY);
  engine.randomOwner = NULL;
  panel.page = DS_PAGE_SONG;
  panel.selection[panel.page] = 0;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK(value == 1);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, -1), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredGet(pending, DS_PAGE_SONG, 0, value));
  CHECK(value == 4);
  panel.page = DS_PAGE_MOD;
  panel.selection[panel.page] = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(pending.count, 4);
  panel.page = DS_PAGE_FILE;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(pending.count, 4);
}

static DsCustomChordStatus dsPanelDeferredTestLookup(void* raw, byte, byte, byte, byte, uint32_t&) {
  return *(bool*)raw ? DS_CUSTOM_BUSY : DS_CUSTOM_DEFAULT;
}

TEST(ds_panel_deferred_session_preserves_edits_until_release) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelState panel;
  dsPanelInit(panel);
  DsPanelDeferredSession session;
  double sessionValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, sessionValues));
  panel.page = DS_PAGE_SONG;
  panel.selection[panel.page] = 0;
  engine.randomOwner = &session;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_BUSY);
  CHECK_EQ(session.state, DS_DEFER_SESSION_IDLE);
  CHECK(session.engine == NULL);
  CHECK(!session.preview.valid);
  engine.randomOwner = NULL;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 2), DS_PANEL_APPLIED);
  panel.selection[panel.page] = 2;
  panel.decimalPlaces = 2;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 25), DS_PANEL_APPLIED);
  panel.selection[panel.page] = 0;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, -1), DS_PANEL_APPLIED);
  CHECK_EQ(session.pending.count, 2);
  CHECK_EQ(engine.harmony.tonic, 0);
  CHECK(engine.runtime.clock.tempo == 120);
  CHECK(dsPanelDeferredSessionRelease(session));
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 1), DS_PANEL_INVALID);
  engine.randomOwner = &session;
  CHECK_EQ(dsPanelDeferredSessionService(session, 100, 32), DS_DEFER_COMMIT_WAIT);
  CHECK_EQ(session.pending.count, 2);
  engine.randomOwner = NULL;
  for (int i = 0; i < 20 && session.state == DS_DEFER_SESSION_COMMITTING; ++i)
    dsPanelDeferredSessionService(session, 100, 32);
  CHECK_EQ(session.state, DS_DEFER_SESSION_FINISHED);
  CHECK_EQ(session.commit.applied, 2);
  CHECK_EQ(engine.harmony.tonic, 1);
  CHECK(engine.runtime.clock.tempo == 120.25);
  CHECK(!dsPanelDeferredSessionCancel(session));
}

TEST(ds_panel_deferred_session_cancel_reports_partial_commit) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  bool lookupBusy = true;
  engine.chord.hasCurrentChord = true;
  engine.chord.lastPattern = 0;
  engine.chord.lastStep = 0;
  engine.chordLookup = dsPanelDeferredTestLookup;
  engine.chordLookupContext = &lookupBusy;
  DsPanelState panel;
  dsPanelInit(panel);
  DsPanelDeferredSession session;
  double sessionValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredSessionInit(session, sessionValues));
  panel.page = DS_PAGE_SONG;
  panel.selection[panel.page] = 0;
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 3), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredSessionCancel(session));
  CHECK_EQ(session.pending.count, 0);
  CHECK_EQ(engine.harmony.tonic, 0);
  CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 3), DS_PANEL_APPLIED);
  panel.selection[panel.page] = 1;
  CHECK_EQ(dsPanelDeferredSessionSelect(session, panel), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredSessionStage(session, panel, 1), DS_PANEL_APPLIED);
  CHECK(dsPanelDeferredSessionRelease(session));
  CHECK_EQ(dsPanelDeferredSessionService(session, 10, 1), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(dsPanelDeferredSessionService(session, 20, 1), DS_DEFER_COMMIT_WAIT);
  CHECK(dsPanelDeferredSessionCancel(session));
  CHECK_EQ(session.state, DS_DEFER_SESSION_CANCELLED);
  CHECK_EQ(session.commit.applied, 1);
  CHECK_EQ(session.pending.count, 0);
  CHECK_EQ(engine.harmony.tonic, 3);
  CHECK_EQ(engine.harmony.scale, 1);
  CHECK(session.pending.owner == NULL);
}

TEST(ds_panel_deferred_readout_matches_applied_value_across_control_types) {
  linn::reset();
  const int16_t lfoDeltas[] = {2, 5, 10, 90, 2, 1, -25, -70, -1, 1, 74, 42};
  const int16_t cvDeltas[] = {2, 1, -20, 20};
  const int16_t busDeltas[] = {1, 1, 7, 1, -1, 5, 1, 2, -3, -5, 1, 1, 1, 1, 1};
  const byte count = 2 + DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + DS_PANEL_BUS_FIELDS;
  for (byte item = 0; item < count; ++item) {
    DsEngine stagedEngine, liveEngine;
    DsTestRandom stagedRandom = {}, liveRandom = {};
    CHECK(dsTestEngineInit(stagedEngine, stagedRandom));
    CHECK(dsTestEngineInit(liveEngine, liveRandom));
    DsVirtualCvBank stagedBank, liveBank;
    CHECK(dsVirtualCvBankInit(stagedBank, 0));
    CHECK(dsVirtualCvBankInit(liveBank, 0));
    stagedEngine.runtime.lattice.enabled = liveEngine.runtime.lattice.enabled = false;
    CHECK(dsEngineAttachVirtualCv(stagedEngine, stagedBank));
    CHECK(dsEngineAttachVirtualCv(liveEngine, liveBank));
    DsPanelState panel;
    dsPanelInit(panel);
    panel.decimalPlaces = 2;
    int16_t delta;
    if (item < 2) {
      panel.page = DS_PAGE_SONG;
      panel.selection[panel.page] = item ? 2 : 0;
      delta = item ? 25 : 2;
    }
    else {
      panel.page = DS_PAGE_MOD;
      byte index = item - 2;
      panel.selection[panel.page] = index < DS_PANEL_LFO_FIELDS ? 9 + index :
        index < DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS ? 9 + 4 * DS_PANEL_LFO_FIELDS + index - DS_PANEL_LFO_FIELDS :
        9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + index - DS_PANEL_LFO_FIELDS - DS_PANEL_CV_FIELDS;
      delta = index < DS_PANEL_LFO_FIELDS ? lfoDeltas[index] :
        index < DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS ? cvDeltas[index - DS_PANEL_LFO_FIELDS] :
        busDeltas[index - DS_PANEL_LFO_FIELDS - DS_PANEL_CV_FIELDS];
    }
    DsPanelDeferredSession session;
  double sessionValues[DS_PANEL_DEFERRED_SLOTS];
    CHECK(dsPanelDeferredSessionInit(session, sessionValues));
    CHECK_EQ(dsPanelDeferredSessionBegin(session, panel, stagedEngine), DS_PANEL_APPLIED);
    CHECK_EQ(dsPanelDeferredSessionStage(session, panel, delta), DS_PANEL_APPLIED);
    CHECK_EQ(dsPanelEditDelta(panel, liveEngine, delta), DS_PANEL_APPLIED);
    DsPanelReadout actual, expected;
    CHECK(dsPanelDescribeDeferred(panel, stagedEngine, session, actual));
    CHECK(dsPanelDescribe(panel, liveEngine, expected));
    CHECK(std::strcmp(actual.label, expected.label) == 0);
    CHECK(std::strcmp(actual.value, expected.value) == 0);
    CHECK_EQ(actual.integer, expected.integer);
    CHECK_EQ(actual.supported, expected.supported);
    CHECK_EQ(actual.option, expected.option);
    CHECK_EQ(actual.percent, expected.percent);
    CHECK_EQ(actual.compact, expected.compact);
    CHECK(!dsPanelDescribeDeferred(panel, liveEngine, session, actual));
    if (item == 2 || item == 2 + DS_PANEL_LFO_FIELDS || item == 2 + DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 6) {
      double invalid = item == 2 + DS_PANEL_LFO_FIELDS ? 6 : -1;
      CHECK(dsPanelDeferredPut(session.pending, panel.page, panel.selection[panel.page], invalid));
      CHECK(!dsPanelDescribeDeferred(panel, stagedEngine, session, actual));
    }
    CHECK(dsPanelDeferredSessionCancel(session));
    CHECK(!dsPanelDescribeDeferred(panel, stagedEngine, session, actual));
  }
}

TEST(ds_panel_deferred_commit_waits_retries_and_reports_partial_cancel) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  bool lookupBusy = true;
  engine.chord.hasCurrentChord = true;
  engine.chord.lastPattern = 0;
  engine.chord.lastStep = 0;
  engine.chordLookup = dsPanelDeferredTestLookup;
  engine.chordLookupContext = &lookupBusy;
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 3));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 1, 2));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 2, 130.25));
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  CHECK(!dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 4));
  CHECK(!dsPanelDeferredRemove(pending, DS_PAGE_SONG, 0));
  CHECK_EQ(dsPanelDeferredCommitService(task, 10, 0), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(dsPanelDeferredCommitService(task, 10, 1), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(engine.harmony.tonic, 3);
  CHECK_EQ(task.applied, 1);
  CHECK_EQ(pending.count, 2);
  CHECK_EQ(dsPanelDeferredCommitService(task, 20, 1), DS_DEFER_COMMIT_WAIT);
  CHECK_EQ(task.cursor, 1);
  CHECK_EQ(task.applied, 1);
  CHECK_EQ(pending.count, 2);
  CHECK_EQ(engine.harmony.scale, 1);
  lookupBusy = false;
  CHECK_EQ(dsPanelDeferredCommitService(task, 30, 1), DS_DEFER_COMMIT_RUNNING);
  CHECK_EQ(engine.harmony.scale, 2);
  CHECK_EQ(task.applied, 2);
  CHECK_EQ(dsPanelDeferredCommitService(task, 40, 1), DS_DEFER_COMMIT_DONE);
  CHECK(engine.runtime.clock.tempo == 130.25);
  CHECK_EQ(task.applied, 3);
  CHECK_EQ(pending.count, 0);
  CHECK(pending.owner == NULL);
  CHECK(!dsPanelDeferredCommitCancel(task));

  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 4));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS, 1));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (int i = 0; i < 20 && task.status == DS_DEFER_COMMIT_RUNNING; ++i)
    dsPanelDeferredCommitService(task, 50, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_UNSUPPORTED);
  CHECK_EQ(task.applied, 1);
  CHECK_EQ(engine.harmony.tonic, 4);
  CHECK_EQ(pending.count, 1);
  CHECK(!dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 5));
  CHECK(dsPanelDeferredCommitRetry(task));
  CHECK_EQ(dsPanelDeferredCommitService(task, 50, 1), DS_DEFER_COMMIT_UNSUPPORTED);
  CHECK_EQ(task.applied, 1);
  CHECK(dsPanelDeferredCommitCancel(task));
  CHECK_EQ(task.status, DS_DEFER_COMMIT_CANCELLED);
  CHECK_EQ(task.applied, 1);
  CHECK_EQ(pending.count, 0);
  CHECK(pending.owner == NULL);
  CHECK_EQ(engine.harmony.tonic, 4);
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 0.5));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  CHECK_EQ(dsPanelDeferredCommitService(task, 60, 1), DS_DEFER_COMMIT_ERROR);
  CHECK_EQ(pending.count, 1);
  CHECK_EQ(task.applied, 0);
  CHECK(dsPanelDeferredCommitRetry(task));
  CHECK_EQ(dsPanelDeferredCommitService(task, 60, 1), DS_DEFER_COMMIT_ERROR);
  CHECK(dsPanelDeferredCommitCancel(task));
  CHECK_EQ(engine.harmony.tonic, 4);
}

TEST(ds_panel_deferred_lfo_matches_live_controls_without_early_changes) {
  linn::reset();
  const int16_t deltas[] = {2, 5, 10, 90, 2, 1, -25, -70, -1, 1, 74, 42};
  const uint32_t now = 100000;
  for (byte index = 0; index < 4; ++index) {
    for (byte field = 0; field < DS_PANEL_LFO_FIELDS; ++field) {
      DsEngine deferred, live;
      DsTestRandom randomDeferred = {}, randomLive = {};
      CHECK(dsTestEngineInit(deferred, randomDeferred));
      CHECK(dsTestEngineInit(live, randomLive));
      deferred.lfos[index].lastMicros = live.lfos[index].lastMicros = now;
      if ((field == 2 && index > 0) || (field == 1 && index == 2)) {
        deferred.lfos[index].syncDivision = live.lfos[index].syncDivision = field == 2 ? 5 : 48;
      }
      if (field == 8 && index == 3) {
        deferred.routes[index].offset = live.routes[index].offset = 32767;
        deferred.ccRoutes[index].offset = live.ccRoutes[index].offset = 32767;
      }
      int16_t delta = field == 2 && index == 2 ? -1 : field == 8 && index == 3 ? 1 : deltas[field];
      DsPanelState panel;
      dsPanelInit(panel);
      panel.page = DS_PAGE_MOD;
      panel.selection[panel.page] = 9 + index * DS_PANEL_LFO_FIELDS + field;
      uint16_t target = 0;
      CHECK(dsPanelCurrentTarget(panel, target));
      DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
      CHECK(dsPanelDeferredInit(pending, pendingValues));
      DsPanelCorePreview preview = {};
      byte before[sizeof(deferred)];
      memcpy(before, &deferred, sizeof(deferred));
      CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, deferred), DS_PANEL_APPLIED);
      CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, deferred, delta), DS_PANEL_APPLIED);
      CHECK(!memcmp(before, &deferred, sizeof(deferred)));
      CHECK_EQ(dsPanelLfoDelta(live, target, delta, now), DS_PANEL_APPLIED);
      DsPanelDeferredCommit task;
      dsPanelDeferredCommitInit(task);
      CHECK(dsPanelDeferredCommitBegin(task, pending, deferred));
      if (index == 0 && field == 1) deferred.runtime.lattice.pulsing = true;
      for (byte pass = 0; pass < 10 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
        dsPanelDeferredCommitService(task, now, 32);
      if (index == 0 && field == 1) {
        CHECK_EQ(task.status, DS_DEFER_COMMIT_WAIT);
        CHECK_EQ(pending.count, 1);
        deferred.runtime.lattice.pulsing = false;
        dsPanelDeferredCommitService(task, now, 32);
      }
      CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
      CHECK_EQ(task.applied, 1);
      if (field == 1) CHECK_EQ(deferred.lfos[index].rateMilliHz, 1050);
      for (byte checkField = 0; checkField < DS_PANEL_LFO_FIELDS; ++checkField) {
        int32_t actual = 0, expected = 0;
        uint16_t checkTarget = DS_PANEL_LFO_TARGET_BASE + index * DS_PANEL_LFO_FIELDS + checkField;
        CHECK(dsPanelLfoValue(deferred, checkTarget, actual));
        CHECK(dsPanelLfoValue(live, checkTarget, expected));
        CHECK(actual == expected);
      }
      CHECK_EQ(deferred.lfos[index].phase, live.lfos[index].phase);
      CHECK_EQ(deferred.lfos[index].lastMicros, live.lfos[index].lastMicros);
    }
  }
}

TEST(ds_panel_deferred_lfo_route_fields_apply_together) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsVirtualCvBank bank = {}; CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false; CHECK(dsEngineAttachVirtualCv(engine, bank));
  DsVirtualPulseSource pulse = {}; CHECK(dsVirtualPulseInit(pulse, bank, 0, 0));
  CHECK_EQ(dsPanelLfoDelta(engine, DS_PANEL_LFO_TARGET_BASE + 5, 5, 100), DS_PANEL_APPLIED);
  CHECK(engine.ccRoutes[0].enabled);
  CHECK_EQ(engine.ccRoutes[0].channel, 1);
  CHECK_EQ(engine.ccRoutes[0].control, 0);
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  DsPanelState panel;
  dsPanelInit(panel);
  DsPanelCorePreview preview = {};
  panel.page = DS_PAGE_MOD;
  panel.selection[panel.page] = 9 + DS_PANEL_LFO_FIELDS + 5;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 5), DS_PANEL_APPLIED);
  panel.selection[panel.page] = 9 + DS_PANEL_LFO_FIELDS + 9;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(!engine.ccRoutes[1].enabled);
  CHECK_EQ(engine.ccRoutes[1].channel, 1);
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (byte pass = 0; pass < 10 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(task.applied, 2);
  CHECK_EQ(pending.count, 0);
  CHECK(engine.ccRoutes[0].enabled);
  CHECK_EQ(engine.ccRoutes[0].channel, 1);
  CHECK(engine.ccRoutes[1].enabled);
  CHECK_EQ(engine.ccRoutes[1].channel, 2);
  CHECK_EQ(engine.ccRoutes[1].control, 0);
  CHECK(dsVirtualPulseClose(pulse));
}

TEST(ds_panel_deferred_cv_matches_live_controls_and_waits) {
  linn::reset();
  const int16_t deltas[] = {2, 1, -200, 200};
  for (byte field = 0; field < DS_PANEL_CV_FIELDS; ++field) {
    DsEngine deferred, live;
    DsTestRandom randomDeferred = {}, randomLive = {};
    CHECK(dsTestEngineInit(deferred, randomDeferred));
    CHECK(dsTestEngineInit(live, randomLive));
    CHECK(dsEngineSetCvSource(deferred, 1, -1500000, 13500000));
    CHECK(dsEngineSetCvSource(live, 1, -1500000, 13500000));
    DsPanelState panel;
    dsPanelInit(panel);
    panel.page = DS_PAGE_MOD;
    panel.selection[panel.page] = 9 + 4 * DS_PANEL_LFO_FIELDS + field;
    uint16_t target = 0;
    CHECK(dsPanelCurrentTarget(panel, target));
    DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
    CHECK(dsPanelDeferredInit(pending, pendingValues));
    DsPanelCorePreview preview = {};
    byte before[sizeof(deferred)];
    memcpy(before, &deferred, sizeof(deferred));
    CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, deferred), DS_PANEL_APPLIED);
    CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, deferred, deltas[field]), DS_PANEL_APPLIED);
    CHECK(!memcmp(before, &deferred, sizeof(deferred)));
    CHECK_EQ(dsPanelCvDelta(live, target, deltas[field]), DS_PANEL_APPLIED);
    DsPanelDeferredCommit task;
    dsPanelDeferredCommitInit(task);
    CHECK(dsPanelDeferredCommitBegin(task, pending, deferred));
    if (field == 2) deferred.cvPending.active = true;
    for (byte pass = 0; pass < 10 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
      dsPanelDeferredCommitService(task, 100, 32);
    if (field == 2) {
      CHECK_EQ(task.status, DS_DEFER_COMMIT_WAIT);
      CHECK_EQ(pending.count, 1);
      deferred.cvPending.active = false;
      dsPanelDeferredCommitService(task, 100, 32);
    }
    CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
    CHECK_EQ(task.applied, 1);
    CHECK_EQ(deferred.cvSource, live.cvSource);
    CHECK_EQ(deferred.cvCenter, live.cvCenter);
    CHECK_EQ(deferred.cvAmplitude, live.cvAmplitude);
    if (field == 2) CHECK_EQ(deferred.cvCenter, -60000000);
    if (field == 3) CHECK_EQ(deferred.cvAmplitude, 120000000);
    CHECK_EQ(deferred.cvHarmonizer.config.enabled, live.cvHarmonizer.config.enabled);
  }
}

TEST(ds_panel_deferred_bus_matches_live_controls_without_early_changes) {
  linn::reset();
  const int16_t deltas[] = {1, 1, 7, 1, -1, 5, 1, 2, -3, -5, 1, 1, 1, 1, 1};
  for (byte bus = 0; bus < 4; ++bus) {
    for (byte field = 0; field < DS_PANEL_BUS_FIELDS; ++field) {
      DsEngine deferred, live;
      DsTestRandom randomDeferred = {}, randomLive = {};
      CHECK(dsTestEngineInit(deferred, randomDeferred));
      CHECK(dsTestEngineInit(live, randomLive));
      DsVirtualCvBank deferredBank, liveBank;
      CHECK(dsVirtualCvBankInit(deferredBank, 0));
      CHECK(dsVirtualCvBankInit(liveBank, 0));
      deferred.runtime.lattice.enabled = live.runtime.lattice.enabled = false;
      bool attachedDeferred = dsEngineAttachVirtualCv(deferred, deferredBank);
      bool attachedLive = dsEngineAttachVirtualCv(live, liveBank);
      CHECK(attachedDeferred);
      CHECK(attachedLive);
      if (!attachedDeferred || !attachedLive) return;
      if (field == 7) deferredBank.envelopes[bus].config.attackMicros = liveBank.envelopes[bus].config.attackMicros = 100099;
      DsPanelState panel;
      dsPanelInit(panel);
      panel.page = DS_PAGE_MOD;
      panel.decimalPlaces = 2;
      panel.selection[panel.page] = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + bus * DS_PANEL_BUS_FIELDS + field;
      uint16_t target = 0;
      CHECK(dsPanelCurrentTarget(panel, target));
      DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
      CHECK(dsPanelDeferredInit(pending, pendingValues));
      DsPanelCorePreview preview = {};
      byte beforeEngine[sizeof(deferred)], beforeBank[sizeof(deferredBank)];
      memcpy(beforeEngine, &deferred, sizeof(deferred));
      memcpy(beforeBank, &deferredBank, sizeof(deferredBank));
      CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, deferred), DS_PANEL_APPLIED);
      CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, deferred, deltas[field]), DS_PANEL_APPLIED);
      CHECK(!memcmp(beforeEngine, &deferred, sizeof(deferred)));
      CHECK(!memcmp(beforeBank, &deferredBank, sizeof(deferredBank)));
      CHECK_EQ(dsPanelBusDelta(panel, live, target, deltas[field]), DS_PANEL_APPLIED);
      DsPanelDeferredCommit task;
      dsPanelDeferredCommitInit(task);
      CHECK(dsPanelDeferredCommitBegin(task, pending, deferred));
      if (bus == 0 && field == 6) deferred.runtime.lattice.pulsing = true;
      for (byte pass = 0; pass < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
        dsPanelDeferredCommitService(task, 100, 32);
      if (bus == 0 && field == 6) {
        CHECK_EQ(task.status, DS_DEFER_COMMIT_WAIT);
        CHECK_EQ(pending.count, 1);
        deferred.runtime.lattice.pulsing = false;
        dsPanelDeferredCommitService(task, 100, 32);
      }
      CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
      CHECK_EQ(task.applied, 1);
      if (field == 6) CHECK_EQ(deferredBank.tuningMilliHz[bus], 440010u);
      for (byte checkField = 0; checkField < DS_PANEL_BUS_FIELDS; ++checkField) {
        int32_t actual = 0, expected = 0;
        uint16_t checkTarget = DS_PANEL_BUS_TARGET_BASE + bus * DS_PANEL_BUS_FIELDS + checkField;
        CHECK(dsPanelBusValue(deferred, checkTarget, actual));
        CHECK(dsPanelBusValue(live, checkTarget, expected));
        CHECK(actual == expected);
      }
      CHECK_EQ(deferredBank.envelopes[bus].config.attackMicros, liveBank.envelopes[bus].config.attackMicros);
      CHECK_EQ(deferredBank.envelopes[bus].config.sustain, liveBank.envelopes[bus].config.sustain);
    }
  }
}

TEST(ds_panel_deferred_bus_route_fields_apply_together) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false;
  bool attached = dsEngineAttachVirtualCv(engine, bank);
  CHECK(attached);
  if (!attached) return;
  DsPanelState panel;
  dsPanelInit(panel);
  panel.page = DS_PAGE_MOD;
  CHECK_EQ(dsPanelBusDelta(panel, engine, DS_PANEL_BUS_TARGET_BASE, 1), DS_PANEL_APPLIED);
  CHECK(bank.ccRoutes[0].enabled);
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  DsPanelCorePreview preview = {};
  byte first = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + DS_PANEL_BUS_FIELDS;
  panel.selection[panel.page] = first;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 1), DS_PANEL_APPLIED);
  panel.selection[panel.page] = first + 1;
  CHECK_EQ(dsPanelCorePreviewBegin(preview, panel, engine), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelDeferredStageCore(pending, preview, panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(!bank.ccRoutes[1].enabled);
  CHECK_EQ(bank.ccRoutes[1].channel, 1);
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  DsVirtualPulseSource pulse = {}; CHECK(dsVirtualPulseInit(pulse, bank, 0, 0));
  for (byte pass = 0; pass < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_WAIT);
  CHECK(!bank.ccRoutes[1].enabled); CHECK(dsVirtualPulseClose(pulse));
  for (byte pass = 0; pass < 12 && (task.status == DS_DEFER_COMMIT_RUNNING || task.status == DS_DEFER_COMMIT_WAIT); ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(task.applied, 2);
  CHECK_EQ(pending.count, 0);
  CHECK(bank.ccRoutes[0].enabled);
  CHECK_EQ(bank.ccRoutes[0].channel, 1);
  CHECK(bank.ccRoutes[1].enabled);
  CHECK_EQ(bank.ccRoutes[1].channel, 2);
}

TEST(ds_panel_deferred_routes_swap_across_lfo_and_bus_atomically) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.runtime.lattice.enabled = false;
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  bool attached = dsEngineAttachVirtualCv(engine, bank);
  CHECK(attached);
  if (!attached) return;
  CHECK_EQ(dsPanelLfoDelta(engine, DS_PANEL_LFO_TARGET_BASE + 5, 5, 100), DS_PANEL_APPLIED);
  DsVirtualCvCcRoute busRoute = bank.ccRoutes[0];
  busRoute.enabled = true;
  busRoute.channel = 2;
  CHECK(dsVirtualCvBankSetCcRoute(bank, 0, busRoute));
  engine.ccState[0].sent = true;
  engine.ccState[0].lastValue = 43;
  engine.ccState[0].lastSentMicros = 77;
  bank.ccRoutes[0].sent = true;
  bank.ccRoutes[0].lastValue = 66;
  bank.ccRoutes[0].lastSentMicros = 88;
  DsPanelDeferred pending;
  double pendingValues[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, pendingValues));
  const byte lfoChannel = 9 + 9;
  const byte busChannel = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 1;
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, lfoChannel, 2));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, busChannel, 1));
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (byte pass = 0; pass < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(task.applied, 2);
  CHECK_EQ(pending.count, 0);
  CHECK(engine.ccRoutes[0].enabled);
  CHECK_EQ(engine.ccRoutes[0].channel, 2);
  CHECK(bank.ccRoutes[0].enabled);
  CHECK_EQ(bank.ccRoutes[0].channel, 1);
  CHECK(!engine.ccState[0].sent);
  CHECK(!bank.ccRoutes[0].sent);

  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, lfoChannel, 1));
  byte beforeEngine[sizeof(engine)], beforeBank[sizeof(bank)];
  memcpy(beforeEngine, &engine, sizeof(engine));
  memcpy(beforeBank, &bank, sizeof(bank));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (byte pass = 0; pass < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_ERROR);
  CHECK_EQ(task.applied, 0);
  CHECK_EQ(pending.count, 1);
  CHECK(!memcmp(beforeEngine, &engine, sizeof(engine)));
  CHECK(!memcmp(beforeBank, &bank, sizeof(bank)));
  CHECK(dsPanelDeferredCommitCancel(task));

  DsCcRoute second = engine.ccRoutes[1];
  second.enabled = true;
  second.channel = 3;
  CHECK(dsEngineSetCcRoute(engine, 1, second));
  engine.ccState[0].sent = engine.ccState[1].sent = true;
  engine.ccState[0].lastValue = 11;
  engine.ccState[1].lastValue = 22;
  engine.ccState[0].lastSentMicros = 111;
  engine.ccState[1].lastSentMicros = 222;
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, lfoChannel, 3));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_MOD, lfoChannel + DS_PANEL_LFO_FIELDS, 2));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  for (byte pass = 0; pass < 12 && task.status == DS_DEFER_COMMIT_RUNNING; ++pass)
    dsPanelDeferredCommitService(task, 100, 32);
  CHECK_EQ(task.status, DS_DEFER_COMMIT_DONE);
  CHECK_EQ(engine.ccRoutes[0].channel, 3);
  CHECK_EQ(engine.ccRoutes[1].channel, 2);
  CHECK(engine.ccState[0].sent && engine.ccState[1].sent);
  CHECK_EQ(engine.ccState[0].lastValue, 22);
  CHECK_EQ(engine.ccState[1].lastValue, 11);
  CHECK_EQ(engine.ccState[0].lastSentMicros, 222);
  CHECK_EQ(engine.ccState[1].lastSentMicros, 111);
}

TEST(ds_panel_strip_relative_no_jump_and_retains_fraction) {
  linn::reset();
  DsPanelState state = {};
  int16_t delta = 99;
  CHECK(dsPanelStripBegin(state, 7, 2500));
  CHECK(dsPanelStripMove(state, 7, 2500, 100, delta));
  CHECK_EQ(delta, 0);
  CHECK(dsPanelStripMove(state, 7, 2560, 100, delta));
  CHECK_EQ(delta, 0);
  CHECK(dsPanelStripMove(state, 7, 2620, 100, delta));
  CHECK_EQ(delta, 1);
  CHECK(dsPanelStripMove(state, 7, 2480, 100, delta));
  CHECK_EQ(delta, -1);
  CHECK(dsPanelStripMove(state, 7, 2300, 100, delta));
  CHECK_EQ(delta, -2);
  CHECK(dsPanelStripEnd(state, 7));
  CHECK(dsPanelStripBegin(state, 8, 100));
  CHECK(dsPanelStripMove(state, 8, 120, 100, delta));
  CHECK_EQ(delta, 0);
}

TEST(ds_panel_strip_rejects_other_owners_and_invalid_values) {
  linn::reset();
  DsPanelState state = {};
  int16_t delta = 55;
  CHECK(!dsPanelStripBegin(state, 0, 100));
  CHECK(!dsPanelStripBegin(state, 1, 4096));
  CHECK(dsPanelStripBegin(state, 1, 100));
  CHECK(!dsPanelStripBegin(state, 2, 200));
  CHECK(!dsPanelStripMove(state, 2, 300, 10, delta));
  CHECK(!dsPanelStripMove(state, 1, -1, 10, delta));
  CHECK(!dsPanelStripMove(state, 1, 300, 0, delta));
  CHECK(!dsPanelStripEnd(state, 2));
  CHECK_EQ(delta, 55);
  CHECK(dsPanelStripMove(state, 1, 300, 10, delta));
  CHECK_EQ(delta, 20);
  CHECK(dsPanelStripEnd(state, 1));
  CHECK(!dsPanelStripMove(state, 1, 300, 10, delta));
}

TEST(ds_panel_coordinates_map_every_control) {
  linn::reset();
  const DsPanelKey top[] = {DS_PANEL_SONG, DS_PANEL_CHORD, DS_PANEL_SEQ1, DS_PANEL_SEQ2,
                            DS_PANEL_SEQ3, DS_PANEL_MIDI, DS_PANEL_MOD, DS_PANEL_EVENTS, DS_PANEL_FILE};
  const DsPanelKey navigation[] = {DS_PANEL_PREVIOUS, DS_PANEL_PREVIOUS, DS_PANEL_PREVIOUS,
    DS_PANEL_GRID_UP, DS_PANEL_GRID_DOWN, DS_PANEL_INFO, DS_PANEL_NEXT, DS_PANEL_NEXT, DS_PANEL_NEXT};
  for (byte i = 0; i < 9; ++i) {
    CHECK_EQ(dsPanelKeyAt(200, 17 + i, 3), top[i]);
    CHECK_EQ(dsPanelKeyAt(200, 17 + i, 2), navigation[i]);
    CHECK_EQ(dsPanelKeyAt(200, 17 + i, 0), i < 3 ? DS_PANEL_K1 : (i < 6 ? DS_PANEL_K2 : DS_PANEL_K3));
    CHECK_EQ(dsPanelKeyAt(200, 17 + i, 1), i == 0 ? DS_PANEL_MINUS : (i == 8 ? DS_PANEL_PLUS : DS_PANEL_STRIP));
    for (byte row = 4; row < 8; ++row) CHECK_EQ(dsPanelKeyAt(200, 17 + i, row), DS_PANEL_NONE);
    CHECK_EQ(dsPanelKeyAt(128, 17 + i, 0), DS_PANEL_NONE);
  }
  CHECK_EQ(dsPanelKeyAt(200, 16, 0), DS_PANEL_NONE);
  CHECK_EQ(dsPanelKeyAt(200, 26, 0), DS_PANEL_NONE);
}

TEST(ds_panel_grouped_keys_use_first_press_and_last_release) {
  linn::reset();
  DsPanelState state = {};
  DsPanelEvent event = {};
  CHECK(dsPanelTouch(state, 200, 17, 0, true, event));
  CHECK(event.valid && event.down && event.key == DS_PANEL_K1);
  CHECK(dsPanelTouch(state, 200, 18, 0, true, event));
  CHECK(!event.valid);
  CHECK(dsPanelTouch(state, 200, 18, 0, true, event));
  CHECK(!event.valid);
  CHECK(dsPanelTouch(state, 200, 17, 0, false, event));
  CHECK(!event.valid);
  CHECK(dsPanelTouch(state, 200, 18, 0, false, event));
  CHECK(event.valid && !event.down && event.key == DS_PANEL_K1);
  CHECK(!dsPanelTouch(state, 128, 17, 0, true, event));
  CHECK_EQ(state.held[0], 0);
}

TEST(ds_grid_coordinates_invert_rows_only_once) {
  linn::reset();
  byte x = 0, y = 0;
  for (byte col = 1; col <= 16; ++col) {
    for (byte row = 0; row < 8; ++row) {
      CHECK(dsGridCoordinates(200, col, row, x, y));
      CHECK_EQ(x, col);
      CHECK_EQ(y, 8 - row);
    }
  }
  CHECK(!dsGridCoordinates(200, 0, 0, x, y));
  CHECK(!dsGridCoordinates(200, 17, 0, x, y));
  CHECK(!dsGridCoordinates(128, 1, 0, x, y));
  CHECK(!dsGridCoordinates(200, 1, 8, x, y));
}

static DsPanelResult dsPanelTestTouch(DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                                      byte column, byte row, bool down) {
  DsPanelEvent event = {};
  if (!dsPanelTouch(panel, 200, column, row, down, event)) return DS_PANEL_INVALID;
  return dsPanelHandleEvent(panel, grid, engine, 200, event);
}

TEST(ds_panel_view_hold_routes_sequence_transforms_and_releases_ownership) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsSeqTrack& track = engine.tracks[0].sequence;
  track.lengths[0] = 3;
  track.rows[0][0] = 1;
  track.rows[0][1] = 2;
  track.rows[0][2] = 4;
  track.rows[0][15] = 8;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_SEQUENCE);
  CHECK_EQ(grid.viewHeld, 2);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_IGNORED);
  DsPanelEvent event = {DS_PANEL_GRID_DOWN, 21, true, true};
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_APPLIED);
  CHECK_EQ(track.rows[0][0], 8);
  CHECK_EQ(track.rows[0][1], 1);
  event.key = DS_PANEL_PREVIOUS;
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_APPLIED);
  CHECK_EQ(track.rows[0][0], 1);
  CHECK_EQ(track.rows[0][1], 2);
  CHECK_EQ(track.rows[0][2], 8);
  event.key = DS_PANEL_PLUS;
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_APPLIED);
  CHECK_EQ(track.rows[0][0], 2);
  CHECK_EQ(track.rows[0][1], 4);
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_BUSY);
  CHECK_EQ(track.rows[0][0], 2);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_SEQUENCE);
  CHECK_EQ(grid.viewHeld, 3);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_CHORD);
  CHECK_EQ(grid.viewHeld, 1);
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.viewHeld, 0);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, false), DS_GRID_IGNORED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  dsGridCancel(grid);
  CHECK_EQ(grid.viewHeld, 0);
}

TEST(ds_panel_view_hold_strip_shifts_sequence_without_editing_menu) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  engine.tracks[0].sequence.rows[0][0] = 1;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_APPLIED);
  CHECK(dsPanelStripBegin(panel, 18, 1000));
  CHECK_EQ(dsPanelEditContextStrip(panel, grid, engine, 200, 18, 1020, 64), DS_PANEL_IGNORED);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], 1);
  CHECK_EQ(dsPanelEditContextStrip(panel, grid, engine, 200, 18, 1150, 64), DS_PANEL_APPLIED);
  CHECK_EQ(engine.tracks[0].sequence.rows[0][0], 2);
  CHECK_EQ(engine.tracks[0].channel, 1);
  engine.runtime.lattice.pulsing = true;
  int16_t position = panel.stripPosition;
  int16_t remainder = panel.stripRemainder;
  CHECK_EQ(dsPanelEditContextStrip(panel, grid, engine, 200, 18, 1250, 64), DS_PANEL_BUSY);
  CHECK_EQ(panel.stripPosition, position);
  CHECK_EQ(panel.stripRemainder, remainder);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  CHECK_EQ(dsPanelEditContextStrip(panel, grid, engine, 200, 18, 1250, 64), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(panel.stripPosition, position);
  CHECK_EQ(panel.stripRemainder, remainder);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, false), DS_GRID_APPLIED);
  CHECK(dsPanelStripEnd(panel, 18));
}

TEST(ds_panel_song_syncs_arranger_and_scrolls_segments) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SONG), DS_PANEL_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_ARRANGER);
  DsPanelEvent next = {DS_PANEL_GRID_DOWN, 21, true, true};
  for (int i = 0; i < 55; ++i) CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, next), DS_PANEL_APPLIED);
  CHECK_EQ(grid.arrangerOffset, 48);
  CHECK_EQ(grid.offset, 0);
  next.key = DS_PANEL_GRID_UP;
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, next), DS_PANEL_APPLIED);
  CHECK_EQ(grid.arrangerOffset, 47);
  CHECK(dsPanelPaintControls(panel, grid, engine, 200));
  CHECK_EQ(getLedColor(20, 2, LED_LAYER_MAIN), COLOR_CYAN);
}

TEST(ds_panel_controller_routes_every_existing_source_target) {
  linn::reset();
  bool seen[123] = {};
  bool native[5] = {};
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) {
    byte count = dsPanelTargetCount(page);
    for (byte index = 0; index < count; ++index) {
      uint16_t target = 0;
      CHECK(dsPanelTargetAt(page, index, target));
      CHECK((target >= 1 && target <= 122) || (target >= DS_TARGET_MIDI_CLOCK_OUTPUT && target <= DS_TARGET_DEDUPE) ||
            (target >= DS_PANEL_LFO_TARGET_BASE && target < DS_PANEL_LFO_TARGET_BASE + 4 * DS_PANEL_LFO_FIELDS) ||
            (target >= DS_PANEL_CV_TARGET_BASE && target < DS_PANEL_CV_TARGET_BASE + DS_PANEL_CV_FIELDS) ||
            (target >= DS_PANEL_BUS_TARGET_BASE && target < DS_PANEL_BUS_TARGET_BASE + 4 * DS_PANEL_BUS_FIELDS));
      if (target >= 1 && target <= 122) { CHECK(!seen[target]); seen[target] = true; }
      else if (target >= DS_TARGET_MIDI_CLOCK_OUTPUT && target <= DS_TARGET_DEDUPE) {
        byte index = target - DS_TARGET_MIDI_CLOCK_OUTPUT;
        CHECK(!native[index]);
        native[index] = true;
      }
    }
    uint16_t target = 4321;
    CHECK(!dsPanelTargetAt(page, count, target));
    CHECK_EQ(target, 4321);
  }
  for (int target = 1; target <= 122; ++target) CHECK(seen[target]);
  CHECK(native[0] && native[1] && native[2] && native[3] && native[4]);
  CHECK_EQ(dsPanelTargetCount(DS_PAGE_EVENTS), 0);
  CHECK_EQ(dsPanelTargetCount(DS_PAGE_FILE), 0);
  CHECK_EQ(dsPanelTargetCount(255), 0);
}

TEST(ds_panel_lfo_controls_edit_and_display_independent_sources) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_MOD), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 3 * DS_PANEL_LFO_FIELDS;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.label, "LFO 4 WAVE") == 0);
  CHECK(strcmp(readout.value, "SINE") == 0);
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].wave, DS_LFO_RISE);
  CHECK_EQ(engine.lfos[0].wave, DS_LFO_SINE);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 5), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].rateMilliHz, 1050);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "1.050 HZ") == 0);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 10), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].syncDivision, 48);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "1/4") == 0);
  CHECK_EQ(dsPanelEditDelta(panel, engine, -10), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].syncDivision, 0);
  CHECK(dsLfoSetSync(engine.lfos[3], micros(), 5));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "5 PULSES") == 0);
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].syncDivision, 6);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 90), DS_PANEL_APPLIED);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK_EQ(readout.integer, 90);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK_EQ(engine.lfos[3].resetPolicy, DS_LFO_RESET_MEASURE);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "MEASURE") == 0);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 5), DS_PANEL_APPLIED);
  CHECK(engine.ccRoutes[3].enabled);
  CHECK(!engine.routes[3].enabled);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "MIDI CC") == 0);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, -25), DS_PANEL_APPLIED);
  CHECK_EQ(engine.ccRoutes[3].depth, 75);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, -70), DS_PANEL_APPLIED);
  CHECK_EQ(engine.ccRoutes[3].amount, -20);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK_EQ(readout.integer, -20);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, -1), DS_PANEL_APPLIED);
  CHECK_EQ(engine.ccRoutes[3].offset, -256);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK_EQ(engine.ccRoutes[3].channel, 2);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 74), DS_PANEL_APPLIED);
  CHECK_EQ(engine.ccRoutes[3].control, 74);
  panel.selection[DS_PAGE_MOD] = 9 + 5;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 5), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 9;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 74), DS_PANEL_APPLIED);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_ERROR);
  CHECK_EQ(engine.ccRoutes[0].base, 0);
  CHECK_EQ(engine.ccRoutes[3].base, 0);
  CHECK(engine.ccRoutes[0].enabled && engine.ccRoutes[3].enabled);
  engine.runtime.lattice.pulsing = true;
  panel.selection[DS_PAGE_MOD] = 9 + 3 * DS_PANEL_LFO_FIELDS + 4;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -1), DS_PANEL_BUSY);
  CHECK_EQ(engine.lfos[3].resetPolicy, DS_LFO_RESET_MEASURE);
}

TEST(ds_panel_lfo_routes_affect_musical_dynamics_and_midi_cc) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_MOD), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 4), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 10;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 74), DS_PANEL_APPLIED);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 64), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 5;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 5), DS_PANEL_APPLIED);
  CHECK(dsEngineServiceCc(engine, micros()));
  linn::drainMidi();
  const uint8_t expected[] = {0xb0, 74, 14};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  panel.selection[DS_PAGE_MOD] = 9 + DS_PANEL_LFO_FIELDS;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 4), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + DS_PANEL_LFO_FIELDS + 5;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  byte effective = 0;
  CHECK(dsEngineResolveDynamics(engine, DS_MOD_SEQ1_DYNAMICS, 70, effective));
  CHECK_EQ(effective, 20);
  CHECK_EQ(engine.tracks[0].dynamics, 70);
}

TEST(ds_panel_lfo_harmonizer_controls_produce_midi) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(engine.cvDurationIndex, 10);
  CHECK_EQ(engine.cvHarmonizer.config.duration, 48);
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_MOD), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 4 * DS_PANEL_LFO_FIELDS;
  DsPanelReadout readout;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK_EQ(engine.cvSource, 1);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "LFO 1") == 0);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(engine.cvHarmonizer.config.enabled);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 12), DS_PANEL_APPLIED);
  CHECK_EQ(engine.cvCenter, 12000000);
  CHECK_EQ(dsPanelEditDelta(panel, engine, -12), DS_PANEL_APPLIED);
  ++panel.selection[DS_PAGE_MOD];
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK_EQ(engine.cvAmplitude, 2000000);
  CHECK_EQ(dsPanelEditDelta(panel, engine, -2), DS_PANEL_APPLIED);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_CHANNEL, false, 2), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_AUTO_REST, false, 2), DS_PARAM_READY);
  CHECK(engine.cvHarmonizer.autoRest);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_MAP, false, 1), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DYNAMICS, false, 70), DS_PARAM_READY);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 1), DS_PARAM_READY);
  engine.chord.muted = true;
  for (byte i = 0; i < 3; ++i) engine.tracks[i].sequence.muted = true;
  CHECK(dsEngineService(engine, 10417, 1, 4));
  linn::drainMidi();
  const uint8_t expected[] = {0x91, 36, 88};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  panel.selection[DS_PAGE_MOD] = 9;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 4), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = 9 + 4 * DS_PANEL_LFO_FIELDS + 3;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK(dsEngineService(engine, 20834, 1, 4));
  CHECK(dsEngineService(engine, 31250, 1, 4));
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 6);
  if (out.size() == 6) CHECK(out[4] != out[1]);
  CHECK(dsLfoSetOffset(engine.lfos[0], 180));
  CHECK(dsEngineService(engine, 41667, 1, 4));
  CHECK(dsEngineService(engine, 52084, 1, 4));
  linn::drainMidi();
  out = host::serialOutput();
  CHECK_EQ(out.size(), 9);
  if (out.size() == 9) CHECK(out[7] != out[4]);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 0), DS_PARAM_READY);
  CHECK(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].enabled);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].queuedDivision, 2);
  panel.selection[DS_PAGE_MOD] = 2;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "MANUAL") == 0);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DURATION, false, 0), DS_PARAM_READY);
  CHECK_EQ(engine.cvHarmonizer.config.duration, 48);
  CHECK(dsLfoSetOffset(engine.lfos[0], 0));
  CHECK(dsEngineService(engine, 62500, 1, 4));
  CHECK(dsEngineService(engine, 72917, 1, 4));
  linn::drainMidi();
  CHECK_EQ(host::serialOutput().size(), 9);
  engine.transportPaused = true;
  engine.runtime.lattice.enabled = false;
  for (byte i = 1; i < DS_LATTICE_PARTS; ++i) engine.runtime.lattice.parts[i].enabled = false;
  CHECK(dsEngineResumePause(engine));
  CHECK(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].enabled);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CV_DIVISION, false, 2), DS_PARAM_READY);
  CHECK_EQ(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].queuedDivision, 3);
  CHECK(engine.runtime.lattice.parts[DS_LATTICE_CV_HARM].enabled);
  CHECK_EQ(engine.cvHarmonizer.config.duration, 3);
}

TEST(ds_panel_virtual_bus_controls_configure_cc_and_envelope) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsVirtualCvBank bank;
  CHECK(dsVirtualCvBankInit(bank, 0));
  engine.runtime.lattice.enabled = false;
  CHECK(dsEngineAttachVirtualCv(engine, bank));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_MOD), DS_PANEL_APPLIED);
  const byte first = 9 + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS;
  const byte bus2 = first + DS_PANEL_BUS_FIELDS;
  panel.selection[DS_PAGE_MOD] = bus2 + 1;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = bus2 + 2;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 74), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = bus2 + 3;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -10), DS_PANEL_APPLIED);
  CHECK_EQ(bank.ccRoutes[1].minimum, -65536);
  panel.selection[DS_PAGE_MOD] = bus2 + 4;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -10), DS_PANEL_APPLIED);
  CHECK_EQ(bank.ccRoutes[1].maximum, 9 * 65536);
  panel.selection[DS_PAGE_MOD] = bus2;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(bank.ccRoutes[1].enabled);
  panel.selection[DS_PAGE_MOD] = bus2 + 5;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 100), DS_PANEL_APPLIED);
  CHECK_EQ(bank.portamentoMicros[1], 100000u);
  panel.selection[DS_PAGE_MOD] = bus2 + 6;
  panel.decimalPlaces = 1;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK_EQ(bank.tuningMilliHz[1], 440100u);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(strcmp(readout.value, "440.100 HZ") == 0);
  panel.selection[DS_PAGE_MOD] = bus2 + 7;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -999), DS_PANEL_APPLIED);
  CHECK_EQ(bank.envelopes[1].config.attackMicros, 100u);
  panel.selection[DS_PAGE_MOD] = bus2 + 9;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -25), DS_PANEL_APPLIED);
  CHECK_EQ(bank.envelopes[1].config.sustain, 32768);
  panel.selection[DS_PAGE_MOD] = bus2 + 11;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(bank.envelopes[1].config.legato);
  panel.selection[DS_PAGE_MOD] = bus2 + 12;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 2), DS_PANEL_APPLIED);
  CHECK_EQ(bank.envelopes[1].config.attackShape, DS_CV_NOW);
  CHECK(dsVirtualCvBankSet(bank, 1, 4 * 65536, 0));
  CHECK(dsVirtualCvBankServiceCc(bank, 0));
  linn::drainMidi();
  const uint8_t expected[] = {0xb1, 74, 64};
  std::vector<uint8_t> out = host::serialOutput();
  CHECK_EQ(out.size(), sizeof(expected));
  for (size_t i = 0; i < out.size() && i < sizeof(expected); ++i) CHECK_EQ(out[i], expected[i]);
  const byte bus3 = first + 2 * DS_PANEL_BUS_FIELDS;
  panel.selection[DS_PAGE_MOD] = bus3 + 1;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = bus3 + 2;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 74), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_MOD] = bus3;
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_ERROR);
  CHECK(!bank.ccRoutes[2].enabled);
  panel.selection[DS_PAGE_MOD] = bus2;
  CHECK_EQ(dsPanelEditDelta(panel, engine, -1), DS_PANEL_APPLIED);
  CHECK(dsEngineDetachVirtualCv(engine));
}

TEST(ds_panel_mod_group_shortcuts_navigate_lfos_and_buses) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_MOD), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, true), DS_PANEL_APPLIED);
  const byte starts[] = {9, 21, 33, 45, 57, 61, 76, 91, 106};
  for (byte start : starts) {
    CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, true), DS_PANEL_APPLIED);
    CHECK_EQ(panel.selection[DS_PAGE_MOD], start);
    CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, false), DS_PANEL_IGNORED);
  }
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(panel.selection[DS_PAGE_MOD], 106);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, false), DS_PANEL_IGNORED);
  panel.selection[DS_PAGE_MOD] = 83;
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(panel.selection[DS_PAGE_MOD], 76);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 2, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(panel.selection[DS_PAGE_MOD], 61);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 2, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, false), DS_PANEL_APPLIED);
  CHECK_EQ(panel.page, DS_PAGE_MOD);
}

TEST(ds_panel_controller_selects_pages_and_edits_independent_tracks) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  grid.offset = 5;
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 20, 3, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 20, 3, false), DS_PANEL_IGNORED);
  CHECK_EQ(panel.page, DS_PAGE_SEQ2);
  CHECK_EQ(panel.selectedTrack, 1);
  CHECK_EQ(grid.view, DS_GRID_SEQUENCE);
  CHECK_EQ(grid.track, 1);
  CHECK_EQ(grid.offset, 0);
  uint16_t target = 0;
  CHECK(dsPanelCurrentTarget(panel, target));
  CHECK_EQ(target, 58);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, true), DS_PANEL_APPLIED);
  CHECK_EQ(engine.tracks[1].voice, 1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, false), DS_PANEL_IGNORED);
  CHECK(dsPanelCurrentTarget(panel, target));
  CHECK_EQ(target, DS_TARGET_SEQ_CHANNEL_1 + DS_TARGET_SEQ_STRIDE);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, false), DS_PANEL_IGNORED);
  CHECK_EQ(engine.tracks[1].channel, 2);
  CHECK_EQ(engine.tracks[0].channel, 1);
  for (int i = 0; i < 30; ++i) {
    CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, true), DS_PANEL_APPLIED);
    CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, false), DS_PANEL_IGNORED);
  }
  CHECK_EQ(panel.selection[DS_PAGE_SEQ2], dsPanelTargetCount(DS_PAGE_SEQ2) - 1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 21, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(grid.offset, 1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 21, 2, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 3, true), DS_PANEL_APPLIED);
  CHECK_EQ(panel.page, DS_PAGE_SONG);
  CHECK_EQ(grid.view, DS_GRID_ARRANGER);
}

TEST(ds_panel_controller_alt_and_sync_do_not_apply_unstaged_edits) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SEQ1), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_SEQ1] = 1;
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, true), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 25, 1, false), DS_PANEL_IGNORED);
  CHECK_EQ(engine.tracks[0].channel, 1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, false), DS_PANEL_APPLIED);
  CHECK_EQ(panel.page, DS_PAGE_SEQ1);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 18, 0, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 0, true), DS_PANEL_APPLIED);
  CHECK(!panel.syncViews);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 0, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 18, 0, false), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SEQ3), DS_PANEL_APPLIED);
  CHECK_EQ(panel.selectedTrack, 2);
  CHECK_EQ(grid.track, 0);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 24, 0, true), DS_PANEL_APPLIED);
  CHECK(panel.syncViews);
  CHECK_EQ(grid.track, 2);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 24, 0, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, false), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, true), DS_PANEL_APPLIED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 17, 0, false), DS_PANEL_APPLIED);
  CHECK_EQ(panel.page, DS_PAGE_FILE);
}

TEST(ds_panel_controller_strip_rolls_back_busy_and_unsupported_edits) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SEQ1), DS_PANEL_APPLIED);
  panel.selection[DS_PAGE_SEQ1] = 23;
  CHECK(dsPanelStripBegin(panel, 9, 2000));
  CHECK_EQ(dsPanelEditStrip(panel, engine, 9, 2050, 100), DS_PANEL_IGNORED);
  CHECK_EQ(panel.stripPosition, 2050);
  CHECK_EQ(dsPanelEditStrip(panel, engine, 9, 2110, 100), DS_PANEL_UNSUPPORTED);
  CHECK_EQ(panel.stripPosition, 2050);
  CHECK_EQ(panel.stripRemainder, 50);
  panel.selection[DS_PAGE_SEQ1] = 1;
  engine.randomOwner = &random;
  CHECK_EQ(dsPanelEditStrip(panel, engine, 9, 2110, 100), DS_PANEL_BUSY);
  CHECK_EQ(panel.stripPosition, 2050);
  CHECK_EQ(panel.stripRemainder, 50);
  engine.randomOwner = NULL;
  CHECK_EQ(dsPanelEditStrip(panel, engine, 9, 2110, 100), DS_PANEL_APPLIED);
  CHECK_EQ(engine.tracks[0].channel, 2);
  CHECK_EQ(panel.stripRemainder, 10);
  CHECK(!dsPanelStripEnd(panel, 10));
  CHECK(dsPanelStripEnd(panel, 9));
  CHECK_EQ(dsPanelEditStrip(panel, engine, 9, 2200, 100), DS_PANEL_INVALID);
}

TEST(ds_panel_controller_info_and_model_guard_are_explicit) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 22, 2, true), DS_PANEL_PARTIAL);
  CHECK(panel.infoHeld);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 22, 2, false), DS_PANEL_PARTIAL);
  CHECK(!panel.infoHeld);
  DsPanelEvent event = {DS_PANEL_PLUS, 25, true, true};
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 128, event), DS_PANEL_INVALID);
  panel.page = DS_PAGE_COUNT;
  CHECK_EQ(dsPanelHandleEvent(panel, grid, engine, 200, event), DS_PANEL_INVALID);
}

TEST(ds_panel_controller_paints_only_fixed_control_rows) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SEQ2), DS_PANEL_APPLIED);
  setLed(16, 3, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  setLed(17, 4, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  CHECK(dsPanelPaintControls(panel, grid, engine, 200));
  CHECK_EQ(getLedColor(20, 3, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(24, 3, LED_LAYER_MAIN), COLOR_BLUE);
  CHECK_EQ(getLedColor(25, 1, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(16, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK_EQ(getLedColor(17, 4, LED_LAYER_MAIN), COLOR_MAGENTA);
  panel.selection[DS_PAGE_SEQ2] = 1;
  CHECK(dsPanelPaintControls(panel, grid, engine, 200));
  CHECK_EQ(getLedColor(25, 1, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(18, 1, LED_LAYER_MAIN), COLOR_BLUE);
  CHECK(!dsPanelPaintControls(panel, grid, engine, 128));
  panel.selection[DS_PAGE_SEQ2] = 255;
  CHECK(!dsPanelPaintControls(panel, grid, engine, 200));
}

TEST(ds_panel_controller_mode_activation_resets_ownership_and_enables_sync) {
  linn::reset();
  DsMode mode;
  DsPanelState panel = {};
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  panel.held[0] = 0x1ff;
  panel.stripActive = true;
  panel.page = DS_PAGE_FILE;
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK(panel.syncViews);
  CHECK_EQ(panel.page, DS_PAGE_SONG);
  CHECK_EQ(panel.held[0], 0);
  CHECK(!panel.stripActive);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
}

static bool dsPanelTestFocusTarget(DsPanelState& panel, uint16_t wanted) {
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
    uint16_t target = 0;
    if (dsPanelTargetAt(page, index, target) && target == wanted) {
      panel.page = page;
      panel.selection[page] = index;
      return true;
    }
  }
  return false;
}

TEST(ds_panel_meter_displays_beat_length) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelReadout readout;
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_METER_NUMERATOR));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(!strcmp(readout.label, "BEATS PER BAR"));
  CHECK(!strcmp(readout.value, "1"));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_METER_DENOMINATOR));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(!strcmp(readout.label, "BEAT LENGTH"));
  CHECK(!strcmp(readout.value, "1/4"));
}

TEST(ds_panel_dedupe_updates_all_note_sources_and_displays_off) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_DEDUPE));
  for (byte index = 0; index <= 10; ++index) {
    uint16_t ticks = 0;
    if (index) CHECK(dsDivisionLookup(index, ticks));
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, index), DS_PARAM_READY);
    CHECK_EQ(engine.dedupeIndex, index);
    CHECK_EQ(engine.dedupeTicks, ticks);
    CHECK_EQ(engine.midiHarmonizer.dedupeTicks, ticks);
    CHECK_EQ(engine.cvHarmonizer.config.dedupeTicks, ticks);
  }
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, 0), DS_PARAM_READY);
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(!strcmp(readout.label, "DEDUPE"));
  CHECK(!strcmp(readout.value, "OFF"));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_DEDUPE, false, 0.5), DS_PARAM_ERROR);
}

TEST(ds_panel_strum_controls_display_source_options) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelReadout readout;
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_STRUM));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM, false, 3), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "HIGH-LOW") == 0);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_STRUM_LENGTH));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM_LENGTH, false, 2), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "1/64") == 0);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_STRUM_CURVE));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_STRUM_CURVE, false, -50), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "-50%") == 0);
}

TEST(ds_panel_readout_names_values_and_unsupported_targets) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelReadout readout;
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_LOOP_ROTATE_1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, -12), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.label, "SEQ 1 LOOP ROTATE") == 0);
  CHECK(std::strcmp(readout.value, "-12") == 0);
  CHECK(readout.supported && readout.compact && !readout.option);
  CHECK_EQ(readout.integer, -12);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 100), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "100") == 0);
  CHECK(!readout.compact);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 128), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "128") == 0);
  CHECK(!readout.compact);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_GRID_1 + DS_TARGET_SEQ_STRIDE));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_GRID_1 + DS_TARGET_SEQ_STRIDE, false, 4), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.label, "SEQ 2 GRID") == 0);
  CHECK(std::strcmp(readout.value, "POOL RANDOM") == 0);
  CHECK(readout.option);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_NOTE_MAP_1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_NOTE_MAP_1, false, 25), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "MASK 8+TR.") == 0);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_DURATION_1));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "STEP") == 0);
  CHECK(!readout.compact);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_DURATION_1, false, 10), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "1/4") == 0);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_DYNAMICS));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.value, "70%") == 0);
  CHECK(dsPanelTestFocusTarget(panel, 4));
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(readout.supported);
  CHECK(std::strcmp(readout.value, "CV") == 0);
  panel.page = DS_PAGE_FILE;
  CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(std::strcmp(readout.label, "FILE") == 0);
  CHECK(!readout.supported);
}

TEST(ds_panel_readout_compact_overflow_and_boundaries) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_LOOP_ROTATE_1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, -12), DS_PARAM_READY);
  setLed(16, 5, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  setLed(17, 3, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(17, 5, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(getLedColor(18, 5, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(getLedColor(16, 5, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK_EQ(getLedColor(17, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 100), DS_PARAM_READY);
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(21, 5, LED_LAYER_MAIN), COLOR_YELLOW);
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 21, 5) & 7, cellSlowPulse);
  CHECK_EQ(getLedColor(19, 5, LED_LAYER_MAIN), COLOR_OFF);
  CHECK(!dsPanelPaintReadout(panel, engine, 128));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 99), DS_PARAM_READY);
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(21, 5, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 0), DS_PARAM_READY);
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(17, 5, LED_LAYER_MAIN), COLOR_OFF);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_GRID_1));
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(17, 5, LED_LAYER_MAIN), COLOR_YELLOW);
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_DYNAMICS));
  CHECK(dsPanelPaintReadout(panel, engine, 200));
  CHECK_EQ(getLedColor(17, 5, LED_LAYER_MAIN), COLOR_CYAN);
}

TEST(ds_panel_info_overlay_clips_and_releases_owned_grid_touches) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_DYNAMICS));
  CHECK_EQ(dsPanelGridTouch(panel, grid, engine, 200, 4, 7, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.steps[0][0], 4);
  panel.infoHeld = true;
  CHECK_EQ(dsPanelGridTouch(panel, grid, engine, 200, 5, 6, true), DS_GRID_IGNORED);
  CHECK_EQ(engine.chord.steps[0][1], 0);
  CHECK_EQ(dsPanelGridTouch(panel, grid, engine, 200, 4, 7, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.owner[3 * 8 + 7], 0);
  setLed(0, 3, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  setLed(17, 3, COLOR_MAGENTA, cellOn, LED_LAYER_MAIN);
  CHECK(dsPanelTextWidth("CHORD DYNAMICS") > 16);
  CHECK(dsPanelPaintGrid(panel, grid, engine, 200, false, 0));
  CHECK_EQ(getLedColor(17, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK_EQ(getLedColor(0, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  unsigned labelPixels = 0;
  for (byte row = 0; row < 8; ++row) for (byte col = 1; col <= 16; ++col)
    if (getLedColor(col, row, LED_LAYER_MAIN) == COLOR_WHITE) ++labelPixels;
  CHECK(labelPixels > 0);
  CHECK(dsPanelPaintGrid(panel, grid, engine, 200, true, 2));
  unsigned valuePixels = 0;
  for (byte row = 0; row < 8; ++row) for (byte col = 1; col <= 16; ++col)
    if (getLedColor(col, row, LED_LAYER_MAIN) == COLOR_WHITE) ++valuePixels;
  CHECK(valuePixels > 0);
  CHECK_EQ(getLedColor(17, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK(!dsPanelPaintInfo(panel, engine, 128, false, 0));
  CHECK_EQ(dsPanelGridTouch(panel, grid, engine, 128, 1, 1, true), DS_GRID_INVALID);
  panel.infoHeld = false;
  CHECK(dsPanelPaintGrid(panel, grid, engine, 200, false, 0));
  CHECK_EQ(getLedColor(4, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(17, 3, LED_LAYER_MAIN), COLOR_MAGENTA);
  CHECK(!dsPanelPaintInfo(panel, engine, 200, false, 0));
}

TEST(ds_panel_readout_all_routes_have_labels_and_explicit_availability) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  unsigned count = 0, supported = 0;
  for (byte page = 0; page < DS_PAGE_COUNT; ++page) for (byte index = 0; index < dsPanelTargetCount(page); ++index) {
    panel.page = page;
    panel.selection[page] = index;
    uint16_t target = 0;
    CHECK(dsPanelCurrentTarget(panel, target));
    DsPanelReadout readout;
    CHECK(dsPanelDescribe(panel, engine, readout));
    CHECK(readout.label[0] != 0);
    CHECK(readout.value[0] != 0);
    double value = 0;
    byte lfoIndex, lfoField;
    bool engineSupports = dsPanelLfoTarget(target, lfoIndex, lfoField) || dsPanelCvTarget(target, lfoField) ||
      dsEngineParamGet(&engine, target, false, value) == DS_PARAM_READY;
    CHECK_EQ(readout.supported, engineSupports);
    if (engineSupports) ++supported;
    else CHECK(std::strcmp(readout.value, "UNAVAILABLE") == 0);
    ++count;
  }
  CHECK_EQ(count, 127u + 4 * DS_PANEL_LFO_FIELDS + DS_PANEL_CV_FIELDS + 4 * DS_PANEL_BUS_FIELDS);
  CHECK(supported > 50);
}

TEST(ds_panel_info_scroll_is_bounded_and_wrap_safe) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_SEQ_LOOP_ROTATE_1));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_SEQ_LOOP_ROTATE_1, false, 128), DS_PARAM_READY);
  panel.infoHeld = true;
  panel.infoStartMillis = 0xffffff00u;
  DsPanelReadout readout;
  CHECK(dsPanelDescribe(panel, engine, readout));
  uint16_t labelWidth = dsPanelTextWidth(readout.label);
  CHECK(labelWidth > 16);
  uint32_t labelDuration = 1400u + (labelWidth - 16) * 160u;
  boolean value = true;
  uint16_t scroll = 999;
  CHECK(dsPanelInfoFrame(panel, engine, panel.infoStartMillis, value, scroll));
  CHECK(!value);
  CHECK_EQ(scroll, 0);
  CHECK(dsPanelInfoFrame(panel, engine, panel.infoStartMillis + 860u, value, scroll));
  CHECK(!value);
  CHECK_EQ(scroll, 1);
  CHECK(dsPanelInfoFrame(panel, engine, panel.infoStartMillis + labelDuration, value, scroll));
  CHECK(value);
  CHECK_EQ(scroll, 0);
  CHECK(dsPanelPaintGridTimed(panel, DsGridState{}, engine, 200, panel.infoStartMillis + labelDuration));
  panel.infoHeld = false;
  CHECK(!dsPanelInfoFrame(panel, engine, 0, value, scroll));
}

TEST(ds_panel_info_navigation_restarts_the_label) {
  linn::reset();
  DsPanelState panel;
  dsPanelInit(panel);
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsPanelSelectPage(panel, grid, DS_PAGE_SEQ1), DS_PANEL_APPLIED);
  host::setMicros(1000000);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 22, 2, true), DS_PANEL_PARTIAL);
  CHECK_EQ(panel.infoStartMillis, 1000u);
  host::setMicros(2500000);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, true), DS_PANEL_APPLIED);
  CHECK_EQ(panel.infoStartMillis, 2500u);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 23, 2, false), DS_PANEL_IGNORED);
  CHECK_EQ(dsPanelTestTouch(panel, grid, engine, 22, 2, false), DS_PANEL_PARTIAL);
}

TEST(ds_panel_crow_clock_division_readout_and_edit) {
  linn::reset();
  DsPanelState panel; dsPanelInit(panel);
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CROW_CLOCK_DIVISION));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 1), DS_PARAM_READY);
  DsPanelReadout readout; CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(readout.supported); CHECK(!readout.compact); CHECK(strcmp(readout.value, "1/192 (48)") == 0);
  CHECK_EQ(dsPanelEditDelta(panel, engine, 1), DS_PANEL_APPLIED);
  CHECK(dsPanelDescribe(panel, engine, readout)); CHECK(strcmp(readout.value, "1/64T (24)") == 0);
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_CLOCK_DIVISION, false, 58), DS_PARAM_READY);
  CHECK(dsPanelDescribe(panel, engine, readout)); CHECK(strcmp(readout.value, "8") == 0);
}

TEST(ds_panel_silent_voice_has_explicit_readout) {
  linn::reset();
  DsPanelState panel; dsPanelInit(panel);
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CHORD_VOICE));
  CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CHORD_VOICE, false, 1), DS_PARAM_READY);
  DsPanelReadout readout; CHECK(dsPanelDescribe(panel, engine, readout));
  CHECK(readout.supported); CHECK(strcmp(readout.value, "NONE") == 0);
}

TEST(ds_panel_crow_output_modes_show_upstream_choices) {
  linn::reset();
  DsPanelState panel; dsPanelInit(panel);
  DsEngine engine; DsTestRandom random = {}; CHECK(dsTestEngineInit(engine, random));
  const char* defaults[] = {"CV", "ENV", "EVENTS", "CLOCK"};
  for (byte i = 0; i < 4; ++i) {
    CHECK(dsPanelTestFocusTarget(panel, DS_TARGET_CROW_OUTPUT_1 + i));
    DsPanelReadout readout; CHECK(dsPanelDescribe(panel, engine, readout));
    CHECK(readout.supported); CHECK(strcmp(readout.value, defaults[i]) == 0);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + i, false, 99), DS_PARAM_READY);
    double value = 0; CHECK_EQ(dsEngineParamGet(&engine, DS_TARGET_CROW_OUTPUT_1 + i, false, value), DS_PARAM_READY);
    CHECK_EQ(value, i == 3 ? 5.0 : 4.0);
    CHECK_EQ(dsEngineParamSet(&engine, DS_TARGET_CROW_OUTPUT_1 + i, false, 1), DS_PARAM_READY);
    CHECK(dsPanelDescribe(panel, engine, readout)); CHECK(strcmp(readout.value, "OFF") == 0);
  }
}

TEST(ds_panel_deferred_clear_preserves_active_commit) {
  linn::reset();
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  DsPanelDeferred pending;
  double values[DS_PANEL_DEFERRED_SLOTS];
  CHECK(dsPanelDeferredInit(pending, values));
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 3));
  DsPanelDeferredCommit task;
  dsPanelDeferredCommitInit(task);
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  CHECK(!dsPanelDeferredClear(pending));
  CHECK(pending.owner == &task);
  CHECK_EQ(pending.count, 1);
  CHECK_EQ(dsPanelDeferredCommitService(task, 10, 1), DS_DEFER_COMMIT_DONE);
  CHECK_EQ(engine.harmony.tonic, 3);
  CHECK(pending.owner == NULL);
  CHECK(dsPanelDeferredPut(pending, DS_PAGE_SONG, 0, 4));
  CHECK(dsPanelDeferredCommitBegin(task, pending, engine));
  CHECK(dsPanelDeferredCommitCancel(task));
  CHECK_EQ(task.status, DS_DEFER_COMMIT_CANCELLED);
  CHECK_EQ(pending.count, 0);
  CHECK(pending.owner == NULL);
}
