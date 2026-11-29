# Compact MIDI timestamp feasibility

The combined diagnostic leaves 4,092 bytes of ordinary SRAM before stack. Its
CC and poly-pressure decimation tables each contain 16 x 128 timestamps. On
the 32-bit Due, the present two tables consume 16,384 bytes. The older
`DsCompactMidiTime` experiment stores three timestamp bytes per entry plus two
256-byte validity maps and two bookkeeping bytes per table: 6,658 bytes each
before any alignment, for a theoretical saving of at most 3,068 bytes across
both tables. That alone cannot reach the 8,192-byte combined stack and margin
planning target for the measured diagnostic.

The experiment is not integrated. It clears validity on epoch changes and must
be checked against every current CC and poly-pressure send, reset and
backpressure path. In particular, a long idle interval spanning a full 32-bit
microsecond wrap can leave the top-byte epoch unchanged, and a 24-bit age
cutoff must preserve the legacy handling of reset timestamps, rate changes,
wrap arithmetic and restored settings. The experimental 24-bit epoch is
16,777,216 microseconds. The current user-firmware decimation control assigns a
7-bit MIDI value multiplied by 1,000; initialization uses 34 times the device
minimum MIDI interval, whose storage field is an unsigned short. Restored
settings and all callers still require inspection before a bound is asserted.

This affects a MIDI hot path. A target instruction and worst-case execution
analysis, targeted host and mutation tests, and the instrument timing
diagnostics required by `CLAUDE.md` are necessary before production adoption.
The user has deferred instrument testing until the final candidate. No change
to the current implementation is justified by this calculation alone.
