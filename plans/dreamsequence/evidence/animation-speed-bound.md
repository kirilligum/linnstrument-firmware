# Touch animation speed storage audit

The experimental retained ARM map allocates 832 bytes for
`touchAnimationSpeed`, a 26 by 8 table of four-byte `unsigned long` values.
A one-byte table would occupy 208 bytes and could save 624 static bytes. This
is only an opportunity: no firmware type, animation behavior, or timing has
been changed, and it does not resolve the enabled product's flash or stack
requirements.

The sole production caller of `startTouchAnimation` passes
`calcTouchAnimationSpeed(..., sensorCell->velocity)`. For seven-bit input the
initial result is between 34 and 196 inclusive. The exhaustive closure model
in `animation-speed-bound-model.log` verifies that, for this input domain,
the current integer smoothing step cannot leave that range. The regression
`touch_animation_speed_tracks_seven_bit_inputs_on_both_models` exercises every
seven-bit input and actual smoothing through the firmware on both model
configurations. Desktop sensing and timing do not model the instrument.

The normal fixed-velocity settings screen and NRPN 251 enforce 1 through 127.
However, version 17 settings restoration copies the configuration without
checking this field, and `calcPreferredVelocity` returns the stored fixed
setting as a byte. A malformed or otherwise out-of-range restored setting can
therefore reach a different domain. No claim is made that narrowing preserves
its existing behavior. Review the supported restore contract and any proposed
normalization before considering a representation change.

`CLAUDE.md` requires a diagnostic and device measurement before touch or timing
changes. The user requested device testing only at the final stage, so do not
change this hot-path representation or claim a measured timing result yet.
