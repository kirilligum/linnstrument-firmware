# Unbound panel parameter diagnostic

The isolated diagnostic source is `parameter-audit-unbound-test.cpp` (SHA-256
`877cb1092d34180d5b4b2ee4da55d205ffc185a00e9288612d83fc4ba3f7d33a`).
It ran on the `overlay-param-audit` copy of the drain-guard candidate, with a
fresh engine and no generator binding. The log is `parameter-audit-unbound.log`.
The diagnostic passed 364 checks and enumerated 122 original panel IDs:
105 returned a parameter value, while 17 did not.

Do not interpret all 17 as missing parameters. IDs 11 and 12 are generator
options that require a bound generator song. IDs 13 to 15, 42, 43, 48, 49,
67, 68, 73, 74, 92, 93, 98 and 99 are actions, for which a value getter is
not the right availability test. Shuffles have a separate readout and action
path, while the other listed actions fall through the generic parameter
readout and show `UNAVAILABLE` in this unbound setup. The result does not show
whether every action can be performed from its selected panel row with a fully
bound product, or whether its behavior matches upstream.

The audit checks only direct value readability, not setting, action dispatch,
precision, persistence or playback. In particular, the parameter implementation
explicitly rejects fractional values for many integer-backed controls. The
105 readable values are not evidence of full parameter parity.

Selected source SHA-256 values in the audited copy:

```
cdf84b931d11d2429bf50d1cf5af7e951f502c67cd9a42fa8c1d7411b1b01c3a  ls_zzz_ds_parameters.ino
0da2d11f23059e5a9268e408e994aa072ceee68d6182abb8f6c5d3f28ae5be0b  ls_zzzzzz_ds_panel_controller.ino
ccc5d74a1cd81d35d6cc41e6ec334094d4599b74fbfd5a9adf66664cbf7ecac1  ls_zzzzzzz_ds_readout.ino
2607f57a18e52abc285df264b3ca16032e74ea05f0eb27f1b31cc41a42d4ba88  ls_zzzzzzzz_ds_surface.ino
```

Next, exercise each action through the fully bound surface path and compare its
state and output with pinned upstream traces. Treat unavailable selected-row
actions and incorrect labels as separate findings; do not advertise a control
as available merely because a lower-level function exists. Changes to touch or
timing behavior remain subject to the repository's physical-measurement rule.
The event adapter acquires the engine's random-owner lease and polls trigger
work cooperatively. A future panel implementation must account for that
ownership and the ordered timeline instead of calling the low-level trigger
directly while another operation owns the engine.

## Selected sequence-start row

The separate `parameter-audit-trigger-test.cpp` diagnostic (SHA-256
`0a3249246e366a8cb2d0250125c5f4d5010c0f7bfbe3468a82a2ad18352b0177`)
selected the first sequence's start-trigger row in a freshly initialized,
unbound engine. The panel readout said `UNAVAILABLE`; a positive delta returned
`DS_PANEL_UNSUPPORTED` and left the sequence stopped. The direct
`dsEngineParamTrigger` call then returned success and started that sequence.
All six diagnostic checks passed; see `parameter-audit-trigger.log`.

This confirms the selected-row API gap under that setup, not the behavior of
every other gesture or a fully bound ordered product. The existing event-trigger
tests cover a separate event-adapter path. A correction needs a documented
gesture, safe dispatch under both timeline ownership modes, and tests that
exercise the real surface. The repository's touch/timing measurement rule
applies before changing that path.
