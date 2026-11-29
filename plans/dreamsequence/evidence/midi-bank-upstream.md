# MIDI bank-select compatibility

The pinned [Dreamsequence source]( https://github.com/dstroud/dreamsequence/blob/c279ac2f43a428b52c28e191958da1eb7c3b318e/dreamsequence.lua#L790-L844 )
sends bank-select MSB and LSB parameter values directly. Program change sends
its parameter value minus one. The prior port subtracted one for all three,
selecting the wrong bank for every valid bank value. The baseline regression
log `midi-bank-upstream-baseline.log` shows the failure before the change.

Upstream permits the bank parameter to reach 128, then passes it through
[Norns MIDI serialization]( https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/lua/core/midi.lua#L194-L217 )
to the [native sender]( https://github.com/monome/norns/blob/42961b9cf7e986933663e8e084c924e6caee3132/matron/src/weaver.c#L1545-L1568 ).
That yields a byte with the high bit set where a MIDI data byte is required.
The port explicitly rejects a bank action at 128 instead of emitting an
invalid byte or silently selecting a different bank. Program change 128 still
sends program byte 127. This is a deliberate handling of an upstream defect,
not literal byte-for-byte compatibility at that one invalid value. The event
operation reports an error and sends no MIDI; its transient parameter retains
the requested value. Fractional parameter behavior remains an independent gap.

The root desktop suite passes 1,154 tests and 3,455,247 checks
(`midi-bank-upstream-full.log`). It covers both bank fields and program changes
on all 16 channels, repeated events, backpressure and captured retry values,
as well as the invalid bank action and its cleanup. The invalid-byte fault
injection was caught (`midi-bank-upstream-invalid-mutation.log`). The normal
retry test caught all three selected program, bank and retry fault injections
(`midi-bank-upstream-retry-mutations.log`). The normal
stock Due configuration compiled with 253,188 flash bytes including initialized
data and 81,772 static RAM bytes (`midi-bank-upstream-due.log`). That build does
not bind the complete product, and its generated `.bin` files were removed.
Physical MIDI output and the full product remain unqualified.
