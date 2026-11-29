# 05: MIDI output, note lifetime and overload behavior

Prerequisites: 04. Owns DS-23 and note-cleanup parts of DS-01/DS-19/DS-25.

## Sources and integration

Reference to_player/process_notes and lib/midi.lua. Local queueMidiMessage,
preSend*/midiSend* helpers, handlePendingMidi, hasActiveMidiNote and MIDI route
selection in ls_midi.ino. Target `ls_ds_midi.ino` and minimally scoped queue
support if enqueue acknowledgment is missing. Current queueMidiMessage returns
void and drops a whole message when full; DS cannot treat that as success.

## Required semantics

For an existing same destination/channel/note, upstream extends remaining
duration to max(old remaining, new duration), resets elapsed time even when
deduping, and suppresses retrigger only while elapsed < threshold. Otherwise
it emits off before on. Preserve exact-threshold behavior. Dynamics is clamped
and converted with floor(127*dynamics), not rounded. Expire once and remove
only after its off has been accepted into a reliable output path.

Different Norns players that share one physical output/channel merge here,
as recorded in CONTRACTS. Independent voices need distinct channels. Store
destination at onset. Channel edits affect future notes; existing notes expire
on the old channel. Route changes require cleanup before switching the route.

## Work packets

1. Choose the measured fixed note-state representation from 01, covering every
   channel/note identity that supported routes can emit. Include dedupe elapsed,
   remaining duration, pending off and retrigger state. Never size the table
   only for six Nymphes voices or the demo song. Use bitsets/packed fields only
   with bounds and rollover proofs.
2. Add an enqueue-result boundary that preserves existing queue framing. Reserve
   enough space for an atomic off/on retrigger pair or retain the entire intent
   until space exists. Respect existing note counters and expression caches;
   do not bypass preSend semantics without a caller audit and equivalent tests.
3. Implement note requests, expiry and stop/exit panic incrementally. Track
   accepted pending notes as well as already-sent notes. A request rejected
   before note-on is distinct from an emitted note waiting for note-off.
   Panic cancels future strums and drains known notes. CC123 is optional
   secondary recovery, never the only evidence that note-offs were paired.
4. Support logical destinations Off/MIDI and the virtual CV/envelope player
   pairs completed in 12. Include channels, mute, configured CC, bank MSB/LSB
   and program events. Match direct bank-select bytes 1..127, reject bank
   value 128 at the MIDI output boundary, and send program 1..128 as 0..127.
   The [MIDI bank evidence](evidence/midi-bank-upstream.md) records the pinned
   sender behavior and tests. Emit patch changes only for explicit actions.
   Budget virtual-player note lifetimes and the physical note array in 01's
   final layout.
   Preserve the selectable Dreamsequence MIDI voice. Each musical part has an
   explicit channel. The LinnStrument LFO routes provide configurable MIDI
   modulation CC. The pinned voice filter suppresses the generic `midi:` NB
   players and exposes its own `midi_ds` players. Those players use
   note-on and note-off for Dreamsequence playback, declare
   `supports_bend = false` and have an empty bend method. The pressure method
   has zero call sites in the application. The generic NB library supplies
   the previously listed bend-range and pressure operations
   for other Norns scripts. In the port, those methods follow the NB host
   boundary in [AD-07](platform-adaptations.csv). Compare the actual selector
   options and verify note cleanup after changing the selected voice or
   channel. The reference fixture runs the pinned filter with both player
   families present.
5. Integrate time-critical clocks and transport with the queue. Add priority
   only with framing tests: never insert a status byte into a partial ordinary
   message incorrectly. Coalesce LFO CC updates by destination/control before
   queueing, retaining the latest value. Note-offs and transport outrank stale
   replaceable modulation; recorded automation actions keep their order.
6. Measure actual throughput. DIN's 31,250 baud gives a theoretical 3,125
   bytes/sec, but handlePendingMidi additionally uses midiMinimumInterval and
   a 2,000 us note-boundary delay in current code. USB selection uses the
   existing bridge/serial path. Do not promise dense streams based on USB
   bandwidth or change these delays without regression and device evidence.
7. Repeat plan 03 transitions with real DS notes and a deliberately full queue.
   Prove inactive ordinary playing still has identical MIDI behavior.

## Tests with explicit examples

`ds_midi_*`: note 60/ch1 duration 48 at tick 0, same note duration 12 at tick 1
must retain the longer remaining lifetime; threshold 2 suppresses at elapsed 1,
allows at elapsed 2, and a suppressed request restarts elapsed. Verify off/on
ordering when retriggering and velocity floor (0.7 becomes 88). Distinct channels
must not dedupe. MIDI note 0 and 127 are valid. Negative/above 127 pitches are
explicitly rejected without byte wrapping; zero dynamics creates no positive-
velocity note-on. Record source deviations and paired-note behavior explicitly.

Fill the queue until only one message fits, request a retrigger pair and prove
no half-pair is acknowledged. Saturate CC updates, then stop: all accepted
note-ons receive offs, no buffer corruption, diagnostics reflect any rejected
new requests. Test channel and route edits, clock bytes, SPP and active notes
across microsecond and pulse rollover. For each channel, verify bank values 1
and 127 on the wire and reject 128. Verify program 1/128 sends 0/127.

Mutations: remove max-duration extension, change < to <= at dedupe threshold,
discard a failed off, convert channel twice, or let stale CCs starve cleanup.
Capture actual serialized bytes after draining, not only queued helper calls.
For timing tests record enqueue and sender timestamps separately; fake serial
speed alone does not reproduce DIN, so simulate that bandwidth explicitly.

Exit when no accepted note can be orphaned in tests, traces match supported
source semantics, throughput limits are measured and retained as candidate
criteria, and old MIDI tests/mutations/Due build pass. Safe rejection under
overload is necessary but does not pass a density requirement that expected
every note to sound. Report that requirement as failed if output is infeasible.

Refinement applied: addressed void enqueue acknowledgment, source velocity
flooring and the actual 2,000 us sender delay rather than its stale comment.
