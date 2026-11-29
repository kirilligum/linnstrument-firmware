# Flash-page audit

The current DueFlashStorage implementation changes the capacity calculation.
The SAM3X8E definitions in Arduino SAM core 1.6.12 specify two 262,144-byte
banks with 256-byte pages and 16,384-byte lock regions. The repository's
`libraries/DueFlashStorage/src/flash_efc.cpp` copies a whole page into a
scratch buffer, changes the requested bytes, and issues an erase-and-write
command for the page. Its comment states that the write runs in polling mode.
The operation is therefore not an asynchronous byte write. The library's
buffer write also rejects addresses below the start of the second bank.

The baseline data in the second bank occupies offsets 0 through 129,163. Its
last byte is inside the page spanning offsets 129,024 through 129,279. A new
song store must not treat the unused 116-byte tail of that page as independent
crash-safe storage: an interrupted erase-and-write of the shared page could
damage the end of an existing settings copy. The first wholly unoccupied page
starts at offset 129,280, leaving 132,864 bytes of complete pages in that bank.

The complete 164,464-byte baseline binary ends inside the first bank's page at
offset 164,352. The first whole page after the image starts at offset 164,608,
leaving 97,536 bytes of complete pages before the second bank. The two
page-aligned spaces total 230,400 bytes in the baseline. This is a physical
upper bound before Dreamsequence code growth, indexes, transaction workspace,
backups, settings, alignment or safety margin. It is not a usable allocation
that has been tested. Any first-bank storage requires new flash access code and
a linker-enforced partition, and its space is reduced by every byte of added
program code and its alignment.

The restricted-song lower bound in `capacity-lower-bound.md` is 149,441 bytes.
Even if an ideal lossless encoder attained that bound with zero metadata, only
80,959 bytes would remain in the combined baseline whole-page regions for all
added program code and all other persistent records and recovery space. A
practical encoder needs more. This arithmetic does not prove impossibility, but
it makes a second-bank-only design and an unbounded flash-write service
unacceptable for the stated full-capacity goal.

For a stronger conditional stress case, two independently chosen states from
the restricted full-song family require at least 298,881 bytes of information.
This represents retaining an arbitrary saved song while editing it into an
arbitrarily different full song. Under the *illustrative* RAM budget in
`resource-budget.json`, the baseline unallocated RAM plus the two ordinary-mode
arrays proposed for exclusive reuse is 29,576 bytes. Even allowing all of that
RAM, with no stack or DS code, alongside the 230,400 whole flash-page bytes gives
259,976 bytes, 38,905 short. The exact two-state count is calculated by
`python3 tools/dreamsequence-reference/capacity_bound.py --copies 2`.

This is conditional on preserving the existing flash layout and only reusing
the identified ordinary-mode arrays. It is not a hardware-wide impossibility
proof: additional safe RAM reuse, a different representation of protected
legacy data, or different save/edit semantics could change the calculation.
Those alternatives have not been demonstrated. The planned crash-safe and live
editing contracts cannot be assumed to work with the illustrative budget.

The stronger 53-bit increment family requires at least 379,521 bytes for two
independent states. The same page-aligned flash and illustrative RAM figures
total 259,976 bytes, a minimum deficit of 119,545 bytes before stack and all
new DS code or workspace. Reserving 4,096 bytes for stack and another 4,096
bytes as the plan's engineering margin leaves 251,784 bytes and increases the
minimum deficit to 127,737 bytes:

```
python3 tools/dreamsequence-reference/capacity_bound.py --copies 2 --increment-bits 53 --available-flash 230400 --available-ram 29576 --stack-reserve 4096 --ram-margin 4096
```

The 17,580 reusable RAM bytes within that 29,576-byte figure are a proposed
exclusive overlay, not established free memory. The comparison is intentionally
generous and depends on the current baseline image and fixed legacy layout.
It does not establish that a different complete design is impossible. It also
does not account for DS code, runtime state, metadata or storage recovery.

The first bank and second bank each have a separate controller, but no timing
claim follows from that fact alone. The effects of command polling, instruction
fetch, interrupt servicing, locking and power interruption remain unmeasured.
A design must test the actual controller and protect existing calibration,
settings and projects. Splitting a call across the bank boundary is required by
the `flash_write` implementation; it explicitly says a single call cannot
cross that boundary. Do not use the present wrapper to write the first bank.

Source anchors: `libraries/DueFlashStorage/src/DueFlashStorage.cpp`,
`libraries/DueFlashStorage/src/flash_efc.cpp`, the pinned Arduino core's
`sam3x8e.h`, and offsets in `linnstrument-firmware.ino` and `ls_settings.ino`.
This is a source audit and size calculation, not a physical write or a
power-failure test.

## Constraint on a stock internal-flash redesign

The SAM3X/A datasheet states that flash commands and reads can run in parallel
only on different memory planes, allowing code fetch from one while the other
is programmed or erased ([Microchip datasheet, section 18.4.3]( https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf )).
The pinned SAM header maps the two 256 KiB flash planes at `0x00080000` and
`0x000c0000`. This permits a design to investigate execution from one plane
while updating the other; it does not make the current library's page writer
asynchronous or prove interrupt, data-read, updater, power-failure or
real-time safety.

The `sequence-accent-target-20261125` synthetic failed-link map places its
low `.text` from `0x00080000` through `0x000c1867` and its `.ds_text` from
`0x000e0000` through `0x0010875b`. The latter extends beyond the physical
flash end at `0x00100000`, and the low section enters the second plane and
overlaps a diagnostic section. This map is not an executable placement. It
also spans both planes, so the documented different-plane guarantee alone
cannot justify live writes in this layout. A stock design must establish a
real, nonoverlapping code and data placement, prove that every fetch and data
read needed while a plane is busy avoids that plane, replace or schedule the
current polling page writer appropriately, and qualify latency on hardware.
The map is a synthetic fixture with extra diagnostic reachability, not proof of
the minimum possible complete firmware size or a flashable image.

The legacy project selection marker is at bank offset 4. Its two 20-byte map
copies start at offsets 8 and 28, and project slot 0 starts at offset 48. All
of those locations share the same 256-byte page. The flash library pre-buffers
and erases/writes the containing page, so an interruption during a project
map, marker or slot 0 write can damage other contents in that page. A
spare-slot transaction improves logical handling of reported write failures,
but its two maps are not physically independent crash-safe copies. Hardware
power-failure behavior has not been measured.
