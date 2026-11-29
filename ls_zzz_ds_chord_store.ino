/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Tag 0 is absent, 1 is unnamed, and 2..34 are the pinned source's 33 names.
// This region format is provisional until the complete song schema is fixed.
boolean dsChordStoreEncode(byte name, uint32_t intervals, byte* output, uint16_t length) {
  if (!output || length != DS_CHORD_STORE_RECORD_SIZE || name > 34 ||
      (intervals & 0xff000000u) || (!name && intervals)) return false;
  output[0] = name;
  output[1] = intervals;
  output[2] = intervals >> 8;
  output[3] = intervals >> 16;
  return true;
}

DsCustomChordStatus dsChordStoreDecode(const byte* input, uint16_t length, byte& name, uint32_t& intervals) {
  if (!input || length != DS_CHORD_STORE_RECORD_SIZE || input[0] > 34) return DS_CUSTOM_CORRUPT;
  uint32_t mask = (uint32_t)input[1] | ((uint32_t)input[2] << 8) | ((uint32_t)input[3] << 16);
  if (!input[0] && mask) return DS_CUSTOM_CORRUPT;
  name = input[0];
  intervals = mask;
  return name ? DS_CUSTOM_PRESENT : DS_CUSTOM_DEFAULT;
}

static const uint32_t DS_CUSTOM_CHORD_PATTERNS[] = {
    145, 137, 133, 1157, 161, 1185, 17569, 4225, 657, 2193, 16529,
    17041, 18577, 149649, 2246801, 1169, 17553, 148625, 2245777,
    273, 1297, 2321, 2185, 649, 1161, 16521, 17033, 17545, 148617,
    2245769, 73, 585, 1097
};
static_assert(sizeof(DS_CUSTOM_CHORD_PATTERNS) / sizeof(DS_CUSTOM_CHORD_PATTERNS[0]) == 33, "custom chord pattern count");

boolean dsCustomChordPattern(byte tag, uint32_t& intervals) {
  if (tag < 2 || tag > 34) return false;
  intervals = DS_CUSTOM_CHORD_PATTERNS[tag - 2];
  return true;
}

// A 24-bit mask is already sorted in the same interval order as find_chord.
// Return 0 for invalid masks, 1 for an unnamed custom chord, or its stored tag.
byte dsRecognizeCustomChord(uint32_t intervals) {
  if (intervals & 0xff000000u) return 0;
  for (byte i = 0; i < 33; ++i) if (DS_CUSTOM_CHORD_PATTERNS[i] == intervals) return i + 2;
  return 1;
}

// Relative pitch classes match gen_chord_lookups, in source chord order.
byte dsChordPresetMenu(byte scale, byte degree, byte* tags, byte capacity) {
  if (scale < 1 || scale > 9 || degree < 1 || degree > 14 || !tags || capacity < 33) return 0;
  uint16_t base = dsBaseScaleMask(scale);
  byte root = dsTriadInterval(scale, degree, 0) % 12;
  uint16_t allowed = ((base >> root) | (base << (12 - root))) & 0x0fff;
  byte count = 0;
  for (byte i = 0; i < 33; ++i) {
    uint32_t mask = DS_CUSTOM_CHORD_PATTERNS[i];
    uint16_t pitchClasses = (mask | (mask >> 12)) & 0x0fff;
    if ((pitchClasses & allowed) == pitchClasses) tags[count++] = i + 2;
  }
  return count;
}

// Full editor labels follow the pinned chord-name order used by stored tags.
// The upstream fraction slash is rendered as ASCII for the existing font.
boolean dsCustomChordLabel(byte scale, int16_t tonic, byte degree, byte tag, char* output, size_t capacity) {
  if (!output || !capacity || tag > 34) return false;
  if (!tag) return dsDiatonicChordName(scale, tonic, degree, output, capacity);
  static const char* const names[] = {
    "Major", "Minor", "Sus2", "Seventh sus2", "Sus4", "Seventh sus4", "Ninth sus4", "5",
    "Major 6", "Major 7", "Add 9", "Major 6/9", "Major 9", "Major 11", "Major 13", "Dominant 7",
    "Ninth", "Eleventh", "Thirteenth", "Augmented", "Augmented 7", "Augmented Major 7",
    "Minor Major 7", "Minor 6", "Minor 7", "Minor add 9", "Minor 6/9", "Minor 9", "Minor 11",
    "Minor 13", "Diminished", "Diminished 7", "Half Diminished 7"
  };
  static_assert(sizeof(names) / sizeof(names[0]) == 33, "custom chord tag count");
  char root[9];
  if (!dsDiatonicChordName(scale, tonic, degree, root, sizeof(root))) return false;
  byte rootLength = 1;
  while (root[rootLength] == '#' || root[rootLength] == 'b') ++rootLength;
  const char* suffix = tag == 1 ? "*" : names[tag - 2];
  size_t suffixLength = strlen(suffix);
  if (rootLength + suffixLength >= capacity) return false;
  memcpy(output, root, rootLength);
  memcpy(output + rootLength, suffix, suffixLength + 1);
  return true;
}

// The reader follows the published bank. Keep the snapshot alive and do not
// reinitialize it while the engine uses this reader; device callbacks must not
// reenter publication or engine dispatch during a lookup.
boolean dsChordSnapshotInit(DsChordSnapshotReader& reader, DsSnapshot& snapshot, uint32_t chordOffset) {
  if (!dsSnapshotReadable(snapshot) || chordOffset > snapshot.latestLength ||
      DS_CHORD_STORE_BYTES > snapshot.latestLength - chordOffset) return false;
  reader.snapshot = &snapshot;
  reader.chordOffset = chordOffset;
  return true;
}

boolean dsChordStoreIndex(byte scale, byte pattern, byte degree, byte step, uint32_t& index) {
  if (scale < 1 || scale > 9 || pattern > 3 || degree < 1 || degree > 14 || step > 15) return false;
  index = (((uint32_t)(scale - 1) * 4 + pattern) * 14 + degree - 1) * 16 + step;
  return true;
}

DsCustomChordStatus dsChordSnapshotGet(DsChordSnapshotReader& reader, byte scale, byte pattern,
                                       byte degree, byte step, byte& name, uint32_t& intervals) {
  uint32_t index;
  if (!reader.snapshot || !dsChordStoreIndex(scale, pattern, degree, step, index)) return DS_CUSTOM_CORRUPT;
  DsSnapshot& snapshot = *reader.snapshot;
  if (snapshot.status == DS_SNAPSHOT_SCANNING || snapshot.status == DS_SNAPSHOT_SELECTING || snapshot.status == DS_SNAPSHOT_COMMITTING)
    return DS_CUSTOM_BUSY;
  if (!dsSnapshotReadable(snapshot) || reader.chordOffset > snapshot.latestLength ||
      DS_CHORD_STORE_BYTES > snapshot.latestLength - reader.chordOffset) return DS_CUSTOM_CORRUPT;
  byte encoded[DS_CHORD_STORE_RECORD_SIZE];
  if (!dsSnapshotRead(snapshot, reader.chordOffset + index * DS_CHORD_STORE_RECORD_SIZE,
                      encoded, sizeof(encoded))) return DS_CUSTOM_BUSY;
  return dsChordStoreDecode(encoded, sizeof(encoded), name, intervals);
}

// One bounded snapshot read; callers must schedule retries outside timing-critical paths.
// The output is untouched unless a complete label is available.
DsChordLabelStatus dsChordSnapshotLabel(DsChordSnapshotReader& reader, byte scale, int16_t tonic,
    byte pattern, byte degree, byte step, char* output, size_t capacity) {
  if (!output || !capacity || dsStoreOverlaps(output, capacity, &reader, sizeof(reader)) ||
      (reader.snapshot && (dsStoreOverlaps(output, capacity, reader.snapshot, sizeof(*reader.snapshot)) ||
       (reader.snapshot->device.context && dsStoreOverlaps(output, capacity, reader.snapshot->device.context, 1)))))
    return DS_CHORD_LABEL_INVALID;
  byte tag = 0;
  uint32_t intervals = 0;
  DsCustomChordStatus status = dsChordSnapshotGet(reader, scale, pattern, degree, step, tag, intervals);
  if (status == DS_CUSTOM_BUSY) return DS_CHORD_LABEL_BUSY;
  if (status == DS_CUSTOM_CORRUPT) return DS_CHORD_LABEL_CORRUPT;
  char label[32];
  if (!dsCustomChordLabel(scale, tonic, degree, tag, label, sizeof(label))) return DS_CHORD_LABEL_INVALID;
  size_t length = strlen(label);
  if (length >= capacity) return DS_CHORD_LABEL_TOO_SMALL;
  memcpy(output, label, length + 1);
  return status == DS_CUSTOM_PRESENT ? DS_CHORD_LABEL_CUSTOM : DS_CHORD_LABEL_DEFAULT;
}

DsCustomChordStatus dsChordSnapshotLookup(void* context, byte scale, byte pattern,
                                          byte degree, byte step, uint32_t& intervals) {
  if (!context) return DS_CUSTOM_CORRUPT;
  byte name;
  return dsChordSnapshotGet(*(DsChordSnapshotReader*)context, scale, pattern, degree, step, name, intervals);
}
