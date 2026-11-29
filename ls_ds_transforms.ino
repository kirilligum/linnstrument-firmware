/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua and
lib/functions.lua. Licensed under GNU General Public License version 3.
See licenses/dreamsequence-GPL-3.0.txt.
*/

void dsSeqTransformsInit(DsSeqTransforms& state) {
  memset(&state, 0, sizeof(state));
}

boolean dsSeqTransformValid(const DsSeqTrack& track, byte pattern) {
  if (pattern > 3 || track.lengths[pattern] < 1 || track.lengths[pattern] > 16) return false;
  for (byte i = 0; i < 16; ++i) if (track.rows[pattern][i] & 0xf000u) return false;
  return true;
}

int32_t dsTransformWrap(int32_t offset, byte length) {
  int32_t result = offset % length;
  return result < 0 ? result + length : result;
}

boolean dsSeqRotate(DsSeqTrack& track, byte pattern, int32_t offset, boolean loop) {
  if (!dsSeqTransformValid(track, pattern)) return false;
  byte length = loop ? track.lengths[pattern] : 16;
  byte rotation = dsTransformWrap(offset, length);
  uint16_t copy[16];
  for (byte i = 0; i < length; ++i) copy[(i + rotation) % length] = track.rows[pattern][i];
  for (byte i = 0; i < length; ++i) track.rows[pattern][i] = copy[i];
  return true;
}

boolean dsSeqRotateAbsolute(DsSeqTrack& track, DsSeqTransforms& state, byte pattern,
                             int16_t value, boolean loop) {
  if (pattern > 3 || (loop ? (value < -9999 || value > 9999) : (value < 0 || value > 15))) return false;
  int16_t& previous = loop ? state.loopRotation[pattern] : state.patternRotation[pattern];
  int32_t offset = (int32_t)value - previous;
  if (!dsSeqRotate(track, pattern, offset, loop)) return false;
  previous = value;
  return true;
}

boolean dsSeqShift(DsSeqTrack& track, byte pattern, int32_t offset) {
  if (!dsSeqTransformValid(track, pattern)) return false;
  byte rotation = dsTransformWrap(offset, 12);
  if (!rotation) return true;
  uint16_t copy[16];
  for (byte i = 0; i < 16; ++i) {
    uint16_t row = track.rows[pattern][i];
    copy[i] = ((uint32_t)row << rotation | row >> (12 - rotation)) & 0x0fff;
  }
  memcpy(track.rows[pattern], copy, sizeof(copy));
  return true;
}

boolean dsSeqShiftAbsolute(DsSeqTrack& track, DsSeqTransforms& state, byte pattern, int16_t value) {
  if (pattern > 3 || value < 0 || value > 11) return false;
  int32_t offset = (int32_t)value - state.shift[pattern];
  if (!dsSeqShift(track, pattern, offset)) return false;
  state.shift[pattern] = value;
  return true;
}

boolean dsSeqSyncTransforms(DsSeqTrack& track, DsSeqTransforms& state, byte pattern,
                             int16_t patternRotation, int16_t loopRotation, int16_t shift) {
  if (pattern > 3) return false;
  DsSeqTrack scratch = track;
  DsSeqTransforms history = state;
  if (!dsSeqRotateAbsolute(scratch, history, pattern, patternRotation, false) ||
      !dsSeqRotateAbsolute(scratch, history, pattern, loopRotation, true) ||
      !dsSeqShiftAbsolute(scratch, history, pattern, shift)) return false;
  memcpy(track.rows[pattern], scratch.rows[pattern], sizeof(track.rows[pattern]));
  state = history;
  return true;
}

boolean dsSeqShuffle(DsSeqTrack& track, byte pattern, boolean loop, const byte* draws, byte drawCount) {
  if (!dsSeqTransformValid(track, pattern)) return false;
  byte length = loop ? track.lengths[pattern] : 16;
  if (drawCount != length - 1 || (drawCount && !draws)) return false;
  for (byte i = length; i > 1; --i) if (!draws[length - i] || draws[length - i] > i) return false;
  uint16_t copy[16];
  memcpy(copy, track.rows[pattern], length * sizeof(uint16_t));
  for (byte i = length; i > 1; --i) {
    byte index = draws[length - i] - 1;
    uint16_t value = copy[i - 1];
    copy[i - 1] = copy[index];
    copy[index] = value;
  }
  memcpy(track.rows[pattern], copy, length * sizeof(uint16_t));
  return true;
}
