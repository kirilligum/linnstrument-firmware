# Experimental clock-fault diagnostic protocol

This describes the isolated `overlay-clock-diag-drain-wip` experiment. It is not
part of a release, has not been run on an instrument, and must not be flashed.
It assumes exclusive ownership of eight backup registers, which has not been
established for the board or bootloader.

Only builds with `DS_CLOCK_DIAGNOSTIC_ENABLED` contain the hardware GPBR mapping,
clock-fault hook and diagnostic serial commands. Desktop tests use a fake array.
After the existing serial handshake:

- `Y` attempts to arm all eight words only if they are zero; response is one
  byte, 1 for armed or 0 for refusal. Zero words do not by themselves prove
  the registers are unowned.
- `T` reads one status byte: 0 empty, 1 armed, 2 ready, 3 incomplete or 4
  foreign. A ready status is followed by six little-endian 32-bit words:
  previous microsecond timestamp, current microsecond timestamp, low and high
  halves of clock phase, beat duration in microseconds, and reason/limit. The
  reason occupies bits 16 to 23 (1 timestamp half-range, 2 backlog); the limit
  occupies bits 0 to 15. Status is based on a versioned marker and CRC-32.
- `Z` clears only a recognized intact armed or ready record and returns one
  byte, 1 for cleared or 0 for refusal. Incomplete or foreign words are retained.

The response is queued and sends at most one byte per serial service call when
there is write capacity. An attempted serial-mode exit discards unsent response
bytes and returns without switching modes until the software UART buffer and
transmitter report empty. The caller may have to request exit again: automatic
retry has not been established. The handler also waits for diagnostic output to
drain before accepting another command. These guards have only been tested with
a fake UART; competing writers, interrupts, routing and actual board behavior
are not yet qualified. A clock fault writes no serial output, sets the record
marker last and never forces a reset or changes MIDI routing. The serial path is available only after
the existing ownership rules permit serial mode. The desktop reset used in the
test only leaves the fake word array intact; it does not emulate the SAM reset
controller, GPBR retention, DTR behavior or physical board power.

Before any physical use, qualify register ownership including ROM/bootloader,
VDDBU wiring and reset retention, bound ISR interference and write ordering,
verify that a reset returns safely to serial mode without losing active notes,
prove updater coexistence and compile/stack fit, and obtain the required device
measurement under the repository's timing-change rules. The user requested no
instrument testing before the final candidate.
