# Experimental file clock diagnostic

This diagnostic exists only in `overlay-file-clock-telemetry-wip` and the
accompanying experimental patch. It is not a product build or a clock fix.
The target build must define `DS_FILE_CLOCK_DIAGNOSTIC` to include it. Desktop
tests include it automatically. No instrument measurements have been taken.

For each file action, the diagnostic tracks the start and end timestamps, the
largest observed difference between the sampling time and the internal clock's
last service, the last clock-service timestamp and the number of valid samples.
It samples at the beginning and end of each file-runner service call. This
observes a service gap; it does not measure worst-case sensor scan latency,
individual SPI transaction time or physical MIDI timing. Instrumenting the
runner also adds some work in diagnostic builds.

After the ordinary serial handshake, the one-byte `T` command requests a
26-byte response, provided serial mode is active, the file action is finished
and the serial transmit buffer has enough free space. If those conditions are
not met it emits no response, so a client must handle a timeout and retry.
Multi-byte values use little-endian encoding:

| Offset | Size | Meaning |
| --- | ---: | --- |
| 0 | 2 | ASCII `DT` |
| 2 | 1 | Protocol version, 1 |
| 3 | 1 | File action |
| 4 | 1 | Final file status |
| 5 | 4 | Start, in microseconds |
| 9 | 4 | End, in microseconds |
| 13 | 4 | Maximum clock-service gap, in microseconds |
| 17 | 4 | Last clock-service timestamp |
| 21 | 4 | Valid clock sample count |
| 25 | 1 | Flags: bit 0, ambiguous timestamp; bit 1, clock fault; bit 2, clock unavailable |

The timestamps use the wrapping 32-bit microsecond clock. An observed modular
gap exceeding `0x7fffffff` is not included in the maximum and sets the ambiguity
flag; one or more complete wraps cannot be detected from this sample alone. Zero
valid samples means there is no valid clock measurement. Each new file action
replaces the previous snapshot, and a reset erases it.

The existing firmware refuses serial mode while the Dreamsequence surface is
active. Consequently, this mechanism can report an action only after a clean
mode exit and cannot recover the specific stuck-exit failure. Opening a serial
port can reset the instrument through DTR and erase the volatile snapshot even
after a clean exit. Neither limitation is solved by this prototype. The port
is not ready for installation or hardware testing.
