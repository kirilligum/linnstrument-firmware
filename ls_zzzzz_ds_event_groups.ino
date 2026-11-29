/* Derived from Dreamsequence by Dan Stroud, GPL-3.0. See licenses/README.md. */

static const char* const dsEventCategories[] = {
  "SONG", "CHORD", "SEQ 1", "SEQ 2", "SEQ 3", "MIDI IN", "CV IN", "CROW EVENTS", "MIDI OUT"
};
static const char* const dsEventSubcategories[] = {
  "MOOD", "CONFIG", "ARRANGER", "GENERATOR", "PATTERN", "NOTES", "STRUM", "OUT 1", "OUT 2", "OUT 3", "OUT 4",
  "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8",
  "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16"
};
static const DsEventGroup dsEventGroups[] = {
  {1,3,0,0}, {4,9,0,1}, {10,10,0,2}, {11,15,0,3},
  {16,17,1,4}, {18,20,1,1}, {21,28,1,5}, {29,31,1,6},
  {32,39,2,1}, {40,49,2,4}, {50,56,2,5},
  {57,64,3,1}, {65,74,3,4}, {75,81,3,5},
  {82,89,4,1}, {90,99,4,4}, {100,106,4,5},
  {107,109,5,1}, {110,113,5,5}, {114,117,6,1}, {118,122,6,5},
  {123,129,7,7}, {130,136,7,8}, {137,143,7,9}, {144,150,7,10},
  {256,258,8,11}, {259,261,8,12}, {262,264,8,13}, {265,267,8,14},
  {268,270,8,15}, {271,273,8,16}, {274,276,8,17}, {277,279,8,18},
  {280,282,8,19}, {283,285,8,20}, {286,288,8,21}, {289,291,8,22},
  {292,294,8,23}, {295,297,8,24}, {298,300,8,25}, {301,303,8,26}
};

boolean dsEventGroupForTarget(uint16_t target, byte& group) {
  for (byte i = 0; i < sizeof(dsEventGroups) / sizeof(dsEventGroups[0]); ++i) {
    if (target >= dsEventGroups[i].first && target <= dsEventGroups[i].last) { group = i; return true; }
  }
  return false;
}

boolean dsEventGroupInfo(byte group, DsEventGroup& result, const char*& category, const char*& subcategory) {
  if (group >= sizeof(dsEventGroups) / sizeof(dsEventGroups[0])) return false;
  result = dsEventGroups[group];
  category = dsEventCategories[result.category];
  subcategory = dsEventSubcategories[result.subcategory];
  return true;
}

boolean dsEventGroupNavigate(uint16_t target, byte field, int16_t delta, uint16_t& result) {
  byte group = 0;
  if (!delta) return false;
  if (!dsEventGroupForTarget(target, group)) {
    if (field != DS_EVENT_FIELD_CATEGORY) return false;
    result = 1;
    return true;
  }
  if (field == DS_EVENT_FIELD_TARGET) {
    result = constrain((int)target + delta, dsEventGroups[group].first, dsEventGroups[group].last);
    return true;
  }
  byte category = dsEventGroups[group].category;
  if (field == DS_EVENT_FIELD_CATEGORY) {
    byte selected = constrain((int)category + delta, 0, (int)(sizeof(dsEventCategories) / sizeof(dsEventCategories[0]) - 1));
    if (selected == category) { result = target; return true; }
    for (byte i = 0; i < sizeof(dsEventGroups) / sizeof(dsEventGroups[0]); ++i)
      if (dsEventGroups[i].category == selected) { result = dsEventGroups[i].first; return true; }
    return false;
  }
  if (field == DS_EVENT_FIELD_SUBCATEGORY) {
    byte first = group, last = group;
    while (first && dsEventGroups[first - 1].category == category) --first;
    while (last + 1 < sizeof(dsEventGroups) / sizeof(dsEventGroups[0]) && dsEventGroups[last + 1].category == category) ++last;
    byte selected = constrain((int)group + delta, first, last);
    result = selected == group ? target : dsEventGroups[selected].first;
    return true;
  }
  return false;
}
