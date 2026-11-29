/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

TEST(ds_workspace_arena_preserves_ordinary_mapping_on_both_models) {
  for (byte model : {128, 200}) {
    linn::reset(model);
    CHECK((void*)&noteTouchMapping[0] == (void*)&dsWorkspaceArena.dreamsequence);
    CHECK_EQ((uintptr_t)&dsWorkspaceArena % alignof(DsWorkspace), 0u);
    linn::press(5, 3, 2000, 2000, 600);
    CHECK(cell(5, 3).hasNote());
    CHECK_EQ(noteTouchMapping[LEFT].noteCount, 1);
    byte note = cell(5, 3).note, channel = cell(5, 3).channel;
    CHECK(noteTouchMapping[LEFT].hasTouch(note, channel));
    linn::release(5, 3);
    CHECK_EQ(noteTouchMapping[LEFT].noteCount, 0);
    CHECK(!noteTouchMapping[LEFT].hasTouch(note, channel));
  }
}
