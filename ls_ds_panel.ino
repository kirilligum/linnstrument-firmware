/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsPanelInit(DsPanelState& state) {
  memset(&state, 0, sizeof(state));
  state.syncViews = true;
}

double dsPanelDecimalStep(byte places) {
  static const double steps[] = {1.0, 0.1, 0.01, 0.001, 0.0001, 0.00001, 0.000001};
  return places <= 6 ? steps[places] : 1.0;
}

const char* dsPanelDecimalStepText(byte places) {
  static const char* const labels[] = {"1", "0.1", "0.01", "0.001", "0.0001", "0.00001", "0.000001"};
  return places <= 6 ? labels[places] : labels[0];
}

DsPanelKey dsPanelKeyAt(uint16_t model, byte column, byte row) {
  if (model != 200 || column < 17 || column > 25 || row > 3) return DS_PANEL_NONE;
  byte x = column - 17;
  if (row == 3) return (DsPanelKey)(DS_PANEL_SONG + x);
  if (row == 2) {
    if (x < 3) return DS_PANEL_PREVIOUS;
    if (x == 3) return DS_PANEL_GRID_UP;
    if (x == 4) return DS_PANEL_GRID_DOWN;
    if (x == 5) return DS_PANEL_INFO;
    return DS_PANEL_NEXT;
  }
  if (row == 1) {
    if (x == 0) return DS_PANEL_MINUS;
    if (x == 8) return DS_PANEL_PLUS;
    return DS_PANEL_STRIP;
  }
  if (x < 3) return DS_PANEL_K1;
  if (x < 6) return DS_PANEL_K2;
  return DS_PANEL_K3;
}

boolean dsGridCoordinates(uint16_t model, byte column, byte row, byte& x, byte& y) {
  if (model != 200 || column < 1 || column > 16 || row > 7) return false;
  x = column;
  y = 8 - row;
  return true;
}

boolean dsPanelTouch(DsPanelState& state, uint16_t model, byte column, byte row,
                     boolean down, DsPanelEvent& event) {
  DsPanelKey key = dsPanelKeyAt(model, column, row);
  if (key == DS_PANEL_NONE) return false;
  uint16_t bit = 1u << (column - 17);
  boolean wasHeld = state.held[row] & bit;
  event.valid = false;
  if (wasHeld == down) return true;
  boolean groupHeld = false;
  for (byte x = 0; x < 9; ++x) {
    if ((state.held[row] & (1u << x)) && dsPanelKeyAt(model, x + 17, row) == key && x != column - 17) groupHeld = true;
  }
  if (down) state.held[row] |= bit;
  else state.held[row] &= ~bit;
  if (!groupHeld) {
    event.key = key;
    event.column = column;
    event.down = down;
    event.valid = true;
  }
  return true;
}

boolean dsPanelStripBegin(DsPanelState& state, uint16_t owner, int16_t position) {
  if (!owner || position < 0 || position > 4095 || state.stripActive) return false;
  state.stripPosition = position;
  state.stripRemainder = 0;
  state.stripOwner = owner;
  state.stripActive = true;
  return true;
}

boolean dsPanelStripMove(DsPanelState& state, uint16_t owner, int16_t position,
                          uint16_t sensitivity, int16_t& delta) {
  if (!state.stripActive || owner != state.stripOwner || position < 0 || position > 4095 ||
      !sensitivity || sensitivity > 4095) return false;
  int32_t movement = (int32_t)position - state.stripPosition + state.stripRemainder;
  delta = movement / sensitivity;
  state.stripRemainder = movement - (int32_t)delta * sensitivity;
  state.stripPosition = position;
  return true;
}

boolean dsPanelStripEnd(DsPanelState& state, uint16_t owner) {
  if (!state.stripActive || owner != state.stripOwner) return false;
  state.stripActive = false;
  state.stripOwner = 0;
  state.stripRemainder = 0;
  return true;
}
