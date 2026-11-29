# Current NETSOL product-path link diagnostic

The normal Arduino SAM 1.6.12 GCC 4.8.3 diagnostic failed in LTO with an
internal compiler error (`netsol-current-retained-diagnostic.log`). The same
source digest `ce37edc318a4b20cccedab8923491e08b700f9e37fddfaa0d4b0b5cc6a18c887`
was compiled using experimental GCC 14.2.1/C++17 with the product binding,
NETSOL selection, scanner, lifecycle and separately retained MIDI, clock-queue
and virtual-clock fixtures. The first layout overflowed the upper code region
by 5,088 bytes (`netsol-current-gcc14-diagnostic.log`). Its map showed free
space in the lower code region. Moving one 5,944-byte surface runtime function
into that lower region produced a split ELF accepted by the placement inspector
(`netsol-current-low-pack-diagnostic.log`, diagnostic linker
`netsol-current-low-pack-diagnostic.ld`).

The inspector reports 391,648 file-backed load bytes over the two currently
allowed 393,216-byte code regions, leaving 1,568 bytes before accounting for
page layout or additional code. The binary's 131,072-byte protected gap was
zero-filled and the raw images were deleted. Static RAM is 97,500 of 98,304
bytes, leaving 804 bytes before stack and interrupts. This is not safe stack
headroom. From the diagnostic map, the synthetic lifecycle state is 1,336 bytes,
the queue fixture is 800 bytes, and a separate MIDI fixture queue is 272 bytes;
those do not establish savings in a real owner. The composite product fixture
itself occupies 9,520 bytes, and the shared workspace arena occupies 16,432
bytes. Allocation lifetimes and the memory for a complete real binding have
not been proven. This fixture does not retain all final functionality, physical
SPI drivers or any safe updater path.

The inspector proves only that ELF load ranges fit its allowed ranges. It does
not authorize flashing, establish target behavior or qualify a changed toolchain.
The selected RAM and flash layout, stack depth, updater, original data, physical
buses, startup, timing and every feature still need qualification.

## Stack lower bound

The same linked fixture generated 1,264 GCC LTO `.su` entries. The retained
`dsSurfaceOrderedCommitFull` has a 2,736-byte static frame. Its disassembly
pushes nine registers (36 bytes) and subtracts 2,700 bytes from SP; this agrees
with the report. That frame alone exceeds the diagnostic's 804-byte remaining
ordinary RAM by 1,932 bytes, before its callers, callees, interrupt frames or
other stack users. It includes a 2,360-byte full-generation preparation snapshot;
its exact reentrancy and source-integrity guarantees cannot be discarded to save
memory. This is a concrete reason the linked fixture cannot safely execute the
full-generation path, rather than a whole-product worst-case stack bound.

One retained `USB_SendStringDescriptor` entry is classified by GCC as `dynamic`
with no bounded qualifier. The `.su` figure for that entry is not a bound on its
full dynamic stack use, and reachability and actual behavior must be analyzed
separately. The runner's optional `--max-frame` gate requires link-time stack
reports, reports the largest frame, rejects an unbounded dynamic entry, and
rejects an oversized frame. A successful gate alone would still not cover
nested calls, interrupts or paths omitted from the fixture. The target run
`netsol-current-stack-gate.log` produced the 2,736-byte frame and failed for
the unbounded dynamic entry; both raw images were deleted.

The harmony-sharing change in the current root implementation reuses the
prepared reset's original harmony as the exact pre/post-lookup snapshot. It
preserves that snapshot until the second check, instead of taking a duplicate.
The same diagnostic fixture and packing strategy, rebuilt after the change,
reports a 2,504-byte full-generation frame, down from 2,736 bytes, with the
same 97,500 static RAM bytes. The ELF is still a synthetic link-only image,
contains a destructive zero-filled gap in its raw representation, and is not
safe to flash; the raw images were deleted. The full frame still exceeds the
804-byte nominal RAM remainder before caller and interrupt stack. The retained
comparison is `atomic-harmony-share-target.log` and the new frame reports under
`build/atomic-harmony-share-target/objects/*.ltrans.su`.

The subsequent arranger-sharing change keeps the original arranger in the
prepared reset until the post-lookup integrity check, and validates its raw
entries before the callback. After that check, the same object is rebuilt for
commit. The corresponding `atomic-arranger-share-target.log` link-only build
reports a 2,368-byte full-generation frame, down 136 bytes from the preceding
harmony-only change and 368 bytes from the original. Static RAM remains 97,500
bytes, leaving 804 before stack in this fixture. The stack requirement still
exceeds the available remainder before callers, callees and interrupts; this
is not an installable image or a full-product measurement. Its raw binaries
were deleted.

The following change reuses the saved session's original song for the external
song conflict check. The owner already requires equality before the transaction,
and the snapshot verifies it again; the saved original remains unchanged during
the transaction. The corresponding `atomic-song-share-target.log` diagnostic
reports a 2,280-byte full-generation frame, 88 bytes below the arranger-sharing
revision and 456 below the initial 2,736-byte frame. Static RAM is unchanged at
97,500 bytes. The nominal remainder is still 804 bytes before stack; callers,
interrupts, a real hardware binding and omitted features are not accounted for.
The link-only raw binaries were deleted.

## Scratch reuse constraints

A desktop debug-type inspection of the current root test executable found a
1,920-byte `DsOrderedFullPrepare`, 376-byte `DsOwnerFreshWorkspace`,
1,448-byte `DsProductTransferWorkspace`, and a 16,424-byte `DsWorkspace`
inside a 16,432-byte ordinary mapping arena. These are host ABI sizes, not ARM
measurements. The initialization workspace alone is too small for the full
snapshot, and the current ordinary-mapping arena has only eight host bytes
outside the active DS member. The product transfer workspace is active under
file or serial ownership and cannot be overlaid without an explicit lifetime
and callback audit. Merely putting the snapshot in a larger union could trade
stack for more static RAM; it would not create RAM in the measured 804-byte
headroom fixture. The pressure timestamp array also remains observable through
expression reset while DS owns the surface, and ordinary sequencer events can
produce poly pressure without a one-to-one live physical touch. No sparse or
truncated replacement has yet been shown semantically equivalent.

## Recovery-code diagnostic

With the later recovery source retained, the original diagnostic placement
failed because initialized data overlapped the manually placed `.ds_low`
section (`netsol-fault-recovery-target.log`). A separate diagnostic linker
shifted that section to 0x000bd900. The same partial GCC 14 lifecycle/scanner
fixture then passed the placement inspector (`netsol-fault-recovery-repacked-target.log`):
391,872 file-backed bytes across the two permitted code regions, leaving
1,344 bytes in aggregate before further product code and page constraints.
It reports 97,500 ordinary static RAM bytes, leaving 804 bytes before stack;
`dsSurfaceOrderedCommitFull` still has a 2,280-byte static frame, excluding
callers, callees and interrupts. This remains an unsafe, partial, synthetic
ELF using an unqualified compiler and a custom placement. The binary's
protected gap contained zeroes and the script deleted the raw images. The
link does not establish a safe updater, device startup, real product ownership,
complete feature coverage or hardware performance.

## Generation snapshot reuse candidate

An isolated candidate overlays the generation transaction's exact snapshot
with the existing song-image workspace and serializes its use with owner, file,
touch and editor work. The old ARM ELF reports `sizeof(DsOrderedFullPrepare)`
as 1,904 bytes and `sizeof(DsSongSettingsImage)` as 2,004 bytes. Compiler
assertions are required for both size and alignment: a first compile failed
because the snapshot requires 8-byte alignment even though GDB's earlier
`alignof` query reported 4. The candidate requests `uint64_t` alignment and
must be recompiled and measured. The desktop prototype tests exercised a
successful full generation and a callback edit that is rejected, but those
runs do not establish target stack headroom or complete ownership safety.
The candidate lives only in the isolated worktree named in HANDOFF and is not
flashable firmware.

The aligned image-lease prototype compiled in the normal unbound Due control
at 259,004 loadable flash and 84,384 static RAM bytes, and its control binaries
were removed (`generation-image-lease-aligned-due.log`). The separate retained
GCC 14 product/lifecycle fixture passed the diagnostic range inspector at
392,480 file-backed bytes and 97,508 static RAM bytes
(`generation-image-lease-aligned-target.log`). Its output had only 32 bytes
remaining in the high code region; 736 bytes remain across both regions in
aggregate before page and omitted-feature costs. The raw zero-filled-gap image
was deleted.

The old full-generation snapshot frame was 2,280 bytes. The leased-snapshot
function `dsSurfaceOrderedCommitFullWithScratch` reports 32 bytes in the new
fixture, while the fallback local-snapshot path is intentionally excluded when
`DS_PRODUCT_BINDING_ENABLED` is set. This is a large reduction for that frame,
not a whole-call stack bound. The fixture leaves 796 bytes before stack and
interrupts. One relevant nested path includes reported frames of 144 bytes for
`dsSurfaceOrderedOwnerService`, 32 for the scratch function, 64 for
`dsBackgroundGeneratorCommitTransaction`, 440 for
`dsGeneratorEngineApplyTransaction`, and 240 for `dsSurfaceOrderedPrepareFull`:
920 bytes before further calls, callers or interrupts. GCC also reports an
unbounded dynamic USB-core frame. The partial diagnostic remains unsafe and is
not a full-product build or a hardware timing result.

## Dual-scratch comparison

The isolated dual-workspace variant passes 1,090 desktop tests and 3,372,359
checks (`generation-dual-scratch-noinline-full.log`). Its normal unbound Due
control compiled at 258,980 loadable flash and 84,388 static RAM bytes; the
control binaries were removed. Its first retained GCC 14 diagnostic overflowed
the upper code region by 40 bytes. Moving one 94-byte function into an unused
low-region diagnostic gap allowed the partial ELF to pass the placement
inspector (`generation-dual-scratch-repacked2-target.log`): 392,456 file-backed
flash bytes and 97,524 ordinary static RAM bytes, leaving 760 aggregate flash
bytes and 780 bytes before stack. The zero-filled-gap raw binary was deleted.

The generation path reports 152 bytes for ordered owner service, 40 for the
leased snapshot wrapper, 80 for background transaction, 200 for the apply
helper and 240 for ordered preparation: 712 bytes before their callees,
callers or interrupts. A scale-change path includes the same first four frames
and 272 bytes for `dsEnginePrepareScale`, totaling 744 before its callees and
interrupts. Neither fits with a credible safety margin in 780 bytes. The
experimental layout, compiler, workspace lifetimes and full product remain
unqualified; the candidate is not suitable for flashing.

## Unqualified NFC comparison

A separate `--nfc-notes` comparison initially overflowed the upper code region;
a diagnostic-only repack moved `dsMappedEventEditService` to an otherwise
unused low-region gap. The resulting GCC 14 ELF has 93,428 ordinary static RAM
bytes, leaving 4,876 before stack, plus a separate 4,096-byte NOLOAD segment at
0x20100000 (`generation-dual-scratch-nfc-repacked-target.log`). The usual
split inspector rejected the NFC segment as designed. A separate narrow ELF
range check found four nonoverlapping file-backed ranges within the two code
regions, totaling 392,688 bytes; the upper region has eight bytes unused
(`generation-dual-scratch-nfc-ranges.txt`). The raw zero-gap image was deleted.
The reported generation frames remain 712 and 744 bytes along the respective
paths before callees and interrupts. A full stack bound, real runtime behavior,
NFC clock/power/startup and reset semantics, physical access, toolchain and
updater remain unqualified. This partial link cannot be flashed and does not
establish that the additional memory is available in the instrument.

## Stock GCC LTO partition diagnostic

The GCC 4.8 documentation describes `-flto-partition=1to1` as a partitioning
mode that can work around some code-ordering issues, and `none` as disabling
partitioning and streaming. This does not establish the cause of our crash.
An unrelated GCC report also shows an LTO compiler crash while processing a
global-constructor function on an AVR toolchain, but it is not evidence that
the same bug affects this SAM build. The isolated prototype runner tests
`-flto-partition=1to1` at link time in session 77421; it changes neither the
normal build nor protected startup. Its script SHA-256 is
`3064ec3d098b1540d63d760b589931de3c8f9f1261171d74bf24829c8b6c4338`.
Sources: [GCC 4.8 optimization options](https://gcc.gnu.org/onlinedocs/gcc-4.8.5/gcc/Optimize-Options.html),
[separate GCC bug report](https://gcc.gnu.org/legacy-ml/gcc-bugs/2018-11/msg01663.html).

Both stock GCC 4.8 LTO partition comparisons, `1to1` and `none`, still crashed
in the global-initializer compilation (`generation-dual-scratch-stock-partition-target.log`
and `generation-dual-scratch-stock-no-partition-target.log`). Neither produced
a raw image or established the cause. The `none` runner SHA-256 was
`f151e0b119fe9319c4146df8b682904e48d4389deffb621ebf58da9eab955a0e`.

## Stock compiler without LTO

A separate GCC 4.8.3 comparison disabled LTO and used `arm-none-eabi-ar` in an
isolated runner. It passed the previous LTO crash but failed to link: the linker
reported the lower ROM region overflowed by 9,012 bytes, the upper by 6,352
bytes, and `.bss` ended at 0x200880b4, 180 bytes past ordinary SRAM before
any stack (`generation-dual-scratch-stock-no-lto-target.log`). The fixed
manual placements also overlap the larger lower `.text`; these numbers are
failed-link diagnostics, not an exact optimized product footprint. No raw
image was produced. The runner SHA-256 was
`98d57a20f18f939e0356f09e111eaafdef6c51b78d81b77ace1bf9a78d99bd5e`.

## NFC documentation and compiled-access emulation

Microchip's SAM3X/A datasheet, revision C (23 March 2015), table 7-1 lists
4 KiB of NFC SRAM for SAM3X8E; sections 7.2.1 and 25.16.4.1 say that NFC
SRAM can serve as general-purpose memory when the NAND flash controller is
not used. Section 25.16.4.2 warns that accesses during an NFC transfer can be
discarded or return undefined data. Section 25.7.2 says the SMC peripheral
clock must be enabled for the controller; it does not by itself establish
whether that clock is required for independent SRAM access. Source:
https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf

A source search over project .ino/.h/.cpp/.c files outside build and tests
found no SMC, NFC or NAND references other than the experimental NFC-note
link and initialization. This search does not audit the Arduino core, binary
libraries, bootloader, or actual instrument hardware.

On the existing dual-scratch NFC repacked diagnostic ELF, the compiled ARM
probe passed (`generation-dual-scratch-nfc-arm-emulation.log`). It verifies
the 4096-byte NOLOAD ELF segment, writes and reads patterns with three seeds,
clears the entire region, and calls the compiled initialization routine with
a nonzero pattern. In the emulator that routine writes the SMC clock-enable
bit and clears all 4096 bytes. Unicorn models the NFC address as ordinary RAM
and the peripheral register as ordinary emulated memory; this is instruction
and layout evidence, not proof of physical access, clock availability,
retention, reset, bus timing, or absence of conflicts. The existing diagnostic
ELF is partial and its raw image is unsafe; this result does not qualify it for
flashing.

A further text search of Arduino SAM 1.6.12 cores, variants, libraries and
system C/C++ source for NFC, NAND and SMC initialization identifiers found no
matches. This is not a binary or complete semantic audit. In the sketch,
`dsInitializeNfcNoteCounters()` is called in `setup()` after the early FWUP
return and before `initializeSequencer()` and `reset()`. The early return means
normal initialization is intentionally skipped in FWUP; whether all FWUP and
pre-initialization paths avoid the table still requires a call-graph and
interrupt audit. A helper-level emulator test is not a startup proof.

## FWUP startup path audit

The guarded sketch startup selects the firmware-update branch before the
experimental initialization. In that branch `setup()` sets serial and USB
routing, paints the recovery display and returns; `setupDone` remains false.
The ordinary `loop()` firmware-mode branch refreshes LEDs. Cooperative
`performContinuousTasks()` and the integration runner return while setup is
incomplete. The product service also returns while its zero-initialized binding
is null; the current sketch contains no board-level product-begin call. The
Arduino core main loop additionally invokes `serialEventRun`, and interrupts
remain enabled, so this is not an exhaustive interrupt/binary call-graph proof.
The current sketch and project libraries contain no `attachInterrupt`, custom
SysTick hook, or serialEvent definition in the searched C/C++/INO sources.
The core SysTick handler invokes the default weak hook and updates the tick;
the actual linked diagnostic contains UART, USB and PIO handlers that require
separate assessment. Future real board binding must preserve FWUP isolation.

A new host regression models pressing Global Settings at boot, fills all note
counters with a sentinel, runs setup and eight firmware-mode iterations, and
checks the recovery mode, incomplete setup and all 4096 bytes. It cannot see
reads that do not change those bytes, interrupts, or real peripheral behavior.

## Combined lifecycle and scratch comparison

The current isolated ordered/dual-scratch source was compiled in a new GCC 14
link-only fixture with NETSOL, scanner, MIDI, virtual-clock and queue probes,
synthetic ordered lifecycle, NFC note memory, and the same diagnostic linker
used by the prior NFC comparison. The link failed because the high code region
exceeded its fixed limit by 5,648 bytes
(`ordered-dual-combined-target-diag.log`). The failed map has 93,508 ordinary
static bytes and a 4,096-byte NOLOAD NFC section. Four visible gaps in the
low region total 1,970 bytes before alignment; this is not a proof of minimum
size or of possible placements. No raw binary remains.

The four generated bound-probe source files match the previous NFC diagnostic
byte for byte. The firmware sources differ: they include the current ordered
lifecycle integration and other candidate changes. A mechanical comparison of
`.ds_text` input sections totals 130,966 bytes before and 136,606 now, a
5,640-byte increase excluding linker fill. Large sections newly named in the
latter include ordered-owner attach, close, virtual pulse attach, and ordered
checkpoint begin. LTO may inline, clone or rename functions between builds,
so these section differences do not isolate the cost of any individual
feature. The target still excludes the desktop-only product-owned ordered
lifecycle, uses an unqualified compiler and unsafe raw layout, and does not
establish a flashable image, full stack bound, or physical memory behavior.

The same-source GCC 14 `-Oz` comparison also failed by 5,648 bytes
(`ordered-dual-oz-target-diag.log`), with the same reported section sizes and
93,508 ordinary static bytes as the `-Os` comparison. Both fixture digests
and diagnostic linker digests match. The compiler invocations explicitly put
`-Oz` in the C, C++ and link extra flags after the platform's `-Os`; the two
sketch object files are not byte-identical. These failed links do not establish
byte-for-byte identity of the output code or a target timing result. No raw
binary was produced. GCC 14 notes that `-Oz` may execute more instructions to
save bytes: https://gcc.gnu.org/onlinedocs/gcc-14.2.0/gcc/Optimize-Options.html .

A separate diagnostic marks `dsWorkspaceOutsideArena` noinline to share its
existing bounds check. The retained link still fails: high-region overflow is
5,632 bytes versus 5,648, and the failed map's ordinary `.text` is 80 bytes
smaller, for 96 mapped bytes saved across those sections. Ordinary static RAM
is unchanged at 93,508 bytes. The map is from a failed, incomplete link; no
raw binary was produced. This is a small code-size change, not evidence that
it is worthwhile under target timing or stack constraints. Its desktop and
unbound control checks are recorded separately in HANDOFF.

A same-source GCC 14 `-finline-limit=80` comparison reduced the failed high
region overflow from 5,648 to 5,616 bytes but increased ordinary `.text` by
64 bytes, a net 32-byte increase across those two mapped sections; failed-map
ordinary static RAM decreased by 8 bytes to 93,500. It did not produce a raw
binary (`ordered-inline80-target.log`). This is a diagnostic only and no
stack or timing qualification follows from the map.

The SAM 1.6.12 core's `USB_SendStringDescriptor` uses a variable-length local
array sized directly from `USBSetup.wLength`, a 16-bit USB request field.
The linked target stack report marks this function dynamic and unbounded; the
core dispatch passes the host-supplied field to it for product and manufacturer
string descriptors. Arduino's main attaches USB when compiled with USBCON;
the exact physical reachability through the LinnStrument board and build
configuration needs proof. A hostile or unusual host request can request far
more than the remaining stack if that endpoint is reachable, so the apparent
4,796-byte RAM remainder cannot be treated as a whole-system stack bound. The
core's use of an 8-bit loop index also deserves separate boundary tests. Do not
change the installed shared Arduino core in place; any fix needs a reproducible
vendored or patched build, USB descriptor compatibility tests, and target
qualification. Core source: `/home/kirill/.arduino15/packages/arduino/hardware/sam/1.6.12/cores/arduino/USB/USBCore.cpp`.

An isolated host prototype extracted `USB_SendStringDescriptor` from the
installed SAM 1.6.12 core (whole source SHA-256
`be8403b0abbcb369a9b140e0421b9c8d04cf52b56dd77f376ff66bf8e2abf945`). A
candidate uses a fixed 254-byte buffer, caps the encoded ASCII string at 126
characters so its one-byte USB descriptor length remains valid, and sends at
most the requested number of bytes. Under host ASan/UBSan it matched the
original byte-for-byte for every request length 0..254 and source length
0..126, then passed long request and long input boundary checks: 32,409 checks
in total. Harness: `build/usb-descriptor-probe/probe.cpp`. This compares the
pure handler with a fake control-transfer function; it does not validate USB
enumeration, interrupts, physical reachability, target code, compiler stack,
license packaging or update behavior. It is not integrated into any build;
the shared installed Arduino core was not changed.

A verbose retained-target diagnostic with `build.core.path` set to the copied
patched core confirms that Arduino CLI compiled that core's actual
`USB/USBCore.cpp` and defined `USBCON` (`ordered-usb-core-target.log`). The GCC
14 LTO stack report lists `USB_SendStringDescriptor` as 272 bytes static,
compared with 24 bytes plus dynamic allocation in the prior unpatched report.
This is one function frame, not a full USB interrupt or system stack bound.
The diagnostic link still failed by 5,648 bytes in the high region; no raw
binary was produced. The board's physical native-USB reachability, actual USB
host enumeration, full compiled call chain, timing, reproducible pinned core
packaging and safe update process remain unverified. The core patch is only in
`build/usb-core-probe/core` and is not integrated into the production build.

## Lean product-owned ordered comparison

A separate GCC 14 diagnostic enables the product-owned ordered lifecycle and
scanner capture but omits the separate synthetic clock, MIDI, virtual-clock
and lifecycle probe fixtures. It retains the synthetic product bus and is
not a physical binding. The split ELF linked (`ordered-lean-target-diag.log`),
with 94,472 ordinary static RAM bytes, 3,832 bytes before stack, and 4,096
bytes in the separate unqualified NFC SRAM segment. A narrow ELF program-header
check confirmed file-backed ranges inside the two allowed flash regions and a
single 4,096-byte NOLOAD NFC segment (`ordered-lean-target-ranges.txt`); the
file-backed segments total 382,052 bytes. This check does not validate the
contents of the gap, updater behavior, startup or a complete product. The raw
image contained zeros in the protected gap and was deleted.

Reported generation frames include 160 bytes for ordered owner service,
48 for the borrowed snapshot wrapper, 200 for the scratch apply helper and
240 for ordered preparation, excluding intervening frames, callers, callees
and interrupts. The unpatched USB descriptor handler is again classified as
dynamic, and NFC startup and physical access remain unqualified. The 3,832
bytes are therefore not a verified safe stack margin. The smaller fixture
also omits independent probe-retained paths and physical drivers; it is not
proof of full feature coverage, final product size or safe operation.

The lean product-owned ordered diagnostic with the copied bounded-USB core
also linked (`ordered-lean-usb-target-diag.log`). Its verbose command compiled
that copied `USBCore.cpp` with USBCON enabled. A narrow ELF header check
reports 382,044 file-backed bytes in the split code regions, 94,472 ordinary
static RAM bytes, and a separate 4,096-byte NOLOAD NFC segment
(`ordered-lean-usb-target-ranges.txt`). The raw binary was zero-filled in the
protected gap and removed. LTO reports 1,130 entries, all marked static, with
272 bytes for `USB_SendStringDescriptor` and the largest reported individual
frame 456 bytes. These are reports for the retained C/C++ LTO compilation;
prebuilt libraries, assembly, call chains, indirect calls, interrupt nesting,
physical drivers and omitted paths are not bounded by the largest frame.
This does not qualify the copied core, experimental compiler or linker, NFC
startup, product completeness, updater or hardware, and must not be flashed.
