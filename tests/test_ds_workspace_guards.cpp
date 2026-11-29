/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

static void dsWorkspaceTestOccupy() {
  new (&dsWorkspaceArena.dreamsequence) DsWorkspace{};
  byte* bytes = (byte*)&dsWorkspaceArena;
  std::memset(bytes, 0, sizeof(dsWorkspaceArena));
  unsigned short count = 1;
  std::memcpy(bytes + offsetof(NoteTouchMapping, noteCount), &count, sizeof(count));
  bytes[offsetof(NoteTouchMapping, firstNote)] = 60;
  bytes[offsetof(NoteTouchMapping, firstChannel)] = 1;
  bytes[offsetof(NoteTouchMapping, lastNote)] = 60;
  bytes[offsetof(NoteTouchMapping, lastChannel)] = 1;
  bytes[offsetof(NoteTouchMapping, musicalTouchCount)] = 1;
  NoteEntry entry = {};
  entry.colRow = combineColRow(5, 3);
  entry.nextNote = -1;
  entry.previousNote = -1;
  std::memcpy(bytes + offsetof(NoteTouchMapping, mapping) + (60 * 16) * sizeof(NoteEntry),
              &entry, sizeof(entry));
  lastValueMidiNotesOn[LEFT][60][0] = 1;
  dsWorkspaceOwner = DS_WORKSPACE_DREAMSEQUENCE;
}

static void dsWorkspaceTestRestore() {
  dsWorkspaceOwner = DS_WORKSPACE_ORDINARY;
  new (&dsWorkspaceArena.ordinary) DsOrdinaryWorkspace;
  initializeArpeggiator();
  initializeLastMidiExpressionTracking();
  lastValueMidiNotesOn[LEFT][60][0] = 0;
}

static std::vector<byte> dsWorkspaceTestSnapshot() {
  byte* bytes = (byte*)&dsWorkspaceArena;
  return std::vector<byte>(bytes, bytes + sizeof(dsWorkspaceArena));
}

TEST(ds_workspace_guard_blocks_ordinary_reset_and_midi_cleanup) {
  linn::reset();
  dsWorkspaceTestOccupy();
  std::vector<byte> before = dsWorkspaceTestSnapshot();
  resetAllTouches();
  initializeArpeggiator();
  midiSendNoteOffForAllTouches(LEFT);
  CHECK(before == dsWorkspaceTestSnapshot());
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsWorkspaceTestRestore();
}

TEST(ds_workspace_guard_blocks_arpeggiator_and_latch_access) {
  linn::reset();
  dsWorkspaceTestOccupy();
  std::vector<byte> before = dsWorkspaceTestSnapshot();
  playingArpNote[LEFT] = stepArpNote[LEFT] = 60;
  playingArpChannel[LEFT] = stepArpChannel[LEFT] = 1;
  Global.arpDirection = ArpReplayAll;
  Global.arpOctave = 0;
  Split[LEFT].arpeggiator = false;
  cell(5, 3).velocity = 100;
  handleArpeggiatorNoteOff(LEFT, 60, 1);
  sendArpeggiatorStepMidiOff(LEFT);
  advanceArpeggiatorForSplit(LEFT);
  performSwitchAssignmentOff(0, ASSIGNED_LATCH, LEFT);
  CHECK(before == dsWorkspaceTestSnapshot());
  CHECK_EQ(lastValueMidiNotesOn[LEFT][60][0], 1);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  dsWorkspaceTestRestore();
}

TEST(ds_workspace_guard_blocks_ordinary_touch_but_keeps_global_settings) {
  linn::reset();
  dsWorkspaceTestOccupy();
  std::vector<byte> before = dsWorkspaceTestSnapshot();
  linn::press(5, 3, 2000, 2000, 600);
  CHECK_EQ(cell(5, 3).touched, ignoredCell);
  linn::release(5, 3);
  CHECK_EQ(cell(5, 3).touched, untouchedCell);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  CHECK(before == dsWorkspaceTestSnapshot());
  host::setSensor(0, GLOBAL_SETTINGS_ROW, 2000, 2000, 400);
  for (byte i = 0; i < 3; ++i) linn::scan(0, GLOBAL_SETTINGS_ROW);
  CHECK_EQ(displayMode, displayGlobal);
  linn::release(0, GLOBAL_SETTINGS_ROW);
  CHECK(before == dsWorkspaceTestSnapshot());
  dsWorkspaceTestRestore();
}

TEST(ds_workspace_guard_blocks_direct_ordinary_touch_helpers) {
  linn::reset();
  dsWorkspaceTestOccupy();
  std::vector<byte> before = dsWorkspaceTestSnapshot();
  linn::select(6, 3);
  sensorCell->note = 61;
  sensorCell->channel = 1;
  sensorCell->velocity = 100;
  cell(5, 3).note = 60;
  cell(5, 3).channel = 1;
  transferFromSameRowCell(5);
  CHECK_EQ(sensorCell->note, 61);
  transferToSameRowCell(5);
  CHECK_EQ(cell(5, 3).note, 60);
  CHECK_EQ(countTouchesForMidiChannel(LEFT, 5, 3), 0);
  prepareNewNote(62);
  CHECK_EQ(sensorCell->note, 61);
  sendNewNote();
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  sensorCell->vcount = VELOCITY_TOTAL_SAMPLES;
  unsigned long prior = lastTouchMoment = 123;
  CHECK(!handleXYZupdate());
  CHECK_EQ(lastTouchMoment, prior);
  CHECK(before == dsWorkspaceTestSnapshot());
  dsWorkspaceTestRestore();
}

TEST(ds_workspace_guard_blocks_mapping_cleanup_and_late_release) {
  linn::reset();
  dsWorkspaceTestOccupy();
  std::vector<byte> before = dsWorkspaceTestSnapshot();
  DsOrdinaryCleanup cleanup;
  dsOrdinaryCleanupInit(cleanup);
  CHECK(!dsOrdinaryCleanupBegin(cleanup, true));
  cleanup.phase = DS_ORDINARY_CLEANUP_RUNNING;
  CHECK(!dsOrdinaryCleanupService(cleanup, 1));
  dsWorkspaceOwner = DS_WORKSPACE_RESTORING;
  CHECK(!dsOrdinaryCleanupService(cleanup, 1));
  dsWorkspaceOwner = DS_WORKSPACE_DREAMSEQUENCE;
  linn::touch(5, 3, 600);
  cell(5, 3).note = 60;
  cell(5, 3).channel = 1;
  linn::release(5, 3);
  linn::drainMidi();
  CHECK(host::serialOutput().empty());
  CHECK(before == dsWorkspaceTestSnapshot());
  dsWorkspaceTestRestore();
}

TEST(ds_workspace_guard_mode_reserves_until_exit) {
  linn::reset();
  linn::press(5, 3, 2000, 2000, 600);
  byte note = cell(5, 3).note, channel = cell(5, 3).channel;
  linn::drainMidi();
  host::clearSerialOutput();
  DsMode mode, other;
  dsModeInit(mode);
  dsModeInit(other);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESERVED);
  CHECK(!dsModeRequestEnter(other, 200, true));
  resetAllTouches();
  CHECK_EQ(lastValueMidiNotesOn[LEFT][note][channel - 1], 1);
  for (byte i = 0; i < 3 && mode.ordinaryCleanup.phase == DS_ORDINARY_CLEANUP_RUNNING; ++i)
    CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK_EQ(mode.ordinaryCleanup.phase, DS_ORDINARY_CLEANUP_DONE);
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_RESERVED);
  linn::release(5, 3);
  linn::press(7, 3, 2000, 2000, 600);
  CHECK_EQ(cell(7, 3).touched, ignoredCell);
  linn::release(7, 3);
  CHECK(dsModeRequestExit(mode));
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
  CHECK(dsOrdinaryMappingsAvailable());
  linn::drainMidi();
  host::clearSerialOutput();
  linn::press(8, 3, 2000, 2000, 600);
  CHECK(cell(8, 3).hasNote());
  CHECK_EQ(noteTouchMapping[LEFT].noteCount, 1);
  linn::release(8, 3);
}

TEST(ds_workspace_guard_refuses_to_release_an_active_union) {
  linn::reset();
  DsMode mode;
  DsEngine engine = {};
  DsGridState grid = {};
  DsPanelState panel = {};
  dsModeInit(mode);
  CHECK(dsModeRequestEnter(mode, 200, true));
  CHECK(dsModeBeginOrdinaryCleanup(mode, true));
  dsWorkspaceOwner = DS_WORKSPACE_DREAMSEQUENCE;
  CHECK(!dsModeRequestExit(mode));
  CHECK_EQ(mode.phase, DS_MODE_ENTERING);
  dsWorkspaceOwner = DS_WORKSPACE_RESERVED;
  CHECK(dsModeServiceOrdinaryCleanup(mode, 4096));
  CHECK(dsModeActivate(mode, true, engine, grid, panel));
  CHECK(dsModeRequestExit(mode));
  dsWorkspaceOwner = DS_WORKSPACE_DREAMSEQUENCE;
  CHECK(!dsModeServiceExit(mode, 2048));
  CHECK_EQ(mode.phase, DS_MODE_LEAVING);
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_DREAMSEQUENCE);
  dsWorkspaceOwner = DS_WORKSPACE_RESERVED;
  CHECK(dsModeServiceExit(mode, 2048));
  CHECK_EQ(dsWorkspaceOwner, DS_WORKSPACE_ORDINARY);
}
