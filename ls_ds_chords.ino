/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
The Euclidean rhythm algorithm follows monome/norns lua/lib/er.lua, revision
42961b9cf7e986933663e8e084c924e6caee3132.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsTransformChord(const DsNoteMapContext& context, byte range, byte maxNotes,
                         byte inversion, int16_t* output, byte capacity, byte& count) {
  if (range > 64 || maxNotes < 1 || maxNotes > 25 || inversion > 16 ||
      context.rawCount > 24 || context.extendedCount > 47) return false;
  byte length = range == 0 ? context.rawCount : range;
  if (!length) { count = 0; return true; }
  if (context.extendedCount == 0) return false;
  byte resultCount = maxNotes == 25 || length <= maxNotes ? length : maxNotes;
  if (!output || capacity < resultCount) return false;
  byte written = 0;
  int bucket = length - 1;
  int pulses = maxNotes - 1;
  boolean thin = maxNotes != 25 && length > maxNotes && maxNotes > 1;
  byte octaveSpan = context.rawCount == context.extendedCount ? 12 : 24;
  for (byte i = 0; i < length; ++i) {
    boolean keep = true;
    if (maxNotes == 1) keep = i == 0;
    else if (thin) {
      boolean pulse = false;
      if (i < length - 1) {
        if (bucket >= length - 1) { bucket -= length - 1; pulse = true; }
        bucket += pulses;
      }
      keep = i == 0 || i == length - 1 || pulse;
    }
    if (keep) {
      int position = i + inversion;
      output[written++] = context.extended[position % context.extendedCount] +
                          (position / context.extendedCount) * octaveSpan;
    }
  }
  count = written;
  return true;
}
