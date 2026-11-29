# 02: logical song, parameter registry and value semantics

Prerequisites: 01 passed with a physical representation. Owns the shared model
for DS-06 through DS-24 and parameter reachability for DS-03/DS-28.

## Sources and target files

Read dreamsequence.lua parameter setup around lines 335-1175, initialization
around 1230-1385, clone_param, bang_params, event derivation helpers, and
lib/events.lua. Source anchors and declarations are inventoried in
source-parameters.csv. Target `ls_dreamsequence.h`, `ls_ds_params.ino`,
`ls_ds_song.ino`, and focused tests/fixtures. Do not alter Configuration,
SequencerProject, StepData or StepEvent to embed the DS song.

## Work packets

1. Define DS bounds and opaque IDs, with checked conversion functions between
   upstream/UI and storage indices. Freeze stable parameter/action IDs in a
   manifest. Allocate ID ranges by family; never use menu position as identity.
   Preserve legacy IDs in later schema changes and reserve retired IDs.
2. Build flash-resident descriptors: stable ID, name, unit, type, bounds,
   default, step/delta behavior, option table, persistence scope, event timing
   order, deferred-edit permission, modulation permission, apply callback.
   Expand three track families and all four pattern bookkeeping states. Keep
   strings and immutable theory/options out of scarce writable RAM.
3. Distinguish stored base, live effective value, pending deferred edit and
   event-editor scratch. `dsSetParam` validates then applies exactly once.
   `dsDeltaParam` follows the source's wrap/clamp/controlspec delta behavior,
   including hidden rotate history and parameter-specific side effects.
   Loading restores base values without firing triggers, sending programs,
   generating patterns or starting transport. Rebuild derived caches after
   validation, in a deterministic order.
4. Define default/new song, default/template selection, song preferences,
   global masks, per-pattern lengths and all transient state. Explicitly mark
   playheads, note lifetimes, touch owners and temporary editor fields nonpersistent.
   Preview, sync views, notifications and dashboards have dispositions too.
5. Define events as tagged records. Legal operation sets are continuous
   Set/Increment/Wander/Random, discrete Set/Random, trigger Trigger. Distinguish
   unset limits from numeric zero. Validate probability 0..100 and min/max
   ordering. Enforce a target's type, not an untyped cast from event bytes.
6. Implement the exact codec selected in 01 with explicit endianness and lengths.
   Validate count, type, range, references, CRC and schema version before use.
   No raw native struct persistence. Unknown IDs/versions return an explicit
   error and leave the old song intact; any later migration has named tests.
7. Provide command results that UI, storage and MIDI can act on: Applied,
   Deferred, Busy, Invalid, Unsupported. No silent success for platform-only
   actions. Freeze signatures and update CONTRACTS with actual types and sizes.

## Specific semantic anchors

- Tonic -12..12 and nine scales; time signature numerator 1..99 and denominator
  options 1/2/4/8/16. Source restricts meter changes during playback; preserve it.
- Chord range 0 means raw chord length; max notes 25 means no thinning, not a
  hard maximum of 25 emitted notes. Range can be 64.
- Duration index 0 means follow division where upstream offers it. MIDI
  harmonizer duration starts at index 1. Do not apply one universal zero rule.
- Sequence pattern-change options are Instantly/On loop/On reset. Selecting
  Instantly can consume an existing queue immediately through its action.
- `prev_seq_*` fields are hidden action history, not UI parameters to delete.
  Reconstructing them incorrectly can rotate a loaded song on first edit.
- The generic event editor allows unbounded Lua numbers; plan 01 must resolve
  actual reachable target semantics before choosing a bounded encoding.
- Program UI uses 1..128 and the source subtracts one for the wire. Bank UI
  also uses 1..128 but the source does not subtract one. Proposed native
  correction: both display 1..128 and emit 0..127. Record this compatibility
  difference with reference vectors; do not call it unchanged source behavior.

## Tests and exit

`ds_params_*`: enumerate every descriptor, prove unique stable IDs, correct
defaults, all valid option boundaries, invalid rejection, one callback per
commit, load without side effects, signed overflow and deferred transactions.
`ds_song_*`: untouched/new song, all track/pattern lengths, all custom chord
addresses, empty versus default chord, codec round trip with maximal values,
corrupt/unknown version rejected with no partial application.

Expected descriptor counts come from the expanded inventory, not a copied
constant from production. Compare names/defaults/ranges to reference metadata.
Mutations cover channel zero-conversion, default-valued events being mistaken
for absence, trigger execution on load and pending-value loss.

Exit when every source parameter has preserved/adapted/unavailable/internal
status, owner and UI route; every supported parameter can be round-tripped;
host tests, new mutations and Due build pass with a measured resource ledger.
Stop if a numeric or storage assumption contradicts 01. Do not replace arbitrary
NB plugins with fake descriptors and call their features ported.

Refinement applied: fixed the 25-means-unlimited chord sentinel, hidden rotation
history, and the distinction between base, deferred and modulated values.
