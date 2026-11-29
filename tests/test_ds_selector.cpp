/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsSelectorTestOwner { bool ready, accept, removeOnCheck; unsigned requests; };
static bool dsSelectorTestAvailable(void* raw) {
  DsSelectorTestOwner& owner = *(DsSelectorTestOwner*)raw;
  if (owner.removeOnCheck) dsModeSelectorRemove(&owner);
  return owner.ready;
}
static bool dsSelectorTestRequest(void* raw) {
  DsSelectorTestOwner& owner = *(DsSelectorTestOwner*)raw;
  ++owner.requests;
  return owner.accept;
}

TEST(ds_selector_uses_the_cell_below_sequencer_only_when_owner_is_ready) {
  linn::reset();
  DsSelectorTestOwner owner = {};
  paintPerSplitDisplay(LEFT);
  CHECK_EQ(getLedColor(14, 3, LED_LAYER_MAIN), COLOR_OFF);
  CHECK(dsModeSelectorInstall(&owner, dsSelectorTestAvailable, dsSelectorTestRequest));
  CHECK(!dsModeSelectorInstall(&owner, dsSelectorTestAvailable, dsSelectorTestRequest));
  CHECK(!dsModeSelectorAvailable());
  owner.ready = true;
  paintPerSplitDisplay(LEFT);
  CHECK_EQ(getLedColor(14, 3, LED_LAYER_MAIN), COLOR_CYAN);
  setDisplayMode(displayPerSplit);
  linn::select(14, 3);
  handlePerSplitSettingNewTouch();
  CHECK_EQ(owner.requests, 1u);
  CHECK_EQ(displayMode, displayPerSplit);
  owner.accept = true;
  handlePerSplitSettingNewTouch();
  CHECK_EQ(owner.requests, 2u);
  CHECK_EQ(displayMode, displayNormal);
  CHECK(dsModeSelectorRemove(&owner));
  CHECK(!dsModeSelectorRemove(&owner));
  linn::reset(128);
  owner = {};
  owner.ready = owner.accept = true;
  CHECK(dsModeSelectorInstall(&owner, dsSelectorTestAvailable, dsSelectorTestRequest));
  CHECK(!dsModeSelectorAvailable());
  CHECK(!dsModeSelectorRequest());
  CHECK_EQ(owner.requests, 0u);
  CHECK(dsModeSelectorRemove(&owner));
}

TEST(ds_selector_does_not_call_a_removed_owner) {
  linn::reset();
  DsSelectorTestOwner owner = {};
  owner.ready = owner.accept = owner.removeOnCheck = true;
  CHECK(dsModeSelectorInstall(&owner, dsSelectorTestAvailable, dsSelectorTestRequest));
  bool available = dsModeSelectorAvailable();
  CHECK(!available);
  if (available) return;
  CHECK(dsModeSelectorInstall(&owner, dsSelectorTestAvailable, dsSelectorTestRequest));
  CHECK(!dsModeSelectorRequest());
  CHECK_EQ(owner.requests, 0u);
  CHECK(dsModeSelector.context == NULL);
}
