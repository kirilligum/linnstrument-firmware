# 06: scales, custom chords, masks and note maps

Prerequisites: 02. Owns DS-06, DS-08, DS-12 and DS-13.

## Sources and files

Read lib/theory.lua, build_scale, update_chord, gen_chord_readout,
gen_chord_name, transform_note and the chord/scale editor helpers in the pinned
main script. Target `ls_ds_theory.ino`, immutable tables in flash, and
tests/test_ds_theory.cpp plus reference fixtures.

## Work packets

1. Port nine scale interval sets and triad/degree lookups: Major, Natural Minor,
   Harmonic Minor, Melodic Minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian.
   Preserve tonic, degree 1..14 and spelling/quality data needed for readouts.
   Separate pitch arithmetic from name formatting so audio paths do not build
   strings. Use signed floor division and positive modulo helpers for negatives.
2. Resolve a chord by (scale, pattern, degree, step), falling back to its default
   only when no custom override exists. Preserve all 24 interval bits, root-
   relative interpretation and source two-octave ordering. Recognize known
   chords using the pinned table; unknown sets show root plus an asterisk.
   Do not store repeated names with each chord slot.
3. Derive raw, densified and extended intervals exactly as update_chord does.
   Dense removes duplicate pitch classes; extended inserts qualifying first-
   octave tones into the second octave without erasing deliberately wide
   voicings. Rebuild only when the relevant chord/scale changes.
4. Port all 25 map choices: nine base maps, then each of eight custom masks
   with ordinary and degree-transposed variants. Base maps are Triad, Chord raw,
   Chord extd., Chord dense, Scale, Scale+tr., Chromatic, Chromatic+tr., Kit.
   Kit excludes tonic transposition. Scale+tr. uses chord degree, while
   Chromatic+tr. uses the triad root semitone offset; they are not interchangeable.
5. Maintain eight 12-bit custom masks for each of nine scales. Port default
   masks, edit/reset behavior, matching-scale recognition and saved global
   mask handling. Keep per-song and globally saved masks distinct as upstream
   does. A global save affects new songs only according to the chosen preference.
6. Define the empty-set edge explicitly. Proposed safe correction: an empty
   custom chord or mask yields no note for dependent maps and an empty readout,
   never division by zero or a fabricated C. Plain chromatic/kit maps continue
   to work. Add a reference-deviation record for any source crash at this edge.
7. Bound output arrays: raw intervals up to 24, dense up to 12, extended per
   the source-derived maximum, transformed chord up to 64. Plan 01 budgets all
   simultaneously live arrays. Pitch stays signed until the MIDI adapter; do
   not wrap negative/above-127 pitches through a byte cast.

## Tests and expected anchors

`ds_theory_*`: compare every scale/degree and map over input note numbers that
include -128, -1, 0, 1, 7, 12, 14, 25 and 128, plus all legal octave/tonic
extremes. Use representable fixture inputs, not only the positive Grid range:
MIDI harmonizer subtracts35 before mapping. Test every single interval bit,
both octaves, duplicate pitch classes and wide sets such as [0,7,16].

With C major, tonic0, map octave 0: Triad degrees1..4 give [0,4,7,12] before
the caller's fixed octave offset; Chromatic gives0 for 1; Kit ignores tonic.
A natural minor tonic9 produces the expected A-based pitches using the source
offset convention. Chord playback adds48 and sequence/harmonizer playback adds36.
Keep these additions outside the map to avoid a double octave shift.

Round-trip every custom chord address and all 9*8 masks through the real store.
Changing a scale must choose that scale's custom state without mutating another.
Deleting an override restores the default; explicitly empty remains empty.
Mutations: C++ truncating division for negative notes, treating empty as absent,
dropping bit 23, transposing Kit, or using semitones for Scale+tr.

Exit when discrete pitch/name/mask fixtures match, empty cases are safe and
documented, table sizes are in the ledger and tests/mutations/Due build pass.
No UI implementation is necessary here; plan 13 must exercise the same commands.

Refinement applied: expanded the note-map count to all 25 and separated degree
transposition from chromatic root transposition.
