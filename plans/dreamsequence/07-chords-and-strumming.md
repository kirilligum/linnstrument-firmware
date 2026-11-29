# 07: chord patterns, voicing and strumming

Prerequisites: 04, 05, 06. Owns DS-07, DS-09 and DS-10.

## Sources and files

Read advance_chord_pattern, set_chord_pattern, pattern queue helpers,
transform_chord, curve_get_y, play_chord and lib/divisions.lua/er semantics.
Target `ls_ds_chords.ino`; clock owns deadlines and MIDI owns note lifetimes.
Arranger hooks are explicit interfaces until plan 09 integrates them.

## Work packets

1. Implement four chord patterns with independent lengths1..16, empty steps,
   current/queued pattern and preview. Changing a queued pattern does not alter
   the sounding chord early. Empty steps preserve the current harmonic context
   as upstream does while emitting no new chord, and still notify track
   start/reset rules. Do not substitute tonic on every empty step.
2. Port range/inversion/thinning in source order. Range0 means raw length.
   Inversion0..16 indexes extended tones. Max notes25 disables thinning and
   range 64 may emit64 tones; values1..24 thin using the pinned Euclidean
   distribution, preserving the source's boundary choices. Do not replace
   thinning with evenly selecting array indices without reference comparison.
3. Compute dynamics and ramp with signed intermediates, source clamps, and the
   MIDI adapter's floor conversion. N=1 avoids division by zero. Snapshot the
   chord's transformed tones and necessary parameters at strum launch as the
   source captures them; later edits should not change already scheduled tones
   except where a new strum explicitly interrupts the old one.
4. Replace the coroutine with one bounded strum state. Off emits the chord in
   order at a shared scheduled instant. Low-high and High-low use increasing
   onset ordinal with reversed note choice for High-low. A new strum invalidates
   all remaining old onsets with a generation token. Already-sounding notes
   still expire through the note manager. Stop, mode exit and load cancel onsets.
5. Implement the curve without runtime exp. For N>1, onset ordinal k=0..N-1,
   curve parameter p=-100..100, normalized offset is:
   `((N-1)/N) * expm1(p*k/100) / expm1(p*(N-1)/100)`.
   For p=0 it is k/N. Source speed and shape are captured at launch, but
   clock.get_beat_sec() is read for each sleep interval. Schedule each delta
   using tempo at that interval's start; do not rescale a wait already pending
   when tempo changes. The following interval uses the new tempo. Verify this
   distinction in REF-CLOCK rather than capturing one tempo for the whole strum.
   This derives from play_chord's normalization; the last onset is before the
   full strum-length interval, not necessarily exactly at its end.
6. Use a small flash table for q=exp(-abs(p)/100) and fixed-point powers. For
   negative p evaluate (1-q^k)/(1-q^(N-1)); for positive p multiply that ratio
   by q^(N-1-k). Choose precision from an exhaustive reference error sweep,
   especially p=1 and N=2/64, and avoid overflow of exp(63). Compute deadlines
   incrementally or cache them within the measured scratch budget. No floating
   point or large exponent work in a clock callback.
7. Integrate mute, duration-follow-step, swing, preview preference and direct
   chord auditions. Preview uses the same MIDI lifecycle with a distinct UI
   command; leaving an editor cannot leave a scheduled audition behind.

## Tests and acceptance

`ds_chord_*`, `ds_strum_*`: all pattern lengths and queues; empty first/last
steps; range 0/1/64; max-notes1/24/25; inversion 0/16; custom chords with gaps;
mute and preview; all 201 curves for representative N plus full min/max sweep;
both directions; 15 strum lengths; interrupted strum; stop mid-strum; tempo
change between onsets and extreme swing. Compare note order, velocity and
scheduled times, then actual serialized MIDI order.

Anchor: C-major default chord emits [48,52,55]; linear N=3 strum starts at
0, speed/3 and 2*speed/3. With dynamics 70 and ramp-100 the three velocities are
88,44,0 before any documented zero-velocity safety adaptation. If velocity 0
is represented as an off/no-on, tests must state that explicitly.

Timing target: fixed-point curve error no more than min(1 ms, 0.01 DS pulse)
against the source schedule at the supported tempo extremes. This is an
arithmetic target before scheduler/wire delay. If a compact method misses it,
report the error distribution and storage tradeoff; do not silently relax it.
No accumulated drift from rounding successive intervals.

Mutations: treat sentinel25 as a cap, shift inversion before range incorrectly,
leave an old generation active, use k/(N-1), or reverse the ramp with note order.
Exit after oracle parity, bounded service behavior, resource checks and Due
build. Physical strum spacing and feel are accepted only in plan 17.

Refinement applied: derived the source normalization explicitly, avoided huge
exponent values, and budgeted64-tone chords rather than 25-tone chords.
