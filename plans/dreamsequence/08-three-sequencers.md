# 08: three independent sequencers

Prerequisites: 07. Owns DS-11, DS-14 and DS-15.

## Sources and files

Reference advance_seq_pattern, reset_seq_pattern, sequence sprockets,
seq_pattern_* actions and chord/measure start/reset callbacks. Target
`ls_ds_sequences.ino`; use shared clock, maps, parameters and note output.

## Work packets

1. Implement3 tracks x4 patterns x16 twelve-bit rows, with individual lengths,
   current/queued pattern, play flag, step cursor, swing phase, division,
   duration, octave, dynamics, accent, probability, mute and output channel.
   Storage rows remain independent of visible Grid page or selected track.
2. Port row selection. Mono chooses the first set bit from low to high even
   if a stored row contains several bits. Pool L chooses ascending, Pool R
   descending, each up to polyphony 1..12. Random shuffles the set-bit pool
   using source Fisher-Yates draw order, then takes min(pool,polyphony).
   Probability is tested once per step, not once per note. Empty rows advance.
3. Port start choices Loop/Every step/Chord steps/Empty steps/Measure/Off-trigger
   and reset choices Every step/Chord steps/Empty steps/Measure/Off-trigger.
   Reset is applied before start at a shared chord/measure boundary as source
   does. A non-loop start plays one pattern pass then disables until retriggered.
   Start and reset trigger actions remain available to Events and the panel.
4. Port Instant/On loop/On reset pattern changes. Source reset consumes the
   queue; an ordinary wrap consumes it only for On loop. Switching the option
   to Instant can apply an existing queue immediately. Resolve the new length
   before advancing its cursor. Test a16-step pattern changing to 1-step at
   the old last step. Never retain a stale local length across a queue switch.
5. Implement accent from the sprocket's downbeat state, not global step parity.
   Duration index 0 follows that track's division; swing affects onset spacing
   according to lattice, not the stored duration by assumption. A mute stops
   new onsets but preserves state advancement and existing note expiration.
6. Integrate chord and measure callbacks with exact ordering from 04/07.
   If both reset a track at one tick, apply source semantics once per callback
   without generating an accidental extra step. Arranger transitions later
   use the same callbacks, not special duplicate sequencer code.

## Tests and expected outcomes

`ds_seq_*`: every track, pattern and length; row bits0/11; three tracks on
different divisions and swing values; all 6*5*3 start/reset/change combinations
using short table-driven cases; queued changes; triggers; arranger-retrigger
hook; muted/empty/probability 0/100 steps; polyphony 1/12 and all pool directions.

For a row with note columns1,4,8 set and polyphony 2, Pool L picks1,4, Pool R
picks8,4, Mono picks1. Random fixtures prescribe shuffle draws and exact order.
Map note choices through production theory and assert resulting MIDI, not
only bitsets. A failed probability draw must not stop the cursor advancing.
Active-track selection changes which pattern the UI edits, not which tracks run.

Use both focused state-machine tests and a continuous-service integration
trace with chords+three tracks. Mutations: apply probability per note, reset
after start incorrectly, always consume queued patterns on wrap, use another
track's duration or stop advancing while muted.

Exit when all state/selection fixtures pass, simultaneous notes use the common
manager, bounds and resource totals remain valid, and old sequencer tests plus
Due build pass. Do not call three monophonic demo tracks full sequencer coverage.

Refinement applied: included every start/reset/change combination, independent
swing accent state and the stale-length hazard during a queued pattern switch.
