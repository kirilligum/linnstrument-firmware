# Potential retained clock-fault diagnostic

The desktop reproduction shows that mode exit can fault immediately after the
ordered timeline detaches. A serial command cannot currently be read while the
surface owner is active, and switching to serial mode is intentionally refused.
A diagnostic that depends on such a switch before releasing ownership would
therefore be inaccessible at the failure point.

The SAM3X/A datasheet describes eight 32-bit general-purpose backup registers
in the VDDBU backup power domain (sections 16.3 and 17), separate from the core
and its SRAM. The same datasheet describes NRST user reset as asserting the
processor and peripheral reset signals (section 12.4.4.3). This suggests a
possible diagnostic design: after explicit diagnostic arming, capture a small
versioned, checksummed clock and owner-state record into reserved backup
registers without serial output on the performance path, then read it through a
serial-only diagnostic after a warm reset and safe normal startup.

Sources: [Microchip SAM3X/A datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf),
sections 12.4.4, 16 and 17; [Microchip part overview](https://www.microchip.com/en-us/product/ATsam3x8e).

This is a research hypothesis, not an implemented or tested diagnostic. A
source search found no calls to the SAM `gpbr_read`/`gpbr_write` functions in
the sketch, project libraries or installed Arduino SAM core apart from their
driver declarations and definitions. That search does not establish ROM
bootloader behavior, third-party usage, register ownership, this board's VDDBU
wiring or retention across its actual DTR reset. General reset, power loss,
brownout and debug behavior must not be assumed equivalent to an NRST user
reset. Startup and device mode after reset must be proven, including possible
DTR resets on serial open and any effect on pending notes.

Any implementation must explicitly reserve registers without overwriting
unknown owners, use a validity marker written last, check record version and
integrity, be bounded and disabled in normal builds, never reset the unit or
change MIDI routing automatically, and leave the existing updater and settings
untouched. Hardware measurement remains required by `CLAUDE.md`, and the user
has requested no instrument testing before the final candidate. No existing
firmware code was changed or instrument accessed for this research.
