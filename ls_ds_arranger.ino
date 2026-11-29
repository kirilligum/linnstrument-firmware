/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsArrangerRebuild(DsArranger& arranger, byte activePattern) {
  if (activePattern < 1 || activePattern > 4) return false;
  byte last = 0;
  for (byte i = 0; i < 64; ++i) {
    if (arranger.raw[i] > 4) return false;
    if (arranger.raw[i]) last = i + 1;
  }
  byte length = last ? last : 1;
  byte held = last ? arranger.raw[last - 1] : activePattern;
  for (byte i = 0; i < length; ++i) {
    if (arranger.raw[i]) held = arranger.raw[i];
    arranger.padded[i] = held;
  }
  for (byte i = length; i < 64; ++i) arranger.padded[i] = 0;
  arranger.length = length;
  return true;
}

void dsArrangerInit(DsArranger& arranger) {
  memset(&arranger, 0, sizeof(arranger));
  arranger.raw[0] = 1;
  dsArrangerRebuild(arranger, 1);
}

boolean dsArrangerTogglePattern(DsArranger& candidate, byte activePattern, byte segment, byte pattern) {
  if (segment < 1 || segment > 64 || pattern < 1 || pattern > 4) return false;
  byte& assignment = candidate.raw[segment - 1];
  assignment = assignment == pattern ? 0 : pattern;
  return dsArrangerRebuild(candidate, activePattern);
}

boolean dsArrangerCue(DsArranger& arranger, byte segment) {
  if (!arranger.length || arranger.length > 64 || segment < 1 || segment > arranger.length) return false;
  arranger.queued = segment;
  return true;
}

DsArrangerResult dsArrangerAdvance(DsArranger& arranger, byte& pattern) {
  if (!arranger.length || arranger.length > 64 || arranger.position > 64 || arranger.queued > 64)
    return DS_ARRANGER_INVALID;
  // An edit can shorten the arrangement while the playhead or cue is beyond
  // its new end. A stale cue no longer selects a segment.
  byte next = arranger.queued <= arranger.length ? arranger.queued : 0;
  if (!next) {
    if (arranger.position < arranger.length) next = arranger.position + 1;
    else if (arranger.loop) next = 1;
    else {
      arranger.position = 0;
      arranger.queued = 0;
      return DS_ARRANGER_END;
    }
  }
  if (arranger.padded[next - 1] < 1 || arranger.padded[next - 1] > 4) return DS_ARRANGER_INVALID;
  pattern = arranger.padded[next - 1];
  arranger.position = next;
  arranger.queued = 0;
  return DS_ARRANGER_STEP;
}
