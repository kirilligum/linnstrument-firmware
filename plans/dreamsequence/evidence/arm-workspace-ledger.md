# Diagnostic ARM workspace ledger

This is a link-only Cortex-M3 fixture, not a firmware image to install. The
values below come from `sizeof` probes compiled with the Arduino SAM toolchain
and executed in ARM emulation. The fixture retains synthetic product owners;
it does not prove production reachability, timing, stack or physical wiring.

| Object | Bytes |
| --- | ---: |
| Composite product | 9,488 |
| Integration inside product | 6,336 |
| Mode inside integration | 920 |
| File checkpoint task | 444 |
| File delete task | 344 |
| File load task | 248 |
| Existing file/serial transfer union | 1,184 |
| Startup plus blank initialization | 304 |
| Existing owner load/save task union | 876 |
| Existing owner image/recovery union | 2,004 |
| Dreamsequence workspace | 15,936 |
| Ordinary mapping arena | 16,432 |

The same toolchain measures the experimental ordered-runtime building blocks:

| Object | Bytes |
| --- | ---: |
| System beat anchor | 40 |
| Quarter-resume source | 32 |
| Timeline broker | 64 |
| Timed clock | 80 |
| Touch replay | 48 |
| Touch queue metadata | 32 |
| Timeline runtime adapter | 12 |
| Clock-run state | 20 |
| One pulse interval slot | 40 |
| One timeline source descriptor | 20 |
| One touch event slot | 16 |
| Ordered pause state | 12 |
| Ordered resume controller | 28 |
| Virtual deadline source | 80 |
| Virtual clock bus | 64 |
| Clock CC sink | 24 |
| Virtual clock queue metadata | 40 |

One of each of the first ten objects, through the source descriptor, totals 388
bytes before alignment. A clock, touch and resume source
need at least three descriptors, increasing that subtotal to 428 bytes. Two
touch slots and the 28-byte start controller raise it to 488 bytes, leaving at
most 8 of the 496 nominal workspace bytes for all other dependencies before
alignment. Two slots are an illustration, not a proven burst capacity. The
ordered pause state is already included in touch replay and must not be counted
again. The quarter-resume ownership pin fits in existing structure padding on
this ARM toolchain, so that source remains 32 bytes.

Adding one virtual-clock deadline, bus, CC sink, queue metadata and fourth
source descriptor increases that illustrative subtotal to 716 bytes before
alignment, queue backing storage, additional deadlines, MIDI input and other
owner state. Some diagnostic fixture objects are already allocated elsewhere;
these subtotals describe possible object composition and must not be added to
the fixture's static-RAM total without first accounting for those allocations.

For a separate storage arithmetic check, the provisional 2,097,152-byte MRAM
layout assigns 2,038,484 bytes to its persistent regions and 3,824 bytes to
panel scratch, leaving 54,844 bytes after those declared ranges. The current
layout and scratch contracts reserve the whole device or tail, however, so
that remainder is not currently available for note counters or a timer queue.
Reserving 4,096 bytes for counters would leave 50,748 bytes for every other
future reservation, before alignment or metadata.
Using any of it requires an explicit revised partition, nonoverlap and recovery
tests, and confirmed physical capacity. The arithmetic does not qualify an
MRAM-backed cache or its latency.

The Dreamsequence workspace currently fits inside the existing ordinary arena
with 496 bytes of nominal space before alignment and further additions. This
does not mean that an arbitrary live object can safely occupy that space: its
lifetime, initialization, alignment and references must be proven. Combining
the three file tasks would replace 1,036 bytes with at least 444 bytes, a
theoretical maximum saving of 592 bytes before control and alignment overhead.
The current file installer explicitly requires nonoverlapping objects and keeps
their pointers, so such a union requires a lifecycle redesign and is not an
implemented saving. Startup and blank initialization are also live together.

The diagnostic also contains the 4,096-byte ordinary note-on counter table
`lastValueMidiNotesOn`. Dreamsequence uses its own note tracking, and the mode
entry cleanup scans all 4,096 counters, admitting any outstanding note-offs
until each count reaches zero before taking over the surface. The separate
sequencer cleanup accesses the same counters first. This is only a further
audit candidate: ordinary note-on/off paths, the sequencer,
arpeggiator, settings previews, resets and cleanup all access it. Borrowing it
would require proving those producers cannot access it for the entire DS mode,
draining ordinary notes first, then restoring the correct empty tracking state
before ordinary producers resume. It has not been overlaid or qualified.
A host regression binds the DS surface, selects the guitar-tuning settings
display and invokes its ordinary touch handler: the preview increments this
counter and its release decrements it. The 64-check test passes and catches an
injected missing counter update. The test does not exercise the physical key
sequence or prove that all settings and output transitions are safe.

One possible replacement is to keep the ordinary note counters in the proposed
external MRAM while DS owns the surface, initialized only after note cleanup,
and return to zeroed RAM counters before ordinary mode resumes. This is not a
selected implementation: the existing MIDI note functions are synchronous,
whereas MRAM acquisition can fail and the write path performs multiple SPI
frames and readback. Sharing that bus with sequencer storage would require a
defined backpressure and note-on/off ordering contract, plus measured timing,
power-loss behavior and board wiring. A sparse in-RAM replacement likewise
needs a proven bound on concurrent tracked notes and an overflow policy that
does not strand a note.
Even assuming the full 4,096 bytes and the theoretical 592-byte file-task
saving could both be recovered without overhead, the first fixture would have at
most 7,684 bytes before stack, 508 bytes below the combined 8,192-byte reserve
and unallocated-margin target. This arithmetic does not account for any new
runtime allocations or for fixture-versus-product differences.

The separate ordinary CC timestamp table remains reachable through foot-switch
sustain during DS mode. A host regression invoking the actual switch handler
passes 64 checks and catches an injected missing timestamp update. This path
must continue to work even if other ordinary touch producers are quiesced, so
overlaying that table without a replacement is not a valid memory saving.
The separate 8,192-byte poly-pressure timestamp table also has reset and send
callers, including whole-expression initialization. It has not been proven
dead throughout DS mode, including transitions into settings, user-firmware
or serial/control modes. Any reuse must preserve or redirect those callers and
restore their state before ordinary input resumes; no such reuse is implemented.

The first size-ledger split-link fixture used 95,308 static RAM bytes, leaving
2,996 bytes of the Due's 98,304-byte RAM before any stack. The extended fixture
with the full-queue ARM probe uses 95,320 bytes, leaving 2,984 bytes. A later
fixture retaining the ordered resume controller uses 95,356 bytes, leaving
2,948 bytes. Each
fixture contains extra synthetic allocations and incomplete product
reachability, so this is neither a production footprint nor a valid safety
margin. The plan requires at least
4,096 bytes of stack reserve plus 4,096 bytes of unallocated margin. Further
code, all interrupts, real ownership and final-device measurements remain open.
The initial reference and ARM-emulation suite passed 76 tests, including the
ledger's nonzero-size and workspace-containment checks. All 77 tests passed on
the extended fixture; all 78 reference and ARM-emulation tests passed on the updated controller-retaining fixture.

Reproduce from `tools/dreamsequence-reference/runner_bound_probe.py` with
`--product --midi-clock --crow-clock --clock-queue --split`, a new retained
directory and the local SAM toolchain, then call `dsProductSizeArmProbe` using
`arm_clock_queue_probe.measure` with `expected=None`. The script removes the
raw split binary: never flash the retained ELF.

The SAM3X8E also documents an NFC SRAM buffer outside the normal 96 KiB Due
linker RAM. A conservative 4 KiB candidate and its unverified prerequisites
are described in [capacity evidence](capacity-lower-bound.md#nfc-buffer-candidate-not-yet-qualified).
None of the measurements above allocate or test that region.
A promising use is the existing 4,096-byte `lastValueMidiNotesOn` table: it
remains fully available to ordinary MIDI and the DS cleanup, rather than being
overlaid. The Arduino SAM startup clears only `_szero.._ezero`; a separate NFC
section would need an explicitly verified initialization path and a linker
assertion. `initializeLastMidiTracking` clears the table later, but invokes
`performContinuousTasks` while clearing it; the current table is already zeroed
by C startup. A replacement must preserve that early-zero guarantee rather than
relying on the later loop. The CPU's mapped NFC address is not evidence that it is accessible
under every startup, clock and power mode. In particular, qualification needs
a complete core/library and bootloader audit, exact section/map checks, and a
physical read/write, reset and timing test. An opt-in candidate now places the table there and clears it after the FWUP
check; that candidate is not enabled in the normal build, has not been
qualified on hardware, and is not yet counted as product-available RAM.

The ordered-reset diagnostic adds a controller state field: the ARM probe
measures the controller as 28 bytes. A link-only fixture retaining the reset
probe uses 95,384 bytes of the ordinary 98,304-byte SRAM, leaving 2,920 before
stack; its NFC buffer is not allocated. An isolated Cortex-M3 emulation of a
reset followed by the retained start used 1,120 simulated stack bytes and
419,040 instructions including setup and teardown. It does not model interrupts,
physical storage, device timing, or whole-system stack; the ELF is not flashable.

The first isolated `--nfc-notes` experiment linked `lastValueMidiNotesOn` at
`0x20100000` as a 4,096-byte, writable, non-file-backed segment. Its ordinary
RAM load is 91,288 bytes, leaving 7,016 bytes before stack in this fixture,
4,096 more than the comparison fixture. That is still 1,176 bytes below the
8,192-byte combined stack reserve and additional-margin target, before any
unrepresented product allocations. The ordinary `_szero.._ezero` startup range
does not include the NFC section, so that first ELF would leave the table
uninitialized. The stock split inspector rejects its NFC segment; the
experiment requires that rejection and deletes its raw binary. It does not
prove physical NFC access, safe initialization, a protected update, or product
readiness. Never flash the retained ELF. Reproduce using
`runner_bound_probe.py --product --midi-clock --crow-clock --clock-queue --split --nfc-notes`
with a new retained directory and the SAM toolchain.

A later diagnostic runs compiled Cortex-M3 loads and stores against a simulated
4 KiB region mapped at the documented NFC address. Three patterns pass,
including verification and clearing of every byte. One representative run
executes 114,695 instructions with 8 simulated stack bytes. The emulator maps
ordinary writable memory there by instruction, so this proves code generation
and indexing only, not the real peripheral's clock, reset, retention, bus
behavior or timing. The real-device initialization and access gates remain open.

An opt-in `DS_NFC_NOTES_ENABLED` implementation now places that table in the
NFC section and calls `dsInitializeNfcNoteCounters` after the protected FWUP
check. The helper enables the SMC peripheral clock and clears the table before
normal setup continues; a build guard requires an explicit NFC-linker flag.
The diagnostic linker asserts the exact address and 4,096-byte section size.
The desktop helper test passes 4,098 checks and its mutation is caught. In
Cortex-M3 emulation, a simulated PMC register records the SMC clock-enable write
and all 4,096 simulated NFC bytes are cleared; this does not model the actual
controller or its clock. The modified fixture again leaves 7,016 ordinary RAM
bytes before stack. The ordinary firmware build does not enable the option,
and the diagnostic ELF fails the standard split inspector and has no raw binary.
Physical access, boot behavior, timing and the product/update path remain open.

A smaller NFC-linked product-core fixture, built without the additional MIDI,
Crow and clock-queue diagnostics, reports 89,884 bytes in ordinary SRAM and leaves
8,420 before stack, only 228 bytes beyond the combined 8,192-byte planning
target. It does not retain the complete ordered timeline, scanner owner,
external clock and virtual-clock queues, or prove their resource requirements.
It is a comparison of link reachability, not evidence of a viable product.
Its NFC segment is likewise unqualified and the raw binary was removed.

An opt-in scanner-capture diagnostic retains the ordered touch adapter and its
synthetic clock and timeline fixtures. Its ARM link reports 95,552 bytes of
ordinary static RAM, leaving 2,752 bytes before stack. A subsequent source-
descriptor check increased the diagnostic text by 128 bytes without changing
the static RAM figure. This fixture does not
include the NFC note-table experiment and is not a whole-product memory budget:
the production owner and physical storage are absent. The protected-gap
inspector ran on the link layout, and the probe deleted its raw binary. This
ELF is a diagnostic and must not be flashed.

The scanner fixture combined with the NFC note-table experiment reports 91,464
bytes of ordinary static RAM, leaving 6,840 bytes before stack, plus the
4,096-byte NFC section. This is 1,352 bytes below the 8,192-byte combined
planning reserve, before the missing production components. The NFC mapping,
peripheral behavior, protected update and timing remain unqualified; the split
inspector rejected the experimental extra segment as required and the probe
removed the raw binary.

The two legacy CC and poly-pressure timestamp tables each occupy 8,192 bytes
in the latest diagnostic. Packing timestamps to 24 bits would save 4,096 bytes
in total, but the current comparison uses 32-bit `micros()` values and a
runtime-configurable decimation interval. A naive truncation can mistake old
entries for recent ones after a wrap. Expiration sweeps would require bounded
execution across long stalls, sleep, settings changes and timer wrap, and a
proof of the existing comparison semantics. No such conversion is included or
counted as savings; it would affect ordinary playing as well as Dreamsequence.

The opt-in scanner watermark and guarded timeline/clock paths increase the
synthetic capture structure to 44 bytes. The latest NFC-linked diagnostic has
91,460 bytes in ordinary static RAM, leaving 6,844 bytes before stack, plus the
4,096-byte NFC section. The fixture's link reachability differs from a final
product, and neither memory region nor physical execution is qualified. The
standard split inspector rejected the experimental extra segment and the raw
binary was deleted.


The virtual-clock ordered-owner link diagnostic reports 92,100 bytes ordinary
static SRAM, leaving 6,204 bytes before stack, plus the unqualified 4,096-byte
NFC section. The owner fixture is 528 bytes and the link also retains other
synthetic scanner and timeline objects, so this is not a final production
footprint. It is 1,988 bytes short of the 8,192-byte stack and margin planning
target before unlinked functionality. The standard split inspector rejected the
extra segment and the probe deleted the raw binary. No device was flashed.

After the disabled-capture build guard, the enabled diagnostic was rebuilt at
`build/ds-arm-owner-v8` and produced the same section sizes. The 84 configured
reference tests pass against that ELF. The NFC section remains experimental;
no raw diagnostic binary was retained and no hardware test was performed.

Adding ordered free-running LFO advancement caused a new diagnostic link to
overlap the protected gap by 220 bytes. The inspector rejected it and no raw
binary was retained. A subsequent diagnostic linker-layout adjustment moves
the surface service into the high region. The rebuilt diagnostic has no
nonzero protected-gap bytes and reports 92,148 bytes ordinary static SRAM,
leaving 6,156 before stack, plus the unqualified 4,096-byte NFC section. That
is 2,036 bytes short of the 8,192-byte planning reserve. The unsupported NFC
segment was rejected by the normal inspector and the raw binary was removed.
The configured reference suite passes 84 tests against this ELF. This does not
establish a safe updater or enable the product.

The experimental CC retry owner diagnostic reports 92,124 bytes ordinary
static SRAM, leaving 6,180 bytes before stack, plus the unqualified 4,096-byte
NFC section. It is 2,012 bytes short of the 8,192-byte planning reserve. The
protected gap contains no nonzero bytes in this link-only layout; the normal
inspector rejected the unsupported NFC segment and the raw binary was removed.
The configured reference suite passes 84 tests against this ELF. The normal
Due build also passes at 257,068 flash bytes and 84,356 bytes static RAM with
Dreamsequence disabled. This fixture is not the complete product or an updater.

The four-bus virtual trigger low-source fixture retains a 176-byte source and
a 536-byte ordered owner. The linked diagnostic reports 92,320 ordinary SRAM
bytes and leaves 5,984 before stack, plus the unqualified 4,096-byte NFC
section. This is 2,208 bytes short of the 8,192-byte planning reserve. The
fixture also retains redundant synthetic objects and is not a production memory
budget. An earlier layout put initialized data into the protected gap and was
rejected; the adjusted diagnostic has no nonzero protected-gap bytes. The
standard inspector rejects its extra NFC segment, and the raw binary is removed.

After reservation and commit guards, the trigger-low diagnostic retains the
same 176-byte source and 536-byte owner. It reports 92,308 ordinary SRAM bytes,
leaving 5,996 before stack, plus the unqualified 4,096-byte NFC section. This
is 2,196 bytes below the 8,192-byte planning reserve. The diagnostic has no
nonzero protected-gap bytes, the normal inspector rejects the extra NFC segment,
and the raw binary was removed. The configured 86-test reference suite passes
against this ELF. This is not a product memory qualification.

The later diagnostic retains an isolated target-code trigger-low probe and
reports 92,332 ordinary SRAM bytes, leaving 5,972 before stack, plus the
unqualified 4,096-byte NFC section. This is 2,220 bytes below the planning
reserve. The probe passes six ARM emulator cases with 1,866 to 3,599
instructions and at most 240 simulated stack bytes. It uses a simulated MIDI
queue and excludes interrupts, real hardware, other call paths and the full
product. The protected gap contains no nonzero bytes, the unsupported NFC
segment was rejected, and the raw binary was removed.

With the experimental bank-service fence retained, the diagnostic reports
92,328 ordinary SRAM bytes, leaving 5,976 before stack, plus the unqualified
4,096-byte NFC section. It is 2,216 bytes below the 8,192-byte reserve. The
source is 176 bytes, the ordered owner is 536 bytes, and the singleton fence
pointers occupy 8 bytes. This fixture retains synthetic objects and is not a
complete product budget. The raw binary was removed; the unsupported NFC
segment remains rejected by the normal inspector.

The bank-fenced diagnostic passes all 87 configured reference tests. Its six
isolated low-source ARM cases use 1,902 to 3,632 instructions and at most 232
simulated stack bytes. These figures exclude interrupt load, real MIDI timing,
normal stop, and all unintegrated source paths.

The later resumable-high diagnostic retains a 184-byte pulse source, a
536-byte ordered owner and 8 bytes of binding pointers. It reports 92,332
ordinary SRAM bytes, leaving 5,972 before stack, plus the unqualified 4,096-byte
NFC section. This is 2,220 bytes below the planning reserve. Seven isolated ARM
emulator cases, including blocked high then low, pass with 1,943 to 4,294
instructions and at most 224 simulated stack bytes. This excludes interrupts,
real MIDI timing, normal stop and unintegrated paths. The protected gap has no
nonzero bytes, the unsupported NFC segment was rejected, and no raw diagnostic
binary was retained. The normal feature-disabled Due build uses 257,100 flash
bytes including initialized data and 84,356 static SRAM bytes.

After the experimental event-adapter binding, the standard Due build reports
257,404 flash bytes including initialized data and 84,352 static SRAM bytes.
Dreamsequence remains disabled in that build. No updated full-product RAM or
stack estimate follows from this build; the last link-only diagnostic above
predates the adapter binding.

The later opt-in diagnostic retaining the event-adapter binding and temporary
clock/pulse ownership fence reports 4,052 bytes of initialized data and 92,360
bytes of BSS, including the unqualified 4,096-byte NFC allocation. That leaves
5,988 bytes of ordinary SRAM before stack. The split inspector rejected the
unsupported NFC segment as expected, and the raw binary was removed. The
seven-case trigger emulator probe passes. These figures do not qualify the
storage, updater, physical NFC memory, whole-system stack or timing.

The subsequent opt-in diagnostic retains the experimental pulse cleanup helper
and reports 4,060 bytes of data and 92,360 bytes of BSS, including 4,096 bytes
in unqualified NFC memory. That leaves 5,980 ordinary SRAM bytes before stack,
2,212 below the 8,192-byte combined stack-and-margin planning target. The
inspector rejects the unsupported NFC segment and the raw binary is removed.
All eight isolated trigger and cleanup emulator cases pass, with at most 248
simulated stack bytes in this probe. The ordinary Due
build with Dreamsequence disabled uses 257,164 flash bytes including initialized
data and 84,352 static SRAM bytes. Neither build qualifies the product.

After the CC-route fence, the opt-in diagnostic reports 4,052 bytes of data
and 92,368 bytes of BSS, again including the unqualified 4,096-byte NFC
allocation. Ordinary SRAM remains 5,980 bytes before stack. Its eight-case ARM
probe passes, the protected gap contains only zero bytes, the inspector rejects
the unsupported NFC segment, and the raw binary was removed. The standard Due
build remains 257,164 flash bytes including initialized data and 84,352 static
SRAM bytes, with Dreamsequence disabled.

The later direct-writer fences link in the opt-in diagnostic with 4,052 bytes
of data and 92,380 bytes of BSS, including the unqualified 4,096-byte NFC
allocation. This leaves 5,968 ordinary SRAM bytes before stack, 2,224 below the
8,192-byte combined stack-and-margin target. The protected gap contains only
zero bytes, the inspector rejects the unsupported NFC segment, and the raw
binary was removed. All eight isolated pulse and cleanup emulator cases pass;
this is not a flashable image or a whole-system qualification. The ordinary
Dreamsequence-disabled Due build remains 257,164 flash bytes including
initialized data and 84,352 static SRAM bytes.

The later experimental ordered-owner pulse attachment diagnostic additionally
retains a synthetic event adapter. It reports 4,052 bytes of data and 92,676
bytes of BSS, including the unqualified 4,096-byte NFC allocation. This leaves
5,672 ordinary SRAM bytes before stack, 2,520 below the 8,192-byte combined
stack-and-margin target. Some objects are diagnostic fixtures rather than final
product allocations. The inspector rejects the unsupported NFC segment and
the raw binary was removed. The eight isolated pulse and cleanup emulator
cases pass; they do not execute the whole owner or qualify a flashable image.
The normal Dreamsequence-disabled build remains 257,164 flash bytes including
initialized data and 84,352 static SRAM bytes.

The corrected ordered-owner diagnostic reuses the existing workspace event
adapter instead of allocating the extra synthetic adapter. It reports 4,052
bytes of data and 92,388 bytes of BSS, including 4,096 bytes in unqualified
NFC memory. Ordinary SRAM headroom before stack is 5,960 bytes, or 2,232 below
the 8,192-byte combined stack-and-margin target. The protected gap is zero,
the inspector rejects the unsupported NFC segment, and the raw binary was
removed. The eight isolated pulse cases pass. Other synthetic fixture objects
remain, and neither this diagnostic nor the Dreamsequence-disabled ordinary
build qualifies a full product or an image to flash.

With the active-event and workspace-release guards, the corrected diagnostic
reports 4,052 bytes of data and 92,396 bytes of BSS, including the unqualified
4,096-byte NFC allocation. It leaves 5,952 ordinary SRAM bytes before stack,
2,240 below the 8,192-byte combined stack-and-margin target. The protected gap
contains only zeros, the inspector rejects the unsupported NFC segment, and the
raw binary was removed. All eight isolated pulse and cleanup emulator cases
pass. Synthetic fixture objects remain, and the diagnostic is not flashable.

The diagnostic including the reusable clear task reports 4,060 bytes of data
and 92,384 bytes of BSS, including 4,096 bytes of unqualified NFC memory. It
leaves 5,956 ordinary SRAM bytes before stack, 2,236 below the 8,192-byte
combined stack-and-margin target. The protected gap contains only zeros, the
inspector rejects the unsupported NFC segment, and the raw binary was removed.
Nine isolated pulse and cleanup scenarios and the configured 87-test reference
suite pass. These are diagnostic fixtures, not a product or whole-system timing
qualification. The ordinary Dreamsequence-disabled build reports 257,156 flash
bytes including initialized data and 84,356 static SRAM bytes.

The subsequent natural-end-reset diagnostic reports 4,052 bytes of data and
92,396 bytes of BSS, including the same unqualified 4,096-byte NFC allocation.
That leaves 5,952 ordinary SRAM bytes before stack, 2,240 below the combined
8,192-byte target. The protected gap is zero, the inspector rejects the NFC
segment, and the raw image was removed. All 87 configured reference tests pass,
including the nine pulse scenarios. This diagnostic remains synthetic and is
not flashable. The normal Dreamsequence-disabled build reports 257,236 flash
bytes including initialized data and 84,356 static SRAM bytes.

With the subsequent generator-stop changes, the same diagnostic reports 4,052
data bytes and 92,400 BSS bytes, including 4,096 unqualified NFC bytes. Ordinary
SRAM headroom is 5,948 bytes before stack, 2,244 below the 8,192-byte target.
The protected gap is zero, the inspector rejects the NFC segment, and the raw
image was removed. All 87 configured reference tests pass, including the nine
isolated pulse scenarios. The standard build with
Dreamsequence disabled uses 257,260 flash bytes including initialized data and
84,356 static SRAM bytes. Neither result qualifies a Dreamsequence image to flash.

The later ordered-end source overflowed the diagnostic second flash region by
890 bytes. The failed link map placed its owner service in that region while
the first region had remaining space. A revised diagnostic selector places the
1,736-byte owner service at 0x8b8f0 in the first region. The new link uses
129,674 of 131,072 bytes in the second region; the protected gap contains only
zero bytes. The inspector rejects the unqualified NFC segment and the raw image
was removed. Data is 4,052 bytes and BSS is 92,436 bytes, including 4,096 NFC
bytes. Ordinary SRAM headroom before stack is 5,912 bytes, 2,280 below the
8,192-byte target. All 87 configured reference tests pass. This is a synthetic link,
not a product partition, usable updater or flashable image.

## Project overlay lifetime and repository constraint

The current desktop project-overlay experiment constructs a
`DsProjectOverlayWorkspace` in the storage of `SequencerProject` with placement
`new` and later reconstructs the project. Other existing experimental union
transitions also use placement `new`. Placement `new` does not allocate from
the heap, but `CLAUDE.md` explicitly prohibits `new` as well as dynamic
allocation. Those prototype operations therefore cannot be promoted as new
production changes under the repository rule.

Replacing placement construction with a cast or `memset` is not an established
fix: object lifetime and the active union member must remain valid for the
compiler and language mode actually used. The [C++ working paper on object
lifetime and union members](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0137r1.html)
shows that lifetime rules depend on the exact construction and assignment
operation; the later [implicit object creation proposal](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p0593r6.html)
changes rules for low-level storage manipulation. Neither by itself certifies
this sketch's Arduino GCC 4.8.3 C++11 build.

A possible no-`new` research direction is to keep the original project object
alive and treat a reserved part of its object representation as bytes, copying
records to and from separately declared, live objects. That would require
redesigning the pointer-based owner and queue interfaces and measuring the
extra scratch memory, copying and real-time cost. A declared union with suitable
trivial members may offer another route, but it requires a documented C++11 and
compiler-specific lifetime argument and may change the persistent configuration
layout. Neither direction has been implemented or qualified. The diagnostic
map's existing unused margin must not be counted as proof that either fits.

A link-only probe on the current experimental snapshot measured these types
with the actual Arduino SAM GCC 4.8.3 toolchain. It adds retained diagnostic
symbols whose sizes encode the compiler's built-in type-trait results; the raw
binary was deleted. The workspace, project and ordered owner are respectively
4,256, 6,214 and 1,000 bytes on this target. The saved project slot remains
6,216 bytes because its storage size is aligned. GCC's built-ins report trivial
default construction, copy construction and copy assignment for the overlay
workspace; for `SequencerProject` they report trivial default and copy
construction but nontrivial copy assignment. These are compiler trait results,
not evidence that a proposed union switch or raw-storage cast has a valid
lifetime. The probe's standard-library trait names were unavailable on this
compiler, so the failed build is retained along with the successful built-in
probe, symbols, patch and hashes under `evidence/project-overlay-traits-*`.
The successful measurement build uses ordinary firmware with Dreamsequence
disabled, and its extra diagnostic arrays are not part of a product.

The normal-inlining partial product/scanner failed map above leaves 4,072 bytes
before stack. Even the deliberately optimistic arithmetic of removing a full
4,256 bytes of duplicated live storage would leave only 8,328 bytes before
stack, 136 above the existing 8,192-byte combined planning reserve. This is not
an achievable saving claim: the diagnostic includes synthetic objects, the
current prototype does not yet place all those objects in the overlay, and a
real implementation adds metadata, storage I/O, other features and interrupt
and stack requirements. A compliant lifetime design and an enabled target build
must be measured before deciding whether this approach fits.

A separately tested working-firmware change defaulted the existing sequencer
record copy operators. On the same ARM toolchain, `SequencerProject` remains
6,214 bytes and GCC now reports trivial copy assignment. Before/after link-only
probes compared 18 relevant sizes and offsets, including configuration size and
project offset, all project/sequencer/pattern fields, step events and event
data; every value matched. The probes, symbol lists, logs and hashes are under
`evidence/sequencer-copy-layout-*` and `evidence/sequencer-trivial-copy-*`.
The ordinary Dreamsequence-disabled working build after this change uses
257,588 flash bytes including initialized data and 84,356 static SRAM bytes.
This measured property still does not establish valid active-member lifetime
transitions without `new`, or a product fit.

In the refreshed normal-inlining product/scanner failed map after defaulting
the sequencer copy operators, the low-region sections include approximately
7,268 bytes for `dsSurfaceDownSnapshot`, 5,104 for
`dsPanelDescribeValue`, and 2,628 for an ordered-owner service specialization.
The high region also includes 1,928 bytes for the synthetic
`dsTimelineClockArmProbe`. These are linker section sizes in a failed synthetic
fixture, not direct source function sizes or whole-product costs. They identify
places to investigate inlining and fixture overhead without weakening the
required feature set. The synthetic probe and no physical board binding mean
that subtracting those bytes does not by itself yield a product estimate.

A further target ABI probe against the current integration snapshot measures
`DsProductIntegration` at 9,520 bytes, including `DsMramIntegration` at 6,376
bytes and its existing `DsProductTransferWorkspace` union at 1,184 bytes.
The save, delete and load task objects are 448, 344 and 248 bytes respectively.
Their sum is 1,040 bytes and their largest member is 448 bytes, so overlapping
them could save at most 592 bytes before any discriminator, lifetime or
transition overhead. This is an upper bound, not an implemented saving: the
current file-storage installer retains and validates all three as distinct live
objects, and no compliant no-`new` transition design has been established.

The same ARM probe reports 16 bytes per touch event, 40 per pulse interval,
1,000 for the ordered owner and 4,256 for the full project-overlay workspace.
The selected 128 touch slots, 16 pulse slots and one owner therefore account
for 3,688 bytes of that workspace, leaving 568 for its other members and
padding. The desktop product currently uses the leased touch and clock slots
but still keeps separate static owner and service objects; placing the entire
workspace in project storage is not implemented by that integration. The
probe's actual sizes and member offsets, source patch and build log are retained
under `evidence/product-task-layout-*`. The ordinary Due probe has Dreamsequence
disabled and its raw binary was deleted. No timing, target overlay, or physical
storage behavior is established by these values.

A current desktop regression now binds the Dreamsequence surface and invokes
the actual split MIDI-mode NRPN handler. `preResetMidiExpression` resets an
ordinary poly-pressure timestamp in channel 16 during that command. The test
passes and detects removal of the timestamp clear
(`active-poly-pressure-settings-full.log`,
`active-poly-pressure-settings-mutation.log`). The full root suite passed
1,083 tests and 3,371,880 checks; the normal unbound Due control compiled at
259,044 loadable flash and 84,384 static RAM bytes. This demonstrates a real
firmware call path, not a physical MIDI timing measurement. Reusing the
8,192-byte table needs a replacement or an ownership/deferral design covering
settings and NRPN input; the table cannot simply be overwritten while DS is
active. This result does not prove a complete list of its users.

## Shared-bank verifier diagnostic stack frames (2026-11-12)

The failed GCC 14/C++17 retained `overlay-shared-bank-verify-target` link emitted
LTO `.su` compiler stack reports. In that synthetic fixture,
`dsSharedBankVerifyBegin.constprop.isra` reports a 608-byte static frame and
`dsSharedBankVerifyService.constprop.isra` reports 504 bytes. These are
individual optimized function frames, not call-chain maxima; callees,
interrupt nesting, caller frames, alternate compiler choices and dynamic
behavior are not included. Because this fixture already overflows its flash
region, the figures do not qualify a firmware image. They do identify the
experimental verifier's copied directory and buffers as a material stack
cost that must be budgeted or redesigned before integration. Do not trade away
exact callback-mutation checks merely to reduce the figure.

The isolated stack-change target comparison removed the planner's temporary
copy. In the prior synthetic GCC14 fixture, the compiler reports `main` at
104 bytes and its separately emitted `dsSharedBankVerifyBegin` at 608 bytes.
In the changed fixture, initialization is inlined into `main`, reported at
392 bytes, and no separate begin frame is emitted. The corresponding apparent
caller-plus-begin frame total falls from 712 to 392 bytes for this specific
optimized call path. This is not a whole-call-chain maximum: other callees,
interrupts, altered inlining and production reachability remain unmeasured.
Verifier service remains 504 bytes. The new failed linker map also reports the
end of `.text` 96 bytes earlier, but high-region overflow remains 13,684 bytes
and lower overlaps remain. Neither fixture is flashable. Logs are
`shared-bank-verify-target.log` and `shared-directory-stack-target.log`.

## Shared storage probe allocations (2026-11-12)

The failed `overlay-shared-boot-slot-target` map records 5,620 bytes across
13 separately declared shared-storage probe globals: boot 864, live save 1,932,
live recovery 764, gate 48, and 2,012 bytes of standalone probe readback,
scan, writer, adapter, callback/device, byte-array, directory and verifier
objects. These numbers describe synthetic simultaneous retention, not a
proposed product allocation. Save and its recovery object coexist by design;
the recovery holds a pointer to the faulted save. Some standalone probe
objects duplicate objects within those owners. Boot and save need a proven
exclusive lifecycle before any memory could be reused between them.

As a deliberately optimistic arithmetic ceiling, removing all 2,012 bytes of
standalone probe auxiliaries from this failed fixture's 99,900-byte static RAM
would leave 97,888 bytes, only 416 before any stack. Also removing the entire
864-byte boot object would leave 1,280 before stack, still 2,816 below the
4,096-byte minimum planning reserve and 6,912 below the 8,192-byte combined
reserve and margin target. This is not an implementation or a proof of what a
restructured product would use: real linking, other owners, alignment, C++11
object lifetime, paths not retained in the fixture and device measurements can
change the result. The current code has not established a compliant overlay.

The retained map also identifies two 832-byte per-cell animation arrays,
`touchAnimationSpeed` and `touchAnimationLastMoment`. A simple narrower speed
array is not yet a behavior-preserving saving: `startTouchAnimation` accepts
an `unsigned long`, and although its only sketch caller computes speed from a
nominal seven-bit velocity, fixed velocity comes from a stored `unsigned short`
and `calcPreferredVelocity` returns it as a byte. A restored out-of-range
value can therefore reach `calcTouchAnimationSpeed`; values above 196 cause
unsigned conversion of a negative calculation, with different results from
naive 8- or 16-bit truncation. The slew logic subsequently updates the stored
speed. The active scan, touch and animation timing contracts also require
instrument diagnostics under `CLAUDE.md`. No type reduction has been made or
counted as a saving. A complete state-range and backup-compatibility contract,
plus timing evidence, would be needed before changing it.

## Correction on placement construction (2026-11-12)

The earlier placement-`new` observations above describe older snapshots, not
the current `overlay-shared-boot-inspect-wip` candidate. A fresh search of its
top-level sketch and header sources found no `new (...)` expression. Four
sketch files, including the song transaction, still include `<new>`, but an
include is not a placement-construction call. The current transaction changes
its job union members through assignments such as `task.job.extract = {}`.
The previous conversational claim that this candidate uses placement `new`
in that transaction was incorrect.

That correction does not prove the assignments are valid in the required
stock toolchain. The [C++ core-language object-lifetime proposal P0137R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0137r1.html)
describes implicit creation through particular union-member assignments in
later wording. The normal Arduino GCC 4.8/C++11 candidate still fails its
explicit C++17 requirement; the exact union member types, active-member
transitions, nested unions, compiler behavior and standard mode need a
separate audit. Removing an unused include or substituting `memset` alone
would not establish valid lifetime or solve the build. No production change is
claimed by this correction.

## Opt-in shared product diagnostic (2026-11-12)

The GCC14/C++17 split-link fixture `build/shared-product-bound-target-retry`
retains one opt-in `DsProductIntegration`, one separately declared
`DsSharedProductResources`, and references to blank format/resume, along with
synthetic clock, lifecycle and scanner probes. It uses an experimental
compiler, unconfigured devices and a diagnostic linker; it is not a product
image or an exact product reachability calculation. Its first attempt lacked
`DS_PRODUCT_ORDERED_EXPERIMENTAL` and failed on missing indexed-owner functions
(`shared-product-bound-target.log`). The retry added that flag in the isolated
measurement script and reached link (`shared-product-bound-target-retry.log`).

The failed map places `dsBoundProduct` at 0x25c0 (9,664) bytes and
`dsBoundShared` at 0x1a88 (6,792) bytes. `_ebss` is 0x20089950 versus the
96 KiB RAM end 0x20088000: static data extend 6,480 bytes beyond the normal
region before any stack. The low ROM region overflows by 4,528 bytes, the
upper region by 44,892 bytes, and the reported sections overlap. The fixture
also retains separate diagnostic objects and code, so these are not the exact
bytes of a completed product, and subtraction alone cannot establish a fit.
No binary was retained. The separate resource bundle is not an acceptable
release allocation without a proven ownership/lifetime and memory redesign.

An additional retained GCC14/C++17 `sizeof` probe in the same type snapshot
emitted these Cortex-M3 values in
`build/shared-product-bound-sizes/objects/linnstrument-firmware.ino.elf.ltrans12.ltrans.s`:

| Type | Bytes |
| --- | ---: |
| Shared product resources | 6,792 |
| NOR device gate | 48 |
| Shared boot | 864 |
| Shared checkpoint including save and recovery | 2,764 |
| Shared upload | 140 |
| Shared deletion | 1,220 |
| Deletion recovery | 448 |
| Blank format and resume | 1,308 |
| Shared directory | 276 |
| Product integration | 9,664 |
| File controller | 112 |
| Slot workflow | 52 |

For screening only, retain the gate, retain boot while a save, delete or load
holds its directory, require deletion and its recovery to coexist, and suppose
format is exclusive. An ideal overlay of these groups would occupy at least
48 + max(864 + 2,764, 864 + 1,220 + 448, 864 + 140, 1,308) = 3,676 bytes,
versus the current 6,792, a maximum reduction of 3,116 bytes before alignment,
discriminators or other overhead. Applying that optimistic difference to the
previous fixture's 6,480-byte RAM overrun would still leave 3,364 bytes beyond
RAM, before stack. This is arithmetic for that fixture, not a valid overlay,
proof of its achievable size, or a whole-product impossibility proof. The
existing code requires object lifetimes and owner transitions to be redesigned,
and the stock compiler/language constraint remains unresolved. The size probe
itself failed link with flash overlaps and overflows (`shared-product-bound-sizes.log`);
its raw binary was removed.

The same retained size-probe fixture was rebuilt with experimental GCC14
`-Oz` in C, C++ and LTO link options (`shared-product-bound-oz.log`). Its
`.text` (0x41228), `.ds_text` (0x2af24), `.bss` (0x196d0) and `_ebss`
(0x20089958) match the `-Os` size-probe diagnostic exactly. The low-region
overflow remains 4,656 bytes, upper-region overflow 44,836 bytes and sections
overlap. This isolated result does not establish that `-Oz` is ineffective
for all source or toolchains, and it does not qualify timing or a firmware
image. The raw diagnostic binary was removed.
Both `-Os` and `-Oz` runs report the same fixture-source SHA-256
`03c3dcd8c33e568a7f58dedf09436b2401f130c7d2379387a1b6e2aed7dc7eb8`
and diagnostic-linker SHA-256
`8b748a0af95fe13d78df31686ba13521c13f912ffc9d45baef2c02fe18101e8c`;
the `-Oz` build options record `-Oz` for C, C++ and link stages. This is a
source and option comparison, not instruction-timing evidence.
