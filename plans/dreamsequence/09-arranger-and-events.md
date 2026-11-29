# 09: arranger and automation events

Prerequisites: 08. Owns DS-16 and DS-17. Full capacity remains mandatory.

## Sources and files

Read gen_arranger_padded, set_arranger_q, get_next_seg, advance_chord_pattern,
apply_arranger_shift, do_events, clone_param, event save/delete/copy branches,
lib/events.lua and lib/functions.lua event table generation. Target
`ls_ds_arranger.ino`, `ls_ds_events.ino`, storage transactions and registry.

## Arranger work packets

1. Implement64 raw pattern entries plus derived padded view. Length is the
   rightmost populated segment, at least1. Gaps inherit the preceding pattern;
   leading gaps use the last populated pattern or the active pattern fallback
   from source. Keep raw empty entries distinct from their padded display.
2. Implement enable, one-shot/loop, current/next/queued segment and chord-pattern
   queues. A timeline cue changes at the current segment boundary. Manual
   chord-pattern selection disables arranger according to the source gesture.
   One-shot ending resets the appropriate transport/pattern state and cancels
   pending onsets; do not wrap to segment 1 accidentally.
3. Implement insertion/deletion/shift of a segment and following content,
   pattern assignment plus event paste, event-only paste and clear. Shift
   pattern and event addresses together. Use a recoverable transaction so
   cancellation, storage exhaustion or power loss cannot leave half-shifted data.
   Shifting beyond segment 64 must have the source's explicit boundary behavior,
   with a fixture; no accidental wrap or silent allocator overflow.

## Event work packets

4. Store all 64*16*15 addresses and allow edits beyond a segment's active chord
   pattern length. Such events remain stored and become reachable if length
   grows; they do not fire outside current playback length. Clearing one lane,
   step or segment affects exactly that set. Track empty/single-type/mixed lane
   summaries without treating an event with value 0 as absent.
5. Resolve stable target/action IDs and run lanes1..15 in order. Run order 1
   events for the upcoming chord step in the lattice pre-action; run order 2
   after advancing arrangement/step and before chord playback. Events are
   ignored when arranger is off. Read each event once from a consistent step
   snapshot so an action changing lengths or next position cannot reenter it.
6. Port Set, Increment, Wander, Random and Trigger. Probability0 never fires;
   100 always fires and uses the same random-draw bypass as source. Wander
   uses the source signed coin toss. Integer/option random bounds are inclusive.
   Controls use raw normalized values where the source does; taper uses its
   map/unmap/quantum. Toggle and momentary types have their own semantics.
   A source momentary trigger releases after 0.2 seconds via the bounded scheduler.
7. Port limit Off/Clamp/Wrap and random-limit Off/On. Source wrap is applied
   stepwise to parameter deltas: it is not ordinary modulo for a nonlinear
   control. Test starting below/above bounds and crossing them in each direction.
   Reversed/invalid bounds fail validation without partially applying an event.
8. Replace source `load(action)()` strings with enumerated callbacks. Parameter
   assignment and extra action are distinct: repeated program/trigger events
   still fire even if the stored value is unchanged; a load/init does not fire
   them. Integrate callbacks for track start/reset, next segment, generators,
   shuffles and MIDI bank/program/virtual CV. Plans10/12 supply the latter
   implementations, and event tests are rerun after those integrations.
9. Bound computation without changing observable delta semantics. Use closed
   form for linear deltas only after proving equivalence, including side effects.
   For nonlinear controls use bounded indexed transitions or equivalent math
   from the registry. A loop for an arbitrary Lua numeric increment cannot run
   unbounded in a clock callback. If exact semantics cannot meet the proven
   deadline, return a resource-design failure; do not silently cap increments.
10. Protect edits and deferred parameter changes. Events modify base values;
    LFOs later overlay effective values. A staged K1 edit overrides that base
    only on release. Playback reads committed event data; editor scratch is
    invisible until Save. Bulk editing must satisfy plan 01's storage/latency proof.

## Tests and exit

`ds_arranger_*`: empty/all 64 segments, leading/interior gaps, trailing deletion,
one-shot, loop, cues at first/last segment, cue superseded, short/long chord
patterns and insertion/copy at bounds. Verify raw and padded data separately.

`ds_events_*`: every operation/type/limit combination, lanes with value 0,
probability 0/100 and exact controlled draws, positive/negative wander, limits
at/around bounds, same target in successive lanes, division pre-event versus
chord/sequence event, same-value trigger, 0.2s release, all 15 lanes populated,
all 15,360 addresses unique, and persistence across copies. Assertions include
ordered action traces and notes at the boundary, not just final parameter values.

Anchor linear Wrap test with range 1..4: starting4, increment+1 ->1; starting1,
increment-1 ->4. A pre-event changing chord step length must alter the imminent
boundary as REF-CLOCK specifies; putting it in order 2 must fail its mutation.
Stress full-lane playback plus all 3 tracks and a strum, then arbitrary cues to
noncached segments. No missing actions, stale reads or silent cache miss.

Mutations: skip lane 15, use segment modulo16, run events when arranger off,
omit pre-action, suppress repeated same-value action, or paste only the pattern
without its events. Exit when source traces and full-capacity tests pass, all
callbacks have real implementations after 10/12, and Due resource checks pass.

Refinement applied: retained events outside current pattern length, distinguished
extra actions from assignments, and required nonlinear delta fidelity.
