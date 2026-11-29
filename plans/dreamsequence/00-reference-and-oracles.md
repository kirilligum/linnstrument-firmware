# 00: pinned reference and behavioral oracles

Prerequisites: none. Owns reference evidence for DS-01 through DS-29 and the
platform disposition audit in DS-28. No production feature is complete here.

## Deliverable and source

Freeze Dreamsequence `c279ac2f43a428b52c28e191958da1eb7c3b318e` and the
baseline firmware `5c86319357afba96be4702db153c38c930b8e22c`.
Read upstream README, dreamsequence.lua, lib/lattice.lua, divisions.lua,
theory.lua, generator.lua, functions.lua, events.lua, midi.lua, crow.lua,
dashboards.lua and the bundled NB adapter. README requires Norns 231114 or
later. Record a specific compatible Norns revision for the external `er`,
`util`, musicutil, parameter/controlspec and clock semantics used by the oracle.
Pin Crow ASL waveform behavior as well for the virtual envelope adapter. DS's
version alone does not pin those dependencies.

Target additions during implementation: `tools/dreamsequence-reference/`,
`tests/fixtures/dreamsequence/`, attribution/license files for ported code,
and a source-coverage manifest. Tool usage is documented in CONTRIBUTING.md.
Do not put a Lua interpreter or reference harness in the firmware binary.

## Work packets

1. Verify the hashes in evidence/source-manifest.json. Make source acquisition
   reproducible with a revision argument and checksum validation. Cache downloads
   outside tracked source or retain only the licensed files actually required.
   No fixture generation from a moving `main` branch.
2. Complete the runtime parameter inventory from source-parameters.csv.
   Expand sequence, pattern, dashboard, output and MIDI-port loops; list the
   system clock parameters, hidden NB voice selectors and dynamically scraped
   NB plugin parameters separately. Give every entry a disposition and owner.
   Groups/separators are UI structure, not stored controls. A regex list of
   declarations does not prove the runtime registry is complete.
3. Build a minimal host Lua harness around the pinned functions. Supply fake
   params, clock, MIDI players and Grid events, with recorded random draws and
   a deterministic callback scheduler. Use real reference util/er and parameter
   delta semantics where they affect music. Do not hand-code the expected
   results using the same algorithms being ported to C++.
4. Capture small reviewable fixtures for harmony, transforms, strums, lattice,
   transport, arrangement, events, generators and all gesture classes. Include
   initial state, input order and post-state, not only final MIDI notes. For
   nondeterministic inputs record each random call's range and returned value.
5. Manually check anchor fixtures: C-major triad [48,52,55] with default chord
   octave/tonic, A-minor interval set [0,3,7], a 1/4 note lasting 48 DS pulses,
   a pattern queue at a loop boundary, and zero-velocity note-on handling.
   The Lua trace establishes exact octave conventions for non-chord streams.
6. Identify unsafe/ambiguous upstream edges: empty custom chords, repeated
   note-off timing, negative wrapping, unbounded generator retries, and the
   Crow output 3 stepped-voltage action that references output 2 in the pinned
   source. Also capture bank actions: unlike program change they currently pass
   the 1..128 parameter directly, without subtracting one. Record a fixture
   and proposed correction; distinguish bug correction
   from parity. Keep the adaptation ledger current.
7. Preserve copyright/license notices for translated/copied upstream logic.
   DS is GPL-3.0; the baseline firmware uses Apache-2.0. Keep original notices,
   identify derived files and prepare corresponding-source/license packaging
   for any later distribution. Do not replace the root license as a shortcut.
   Third-party tables and helper code need their own provenance too.

## Required fixture groups

| Group | Required coverage |
| --- | --- |
| REF-HARM | 9 scales, 14 degrees, 24-bit custom chords, 25 maps including 8 ordinary/transposed masks, negative/octave edges |
| REF-CLOCK | 48 PPQN, all division indices, both swing phases, pre-actions, changes on boundaries |
| REF-NOTES | dedupe threshold 0/exact boundary, longer/shorter overlap, dynamics floor, retrigger off-before-on |
| REF-PLAY | all sequence start/reset/change modes, empty chord steps, independent lengths |
| REF-EVENT | every operation, probability boundaries, wrap/clamp, numeric type, both execution orders |
| REF-EDIT | copies, clears, rotate/shift, queues, deferred edits, cancel, last page/lane/step |
| REF-GEN | every named generator plus Random selection, rerolls and selected-track behavior |
| REF-STORE | complete logical song equality independent of physical encoding |

Discrete outputs must match exactly. Tolerances for continuous curves belong
in fixture metadata and must be justified in plans 04/07. A same seed in two
different PRNGs is not a reference comparison.

## Exit and tests

Reproduce the baseline desktop suite and Due build. Prior research measured
143 tests / 4,593 checks, 164,464 binary bytes and 86,308 static RAM bytes; those
numbers are a comparison point, not an instruction to fake a matching result.
Repeat oracle generation and require byte-identical fixture output. Validate
that changing a reference input changes its expected trace; review anchor
fixtures by hand. The harness itself is tested, but later plans must still
exercise production C++ through the ordinary test runner.

Source acquisition alone requires no firmware mutation row. As each feature
test is added, its owning plan supplies a mutation against production firmware;
corrupting an expected fixture is not a substitute for that check.

Exit when all upstream modules and parameter families have owners, source
pins are reproducible, fixture format is established and representative
fixtures exist for plan 01/02. Remaining fixture cases may be filled by their
owning feature plan before its code is accepted. Stop for an incompatible
dependency or a newly discovered feature with no disposition; do not omit it.

Refinement applied: separated static declarations from runtime parameters,
specified random draw replay, and added external Norns helper provenance.
