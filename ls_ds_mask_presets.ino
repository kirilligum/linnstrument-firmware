/* Derived from Dreamsequence by Dan Stroud, GPL-3.0. See licenses/README.md. */

static const DsMaskPreset dsMaskPresets[] = {
  {"ALTERED SCALE", "013468a"},
  {"BALINESE", "01378"},
  {"BLUES MAJOR PENTATONIC", "02579"},
  {"BLUES MINOR PENTATONIC", "0358a"},
  {"BLUES SCALE", "03567a"},
  {"CHROMATIC", "0123456789ab"},
  {"DIMINISHED HALF WHOLE", "0134679a"},
  {"DIMINISHED WHOLE HALF", "0235689b"},
  {"DORIAN", "023579a"},
  {"DORIAN BEBOP", "0234579a"},
  {"DOUBLE HARMONIC", "014578b"},
  {"EAST INDIAN PURVI", "014678b"},
  {"EIGHT TONE SPANISH", "0134568a"},
  {"ENIGMATIC", "01468ab"},
  {"GAGAKU RITTSU SEN POU", "02579a"},
  {"HARMONIC MAJOR", "024578b"},
  {"HARMONIC MINOR", "023578b"},
  {"HUNGARIAN MAJOR", "034679a"},
  {"HUNGARIAN MINOR", "023678b"},
  {"IN SEN POU", "01528"},
  {"IWATO", "0156a"},
  {"MELODIC MINOR", "023579b"},
  {"LEADING WHOLE TONE", "02468ab"},
  {"LOCRIAN", "013568a"},
  {"LYDIAN", "024679b"},
  {"LYDIAN MINOR", "024678a"},
  {"MAJOR", "024579b"},
  {"MAJOR BEBOP", "0245789b"},
  {"MAJOR LOCRIAN", "024568a"},
  {"MAJOR PENTATONIC", "02479"},
  {"MINOR PENTATONIC", "0357a"},
  {"MINOR PENTATONIC B5", "0356a"},
  {"MIXOLYDIAN", "024579a"},
  {"MIXOLYDIAN BEBOP", "024579ab"},
  {"NATURAL MINOR", "023578a"},
  {"NEAPOLITAN MAJOR", "013579b"},
  {"NEAPOLITAN MINOR", "013578b"},
  {"OKINAWA", "0457b"},
  {"ORIENTAL", "014569a"},
  {"OVERTONE", "024679a"},
  {"PERSIAN", "014568b"},
  {"PHRYGIAN", "013578a"},
  {"PROMETHEUS", "02469a"},
  {"SIX TONE SYMMETRICAL", "014589b"},
  {"SUSPENDED PENTATONIC", "0257a"},
  {"WHOLE TONE", "02468a"},
};

byte dsMaskPresetCount() { return sizeof(dsMaskPresets) / sizeof(dsMaskPresets[0]); }
const DsMaskPreset* dsMaskPreset(byte index) {
  return index >= 1 && index <= dsMaskPresetCount() ? &dsMaskPresets[index - 1] : NULL;
}
byte dsMaskPresetInterval(char digit) { return digit >= '0' && digit <= '9' ? digit - '0' : digit >= 'a' && digit <= 'b' ? digit - 'a' + 10 : 255; }
uint16_t dsMaskPresetBits(byte index) {
  const DsMaskPreset* preset = dsMaskPreset(index);
  if (!preset) return 0;
  uint16_t bits = 0;
  for (const char* p = preset->intervals; *p; ++p) bits |= 1u << dsMaskPresetInterval(*p);
  return bits;
}
byte dsMaskPresetMatchSorted(uint16_t bits) {
  if (!bits || (bits & 0xf000u)) return 0;
  for (byte i = 1; i <= dsMaskPresetCount(); ++i) {
    const DsMaskPreset* preset = dsMaskPreset(i);
    if (dsMaskPresetBits(i) != bits) continue;
    byte previous = 0;
    bool sorted = true;
    for (const char* p = preset->intervals; *p; ++p) {
      byte note = dsMaskPresetInterval(*p);
      if (p != preset->intervals && note <= previous) sorted = false;
      previous = note;
    }
    if (sorted) return i;
  }
  return 0;
}
