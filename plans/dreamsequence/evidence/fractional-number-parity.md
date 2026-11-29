# Fractional automation values remain incomplete

The pinned upstream event lookup lists `chord_dynamics` as a parameter event.
In the pinned `dreamsequence.lua`, the event Set branch calls `params:set` for
this type, while playback reads the parameter as a number. The checked-in
`event_number_targets.csv` fixture was generated with the pinned Norns Number
implementation. It includes fractional Set and Delta results, such as 50.5
for a 0 through 100 Number. The fixture's SHA-256 is
`996a4947f3703ccc8397a3feb4639a1e741f212ecb938d1b0b6076212eb3c7d3`.
The pinned Norns `number.lua` and `util.lua` hashes were independently checked
against `source-manifest.json`; a host Lua 5.4 invocation of those exact files
set chord dynamics to 70.5 and read back 70.5
(`fractional-dynamics-norns-reference.log`). This is a source-level host
comparison, not a run on a Norns device.
An additional host Lua fixture calls the pinned Dreamsequence MIDI player
with values from the pinned Norns Number class and no dynamics ramp. It emits
velocity 88 at dynamics 70 and velocity 89 at 70.5
(`fractional-dynamics-velocity-reference.lua` and `.log`). This demonstrates a
musically observable difference in that source-level setup. It does not prove
that the entire native playback path currently matches the upstream player.

The current `ds_engine_number_targets_match_norns_integer_cases` host test
enumerates 43 expanded numeric targets. For 259 target/fixture-row pairs with
fractional expected values it explicitly requires `DS_PARAM_ERROR` and the
unchanged original value. Therefore its passing result does not establish
fractional parity. The existing focused test run and check count are in
`fractional-number-existing-test.log`.

The engine holds chord dynamics in an 8-bit field, and the parameter setter
rejects a nonintegral value after clamping. The core-settings representation
already stores doubles, but `dsCoreSettingsValueValid` rejects fractional
values for these targets. Consequently widening just the event record or
removing that validator would not preserve the live value, playback behavior,
or the save/load round trip. The same issue affects other integer-backed
targets, including timing parameters that require separate hardware timing
qualification under `CLAUDE.md`.

An isolated regression requests 70.5 for chord dynamics. Its baseline run
reports `DS_PARAM_ERROR`, not `DS_PARAM_READY`
(`fractional-dynamics-parity-baseline.log`). That run used the old `CHECK_EQ`
macro, which truncated its separate returned-value comparison to an integer;
it does not establish the exact returned value. The retained test source
`fractional-dynamics-parity-test.cpp` changes that comparison to `CHECK`.
Rerunning it with the corrected framework produces both the expected-status
failure and the returned-value failure (`fractional-dynamics-parity-final.log`).
This directly exercises the engine parameter API, not
the entire surface-to-event path, Norns UI reachability or a physical
instrument.

Correcting this class requires a precise representation for the complete
upstream-supported value domain, target-specific downstream semantics,
durable round trips and resource accounting. Discrete indices and timing
targets cannot safely be treated as floating-point array indices, and rounding
all values would silently narrow the upstream contract. Tests must compare the
full event action and musical output against the pinned upstream source, not
simply replace the existing expected error with success.

Source verification: Dreamsequence checkout revision
`c279ac2f43a428b52c28e191958da1eb7c3b318e`; `dreamsequence.lua` SHA-256
`597f937b6b233d3a2d5d9f16243645e8b332db1d3b867ce83d53036417b2ec39`;
`lib/events.lua` SHA-256
`5536f594465a578b211caa08d1f5aba22fe9d85c4ab6cebc77ece11c52d3e65a`.
