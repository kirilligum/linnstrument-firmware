# Internal memory options, preliminary research

The stock board uses an Arduino Due with 512 KiB flash and 96 KiB SRAM. The
current baseline image plus fixed legacy storage cannot meet the saved-plus-live
full-capacity contract even if every SRAM byte were available for song data;
see [capacity calculation](capacity-lower-bound.md). This finding assumes the
current firmware image and legacy flash layout. It does not rule out a smaller
complete firmware or a redesigned representation of existing data.

On 2026-11-06, Roger Linn Design's public [engineering-files page](https://www.rogerlinndesign.com/support/support-ls-engineering-files)
listed mechanical parts, but no circuit-board schematic or chip-select map.
Its [sensor description](https://www.rogerlinndesign.com/support/how-linnstruments-sensor-works)
confirms that the Due-derived controller shares its electronics with the
scanning circuit. The [Arduino Due pinout](https://docs.arduino.cc/resources/pinouts/A000056-full-pinout.pdf)
therefore identifies processor signals, not which pads are free on this
particular LinnStrument board. These sources do not establish a safe wiring
plan for serial LNL 00574.

The manufacturer's [serial-number change list](https://www.rogerlinndesign.com/where-to-buy/buying-used)
places LNL 00574 after the sensor-connector change at LNL 00201 and before the
USB-jack change at LNL 00700. Replacement parts may alter an individual unit;
these serial milestones do not identify free memory-bus pins or prove the
installed board has never been replaced.

Possible internal hardware additions to investigate, not approved designs:

| Candidate | Manufacturer-reported capacity | Consequence |
| --- | --- | --- |
| One 23LC1024 SPI SRAM | 131,072 bytes, volatile | Adds workspace but loses its contents when power is removed. It still needs a separate crash-safe saved-song store. |
| One CY15B104Q SPI F-RAM | 524,288 bytes, nonvolatile | Exceeds the 379,521-byte restricted two-state lower bound, but that bound excludes most song fields, indexing and recovery. This does not prove one chip supports the complete format. |
| Two CY15B104Q chips | 1,048,576 bytes combined, nonvolatile | The illustrative two-copy 28-byte-event budget is 926,016 bytes before further metadata, so this is a candidate for analysis, not a demonstrated full-capacity solution. |
| One CY15B108QN-40SXI SPI F-RAM | 1,048,576 bytes, nonvolatile | The same nominal capacity as two 4-Mbit chips in one SOIC-8 package. The complete song format, wiring and timing remain unproven. |
| One CY15B116QN SPI F-RAM | 2,097,152 bytes, nonvolatile | More space for a complete format and transactions; the manufacturer's cited part uses a 24-ball FBGA package, making hand assembly and an adapter more demanding. |

The [Microchip 23LC1024](https://www.microchip.com/en-us/product/23LC1024)
is a 128 KiB SPI SRAM rated up to 20 MHz. The [Infineon CY15B104Q datasheet](https://www.infineon.com/assets/row/public/documents/10/49/infineon-cy15b104q-4-mbit-512-k-8-serial-spi-f-ram-datasheet-en.pdf)
describes 512 KiB nonvolatile F-RAM, SPI mode 0 or 3, a 2.0 to 3.6 V supply,
and up to 40 MHz at 2.7 to 3.6 V. [Arduino's Due specifications](https://docs.arduino.cc/hardware/due/)
identify the 84 MHz SAM3X8E and 96 KiB SRAM. These component facts do not
establish that a particular LinnStrument can accommodate or wire the parts.

The manufacturer's [CY15B108QN-40SXI product page](https://www.infineon.com/part/CY15B108QN-40SXI)
specifies 1 MiB, 1.8 to 3.6 V, up to 40 MHz SPI and an SOIC-8 package. The
[CY15B116QN datasheet](https://www.infineon.com/assets/row/public/documents/10/49/infineon-cy15b116qn-40bkxie-datasheet-en.pdf)
specifies 2 MiB and an FBGA package. Neither source establishes an available
LinnStrument pin, usable board space, or a safe connection. No hardware upgrade
has been chosen or performed.

An isolated CY15B108QN-40SXI command driver now exists and is exercised against
a simulated SPI device, as recorded in [plan 01 progress](../progress/01.md).
It does not provide physical bus wiring or establish that the complete song
format fits this device.

The firmware already uses SPI for the LEDs, sensor shift registers and ADC,
with chip-select definitions 10, 4 and 52. Sharing that bus could affect sensor
and display timing. The available physical pads, a safe separate chip select,
electrical levels on each connected signal, power budget, reset behavior,
mounting space and wiring are not established by this source inspection.
The setup calls marked `/*!!*/` protect update recovery and must not be changed.
Roger Linn Design describes the instrument as based on the [Arduino Due circuit](https://www.rogerlinndesign.com/support/support-linnstrument-source-code)
and documents [board-revision-dependent disassembly](https://www.rogerlinndesign.com/support/support-ls-repair-old).
The public [engineering-files page](https://www.rogerlinndesign.com/support/support-ls-engineering-files)
lists enclosure and playing-surface files; it does not establish a connector
or pinout for this proposed memory add-on.
An internal mod would require a schematic and board-revision review, a tested
bus-arbitration design, hardware work, firmware drivers, power-failure testing
and physical qualification. Do not infer that it is a simple plug-in upgrade.

The 28-byte figure is a planning representation, not a proven complete codec.
For one copy it budgets 430,080 event bytes, 32,256 custom-chord bytes and
672 basic pattern bytes, totaling 463,008. Two copies total 926,016 bytes,
leaving 122,560 bytes in 1 MiB before other fields and metadata. This is only
an arithmetic candidate; masks, journals, implementation code, lookup
indexes, backup/update compatibility and realistic timing still need accounting.
For comparison, a straightforward record containing three binary64 values,
a 16-bit target and four one-byte fields takes 30 serialized bytes. At that
size, 15,360 events plus 8,064 four-byte chords and 672 basic-grid bytes use
493,728 bytes per copy, or 987,456 for two, leaving 61,120 bytes in 1 MiB
before headers, all other song state, backups and metadata. This is arithmetic,
not proof that these fields describe the full upstream song or fit a chip.
The implemented event record adds a one-byte presence/version tag, making it
31 bytes. The same illustrative two-copy calculation is then 1,018,176 bytes,
leaving 30,400 bytes of 1 MiB before the other fields and metadata. This codec
only represents the current engine event record and does not settle the full
upstream song schema or any multi-song capacity.

## Two-chip transaction budget, illustrative

Two 1 MiB parts provide 2,097,152 addressable bytes. One possible allocation
for an independently recoverable live song and saved song is four equal
522,000-byte banks: two banks for the live snapshot and two for the saved
snapshot. After the existing 24-byte snapshot header, each bank has 521,976
payload bytes. Events and custom chords alone occupy 508,416 bytes, leaving
13,560 bytes per bank for all other song data. Four banks occupy 2,088,000
bytes, leaving 9,152 bytes outside them. A two-bank 160-byte manifest snapshot
uses 368 of those bytes, and a two-bank 220-byte global mask snapshot uses 488,
leaving 8,296 bytes for any other global metadata or allocation.

This arithmetic does not define the complete song payload, prove the remaining
13,560 bytes per bank is enough, provide additional saved slots, or establish
cross-snapshot ownership and crash recovery. Those are still required before a
layout can be selected. Two independently selected chips can share an SPI bus
in principle, but the available chip-select pins, reset behavior, bus timing,
electrical design and physical fit have not been established. Infineon's
[40 MHz part datasheet](https://www.infineon.com/assets/row/public/documents/10/49/infineon-cy15b108qn-cy15v108qn-8mb-excelon-lp-ferroelectric-ram-f-ram-serial-spi-1024k-8-40-mhz-industrial-datasheet-en.pdf?fileId=8ac78c8c7d0d8da4017d0ee7134b6ff4)
describes the SPI interface; it is not a LinnStrument wiring specification.

## Live F-RAM plus a larger saved-song flash, unselected alternative

Using two 1 MiB F-RAM chips for just one recoverable live song and one saved
song leaves no demonstrated space for additional full-capacity song slots or
a template. Another architecture to investigate is one 1 MiB F-RAM for the
two live banks plus a separate 16 MiB serial NOR device for saved slots.
Winbond's [W25Q128JVFIQ product family listing](https://www.winbond.com/export/sites/winbond/product-selection-guide/file/2025-Product-Selection-Guide-Winbond-Code-Storage-Flash-Memory.pdf)
lists a 128 Mbit, 2.7 to 3.6 V SPI part in an SOP-16 package. This is a
component example, not a selected board or a purchase recommendation.

For arithmetic only, 16 MiB divided into 32 banks of 524,288 bytes gives 16
independent two-bank slots, potentially 15 songs and one template. Each bank
would have 524,264 bytes after the current 24-byte snapshot header, leaving
15,848 bytes after events and custom chords. The live F-RAM could reserve two
522,000-byte banks, leaving 4,576 bytes for global metadata. Neither allocation
proves that all fields fit or accounts for the final complete format.

The current provisional pattern block is 605 bytes, the four-LFO configuration
block is 100 bytes, the virtual-bus configuration block is 344 bytes and the
mask block is 220 bytes. If all four were included
once in each live-bank payload alongside the current event and chord records,
the resulting total would be 509,685 bytes, leaving 12,291 bytes of the
illustrative 521,976-byte payload. Song parameters, metadata, versioning and
any required indexes are not included. This ledger is
an arithmetic checkpoint, not a complete format or proof of capacity.

Serial NOR cannot simply be substituted for the current byte-writable F-RAM
callbacks: its erase and program rules require a separate bounded driver and
transaction protocol, power-loss tests, wear accounting and nonblocking status
polling. In particular, `DsSnapshot` invalidates a candidate by writing `0x00`
and later publishes it by writing `0xa5` to the same byte. NOR programming
cannot restore the required zero bits to one without erasing the sector, so the
existing snapshot commit protocol is unsuitable for NOR as written. A NOR
format must instead start from erased `0xff`, publish by clearing bits, and
retain a previously committed bank until the new bank is verified.
Concurrent saves, source pinning, corrupt slot recovery, electrical
wiring and timing all remain unproven. The manufacturer's part information does
not establish spare pads, available chip selects or physical room in this
instrument. No hardware change has been made.

Winbond's [revision F datasheet](https://www.winbond.com/resource-files/w25q128jv%20revf%2003272018%20plus.pdf)
describes 4 KiB sectors, page programs of up to 256 bytes and status polling
during erase or program. Its 400 ms maximum for one sector erase would make
128 sequential sector erases take up to 51.2 seconds before program and
verification, using that revision's stated conditions. A real design needs
the exact selected part's current timing limits, a responsive background state
machine and a clear save-progress display; it cannot assume an instant save.

Adding the currently provisional MIDI harmonizer (13), core parameters (660),
internal source (16) and generator settings (8) blocks to the 509,685-byte
example gives 510,382 bytes and leaves 11,594 bytes in the 521,976-byte live
payload. This remains incomplete: it excludes at least the final song
container, any required event-manifest/index data, remaining native settings,
versioning and recovery metadata. These numbers do not establish a finished
schema or physical feasibility.

The provisional DST1 source adds a 24-byte header to those blocks, for a
510,406-byte stream and 11,570 bytes remaining within the illustrative live
payload. The stream is not the complete song schema, so this remains a lower
bound on necessary payload rather than a capacity guarantee.

The current desktop implementation's simultaneous two-bank allocation, if
all four stores are placed in FRAM without sharing, has the following minimum
sizes: event backing `2 * (476,160 + 24) = 952,368` bytes; custom chords
`2 * (32,256 + 24) = 64,560`; mapped manifest `2 * (160 + 24) = 368`; and
provisional full-song staging `2 * (510,414 + 24) = 1,020,876`. Total: 2,038,172
bytes before alignment, other stores, additional metadata or changes to the
incomplete song schema. Thus the 1,048,576-byte candidate cannot hold this
particular simultaneous layout: it falls short by 989,596 bytes. A 2,097,152-byte
FRAM would nominally leave 58,980 bytes, which is not yet a capacity guarantee.
A different design may place some stores in NOR or safely share space, but must
prove transaction isolation, performance and recovery before reducing this
allocation. This calculation is not a selected part or a wiring design.

A further candidate to investigate is 16-Mbit SPI MRAM in SOIC-8, rather than
FBGA F-RAM: [Avalanche's industrial data-sheet index](https://www.avalanche-technology.com/support/gen-2/industrial-data-sheets/)
lists 16-Mbit serial SPI parts in 8-pin SOIC and 2.70-3.60 V versions.
The [manufacturer's family page](https://www.avalanche-technology.com/resources/1mbit-16mbit-spi-p-sram-memory/)
links its datasheet. This is a candidate for package and capacity investigation,
not proof of a drop-in replacement for the existing FRAM driver. Exact ordering
variant availability, command/identity compatibility, write behavior, power
sequencing, PCB wiring and physical installation remain to be established.

The [AS3016101 family datasheet, revision G](https://www.avalanche-technology.com/wp-content/uploads/16Mb-Serial_SPI-Rev-G-07_30_2024.pdf)
describes a 16-Mbit SPI 3 V variant, a 24-bit address, four-byte identification,
read/write commands and 50 MHz operation. An experimental desktop-tested
`DsMram` driver targets the 3 V, 50 MHz identity; it requires a correctly
configured, exclusively owned physical SPI bus and does not select or wire a
part. The datasheet's status-register text says write enable may persist across
writes, while its general instruction text says it clears after each write.
The prototype sends write-enable before each write and write-disable afterward,
checks the status and verifies readback. Startup, brownout, exact orderable
variant, bus timing and hardware behavior are not qualified; the datasheet
also specifies power-up and chip-select requirements for a real board.

The provisional layout now also reserves a two-bank 128-byte root record,
which adds `2 * (128 + 24) = 304` bytes. Its current total is 2,038,476 bytes,
leaving 58,676 bytes of a 2,097,152-byte device before any other allocation.
The root record is only a tested identity/selection prototype: it does not yet
coordinate live edits, prevent reuse of referenced banks, or prove whole-song
atomicity. The earlier four-store figures remain useful as their subtotal.

Adding three sequence-pattern selections, the selected track and MIDI-clock
output to the provisional native block increases the DST3 stream to 510,418
bytes. Two staging banks now require 1,020,884 bytes, and the five-store
allocation including the root becomes 2,038,484 bytes, leaving 58,668 bytes of
2 MiB before other allocations. This does not establish the final schema.

The manufacturer's [engineering-files page](https://www.rogerlinndesign.com/support/support-ls-engineering-files)
lists mechanical parts (surface, panels, chassis and wood sides), rather than a
main-board electrical schematic. The public [firmware support page](https://www.rogerlinndesign.com/support/support-linnstrument-source-code)
confirms an Arduino Due-compatible processor but does not identify unused
physical pads or prove that a stock Due connector exists inside a LinnStrument.
A board-specific electrical source or direct inspection is still needed before
choosing chip-select pins or an installation method.

The locally installed Arduino SAM core maps the fourth SPI peripheral select,
channel 3, to PB23, exposed as pin 78 in its variant definition. The other
three channels are already assigned in this firmware to LEDs, sensors and the
ADC. Arduino's [Due pin mapping](https://docs.arduino.cc/retired/hacking/hardware/PinMappingSAM3X)
marks pin 78 unconnected on the stock Due. This mapping does not establish
whether PB23 is routed, unused or accessible on the custom LinnStrument board.
A usable select and electrical integration are still unresolved.

The user identified the instrument as LinnStrument 200 serial LNL00574.
Roger Linn Design's [hardware history](https://www.rogerlinndesign.com/where-to-buy/buying-used)
places that serial in 2016, after the sensor-connector change at LNL00201 and
before the USB-jack change at LNL00700. This describes its original production
range, not necessarily its current parts. It does not identify board revision,
available SPI pads, chip selects, power capacity or safe storage wiring.

The locally installed SAM 1.6.12 `SPI.cpp` implementation of byte transfer
busy-waits on transmit and receive readiness without calling `yield()`.
Its SHA-256 is
`88a03f742111f6f0c29ce0c3016f5a164a2a5d0221042031c5da5dca6417cabc`.
The sketch's direct SPI calls are in the LED and sensor paths. This narrows
the cooperative interleaving analysis, but it does not prove interrupt-level
exclusion, electrical safety or timing on a particular instrument.

A desktop integration run now passes the first-use, save and recovery path
through the experimental MRAM driver and a simulated SPI device. The observed
save in this fixture clocked 2,499,530 bytes in 78,952 frames. At the firmware's
configured 21 MHz SPI clock that is approximately 0.952 seconds of wire time
alone, without CPU execution, gaps between frames, sensor and LED activity, or
any physical device delays. This is a particular save with mostly empty event
slots, not a measured instrument save time or a worst-case workload.

For a 64-byte verified write, the driver acquires the bus across six frames,
clocking 142 bytes in total, including write enable, status, write, readback,
write disable and status. That is at least 54.1 microseconds at 21 MHz. A
64-byte read clocks 68 bytes, at least 25.9 microseconds. These are arithmetic
lower bounds, not measured interruptions: the physical SPI bridge and its
ownership rules do not yet exist, and the effect on sensing, LEDs and MIDI
scheduling requires hardware-specific analysis and measurement.

## USB controller DPRAM, investigated but not usable as ordinary SRAM

The SAM3X/A datasheet sections 39.2, 39.4.4 and 39.5.1.6 describe another
4,096-byte dual-port RAM inside the USB controller, separate from NFC SRAM.
It is exposed through endpoint or pipe FIFO windows whose addressing and bank
ownership are managed by the peripheral. Allocating or freeing an endpoint can
move another endpoint's memory window and lose data. The datasheet does not
establish that this FIFO is random-access SRAM or that it can be safely used as
stack or general workspace. It is therefore not counted toward the available
RAM or the capacity calculation.

The firmware's protected setup routes its USB and DIN options through board
control pins; source inspection alone does not establish that the MCU USB
controller is physically disconnected, uninitialized by the core or otherwise
free throughout boot, firmware update, sleep and all device modes. A dedicated
FIFO workload might be researched only after a complete core and board audit,
peripheral clock and reset analysis, and non-destructive hardware tests. Even a
successful FIFO use would not replace persistent song storage or prove timing.
Source: [Microchip SAM3X/A datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf).

Even assuming, solely for arithmetic, that all 4,096 USB DPRAM bytes could be
used independently for arbitrary song data as well as the NFC candidate, the
restricted saved-plus-live lower bound would still exceed the current baseline
and protected-layout capacity by 42,365 bytes. That hypothetical is optimistic:
the USB memory is FIFO-managed and may be in use. It is not evidence that
stock hardware can meet the full-capacity contract.

The [Everspin EM032LXQ family](https://www.everspin.com/products/series/em032lxq)
lists 32-Mbit (4 MiB) serial STT-MRAM parts, which could provide more room for
both the project journal and clock queue than the current 16-Mbit candidate.
The listed parts are 1.8 V, so this is not a direct electrical replacement on
the 3.3 V bus. The [manufacturer datasheet](https://www.everspin.com/file/158451/download)
needs a complete command, timing, endurance and power-failure comparison before
adapting the existing AS3016101 driver. Larger capacity alone does not establish
the queue's maximum requirement, a compatible board connection, availability,
or a qualified design.

A further check of Roger Linn Design's [engineering-files page](https://www.rogerlinndesign.com/support/support-ls-engineering-files)
found downloads for the playing surface, panels, wood sides and chassis, but it
does not list an electronic schematic or PCB routing files. Those mechanical
files do not establish an accessible SPI select or the wiring of LNL00574.

The LinnStrument firmware developer's [hardware presentation](https://www.slideshare.net/slideshow/from-arduino-to-linnstrument/76858346)
describes the LED, sensor and ADC sharing SPI and illustrates an LED refresh
at approximately 100 microsecond intervals. Its board photos are explicitly of
a preproduction prototype, so they cannot identify accessible select pads on
LNL00574. Together with the 54.1 microsecond theoretical minimum for the
experimental verified 64-byte write above, the presentation motivates a real
bus-contention and scan-timing measurement; it does not establish that such a
write is safe or that every refresh is blocked for its entire duration.


## 3.3 V 32-Mbit NETSOL candidate (2026-11-09)

The [NETSOL S3A3204x0M revision 1.5 datasheet](https://netsol.co.kr/wp-content/uploads/2025/08/S3A3204x0M_rev1.5.pdf) lists the 3.3 V S3A3204V0M family as 32 Mbit (4,194,304 bytes), with single SPI support, and lists the industrial 8-pin SOIC S3A3204V0M-AI1AT00. The [manufacturer product page](https://netsol.co.kr/serial-products/) lists the 3.3 V 32-Mbit family as mass production but its family package summary does not list SOIC. A [DigiKey listing](https://www.digikey.com/en/products/detail/netsol/S3A3204V0M-AI1AT/22528974) lists an abbreviated SOIC order code as active; confirm the exact full order code and availability with the supplier before any purchase. This is a candidate, not a board-approved part.

Compared with the provisional 2,038,484-byte five-store allocation above, this part would leave 2,155,820 bytes before alignment, the clock queue, further stores and metadata. This is simple capacity arithmetic, not proof of full-song, multi-slot or worst-case queue capacity. It does not provide executable code space or main SRAM.

The common single-SPI commands resemble the existing AS3016101 experiment: ID 0x9f, status 0x05, WREN 0x06, WRDI 0x04, 24-bit-address read 0x03 and write 0x02. The datasheet's ID fields imply d9 01 06 01 for the 3.3 V 32-Mbit configuration; this is an interpretation of its bit table and must be verified on the exact ordered device. Existing `dsMramProbe` deliberately accepts only e6 11 04 06 and `DS_MRAM_BYTES` is 2 MiB, so the present driver neither recognizes nor uses this part. Merely changing the ID and size is unsafe.

In particular CR3 bit 4 can enable wrapping reads as short as 16 bytes, while the existing driver assumes continuous reads up to 64 bytes. CR4 bits 1:0 select normal, SRAM-like, or persistent write-enable behavior, and the table does not establish a safe default. Configuration and status are nonvolatile; the datasheet also calls for nonvolatile register initialization after high-temperature reflow. A candidate driver must read and validate CR3 and CR4, status and identity before exposing the device, reject unsupported configurations without writing configuration registers implicitly, and prove repeated writes and reads across wrap, 64-byte and end-of-device boundaries. Its fake must simulate nondefault CR3/CR4, protection, transport errors and ambiguous partial writes. Commissioning policy and exact setup values require careful review against the selected part and datasheet, including what to do after reflow and interrupted configuration.

The datasheet specifies a 2 ms minimum from Vcc reaching its minimum to the first chip select for the 3.3 V variant and a pull-up on chip select. The physical board select, supply and timing, shared-SPI arbitration, sensor interruption, brownout behavior and recovery remain unverified. No chip was ordered, connected or tested. Neither this candidate nor its nominal capacity resolves the flash and stack limits or establishes a flashable product.

Using the same provisional 3,824-byte panel scratch reservation described in `../progress/13.md`, the arithmetic remainder is 2,151,996 bytes, or at most 268,999 eight-byte virtual-clock records with four bytes left. This hypothetical is not a queue design: it reserves all remaining bytes, excludes other allocations, and retains the separate-recovery-medium assumption in that earlier analysis. The pinned upstream scheduler bound documented there is 100 shared sleeps, but native producers and true scheduling throughput remain unbounded by this calculation.

NETSOL's [application note, revision 1.0](https://netsol.co.kr/wp-content/uploads/2024/12/S3Axx04x0M_Application_Note_rev1.0.pdf) provides a post-reflow register-initialization sequence: after power-up, it describes writing configuration registers, status, and augmented-area protection, then reading them back. It also states that the ordinary 0x03 read does not depend on the configurable read-latency bits. The note leaves some configuration values to the user and uses 256-byte wording in parts of its general sequence despite listing the 32-Mbit variant separately, so the exact procedure for the selected 32-Mbit order code needs a device-specific review. The scratch driver does not perform commissioning and must not be assumed to satisfy that requirement. Automatic startup must not silently clear a previously configured device's protection or overwrite unrelated data.

## Larger MCU substitution check (2026-11-09)

Microchip's broad [SAM4 family page](https://www.microchip.com/en-us/products/microcontrollers/32-bit-mcus/pic32-sam/sam-4) makes a family-level compatibility statement, but it is not evidence that a particular SAM4 part is a drop-in replacement for LinnStrument's SAM3X8E. The [SAM3X datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf), table 4-3, labels 144-lead SAM3X8E pin 1 as PB26 and pin 3 as PA10. The [SAM4E datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/DataSheets/Atmel-11157-32-bit-Cortex-M4-Microcontroller-SAM4E16-SAM4E8_Datasheet.pdf), table 4-4, labels 144-lead SAM4E pin 1 as PD0 and pin 3 as VDDOUT. Thus a same-footprint SAM4E16E is not a demonstrated pin-compatible swap; different signal and supply assignments rule out assuming it can be substituted as-is. This comparison alone does not establish the actual package, circuit routing, supply wiring, board revision, peripheral compatibility or recovery path in LNL00574. A replacement board or adapter and firmware port would require its own electrical design and validation. No MCU swap is proposed for installation, and none was performed.

## Multi-song capacity comparison (2026-11-12)

The experimental shared-spare NOR layout reserves 18 banks of 512,000 bytes
for 16 song slots, one template and one spare, plus 8,192 directory bytes.
That is 9,224,192 bytes. It cannot fit on the 4,194,304-byte NETSOL part as
currently encoded, even if nothing else uses that chip. Its 16 MiB NOR geometry
is an arithmetic fit only; it remains unbound to a verified circuit and its
atomic writer, recovery and migration are not complete.

A codec-independent comparison is less restrictive but still significant:
`python3 tools/dreamsequence-reference/capacity_bound.py --increment-bits 53
--copies 18` reports 3,415,681 bytes for 18 independently chosen states from
the restricted family, leaving at most 778,623 bytes of a 4 MiB device for all
other states, indexing, metadata and recovery. Eighteen independent states is
an intentionally stronger conditional assumption than the 16 saved songs plus
template plus transaction-spare layout: the spare need not always hold an
independent complete logical song. The bound is not a proof that 4 MiB is
insufficient for a different transaction design. The current 510,418-byte
serialized song representation, however, does not fit the shared-spare layout
there. A separate 16 MiB NOR plus MRAM design likewise needs two safe physical
selects, bus arbitration, power and timing evidence before it can be selected.
