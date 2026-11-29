# Restricted event codec experiment

`tools/dreamsequence-reference/restricted_event_codec.h` implements a fixed
nine-byte record for the restricted event family used by the storage lower
bound: one predetermined target, Increment, Clamp, a signed 32-bit increment,
a negative lower limit, a positive upper limit, and probability 0 through 100.
The record uses 67 bits and checks its five spare bits and all field ranges.
It has no allocation, pointers or compiler-dependent structure serialization.
Invalid input is rejected without changing the caller's destination.

This is an experiment for one possible record type, not a full event codec.
It cannot represent empty slots, other targets or operations, non-integer
values, arbitrary limits, or values outside its restricted family. It must not
be used as the complete song format or treated as a passed capacity gate.

At nine bytes per event, 15,360 events take 138,240 bytes. If all 8,064
custom chords used exactly three bytes each and the compact pattern model used
672 bytes, that restricted song would take at least 163,104 bytes before
presence information, headers, indexes, checksum or any other settings. This
is 13,663 bytes above the information-theoretic lower bound for the restricted
family. A second independent restricted song at that fixed-record size would
require 326,208 bytes before recovery or other overhead.

The standalone C++ test checks minimum and maximum signed increments, every
allowed limit value, all 15,360 positions, invalid padding and field values.
It passed under the host address and undefined-behavior sanitizers. A separate
Arduino SAM 1.6.12 ARM object containing encode and decode occupied 244 bytes
of text and zero static data/BSS. The object did not link the full firmware;
this is not a firmware flash measurement, performance benchmark, or proof
that flash access and recovery work.

As a test-quality check, changing the encoded probability shift from four bits
to three in a temporary copy caused the standalone test to fail. This was a
codec experiment, not a repository firmware mutation test.

The next experiment must add the real target/operation/type domains and
numeric semantics, compare a variable record plus interning against this fixed
record, and account for editing, indexing and crash recovery. No reduction in
the agreed feature or song capacity follows from the experiment.
