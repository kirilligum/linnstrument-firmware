/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, lib/theory.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

static const byte DS_SCALE_INTERVALS[9][7] = {
  {0, 2, 4, 5, 7, 9, 11},
  {0, 2, 3, 5, 7, 8, 10},
  {0, 2, 3, 5, 7, 8, 11},
  {0, 2, 3, 5, 7, 9, 11},
  {0, 2, 3, 5, 7, 9, 10},
  {0, 1, 3, 5, 7, 8, 10},
  {0, 2, 4, 6, 7, 9, 11},
  {0, 2, 4, 5, 7, 9, 10},
  {0, 1, 3, 5, 6, 8, 10}
};

static const unsigned short DS_DEFAULT_MASKS[9] = {
  661, 1193, 169, 169, 1193, 1193, 661, 661, 1129
};

// Upstream chooses the lower-ranked enharmonic key for each scale. The bit
// selects a flat tonic for the five pitch classes with sharp/flat spellings.
static const uint16_t DS_CHORD_FLAT_KEYS[9] = {
  0x50a, 0x400, 0x408, 0x508, 0x408, 0x000, 0x54a, 0x508, 0x000
};

// ASCII b and dim stand in for the upstream flat and diminished glyphs.
// A too-small buffer or invalid input leaves the output unchanged.
boolean dsDiatonicChordName(byte scale, int16_t tonic, byte degree, char* output, size_t capacity) {
  if (scale < 1 || scale > 9 || degree < 1 || degree > 14 || !output || !capacity) return false;
  static const char letters[] = "CDEFGAB";
  static const byte natural[] = {0, 2, 4, 5, 7, 9, 11};
  static const byte sharpRoot[] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
  int key = tonic % 12;
  if (key < 0) key += 12;
  byte root = sharpRoot[key];
  if (DS_CHORD_FLAT_KEYS[scale - 1] & (1u << key)) root = (root + 1) % 7;
  byte step = (degree - 1) % 7;
  byte letter = (root + step) % 7;
  int accidental = (key + DS_SCALE_INTERVALS[scale - 1][step] - natural[letter] + 12) % 12;
  if (accidental > 6) accidental -= 12;
  if (accidental < -3 || accidental > 3) return false;
  int third = dsTriadInterval(scale, step + 1, 1) - dsTriadInterval(scale, step + 1, 0);
  int fifth = dsTriadInterval(scale, step + 1, 2) - dsTriadInterval(scale, step + 1, 0);
  const char* quality = third == 4 && fifth == 7 ? "" : third == 3 && fifth == 7 ? "m" :
    third == 3 && fifth == 6 ? "dim" : third == 4 && fifth == 8 ? "+" : NULL;
  if (!quality) return false;
  char result[9];
  byte length = 0;
  result[length++] = letters[letter];
  while (accidental > 0) { result[length++] = '#'; --accidental; }
  while (accidental < 0) { result[length++] = 'b'; ++accidental; }
  while (*quality) result[length++] = *quality++;
  if (length >= capacity) return false;
  result[length] = 0;
  memcpy(output, result, length + 1);
  return true;
}

uint16_t dsBaseScaleMask(byte scale) {
  if (scale < 1 || scale > 9) return 0;
  uint16_t result = 0;
  for (byte i = 0; i < 7; ++i) result |= 1u << DS_SCALE_INTERVALS[scale - 1][i];
  return result;
}

// Scale and degree follow the upstream one-based interface; tone is zero-based.
short dsTriadInterval(byte scale, byte degree, byte tone) {
  if (scale < 1 || scale > 9 || degree < 1 || degree > 14 || tone > 2) return -1;
  byte position = degree - 1 + 2 * tone;
  return DS_SCALE_INTERVALS[scale - 1][position % 7] + 12 * (position / 7);
}

short dsDefaultScaleMask(byte scale, byte mask) {
  if (scale < 1 || scale > 9 || mask < 1 || mask > 8) return -1;
  return mask == 1 ? DS_DEFAULT_MASKS[scale - 1] : 0;
}

boolean dsSetChord(DsNoteMapContext& context, byte scale, byte degree, boolean custom, uint32_t intervals) {
  if (scale < 1 || scale > 9 || degree < 1 || degree > 14 || (intervals & 0xff000000u)) return false;
  context.scale = scale;
  context.degree = degree;
  for (byte i = 0; i < 3; ++i) context.triad[i] = dsTriadInterval(scale, degree, i);
  context.rawCount = 0;
  if (custom) {
    for (byte i = 0; i < 24; ++i) {
      if (intervals & (1ul << i)) context.raw[context.rawCount++] = context.triad[0] + i;
    }
  }
  else {
    for (byte i = 0; i < 3; ++i) context.raw[context.rawCount++] = context.triad[i];
  }
  context.denseCount = 0;
  context.extendedCount = 0;
  if (!context.rawCount) return true;
  short first = context.raw[0];
  short last = context.raw[context.rawCount - 1];
  for (byte i = 0; i < context.rawCount; ++i) context.extended[context.extendedCount++] = context.raw[i];
  if (last - first <= 11) {
    for (byte i = 0; i < context.rawCount; ++i) context.dense[context.denseCount++] = context.raw[i];
    return true;
  }
  for (byte i = 0; i < context.rawCount; ++i) {
    short value = context.raw[i] - first > 11 ? context.raw[i] - 12 : context.raw[i];
    byte at = 0;
    while (at < context.denseCount && context.dense[at] < value) ++at;
    if (at == context.denseCount || context.dense[at] != value) {
      for (byte j = context.denseCount; j > at; --j) context.dense[j] = context.dense[j - 1];
      context.dense[at] = value;
      ++context.denseCount;
    }
    if (i + 1 < context.rawCount && context.raw[i] < first + 12 && context.raw[i] + 12 > last) {
      context.extended[context.extendedCount++] = context.raw[i] + 12;
    }
  }
  return true;
}

boolean dsMapNote(const DsNoteMapContext& context, byte map, int32_t noteIndex, int8_t octave, int32_t& result) {
  if (map < 1 || map > 25 || context.scale < 1 || context.scale > 9 ||
      context.degree < 1 || context.degree > 14 || noteIndex < -32767 || noteIndex > 32767 ||
      octave < -4 || octave > 4 || context.tonic < -12 || context.tonic > 12 ||
      context.rawCount > 24 || context.extendedCount > 47 || context.denseCount > 24) return false;
  int32_t zero = noteIndex - 1;
  int32_t base = octave * 12;
  if (map == 7 || map == 8 || map == 9) {
    result = zero + base + (map == 9 ? 0 : context.tonic);
    if (map == 8) result += context.triad[0];
    return true;
  }
  const int16_t* notes = NULL;
  byte count = 0;
  short extraOctaves = 1;
  int16_t scaleNotes[12];
  if (map == 1) {
    notes = context.triad;
    count = 3;
  }
  else if (map >= 2 && map <= 4) {
    notes = map == 2 ? context.raw : (map == 3 ? context.extended : context.dense);
    count = map == 2 ? context.rawCount : (map == 3 ? context.extendedCount : context.denseCount);
    if (count && map != 4) extraOctaves += (notes[count - 1] - notes[0]) / 12;
  }
  else if (map == 5 || map == 6) {
    for (byte i = 0; i < 7; ++i) scaleNotes[i] = DS_SCALE_INTERVALS[context.scale - 1][i];
    notes = scaleNotes;
    count = 7;
    if (map == 6) zero += context.degree - 1;
  }
  else {
    uint16_t mask = context.masks[(map - 10) / 2] & 0x0fffu;
    if (!mask) mask = dsBaseScaleMask(context.scale);
    byte presetId = context.maskPresets[(map - 10) / 2];
    const DsMaskPreset* preset = dsMaskPreset(presetId);
    if (preset && dsMaskPresetBits(presetId) == mask) {
      for (const char* p = preset->intervals; *p; ++p) scaleNotes[count++] = dsMaskPresetInterval(*p);
    }
    else for (byte i = 0; i < 12; ++i) if (mask & (1u << i)) scaleNotes[count++] = i;
    notes = scaleNotes;
    if (map & 1) zero += context.degree - 1;
  }
  if (!count) return false;
  int32_t quotient = zero / count;
  int32_t remainder = zero % count;
  if (remainder < 0) { remainder += count; --quotient; }
  result = notes[remainder] + (quotient * extraOctaves * 12) + base + context.tonic;
  return true;
}
