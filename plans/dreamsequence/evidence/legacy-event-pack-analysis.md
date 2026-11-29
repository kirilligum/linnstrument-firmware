# Experimental legacy event packing and flash-region calculation

The current `StepEvent` stores six bytes for 42 used bits: note 7, duration 10, velocity 7, pitch offset 8, timbre 7 and row 3. Source search finds the low six bits of `data[5]` only in the setter's preservation mask; they are not read by the current `StepEvent` getters. This is a current-source observation, not a guarantee about every historical or third-party firmware or arbitrary stored bytes. Exact raw preservation requires rejecting nonzero low bits or storing them elsewhere. The serial backup and restore protocol currently exposes raw project and configuration structures, so any future format must reconstruct those bytes exactly or explicitly refuse a conversion; it cannot silently erase them.

The previously measured ARM layout has 1,024 events per project, a 6,214-byte `SequencerProject`, a 6,216-byte aligned slot and an 11,720-byte `Configuration`. Packing 1,024 events at 42 bits instead of 48 would save 768 bytes in each of 17 project slots and in each of two configuration copies. With the current 4-byte project base, 44-byte marker/index block and 4-byte settings marker, the current upper bound is `4 + 44 + 17*6216 + 4 + 2*11720 = 129164` bytes. An illustrative compact representation with all other bytes unchanged and 4-byte project alignment would use `4 + 44 + 17*5448 + 4 + 2*10952 = 114572` bytes. Seven 16 KiB lock regions are 114,688 bytes, leaving 116 bytes for any additional metadata and alignment. This is an extremely tight arithmetic result, not an implemented, safe flash layout. It assumes the measured ARM layouts, 4-byte unsigned long, no extra per-record bytes and no changes to the ordinary data contracts.

A one-region gain could supply 16 KiB of code space in a split firmware layout, but it would require a versioned format, bounded integrity metadata, explicit handling of every noncanonical legacy byte, checked historical settings imports and exports, a two-phase migration with recovery at every power-loss boundary, a rollback/old-firmware recovery design, and updater support that preserves calibration and projects. During migration, new code must never overwrite the only valid old copy, including the spare slot and two configuration copies. Existing flash erases occur by pages and lock regions, and the raw split binary has a destructive protected gap. Additional staging on independently verified nonvolatile storage or another proven transaction design is necessary. The external memory bus and electrical installation remain unverified. This calculation does not establish that 116 bytes are enough for the required integrity data, or that a complete port fits in the resulting flash and stack budgets.

An isolated codec prototype is in `build/legacy-event-pack-wip/linnstrument-firmware`. It packs 42 bits per event in a bounded one-event-at-a-time service, with a complete preflight that rejects nonzero unused bits before writing output; decoding reconstructs byte-identical canonical events. It rejects overlapping input/output and nonzero final padding. This is not connected to flash, the updater, a migration flow, the normal sequencer or product firmware. The first focused tests are session 23991 (`legacy-event-pack-focused.log`). No physical data was accessed or changed.

A fixed 42-bit encoding cannot losslessly represent all possible 48-bit event byte strings. The prototype therefore accepts only events whose six unused bits are zero and reconstructs their original bytes. A complete migration cannot reject a legitimate user project silently: it must define and test a recovery or alternate representation for every noncanonical legacy event, or demonstrate that those byte patterns are impossible for every supported source. The prototype preflight covers one contiguous event array per invocation; proving the whole project is clean before any old flash is overwritten requires an owner that scans every pattern and both configuration copies first.

Each sequencer pattern contains 128 events. Its packed event block is exactly 672 bytes, and 128 * 42 is byte-aligned. Therefore eight independently packed pattern blocks can occupy the same 5,376-byte sequence as packing all 1,024 events continuously, without requiring a 5,376-byte working buffer. The separate pattern-by-pattern equivalence test is prepared in `build/legacy-event-pack-stream-wip/linnstrument-firmware`; it has not yet run. A 672-byte buffer still needs an ownership and measured stack/RAM budget, and incremental persistent I/O and whole-project preflight are not implemented.

## Link-only reclaimed-region experiment

The synthetic hybrid fixture in `build/legacy-reclaim-retain-shadow` retains the experimental NETSOL product path and the legacy codec through a deliberately non-runnable pointer fixture. Its diagnostic linker assumes the existing protected region has already been reduced from eight to seven 16 KiB lock regions and begins high code at `0xDC000`. It also repacks two functions previously fixed in low flash into the high region. The link succeeded, with GNU `size` reporting 396,972 text plus 3,248 initialized data = 400,220 loadable bytes, leaving 9,380 of the hypothetical 409,600 bytes. Static RAM is 93,176 bytes (3,248 data plus 89,928 bss), leaving 5,128 before stack. The link contains partial product paths, experimental GCC 14/C++17 and diagnostic overlays; it does not retain a complete migration or every final feature, and the codec fixture does not allocate the 672-byte pattern buffer. The result is not a minimum footprint or a usable firmware image.

The existing `inspect-split` correctly rejected the ELF because it allows only the existing protected layout and the new image exceeds its permitted load size (`legacy-reclaim-retained-target.log`). The raw binary covers and would overwrite the existing storage region; the runner deleted it. The ELF is link-only and must never be flashed or run. There is no completed migration, rollback, backup procedure, physical storage binding or on-device qualification. The link demonstrates only that this hypothetical split has room for this partial fixture before those additions and subject to further stack work.

A lossless extension is being tested separately in `build/legacy-event-lossless-wip/linnstrument-firmware`. It packs the six remaining bits into an explicitly paired residual stream: 96 bytes per 128-event pattern or 768 bytes per full project. That is 14,592 bytes for the 17 legacy project slots and two configuration copies, excluding headers, integrity data and any transactional duplicate. Two complete residual copies would be 29,184 bytes before overhead. The paired streams can reconstruct every original 48-bit event byte sequence, but atomic publication, missing or corrupt sidecar behavior, installation and rollback remain unimplemented. Both internal flash and the extra nonvolatile store would be required for this particular layout; this arithmetic does not select its physical partition. Focused session 90143 is running (`legacy-event-lossless-focused.log`).

The subsequent hypothetical-region fixture retains both lossless encoder and decoder through a volatile-selected entry (`legacy-lossless-both-retained-target.log`). It links at 400,596 loadable bytes of the hypothetical 409,600 and 93,192 static RAM bytes, leaving 9,004 flash bytes and 5,112 RAM bytes before stack. Relative to the strict-codec fixture it adds 376 loadable bytes and 16 static RAM bytes. The fixture does not allocate the 672-byte main pattern buffer or the 96-byte sidecar buffer; if both were separate static allocations, the arithmetic remainder before stack would be 4,344 bytes, but actual ownership and alignment are not established. The migration, journaling, verification and full port are not linked. The current inspector rejected the ELF because the region is currently protected, and the raw binary was deleted. This is a hypothetical link, not a usable image or a measured runtime stack.

## Migration requirements to investigate next

The compact layout cannot be installed by writing the new split image over the old instrument. A candidate design must first preserve the entire original 131,072-byte protected region, including both configuration copies, the project map, spare project slot and unknown padding, on independently verified nonvolatile storage. It must retain a separately validated way to restore those exact bytes. For every slot and configuration copy, its 42-bit event data and six-bit residual must be staged, verified by decoding against the original bytes, and associated with the right generation before any authoritative source is discarded. Recovery after interruption must identify whether old or compact storage is authoritative without inferring that a partially written marker represents a completed operation.

This is not solved merely by writing a journal: a recovery program must be reachable if power fails during flash rewriting, and the current updater, raw binary gap, bootloader behavior, physical memory startup and old-firmware rollback must all agree on which regions can be erased and restored. Settings and calibration exports, historic serial restores, project index/spare invariants, read/write failures and missing or wrong storage chips must be covered. The design must prove fail-closed behavior at every write, erase, verify, publish and firmware-update boundary, including recovery under repeated faults, before treating the reclaimed region as available. These are requirements, not completed steps or permission to rewrite the instrument.

The lossless WIP now asserts the event count, six-byte event layout, contiguous 768-byte pattern-event prefix, and the measured 6,214-byte project, 5,504-byte project offset and 11,720-byte configuration on ARM. Its focused desktop tests passed seven tests and 4,211 checks, and the normal Arduino Due control compiled with those assertions (`legacy-event-layout-focused.log`, `legacy-event-layout-control-due.log`). That build still omits the new mode and linker can remove the codec. It confirms those specific compile-time layouts for the selected toolchain; it does not prove historical data or migration safety.

The isolated backup experiment reserves two `DsSnapshot` banks of 131,072 + 24 bytes each, a total of 262,192 bytes. Purely as a capacity upper-bound illustration, subtracting that reservation and two complete 14,592-byte residual sets from the earlier hypothetical 2,151,996-byte remainder yields 1,860,620 bytes before all other allocations, metadata, alignment, persistence policies and future schema changes. This does not prove that the stores can share a chip or that the queue, recovery and song partition fit; the existing analysis assumed a separate recovery medium in places and that assumption must be reconciled with any real partition map.

The hypothetical seven-region ARM fixture also retained the read-only backup task alongside the lossless codec and partial product (`legacy-backup-retained-target.log`). GNU `size` reports 398,004 text and 3,248 initialized data, or 401,252 loadable bytes, leaving 8,348 of the hypothetical 409,600 code bytes. Static RAM is 93,304 bytes (3,248 data plus 90,056 bss), leaving 5,000 bytes before stack. The fixture's task is static, but it does not allocate its `DsSnapshot`, the 672-byte main and 96-byte residual buffers, or the physical bus. Relative to the preceding hypothetical both-direction codec fixture this adds 656 loadable and 112 static bytes; link-time optimization may change code placement and these are partial fixtures. The current inspector rejected the ELF under the real protected layout, and its raw binary was deleted. This is not runnable or flashable and does not prove recovery, full integration, or stack margin.

A source audit shows that the freeze needed by the backup cannot be equated with simply blocking touches. Ordinary settings saves write a configuration and marker, project saves write a spare slot and switch an index marker, serial restore writes settings directly, and project restore has its own flash writes. The protected setup block also contains a first-time marker write and must not be altered. The shared `DueFlashStorage::write` methods are a useful central observation point for ordinary firmware writes, but a lock there alone does not prove quiescence: an operation can be in flight across multiple writes, and `writeAdaptivelyToFlash` can service other work between chunks. An owner must account for the entire logical transaction, serial/updater paths, startup and reentrant execution before asserting the source is frozen. The current backup API's boolean is only a contract and must not be wired as an unconditional `true`.

## Recovery execution boundary

The current raw legacy region starts at 0xC0000 and spans 131,072 bytes through 0xE0000. The seven-region link experiment places executable code beginning at 0xDC000, so a blind restore of that entire legacy region while that experiment is executing would overwrite 0xDC000 through 0xDFFFF, including its own code. The current split inspector accepts code only below 0xC0000 or at/above 0xE0000 and rejects the hypothetical seven-region ELF. Therefore the simulated snapshot recovery work must not be connected to a raw write on the reclaimed layout. A complete design needs a separately qualified recovery execution image or other nonoverlapping execution mechanism, plus a precise updater and power-loss protocol; the existence of FWUP or a backup alone does not prove that path. This is an address overlap calculation from the current diagnostic layouts, not evidence of actual board wiring or a working recovery image.

The read-only `inspect-recovery` diagnostic now requires the full 61-entry
SAM3X8E vector table and checks each nonzero exception handler points to
file-backed executable first-bank code. This catches unsafe static vectors,
but allows zero entries, does not analyze handler instructions or indirect
calls, and cannot detect runtime VTOR changes. Passing it does not prove a
working rescue, a safe erase operation, or that interrupts are configured
safely. The accepted control ELF is ordinary firmware, not a rescue image.

The [SAM3X/A datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf),
sections 7.2.4 and 49.1, identifies additional constraints. Its revision A
errata list SAM3X8E chip ID `0x285E0A60`: with GPNVM2 set, the boot alias
does not present the whole second bank as might otherwise be assumed; flash
programming requires six wait states; and the documented unique-ID read
sequence must execute from SRAM with its stated workaround. The actual
instrument chip revision has not been identified. Treat these constraints as
design requirements for compatible recovery and identity implementations,
not proof of this instrument's revision or of a safe programming sequence.

## Board information relevant to serial LNL 00574

Roger Linn Design's [replacement-parts instructions](https://www.rogerlinndesign.com/support/support-ls-repair-old) explicitly distinguish the LinnStrument 200 USB-jack repair procedure at serial LNL00700 and above. The supplied LNL00574 is below that threshold. This establishes a published distinction for the USB-jack repair procedure only; it does not identify the exact board schematic, spare pins, memory devices, chip revision or a safe storage modification for this unit. The [source-code page](https://www.rogerlinndesign.com/support/support-linnstrument-source-code) describes the instrument as based on the Arduino Due circuit. Neither source proves the experimental MRAM or NOR buses are physically available or installed. The explicit stock-hardware gate and the user's flashable-firmware goal remain unsatisfied.

## Template allocation in the experimental slot store

The current isolated candidate's Winbond NOR geometry is 16,777,216 bytes,
partitioned as sixteen 1,048,576-byte song slots (`DS_NOR_SONG_SLOT_COUNT` and
`DS_NOR_SONG_SLOT_BYTES` in `ls_ds_store.h`). Thus those fixed partitions cover
the entire hypothetical NOR capacity. A full-song template cannot be added as
an extra same-size partition in that layout without changing the geometry,
using other proven storage, or reducing the existing slot count. This is not a
proof that another lossless transactional layout cannot work, nor evidence that
a NOR device is fitted or can be wired to this instrument. Do not silently use
a user's slot as the template or claim the template requirement is implemented.

For the existing fixed `DS_SONG_SOURCE_BYTES = 510,418` plus the 24-byte
NOR header, the current writer requires 4,096-byte aligned banks. Rounding one
bank up gives 512,000 bytes; even repacking all 16 slots to two such banks
recovers only 393,216 bytes. Seventeen two-bank records at that size would need
17,408,000 bytes, exceeding the 16,777,216-byte hypothetical device by
630,784 bytes. This arithmetic assumes independent two-bank full-size records
using the current codec. A different validated journal, shared copy-on-write or
smaller lossless encoding could change the result; the calculation does not
establish a lower bound for every design.

A shared-spare layout is a possible alternative to independent A/B banks for
each record. For example, sixteen songs plus one template and one shared spare
would occupy 18 banks of 512,000 bytes, or 9,216,000 bytes, leaving 7,561,216
bytes in the hypothetical 16 MiB device before directory, erase alignment,
migration, checkpoints, bad-block policy or other allocations. This is only
capacity arithmetic. A real implementation would require serialized writers,
a durable independently recoverable directory, a verified new bank before
publication, old-bank retention until publication is unambiguous, recovery of
orphaned banks, safe deletion, and migration that preserves all existing
slots across each power-loss boundary. Existing per-slot A/B code does not
implement that protocol. The approach does not address the stock-hardware gate
or prove that this instrument contains or can use the hypothetical device.

## Larger controller package comparison (2026-11-12)

Microchip's [SAM3X/A datasheet, table 4-3](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf)
lists pin 3 of the 144-lead LQFP SAM3X8E as PA10, while its
[SAM4E datasheet, table 4-4](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11157-32-bit-Cortex-M4-Microcontroller-SAM4E16-SAM4E8_Datasheet.pdf)
lists pin 3 of the 144-lead LQFP SAM4E16E as VDDOUT. The same package pin
numbers therefore do not have the same function, and replacing the former
with the latter as a drop-in part is not supported by these tables. This
comparison does not establish the package fitted to LNL 00574, the board's
connections, other pins, electrical safety, peripheral compatibility or a
practical adapter.

The SAM4E16E configuration table in that datasheet specifies 1,024 KiB flash
and 128 KiB SRAM, not 2 MiB flash. These larger memories could be relevant to
a redesigned controller, but the current firmware targets the SAM3X Arduino
core and has not been ported, linked, updated, timed or tested on SAM4E. The
SAM4E's SRAM and flash figures also do not remove the separate full-song
persistent-storage requirement. This comparison is research only and does not
recommend modifying the instrument.
