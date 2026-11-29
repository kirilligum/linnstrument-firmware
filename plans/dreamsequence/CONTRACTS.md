# Shared implementation contracts

These are proposed production boundaries, not code already present. Plan 01
may revise physical layouts based on evidence. It must update this document
before dependent code is written. Behavioral contracts remain binding unless
an explicit deviation is recorded in DECISIONS.md.

## Files and ownership

Use a small `ls_dreamsequence.h` included early in the main sketch for shared
DS types and declarations if it works with both merge paths. Keep all functions
and globals prefixed `ds`/`DS_`. Implementation units are `ls_ds_*.ino` as named
in individual plans. Never depend on alphabetic inclusion accidentally placing
a type before generated Arduino prototypes. Prove host and Due builds early.

Only the parameter layer mutates parameter state; engines submit requests.
Only the MIDI adapter owns DS output note lifetime. Only the storage layer
knows byte offsets and commit markers. Only the mode layer activates the
exclusive runtime arena. UI code calls commands, not engine internals.

## Coordinates and indices

| Domain | Contract |
| --- | --- |
| Firmware surface | col 0 is controls; valid playing cols are 1 through NUMCOLS-1; row 0 is bottom. |
| DS Grid | external x=1..16, y=1..8 from top; map col=x, row=8-y on model 200. |
| Panel | cols 17..25 only after a model/capability check; exact rows in plan 14. |
| Storage indices | zero-based track 0..2, pattern 0..3, step 0..15, note bit 0..11, segment 0..63, lane 0..14. |
| User/reference indices | upstream one-based indices converted at the boundary; never mix with storage indices. |
| Chord degrees | stored 0 means empty; 1..14 preserve the upstream degree encoding. |
| MIDI | user channels 1..16; adapter converts once to wire channel 0..15; notes 0..127. |

Model 128 rejects DS entry and does not touch cols 17..25. Ordinary modes still
work on both models. Tests cover first/last valid and first invalid indices.

## Logical data, independent of physical encoding

- Song includes parameters, 3x4x16 twelve-bit sequence rows and lengths,
  4x16 chord degrees and lengths, 64 arranger entries, 9x8 twelve-bit masks,
  all event addresses and custom-chord addresses, and four LFO configurations.
- Custom chord key is (scale, chord pattern, degree, step). Use 24 interval bits
  plus explicit presence, because default chord and edited empty chord differ.
  Names are derived from intervals and the pinned theory tables.
- Event key is (segment, step, lane). Record stable target/action ID, operation,
  probability, limit mode, value and optional min/max. Timing order and value
  interpretation come from the registry. Do not serialize pointers, structs
  with compiler padding, Lua callbacks or display names as identity.
- Numeric values are typed by the registry: bounded integer, enum, trigger,
  or explicitly specified control value. A generic int32 is not assumed
  equivalent to Lua numbers. Plan 01 establishes encoding and supported
  precision from the complete parameter domain before allocating event storage.
- Use checked signed intermediates for pitch, delta, bounds and wrap arithmetic.
  Validate on decode and before indexing. Empty lists must never divide by zero.

## Proposed interface boundaries

Names are concrete handoff names; exact signatures are finalized in plan 02
after footprint measurements. Use fixed buffers and explicit results.

| Boundary | Entry points and responsibilities |
| --- | --- |
| Mode | `dsCanEnter`, `dsEnter`, `dsRequestExit`, `dsService`, `dsResetRuntime`; entry/exit are state machines, not blocking flushes. |
| Commands | `dsDispatchCommand`; selection, edits, transport and context actions have one path from Grid, panel and tests. |
| Parameters | `dsGetParam`, `dsSetParam`, `dsDeltaParam`, `dsInvokeAction`; reason is UI/Event/Load/Modulation; load does not trigger actions. |
| Storage | `dsReadEventStep`, `dsReadCustomChord`, `dsBeginEdit`, `dsCommitEdit`, `dsRequestSave`, `dsStorageService`; explicit Ready/Pending/Rejected/Corrupt states. |
| Clock | `dsClockService(nowUs)`, `dsOnMidiClock`, `dsOnTransport`; 48 pulses per quarter, separate wall and musical time. |
| Harmony | `dsBuildChord`, `dsTransformChord`, `dsMapNote`; bounded caller-owned outputs and explicit empty/error results. |
| Players | `dsAdvanceChord`, `dsAdvanceSeq`, `dsAdvanceArranger`, `dsRunEvents`; shared boundary ordering comes from upstream traces. |
| Notes | `dsRequestNote`, `dsExpireNotes`, `dsPanic`, `dsMidiService`; MIDI and virtual-player lifetimes share the dispatch contract; no direct Serial output. |
| Modulation | `dsSampleModSource`, `dsAdvanceLfos`, `dsResolveModulatedValue`; routes never recursively invoke each other. |
| UI | `dsHandlePress`, `dsHandleMove`, `dsHandleRelease`, `dsPaint`; cancellation called on every view/mode transition. |

For any read/edit returning Pending, the caller keeps the old valid state and
shows an explicit busy state. Playback must have its data before its deadline;
Pending is not permission to skip an event or replay a stale segment. Plan 01
must prove that storage can meet this contract, including arbitrary queued jumps.

## Timing and ordering

Use a monotonic musical pulse counter plus fractional deadlines where needed.
No Lua VM, coroutines, heap allocation, floating point in the hot path, sleeps
or waiting for I/O. `calcTimeDelta`-style unsigned elapsed time handles micros()
rollover. Comparisons use an explicit bounded horizon; do not store durations
that overflow a signed half-range without an epoch or subdivision scheme.

Port the modified lattice's order, pre-actions, swing polarity and division
change alignment. At the same timestamp, capture the upstream trace to settle
pre-event/chord/measure/sequence order. Do not assume a generic scheduler's
insertion order matches it. Note-off service also runs when musical transport
is stopped, according to the chosen stop semantics in plan 04.

UI input is consumed before a bounded service pass; all musical changes pass
through the parameter/command layer. Each command is applied once. Deferred
K1 changes use a staged transaction; live LFO overlays cannot corrupt its base
values. Save/load and bulk edit transactions commit atomically at documented
boundaries and have cancellation/error paths.

## MIDI identity and overload

Use one physical route with explicit logical destinations. Same route/channel/
note has one wire note lifecycle. Upstream distinguishes player objects, so
merging players onto one channel is an adaptation: dedupe and duration extend
at the physical destination. Distinct channels preserve independent notes.
Do not alias unrelated logical players silently in tests of upstream parity.

Virtual CV/envelope destinations have their own logical identity and release
state, even when their CC adapter shares a MIDI channel. The illustrative
all-channel MIDI timer array does not include those states. Plan 01 must budget
the full set of supported bus/player combinations before it can pass.

Reject a new note before acknowledging it if it cannot be tracked and sent.
Never forget an already accepted note-off because the output queue is full.
The adapter retries pending offs, reserves output capacity and coalesces
replaceable CC values. Stop/exit drains pending offs incrementally before
releasing the runtime arena. Store destination with each active note so channel
or route edits cannot send its off somewhere else. Quantify throughput using
the actual sender, including its interval delays, not just DIN baud rate.

Overload safety is not full musical fidelity. Stress acceptance records both
zero stuck notes and whether all requested notes/events were delivered on time.
Do not pass a musical-density case by dropping its output safely.

## Tests and evidence

Production firmware is the system under test. Lua is a reference for expected
vectors, not a replacement implementation. Host mocks control time, sensors,
flash and serial output; do not bypass production dispatch to prove UI behavior.
Low-level arithmetic tests can call production helpers directly.

Each fixture records source revision, parameters, initial state, inputs,
ordered random draws, expected state/MIDI/LEDs and allowed numeric tolerance.
Discrete output must match exactly. Fixed-point timing/curves need measured
error against reference, with provisional targets specified in plans 04/07.
Tests involving real clocks also distinguish scheduled time from wire time.

Do not lower resource or latency acceptance limits after observing a failure
without recording the change and its musical consequence. Full capacity,
active working set, edit workspace, persistent copies, transfer buffers and
stack all belong in the same resource ledger.
