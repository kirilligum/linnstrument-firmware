# Instrument and engine boundary audit

This is an analysis of the isolated `build/panel-trigger-playback` candidate,
not a selected hardware design or completed split. The real instrument and
its board revision have not been inspected.

The candidate calls the product, integration, file and restore runners from
`linnstrument-firmware.ino`'s main loop. The same loop seals ordered scanner
input and calls surface, runtime and live-shift service, using both `micros()`
and `millis()`. `ls_handleTouches.ino` intercepts down, strip-move and release
events and decides whether to capture, ignore or consume them based on the
active mode and storage lifecycle. A split must preserve those decisions and
the ordering between a scan, input capture, clock and generated MIDI. It
cannot be implemented by replacing the storage driver's read/write functions.

The surface runtime checks instrument-local mode flags, transport state and
ownership of clock, touch, virtual MIDI and asynchronous tasks. The product
binding accesses the instrument's `Project` object and its recovery lease,
storage drivers, MIDI drain state and UI state. Those pointers and ownership
checks cannot cross processors. A split requires explicitly owned state and
message boundaries, not serialized addresses or remote pointers. Independent
resets, queue exhaustion, input loss and lost note-offs must be accounted for.
There is no implemented or qualified protocol in this candidate.

The existing `DsStoreDevice` contract in `ls_ds_store.h` requires successful
writes to be durable before the callback returns. A PSRAM-backed callback
cannot satisfy that contract across power loss. The existing virtual-clock RAM
adapter is useful for volatile queue state, but its existence does not make
PSRAM a safe replacement for the snapshot backing store. A coprocessor design
must distinguish volatile workspace from saved-state storage and preserve the
snapshot publication and recovery guarantees; either a suitably durable
device or a redesigned persistence protocol is needed.

The existing `user_firmware_mode.md` describes a supported raw MIDI surface
protocol that can be used as a behavioral reference. It supplies touches,
velocity and LED painting, but it disables normal note generation, does not
survive power cycling, hides its lights while Global Settings is open, and
does not by itself route generated notes to the user's synthesizer. Its queue
can drop whole messages when full. It is therefore not a drop-in full-port
solution, and using the same MIDI route for both the raw surface and synth
needs a separate routing design.

As an illustration, that protocol's full 26-by-8 repaint needs 208 color
messages plus two cursor setup messages. At the DIN MIDI wire rate of 31,250
bits per second, assuming 10 serial bits per byte, three bytes per message
take 201.6 ms of wire time. Running status could reduce this to 134.7 ms
(one status byte plus two data bytes per message), if used throughout; actual
firmware timing and other traffic can increase latency. This calculation is
not a measurement or an assertion about a new internal transport. Incremental
updates and a faster dedicated link may help, but neither is yet designed or
measured.

The public manufacturer [engineering-files page]( https://www.rogerlinndesign.com/support/support-ls-engineering-files )
offers enclosure and playing-surface mechanical files; it does not identify a
controller connector or circuit schematic on that page. Firmware pin usage
alone cannot identify an accessible, electrically unused connection on
LNL00574. Candidate link pins, signal levels, power headroom and mounting
remain unverified.
