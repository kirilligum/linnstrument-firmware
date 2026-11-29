# 10: generators, rotations, shifts and shuffles

Prerequisites: 09. Owns DS-18 and algorithmic parts of DS-04/DS-15.

## Sources and files

Read lib/generator.lua and lib/functions.lua in full; also seq_pattern_rotate_abs,
seq_loop_rotate_abs and seq_shift_abs. Target `ls_ds_generators.ino` and
`ls_ds_transforms.ino`, with shared parameter and transaction interfaces.

## Complete algorithm inventory

Chord algorithms: Random selector, **4-passing**, **I-vi stagger**, **2-chord+**.
Sequence algorithms: Random selector, **Seq. up**, **Seq. down**, **Seq up-down**,
**Seq down-up**, **ER 1-note**, **ER 2-note**, **Strum up**, **Strum down**,
**Dual seq**. Preserve the source names and ordering so events/selectors retain
meaning. Port generator(), chord_generator_lite(), individual chord/sequence
generators and event wrappers, not just the algorithms' note shapes.

## Work packets

1. Introduce a deterministic DS PRNG service with an explicitly documented
   algorithm and seed format. A suggested implementation is xorshift32 with
   shifts13/17/5, a nonzero seed, and unbiased bounded draws. Finalize it before
   writing persistent seed expectations. Original musical operations share
   their source-ordered stream; new LFO randomness uses a separate stream so
   enabling an LFO does not perturb generator/probability draw order. Oracle
   tests inject draw sequences, never assume Lua math.random uses this PRNG.
2. Port mode-chord type construction, safe/passing-chord logic and all three
   named chord algorithms. Preserve accompanying tonic, scale, octave, tempo,
   duration/division and length edits. The full generator changes tempo only
   for internal clock. Individual/event generator scopes must match source.
3. Port common sequence pre-randomization, tempo-dependent division selection,
   odd/tuplet length decisions, Euclidean rhythms, note/octave choices and all
   nine named sequence algorithms. Preserve draw consumption order, including
   draws used to select the Random algorithm. Audit the source duration logic
   referencing seq_div_index_1 even when another track is selected; record its
   observed result and proposed bug correction before changing it.
4. Port octave_split_up, double_space, clear_seq, pick_octave and write_seq.
   Keep selected track/pattern isolation and length updates. Build output in a
   bounded scratch transaction and commit through the song/parameter layer.
   No partially generated pattern should become audible between service passes.
5. Port whole-pattern rotation, loop-only rotation, horizontal shifts, chord
   octave wrapping, sequence shuffles and pattern/loop event actions. Chord
   rotations also relocate the corresponding custom chords. Preserve hidden
   previous-rotation bookkeeping so repeat edits apply the intended delta.
6. Make expensive generation incremental. Preserve a valid last state until
   commit and expose Busy/cancel on the panel. Source retry loops can be
   unbounded; use a documented watchdog that fails the generation transaction
   explicitly rather than blocking scans or emitting a fabricated fallback.
   Normal successful draw streams must match the oracle. Event-triggered
   generation needs a measured commit deadline at its source musical boundary;
   a late result is a failed realtime requirement, not permission to apply it
   a bar later without recording a scope change.

## Tests and exit

`ds_generator_*`: all 3 chord and 9 sequence algorithms, Random choice, full versus
lite/event wrapper, every scale and selected track, tempo extremes, retry paths,
cancel and watchdog failure. Fixtures specify random call ranges and outputs;
an extra/missing draw fails immediately. Assert all changed parameters and
untouched tracks, not just generated notes. Multiple seeds for structural
invariants supplement but do not replace reference vectors.

`ds_transform_*`: identity, +/-1, full-length and large shifts; length 1/16;
loop rotation leaves outside rows unchanged; move custom chords with chord
steps; inverse shifts restore the exact song; shuffle preserves the multiset
and uses expected draw order. Test while playback reads the old snapshot.

Mutations: omit selected-track isolation, rotate notes without custom chords,
use modulo with negative results, change tempo under MIDI slave, omit one
generator side effect, or consume a random draw for a probability 100 event.
Exit after all named algorithms and actions are covered, the full generator
side-effect audit is complete and tests/mutations/Due build pass.

Refinement applied: enumerated every algorithm and auxiliary transform, and
made generation's potentially unbounded retry/commit behavior explicit.
