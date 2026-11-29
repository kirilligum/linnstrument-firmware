/* Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_grid_chord_release_keeps_original_owner_across_view_change) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  CHECK(dsGridSetView(grid, DS_GRID_CHORD, 0, 8));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 5, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.steps[0][15], 5);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 5, 0, true), DS_GRID_IGNORED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 5, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 5, 0, true), DS_GRID_APPLIED);
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 2, 0));
  engine.chord.activePattern = 1;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 5, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.steps[0][15], 0);
  CHECK_EQ(engine.chord.steps[1][15], 0);
}

TEST(ds_grid_chord_hold_cancel_preserves_selected_chord) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  engine.chord.steps[0][0] = 2;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 7, true), DS_GRID_APPLIED);
  CHECK(dsGridKeepChord(grid, 2, 7));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 7, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.steps[0][0], 2);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 7, true), DS_GRID_APPLIED);
  dsGridCancel(grid);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 7, false), DS_GRID_IGNORED);
  CHECK_EQ(engine.chord.steps[0][0], 2);
}

static bool dsGridTestArrangerEvents(void*, DsEngine&, byte, byte, byte) { return true; }

TEST(ds_grid_arranger_assignment_paging_and_playback_controls) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 2, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_ARRANGER);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 2, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 10, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.arrangerOffset, 48);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 10, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 7, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.arranger.raw[63], 1);
  CHECK_EQ(engine.arranger.length, 64);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 7, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.arranger.raw[62], 2);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, false), DS_GRID_APPLIED);
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, true), DS_GRID_BUSY);
  CHECK_EQ(engine.arranger.raw[62], 2);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.arranger.raw[62], 0);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, true), DS_GRID_UNSUPPORTED);
  CHECK(!engine.arrangerEnabled);
  engine.arrangerEvents = dsGridTestArrangerEvents;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, true), DS_GRID_APPLIED);
  CHECK(engine.arrangerEnabled);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 0, true), DS_GRID_APPLIED);
  CHECK(engine.arranger.loop);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 3, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.timelineSegment, 50);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 2, 3, false), DS_GRID_APPLIED);
  CHECK(dsGridPaint(grid, engine, 200));
  CHECK_EQ(getLedColor(16, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(10, 0, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(getLedColor(1, 0, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(16, 2, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK(!dsGridPaint(grid, engine, 128));
}

TEST(ds_grid_three_view_holds_retain_first_remaining_owner) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 2, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_SEQUENCE);
  CHECK_EQ(grid.viewHeld, 7);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_ARRANGER);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 2, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_CHORD);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, false), DS_GRID_APPLIED);
  CHECK_EQ(grid.viewCount, 0);
  CHECK_EQ(grid.viewHeld, 0);
}

TEST(ds_grid_held_view_pattern_keys_toggle_mute_without_queueing) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 7, true), DS_GRID_APPLIED);
  CHECK(engine.chord.muted);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 7, true), DS_GRID_IGNORED);
  CHECK(engine.chord.muted);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 7, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.queuedPattern, 255);
  CHECK(dsGridPaint(grid, engine, 200));
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 16, 7) & 7, cellSlowPulse);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, true), DS_GRID_APPLIED);
  CHECK(engine.tracks[1].sequence.muted);
  CHECK(!engine.tracks[0].sequence.muted);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.cursor.queuedPattern, 255);
  CHECK(dsGridPaint(grid, engine, 200));
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 15, 7) & 7, cellSlowPulse);
  engine.runtime.lattice.pulsing = true;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 6, true), DS_GRID_BUSY);
  CHECK(engine.tracks[1].sequence.muted);
  engine.runtime.lattice.pulsing = false;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, false), DS_GRID_APPLIED);
}

TEST(ds_grid_timeline_keeps_staged_shift_until_retried_or_cancelled) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine;
  DsTestRandom random = {};
  CHECK(dsTestEngineInit(engine, random));
  CHECK(dsGridSetView(grid, DS_GRID_ARRANGER, 0, 0));
  grid.arrangerOffset = 48;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 3, true), DS_GRID_APPLIED);
  CHECK(grid.timelineHeld);
  CHECK_EQ(grid.timelineSegment, 64);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_UNSUPPORTED);
  CHECK_EQ(grid.view, DS_GRID_ARRANGER);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 3, true), DS_GRID_UNSUPPORTED);
  grid.timelineShift = -2;
  grid.timelineShiftMode = true;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 7, true), DS_GRID_UNSUPPORTED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 3, false), DS_GRID_APPLIED);
  CHECK(!grid.timelineHeld);
  CHECK(grid.timelinePending);
  CHECK_EQ(grid.timelineSegment, 64);
  CHECK_EQ(grid.timelineShift, -2);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 3, true), DS_GRID_UNSUPPORTED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 3, true), DS_GRID_APPLIED);
  CHECK(grid.timelineHeld);
  CHECK_EQ(grid.timelineShift, -2);
  grid.timelineShift = 0;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 3, false), DS_GRID_APPLIED);
  CHECK(!grid.timelinePending);
  CHECK_EQ(grid.timelineSegment, 0);
  CHECK(!grid.timelineShiftMode);
}

TEST(ds_grid_sequence_mono_poly_lengths_and_bounds) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  dsSeqInitTrack(engine.tracks[1].sequence);
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 1, 8));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 4, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.rows[0][15], 8);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 4, 0, false), DS_GRID_APPLIED);
  engine.tracks[1].sequence.poolMode = 2;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 1, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.rows[0][15], 9);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 13, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.lengths[0], 16);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 0, true), DS_GRID_UNSUPPORTED);
  CHECK_EQ(dsGridTouch(grid, engine, 128, 1, 0, true), DS_GRID_INVALID);
  CHECK(!dsGridSetView(grid, DS_GRID_SEQUENCE, 3, 0));
}

TEST(ds_grid_paints_chord_steps_and_pattern_state) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  engine.chord.lengths[0] = 16;
  engine.chord.steps[0][0] = 2;
  engine.chord.position = 1;
  engine.chord.queuedPattern = 1;
  for (byte i = 0; i < 3; ++i) dsSeqInitTrack(engine.tracks[i].sequence);
  CHECK(dsGridPaint(grid, engine, 200));
  CHECK_EQ(getLedColor(2, 7, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(getLedColor(3, 7, LED_LAYER_MAIN), COLOR_BLUE);
  CHECK_EQ(getLedColor(15, 7, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(16, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(16, 6, LED_LAYER_MAIN), COLOR_YELLOW);
  CHECK_EQ(getLedColor(16, 1, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(ledVisible(LED_LAYER_MAIN, 15, 0) & 7, cellSlowPulse);
}

TEST(ds_grid_paints_sequence_window_without_touching_128) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  for (byte i = 0; i < 3; ++i) dsSeqInitTrack(engine.tracks[i].sequence);
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 1, 8));
  engine.tracks[1].sequence.rows[0][15] = 1u << 11;
  engine.tracks[1].sequence.lengths[0] = 16;
  engine.tracks[1].sequence.cursor.position = 16;
  engine.tracks[0].sequence.cursor.queuedPattern = 1;
  CHECK(dsGridPaint(grid, engine, 200));
  CHECK_EQ(getLedColor(12, 0, LED_LAYER_MAIN), COLOR_WHITE);
  CHECK_EQ(getLedColor(1, 0, LED_LAYER_MAIN), COLOR_BLUE);
  CHECK_EQ(getLedColor(13, 0, LED_LAYER_MAIN), COLOR_CYAN);
  CHECK_EQ(getLedColor(15, 7, LED_LAYER_MAIN), COLOR_GREEN);
  CHECK_EQ(getLedColor(14, 6, LED_LAYER_MAIN), COLOR_YELLOW);
  linn::reset(128);
  setLed(1, 0, COLOR_RED, cellOn);
  CHECK(!dsGridPaint(grid, engine, 128));
  CHECK_EQ(getLedColor(1, 0, LED_LAYER_MAIN), COLOR_RED);
}

TEST(ds_grid_selects_views_and_queues_chord_pattern) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  engine.chord.queuedPattern = 255;
  engine.arrangerEnabled = true;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 6, true), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.queuedPattern, 255);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 6, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.chord.queuedPattern, 1);
  CHECK(!engine.arrangerEnabled);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_SEQUENCE);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 0, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 16, 1, true), DS_GRID_APPLIED);
  CHECK_EQ(grid.view, DS_GRID_CHORD);
}

TEST(ds_grid_sequence_pattern_queue_and_second_tap) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  for (byte i = 0; i < 3; ++i) dsSeqInitTrack(engine.tracks[i].sequence);
  engine.tracks[1].sequence.cursor.changeMode = 2;
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 0, 0));
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.cursor.queuedPattern, 2);
  CHECK_EQ(grid.track, 1);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.cursor.activePattern, 2);
  CHECK_EQ(engine.tracks[1].sequence.cursor.queuedPattern, 255);
}

TEST(ds_grid_multiple_pattern_keys_do_not_partially_copy) {
  linn::reset();
  DsGridState grid = {};
  DsEngine engine = {};
  for (byte i = 0; i < 3; ++i) dsSeqInitTrack(engine.tracks[i].sequence);
  CHECK(dsGridSetView(grid, DS_GRID_SEQUENCE, 0, 0));
  engine.tracks[0].sequence.rows[0][0] = 17;
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, true), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 6, true), DS_GRID_UNSUPPORTED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 14, 6, false), DS_GRID_APPLIED);
  CHECK_EQ(dsGridTouch(grid, engine, 200, 15, 5, false), DS_GRID_APPLIED);
  CHECK_EQ(engine.tracks[1].sequence.rows[1][0], 0);
  CHECK_EQ(engine.tracks[0].sequence.cursor.queuedPattern, 255);
  CHECK_EQ(engine.tracks[1].sequence.cursor.activePattern, 0);
  CHECK_EQ(grid.patternHeld, 0);
  CHECK(!grid.patternConflict);
}
