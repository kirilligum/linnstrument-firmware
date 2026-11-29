# Split-flash link experiment

This is an incomplete, non-runnable diagnostic. Do not flash its output. It
uses artificial fixture overlays, omits the production mode owner and physical
storage bus, and retains the diagnostic probe. No hardware was accessed.

The SAM3X8E has two 256 KiB flash banks with 16 KiB lock regions. Existing
project and settings writes start at `0xC0000`. This experiment reserves the
first eight lock regions of that bank, `0xC0000..0xDFFFF`, and places selected
Dreamsequence code at `0xE0000..0xFFFFF`. It retains vectors, remaining code,
exception index and the `.relocate` load image in `0x80000..0xBFFFF`.

On the partial diagnostic built for this experiment, with LTO and function
sections enabled at the link, the experimental linker map reports:

| Region | Placement | Size |
| --- | --- | ---: |
| Low-bank `.text` | `0x80000..0xA78A3` | 161,956 bytes |
| Low-bank exception index and `.relocate` load | `0xA78A4..0xA8867` | 4,036 bytes |
| High-bank `.ds_text` | `0xE0000..0xFD241` | 119,362 bytes |
| High-bank headroom | `0xFD242..0xFFFFF` | 11,710 bytes |
| Static SRAM | `0x20070000..0x20087627` | 95,784 bytes |

Static SRAM leaves 2,520 bytes before stack, without a measured stack or
interrupt margin. The normal contiguous partial diagnostic from that same
source reports 285,176 flash and 95,752 static SRAM bytes. Neither figure is
an integrated product or a proof that the complete port will fit.

The generated raw binary is 512,578 bytes. Its 131,072-byte gap covering
`0xC0000..0xDFFFF` contains zero bytes, not absent data. A conventional raw
binary flash would write that gap and erase existing settings and projects.
The production builder therefore continues to reject images larger than the
first flash bank. This experiment does not authorize changing that guard.

`go run ./tools/linnstrument inspect-split FILE.elf` now checks the ELF load
addresses, protected gap, overlap, vector stack and reset entry, and reports
hashes of the file-backed ranges. It is a read-only diagnostic. It does not
emit a flash package, assess RAM stack margin or prove that an updater can
preserve settings during a split-bank write.

The page report for the retained fixture is 649 low-bank pages and 467
high-bank pages, with partially covered pages at `0xA8800` and `0xFD200`.
Adjacent ELF loads sharing a page are counted together. This is a coverage report, not an erase plan:
the missing bytes and interrupted-write behavior still need an explicit policy.

The existing updater path is unsuitable for preserving the gap in place. The
locally installed Arduino SAM 1.6.12 16U2 bridge source selects an erase/reset
sequence on the 1200-baud control-line event. Its source SHA-256 is
`77c9f1f8ce2114bb97d53eae55e24660db9fa3e3feb56d32f8a0f7819b04e6e2`;
[Arduino's bridge source](https://github.com/arduino/ArduinoCore-sam/blob/790ff2c852bf159787a9966bddee4d9f55352d15/firmwares/atmega16u2/arduino-usbserial/Arduino-usbserial.c)
shows the same mechanism. The [SAM3X datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/Atmel-11057-32-bit-Cortex-M3-Microcontroller-SAM3X-SAM3A_Datasheet.pdf)
describes the erase pin as reinitializing flash. The current `flash` command
also passes `-e`, which the installed Linux `bossac` 1.6.1-arduino help describes
as erasing all flash. That binary's SHA-256 is
`721c2220ab0da76a2ae9692edb566505327de37b3578c9a8184135b6316929c6`.
The actual instrument's bridge firmware has not been read or tested. A future
split updater needs a separately qualified boot and recovery route, or a
verified backup and restore design that accounts for the full erase.

The companion now has an in-memory split-overlay simulation, not an updater or
CLI flash path. It requires a full 512 KiB snapshot, validates the ELF load
layout and vector using the existing inspector, copies the snapshot, then
overlays only the validated load bytes. Tests compare every byte against a
synthetic snapshot, including partial pages and the entire protected gap, and
reject an incomplete snapshot or a gap-crossing load. Skipping a load or
corrupting the gap is caught by fault injection. This proves only the offline
byte operation: the firmware does not yet obtain a complete device-matched
instrument snapshot, persist and verify it before erase, restore after a
power failure, or qualify a physical boot and recovery route.

The ordinary companion discovers a single matching USB VID/PID or asks for an
explicit port when several are present. Its backup checksum checks the
stored settings and projects for corruption, but it is not proof that a
later connection is the same physical instrument. The supplied case serial has
not been tied to a verified USB identifier or board revision.
A split updater must establish and test its device-matching method before it
uses any snapshot to reconstruct a protected region.

For reproduction, the retained source and build outputs are in
`/tmp/ds-current-guard-20261104` and `/tmp/ds-split-current-build` for this
session. The source is produced with:

```sh
python3 tools/dreamsequence-reference/footprint_probe.py \
  --arduino-cli /tmp/linnstrument-dreamsequence.jrKIw7/arduino-cli \
  --overlay-all-ds-state --include-nor --include-song-codecs \
  --share-song-fixtures --lto --include-deferred-panel \
  --external-deferred-panel --retain-dir /tmp/ds-current-guard-20261104
```

The temporary linker script starts from Arduino SAM 1.6.12's Due `flash.ld`,
changes `rom` to origin `0x80000` and length `0x40000`, adds `dsrom` at
`0xE0000` of length `0x20000`, and places `*(.text._Z*ds* .text.ds*)` in a
`.ds_text` output section in `dsrom` before the ordinary `.text` rule. The
link uses `-flto -ffunction-sections -fdata-sections` and the plugin-aware GCC
archiver. The wildcard and LTO partitioning are diagnostic choices, not a
stable production placement policy.

The firmware now limits its own legacy flash writes to the first 128 KiB of
bank 1 and rejects invalid serial restore extents and project indexes before
acknowledging data. Due-target compile-time checks cover both current settings
copies and all 16 supported historical configuration layouts. This is only one
part of safe partitioning. Remaining work includes an ELF-aware partition and
loader design, preservation and recovery across updater failure, serial restore integration and flash write-error feedback,
corrupt-map recovery, boot and USB recovery, RAM and stack fit, and physical
measurements of flash writes, interrupts and code execution across banks. The
external-storage wiring and full feature integration are also unresolved.

### Updated deferred-owner probe

The newer deferred-owner footprint probe (`--include-deferred-owner` in addition
 to the flags above) reported 298,916 bytes of flash and 95,872 bytes of static
RAM in its ordinary single-region link. Its source deliberately overlays state
whose simultaneous use is not yet proven safe, so this is a footprint probe,
not an integrated or runnable product.

The old `ds` wildcard overfilled the 128 KiB high region by 3,092 bytes. A
narrower function selection linked, but `inspect-split` rejected it because the
load address of `.relocate` extended into the protected gap. In that attempt,
the linker reported success: a successful link alone is not sufficient evidence
that initialized data is outside the gap. After moving more function groups,
the read-only ELF inspector accepted these load ranges:

- Low code: `0x80000`, 240,644 bytes; initialized data immediately after it,
  4,036 bytes. Together these leave 17,464 bytes in the low bank.
- High code: `0xE0000`, 54,366 bytes, leaving 76,706 bytes in the high region.
- RAM load segment: 95,924 bytes including its 4,036 initialized bytes,
  leaving 2,380 bytes before stack and other runtime requirements.

This selection remains an unstable GCC/LTO diagnostic and does not prove stack
safety, safe state sharing, execution timing, storage integration, or a viable
updater. Its retained temporary script and ELF are under
`/tmp/ds-split-20261104-current/`; they are not installation artifacts. A
production linker must explicitly constrain the load address of initialized
RAM data and independently validate all ELF load ranges. Do not generate a
flashable package or relax the first-bank update guard on this evidence.

### Bound runner fixture

The newer synthetic runner fixture allocates the MRAM integration, serial
link, export task and restore runner. With LTO, the diagnostic linker at
`tools/dreamsequence-reference/due_split_diagnostic.ld` places 237,544 bytes
of executable load and 4,036 bytes of initialized data in the low bank,
leaving 20,564 bytes there. It places 48,354 executable bytes in the high
region, leaving 82,718 bytes there. The ELF inspector reports no file-backed
load in `0xC0000..0xDFFFF`; static RAM is 92,292 bytes, leaving 6,012 bytes
before stack. The linker emitted alignment warnings for `.eh_frame`.

The raw binary spans 441,570 bytes and contains 131,072 zero bytes over the
protected gap. The probe deletes this binary after inspection and retains only
the ELF and diagnostic build files. This fixture has an unconfigured bus,
artificial call sites, no NOR slots or production host recovery, and no
measured runtime stack, interrupt margin or timing. It cannot be flashed or
treated as proof that the complete port fits. In particular, the existing
1200-baud erase and updater path remain unsuitable for preserving the gap.

Reproduce with `runner_bound_probe.py --split --retain-dir NEW_DIRECTORY` and
provide local `--arduino-cli` and `--size-tool` paths as needed. The run's
fixture source SHA-256 is
`25b2811de7e8b992257ba6129abd41e385e90466267439509fadfb8408051118`; the
diagnostic linker SHA-256 is
`25acaaf504a4557edd92f9be1edcb472d2b8bb4a1d888be044ef32aef91b936b`.
The inspector and size report are read-only. They do not produce an updater
or authorize a flash.

### Offline snapshot overlay report

`go run ./tools/linnstrument simulate-split ELF SNAPSHOT` reads a split ELF and
a complete 512 KiB snapshot, simulates replacing the ELF load ranges in memory,
and reports hashes and a changed-byte count. It does not write a candidate or
contact an instrument. On a synthetic `0xA5` snapshot and an earlier synthetic
product ELF, it reported 314,015 changed bytes while preserving the protected
gap. Tests cover partial pages, invalid loads, short snapshots and input
preservation. This does not establish snapshot identity, device compatibility,
durable backup, recovery, erase behavior, or safe flashing.

The subsequent composite product fixture built from the current source has
242,560 bytes of low code, 4,036 initialized bytes and 68,132 bytes of high
code. Its static RAM is 93,676 bytes, leaving 4,628 bytes before stack. The
raw binary again zeroed the protected gap and was deleted by the probe. The
retained ELF is a synthetic diagnostic, not a product image or an updater.

After the sanitizer fixes, the composite diagnostic has 241,576 low-code
bytes, 4,028 initialized bytes and 68,704 high-code bytes. Static RAM is
93,660 bytes, leaving 4,644 before stack. Its raw binary again zeroed the
protected gap and the probe deleted it. This is still a link fixture with no
qualified device binding, timing, stack margin or safe installation path.

The later `--product --midi-clock --split` fixture also retains the isolated
external-clock and engine paths plus one clock object. Its diagnostic ELF
contains 243,128 low-code bytes, 4,028 initialized bytes and 69,248 high-code
bytes. Static RAM is 93,688 bytes, leaving 4,616 before stack. The generated
raw binary contained zeros in the protected gap and was removed. The fixture
uses artificial calls and does not connect MIDI input, qualify all feature
paths or prove stack and timing safety. Its source SHA-256 is
`16412feb1d79b1696c37c0cfb3f4e3aae1b3c4d8daa3ff56a2c5f88605f96a8b`.

After adding the interrupted-pulse loss resolver to that fixture, a fresh
link has 245,200 low-code bytes, 4,028 initialized bytes and 67,248 high-code
bytes. Static RAM remains 93,688 bytes, leaving 4,616 before stack. The raw
binary again filled the protected gap with zeros and was deleted. Fixture
source SHA-256:
`fa6eba67595a9e43608c4ad46d4d2cd43dd4f45270f403936822209b394134bd`.
These results remain diagnostic only and do not establish a safe firmware image.

With the engine-level clock-switch guards retained, the next fixture has
244,224 low-code bytes, 4,036 initialized bytes and 68,650 high-code bytes.
Static RAM is 93,692 bytes, leaving 4,612 before stack. The linker warned about
`.eh_frame` alignment, and the gap-filled raw binary was again removed. The
fixture source SHA-256 is
`bc24cd7c2535e9d6e3998a0898f8916a070b118b5871ca32821c2e4ff63569e8`.
It remains a synthetic link and does not include the missing mode or parser
connections, a qualified updater, or device timing and stack evidence.

Retaining the 32-entry transport queue as well produced 245,648 low-code
bytes, 4,036 initialized bytes and 68,256 high-code bytes. Static RAM rose to
93,988 bytes, leaving 4,316 before stack. The gap-filled raw binary was again
deleted. Fixture source SHA-256:
`e5d9de2534fa2d49cf5ef0cb003bc887ca78e943cd70d79a0216103b45aa01a9`.
This snapshot predates the queue dispatcher and remains an incomplete synthetic
link, not an installation or timing qualification.

Retaining the queue dispatcher as well produced 246,328 low-code bytes,
4,036 initialized bytes and 67,212 high-code bytes. Static RAM was 93,980
bytes, leaving 4,324 before stack. The protected gap in the raw binary again
contained zeros and the probe deleted that binary. Fixture source SHA-256:
`0f022bdfbbfe46afee20bc01c0071a1adcc7a22f722207288f3843c20b3fd51e`.
The parser, mode integration and complete workload remain absent, so this is
not a final resource or timing qualification.

Adding the provisional ordered transport driver to the fixture produced
247,200 low-code bytes, 4,036 initialized bytes and 67,136 high-code bytes.
Static RAM was 93,992 bytes, leaving 4,312 before stack. The gap-filled raw
binary was removed. Fixture source SHA-256:
`47d3c44f7c79df23f58d73800021675dcea923d328b3f659ff61ee53c65efbab`.
This snapshot predates the driver's later busy-callback checks and still omits
the parser and mode connections; it is not a final firmware measurement.

With the busy-callback and queue-reset checks retained, the latest diagnostic
has 247,208 low-code bytes, 4,036 initialized bytes and 67,136 high-code bytes.
Static RAM is 93,992 bytes, leaving 4,312 before stack. The raw binary again
filled the protected gap with zeros and was deleted. Fixture source SHA-256:
`2cfbe963beae737d9956be4af368827b6eca76a982ff63464c5fd05699648f79`.
This excludes the unfinished parser and mode wiring and does not prove stack,
timing, recovery or a safe update method.

After moving the clock, transport queue and driver storage into the mode-owned
object, the synthetic fixture has 247,288 low-code bytes, 4,036 initialized
bytes and 67,176 high-code bytes. Static RAM is 93,972 bytes, leaving 4,332
before stack. The raw binary again zeroed the protected gap and was removed.
Fixture source SHA-256:
`c325663186cc95e7c1c5552a0579c336cc9f010cbe8f400d6c35322f41bdccb3`.
It still lacks parser and mode wiring and is not an update artifact.

The synthetic product fixture retaining the opt-in parser capture and mode
clock workspace links with 248,752 low-code bytes, 4,036 initialized bytes and
67,068 high-code bytes. Static RAM is 94,000 bytes, leaving 4,304 bytes before
stack. Its raw binary again zeroed the protected gap and was deleted. Fixture
source SHA-256:
`0163fc226902793352057e72ef09ddb3fae64f9532968322c7d6eeada0b19a06`.
This diagnostic does not include the unfinished transport consumer or prove
stack, timing, hardware binding or a safe update path.

An intermediate fixture retaining the bounded capture queue service linked
with 248,192 low-code bytes, 4,044 initialized bytes and 67,592 high-code
bytes. Static RAM was 94,012 bytes, leaving 4,292 before stack. The generated
binary again zeroed the protected gap and was deleted. Fixture source SHA-256:
`98c24075d33cc1714262336e71fcd90cf454d46efc56f52cd83d2f96c0ac51a4`.
This snapshot predates the pending-pulse ordering guard. It is diagnostic only.

With the pending-pulse ordering guard, the synthetic fixture linked with
248,200 low-code bytes, 4,044 initialized bytes and 67,592 high-code bytes.
Static RAM was 94,004 bytes, leaving 4,300 before stack. The raw binary again
zeroed the protected gap and was deleted. Fixture source SHA-256:
`9e9bcc63b73afb45573fc11cc3116f542ca714a6bbcbbab6bd28d3feb711e1be`.
This remains a link-only snapshot without qualified installation, stack or
timing evidence.

The later ownership and control-transition fixture linked with 248,408 bytes
of low code, 4,036 initialized bytes and 67,416 bytes of high code. Static RAM
was 93,996 bytes, leaving 4,308 before stack. The generated raw binary zeroed
the protected gap and was deleted. Fixture source SHA-256:
`4a9ac76bb5b2610823692d33a538a2dcd351bebf528d111c85d4c89822bf45b8`.
This is a synthetic diagnostic, not an installation or timing qualification.

After the asynchronous and surface-loop fences, the diagnostic fixture linked
with 247,448 bytes of low code, 4,036 initialized bytes and 68,468 bytes of
high code. Static RAM was 93,984 bytes, leaving 4,320 before stack. The raw
binary zeroed the protected gap and was deleted. Fixture source SHA-256:
`e05dd5360e7080f832635f84da55ab302f330562426b4da3efbaa79ed1bf8418`.
The remaining stack, real-time, hardware and safe installation gates are open.

With the timestamp-horizon helper retained, the synthetic fixture linked with
248,648 low-code bytes, 4,028 initialized bytes and 67,312 high-code bytes.
Static RAM was 93,992 bytes, leaving 4,312 before stack. The raw binary again
zeroed the protected gap and was deleted. Fixture source SHA-256:
`77d8f2a6dd507d58759162fef1f0f779b210a8f890d36773bb2054094339901d`.
The target image and physical resource margins remain unqualified.

The isolated MIDI timeline coordinator is retained in a later diagnostic link:
247,488 low-code bytes, 4,044 initialized bytes and 69,216 high-code bytes.
Static RAM was 94,004 bytes, leaving 4,300 before stack. The raw image again
zeroed the protected gap and was deleted. Fixture source SHA-256:
`e96093232c3f8f8c01d43f0d28d5aee8d16ddfbc999d6eb837e9d183149c41e7`.
The coordinator is not connected to production transport or the surface loop;
this link is not a safe or qualified product image.

After the future-event timeline adjustment, the synthetic link contains
248,024 low-code bytes, 4,036 initialized bytes and 68,764 high-code bytes.
Static RAM is 93,992 bytes, leaving 4,312 before stack. The raw image zeroed
the protected gap and was deleted. Fixture source SHA-256:
`5b6895b66deb6438e138afb46020d03861db69f5fd295c5967fde19aff58991a`.
This remains a diagnostic with no qualified updater, bus binding or stack and
timing measurement.

An intermediate fixture retaining the explicit loss-recovery operation linked
with 250,208 low-code bytes, 4,044 initialized bytes and 66,756 high-code bytes.
Static RAM was 94,008 bytes, leaving 4,296 before stack. Its raw image zeroed
the protected gap and was deleted. Fixture source SHA-256:
`02f0e3a56544a9a8a4f2b75ae5e1ec482439fc67d1bcabeb2220d7296fa8b76a`.
This predates the later pending-output-transport guards and remains a synthetic,
non-installable measurement.

With pending outgoing-transport guards, a subsequent synthetic link contains
249,136 low-code bytes, 4,036 initialized bytes and 67,832 high-code bytes.
Static RAM is 93,996 bytes, leaving 4,308 before stack. The raw image zeroed
the protected gap and was deleted. Fixture source SHA-256:
`9f5c1f817fe768d2fb563489bd07108ab5176ebab28d04e5654e25030765fba5`.
This snapshot predates additional capture ownership guards and is not a safe
firmware installation or a physical resource qualification.

The current synthetic fixture with capture ownership guards contains 249,744
low-code bytes, 4,036 initialized bytes and 67,368 high-code bytes. Static RAM
is 94,000 bytes, leaving 4,304 bytes before stack. The raw binary zeroed the
protected gap and was deleted. Fixture source SHA-256:
`443cfcc7efca9e226f2f4385e9936fa7374efb416f25e5325ec1859a333ccd8b`.
It does not establish a qualified bus, updater, stack margin or real-time
performance.

With the surface loop respecting an attached MIDI clock, the synthetic fixture
links with 249,536 low-code bytes, 4,036 initialized bytes and 67,668 high-code
bytes. Static RAM is 93,996 bytes, leaving 4,308 before stack. The raw binary
zeroed the protected gap and was deleted. Fixture source SHA-256:
`f11ac57e65870d16d9a518796dbf175d0bf1b1d23a569572967d0c744fe7b44e`.
This is not a completed product image or a qualified update and timing result.

With mode-level loss handling and its readout retained, the synthetic link
contains 250,320 low-code bytes, 4,028 initialized bytes and 67,288 high-code
bytes. Static RAM is 94,004 bytes, leaving 4,300 before stack. The generated
raw image zeroed the protected gap and was deleted. Fixture source SHA-256:
`8d473c25bb722fb12c1fbdf27ba481c3704cf268a9fcf5ecc898a67f218ce612`.
This remains a link-only diagnostic, not a qualified product or updater.

With surface reentry guards retained, the synthetic fixture links with 250,432
low-code bytes, 4,036 initialized bytes and 67,532 high-code bytes. Static RAM
is 93,996 bytes, leaving 4,308 bytes before stack. The raw image zeroed the
protected gap and was deleted. Fixture source SHA-256:
`e5c3264c3e9af6bd49a30adcb6d59c6965e1f578830ae8987fd8d71f8c26d5bf`.
No physical stack, bus, timing or installation safety has been established.

An intermediate restart-latch fixture linked with 249,760 low-code bytes,
4,044 initialized bytes and 68,556 high-code bytes. Static RAM was 93,984
bytes, leaving 4,320 before stack. The raw binary zeroed the protected gap and
was deleted. Fixture source SHA-256:
`15e47c55ac4ab0026d33acda796f8dcb6879f8176ea65d682c493949cf39a213`.
It predates the later recovery test refinement and is not an installable image.

With the reentrant generator-reset guard, the synthetic fixture links with
250,728 low-code bytes, 4,036 initialized bytes and 67,660 high-code bytes.
Static RAM is 93,992 bytes, leaving 4,312 before stack. The raw binary zeroed
the protected gap and was deleted. Fixture source SHA-256:
`ac0dffea6d45c552e9ef47c091bde3b87048681a26314811a4699a29a96f53b7`.
The product binding, updater, stack margin and physical timing are unqualified.

With the stopped-source timestamp fence, the synthetic fixture links with
251,408 low-code bytes, 4,044 initialized bytes and 66,944 high-code bytes.
Static RAM is 94,000 bytes, leaving 4,304 before stack. Fixture source
SHA-256: `6c85acf124143aee11ee225107b7f17750a650a90db698beef8cc50d876bc222`.
The raw binary zeroed the protected gap and was deleted. This is link-only
evidence, not a qualified product, updater, stack budget or physical test.

With the post-callback queue timestamp recheck, the synthetic fixture links
with 251,216 low-code bytes, 4,044 initialized bytes and 67,260 high-code
bytes. Static RAM is 94,004 bytes, leaving 4,300 before stack. Fixture source
SHA-256: `76c479ded1582596eb00f523fef20787263347fbc5c63611e3b222d8093c0354`.
The raw binary zeroed the protected gap and was deleted. The link does not
qualify the product binding, updater, stack margin or physical timing.

With queued-restart clock retention, the synthetic fixture links with 249,720
low-code bytes, 4,044 initialized bytes and 68,688 high-code bytes. Static RAM
is 94,000 bytes, leaving 4,304 before stack. Fixture source SHA-256:
`5fd2403144f21db25510f3030878a116a43db0e9a00361aaf4788210cf240e59`.
The raw image zeroed the protected gap and was deleted. This remains a
link-only diagnostic, not an installable or hardware-qualified firmware.

With LFO transport-signal preflight, the synthetic fixture links with 251,664
low-code bytes, 4,044 initialized bytes and 66,848 high-code bytes. Static RAM
is 94,008 bytes, leaving 4,296 before stack. Fixture source SHA-256:
`43c0fcfd47e6cbfde868c8ea88109f20da817024da850d1af888130bbb22799d`.
The raw image zeroed the protected gap and was deleted. Stack, timing, product
binding and a safe update route remain unqualified.

With serial-read timestamp capture, the synthetic fixture links with 251,688
low-code bytes, 4,044 initialized bytes and 66,848 high-code bytes. Static RAM
is 94,008 bytes, leaving 4,296 before stack. Fixture source SHA-256:
`4b3285c908005df04bc79193f773c14d18689a253a1dd06136830aa50bb5a13c`.
The raw binary zeroed the protected gap and was removed. This remains a
link-only diagnostic, with no qualified stack, timing, bus or updater.

With synchronized LFO validation, the synthetic fixture links with 248,952
low-code bytes, 4,044 initialized bytes and 69,840 high-code bytes. Static RAM
is 94,012 bytes, leaving 4,292 before stack. Fixture source SHA-256:
`4dc5ba2475bfcd9d6346858b7fbaff0dc3d73d5edcf5f65393b0ae76089e9f0a`.
The raw binary zeroed the protected gap and was removed. This does not qualify
the physical binding, update route, stack margin or timing.

With the reentrant Start guard, the synthetic fixture links with 251,184
low-code bytes, 4,044 initialized bytes and 67,664 high-code bytes. Static RAM
is 94,012 bytes, leaving 4,292 before stack. Fixture source SHA-256:
`6d2a72febb2dc0d6734c9cdc5e71f657f17941bf102091e8c1ff2ef9dc0439a1`.
The raw binary zeroed the protected gap and was removed. This is not an
installable or hardware-qualified firmware.

With variable-duration virtual pulses, the synthetic fixture links with
249,840 low-code bytes, 4,028 initialized bytes and 69,004 high-code bytes.
Static RAM is 93,976 bytes, leaving 4,328 before stack. Fixture source SHA-256:
`6f3cf2b766bbe9edab63e58b8f4822bd1de48f7ce93e26be21ab8a7227fbdf6c`.
The raw image zeroed the protected gap and was removed. The link alone does not
qualify the product, update route, stack or timing.

With the Crow clock duration calculation added, the synthetic fixture links
with 249,832 low-code bytes, 4,036 initialized bytes and 69,004 high-code
bytes. Static RAM is 94,008 bytes, leaving 4,296 before stack. Fixture source
SHA-256: `c68f24ac0ebb6c6a1494b5c91502dd38fa3c4499f4549459cf2dcf2ff19f11a1`.
The duration calculation has no production caller yet and is not retained in
this link, so these figures do not include its eventual code footprint. The
raw image zeroed the protected gap and was removed.

A separate synthetic fixture explicitly retains the Crow clock calculation.
It links with 252,096 low-code bytes, 4,052 initialized bytes and 66,732
high-code bytes. Static RAM is 94,008 bytes, leaving 4,296 before stack.
Fixture source SHA-256:
`8d804b4950bccb528e79dfffed5e64d024f1954acb95b7726bffb4e82c0e0f8b`.
The extra fixture call and volatile inputs affect the linked size. ARM
instruction-level emulation of its isolated wrapper matches all 2,784 source
cases and observes at most 52 stack bytes and 1,092 instructions, excluding
interrupts and the rest of the firmware. The raw binary was removed because it
zeroed the protected gap. This is not a firmware image or timing qualification.

With virtual-pulse fault cleanup, the retained-clock diagnostic links with
252,304 low-code bytes, 4,044 initialized bytes and 66,840 high-code bytes.
Static RAM is 94,016 bytes, leaving 4,288 before stack. Fixture source SHA-256:
`5f9d5fa53f8727545da45e047bb3f25daed91113fae7c1a8bf896ff7e42a56c6`.
The raw binary zeroed the protected gap and was removed. This remains an
unqualified link fixture with no established physical update path.

With virtual-pulse stop cancellation, the retained-clock diagnostic links
with 250,624 low-code bytes, 4,044 initialized bytes and 68,232 high-code
bytes. Static RAM is 94,000 bytes, leaving 4,304 before stack. Fixture source
SHA-256: `0e23dad4f67bea165d296edfdfddbdd130a9b8b7f1bc5c88fb91b8d762e15611`.
The raw binary zeroed the protected gap and was removed. This is link-only
evidence, not an installable or hardware-qualified firmware.

The isolated storage-backed clock timer queue was retained for the following
diagnostic with simulated store callbacks, along with the existing product,
MIDI-clock and Crow calculation fixtures. It links with 253,536 low-code
bytes, 4,060 initialized bytes and 66,780 high-code bytes. Static RAM is 94,060
bytes, leaving 4,244 before stack. Fixture source SHA-256:
`2f27ce319f7d1729db50ff12b2996b38f5387a59281c76b0b065de8128637d8e`.
At a simulated 7,333-record capacity, instruction-level emulation observed
10,554 instructions and 168 stack bytes for a worst-path insertion, and
16,367 instructions and 200 stack bytes for a worst-path expiration. The fake
store performs no SPI, and the figures exclude interrupts, real storage timing,
the rest of the firmware and any production timer-owner or storage allocation.
The raw image zeroed
the protected gap and was removed. This is not a flashable product.

The later simulated-store diagnostic additionally retained the experimental
asynchronous timer queue. Its isolated source snapshot SHA-256 was
`13ed3b09bad3be4b2b895695dbcabea4a3f9edec46a98fba328fa34c82ae35d2`.
It linked 321,300 bytes of code and read-only data, 4,060 initialized bytes,
and 89,964 BSS bytes, leaving 4,280 bytes of the Due's 98,304-byte SRAM
before stack and interrupt usage. The isolated asynchronous insertion wrapper
used 224 bytes of stack in Unicorn for the tested synthetic counts, including
7,332 and 536,870,910 existing records. These measurements exclude real SPI,
interrupts, other call chains, and the product's complete storage owner. The
fixture removes its unsafe raw split-bank binary and must not be installed.

A follow-up diagnostic retained both asynchronous insertion and expiration;
its source snapshot SHA-256 was
`fd09c697bce623ac13256bcce4f4042726ee407d5aa39636ecc9a0409c49f149`.
It linked 321,868 bytes of code and read-only data and 94,024 bytes of static
RAM, again leaving 4,280 bytes before stack. The simulated ARM wrappers used
248 bytes of stack at the synthetic counts tested. This remains a link and CPU
simulation, not a real-time, physical-store, or installation qualification.

A subsequent link included a real 800-byte transient RAM timer backing region
in the synthetic product fixture, source snapshot SHA-256
`f72eb00e3413f780c35bd6ba0a4b62a096b723b6d1bb3d90f32695de1f989735`.
Its low-bank load was 255,408 bytes of executable data plus 4,060 bytes of
initialized data, leaving 2,676 bytes of that 262,144-byte bank. It used
94,828 static RAM bytes, leaving 3,476 bytes before stack and interrupts. The RAM-backed insertion diagnostic used 288 stack bytes in
Unicorn at 0, 1, and 99 existing synthetic deadlines. The 99-deadline run
executed 9,534 instructions including filling the fixture buffer. This is not
a per-poll measurement, a cycle count, or a full-system stack or timing
qualification. The resulting raw image was removed and is not installable.

An additional fixture retained the experimental constant-tempo pulse-time
helper alongside the 800-byte clock store; source snapshot SHA-256
`4dcfdd5feba683e905ebf89963c9fe6f0fac04fde7abc99db0e8208fc4f98da9`.
Its static RAM was 94,852 bytes, leaving 3,452 bytes before stack. The isolated
ARM wrapper used 184 bytes of stack; reconstructing 96 nominal crossings in
one wrapper run executed 68,648 instructions including setup and checking.
This is not a cycle count or an integrated timing budget. The raw binary was
removed and must not be flashed.

The following ARM fixture additionally checks each reconstructed timestamp for
96 crossings at 120 BPM. Its source snapshot SHA-256 was
`ec502692ae9cc3fca42eabc0698c97449500ef4e566037249a9368d5e92dbd0f`.
Its low-bank load totals 257,796 bytes, leaving 4,348 bytes in that bank; it
uses 94,844 bytes static RAM, leaving 3,460 bytes before stack. The isolated
wrapper takes 184 bytes of stack and 75,949 simulated instructions for that
one-second scenario, including its independent timestamp checks. These values
are diagnostic only and do not establish playback timing. The raw split-bank
image was removed.

After correcting the fractional-boundary error, the diagnostic fixture with
the explicit regression case used source SHA-256
`16d7ac578755beb8bb40998afe77c86fa49a8c22c5039c004349c15059f2dbc7`.
Its static RAM was 94,856 bytes, leaving 3,448 bytes before stack. The ARM
wrapper used 192 bytes of stack in simulation. The explicit rounding regression
executed 2,407 instructions, while 96 crossings plus independent checks used
210,965 instructions. This increased work is not a cycle count or a proven
playback budget. The split-bank binary was removed and is not installable.

A later fixture retained the isolated pulse-interval queue with two static
slots as well as the 800-byte virtual clock store. Its source SHA-256 was
`634ff6dbb3c69fc607ee94d39ab2ab5aac26cd18f6568026c9036367eec63552`.
It used 94,924 bytes static RAM, leaving 3,380 bytes before stack and
interrupts. A simulated wrapper that enqueued and committed 28 pulses across
two tempo intervals used 248 bytes of stack and executed 63,795 instructions.
This does not select a production queue capacity or establish real-time
performance. The unsafe split-bank binary was removed.

The subsequent interval-queue fixture includes the half-cycle window guard.
Its source SHA-256 was
`314b98f2ff9c7a5a4be811c8f91e5ba3f827c002df69e3b2140f3b6587a97386`.
It used 94,928 bytes of static RAM, leaving 3,376 bytes before stack and
interrupts. The isolated 28-pulse queue wrapper used 248 bytes of stack and
63,800 simulated instructions. These figures do not qualify queue capacity,
real-time behavior, full stack use, or installation. Its raw binary was removed.
The target symbol table assigns 80 bytes to the two interval slots, or 40
bytes per slot in that fixture. At unchanged layout, raising this particular
array from two slots to 100 would add 3,920 bytes, exceeding the 3,376 bytes
left before stack. This is a diagnostic arithmetic comparison, not a final
architecture or a measurement of any external-memory implementation.

The retry-aware queue diagnostic, source SHA-256
`37333d4463358ac65cbdd5be18fa7ee81cc084f0f42492ca9f1609c46c06b871`,
includes a simulated half-cycle FULL, drain, and successful retry. Its static
RAM was 94,924 bytes, leaving 3,380 bytes before stack and interrupts. The
isolated queue wrapper used 264 bytes of stack and 70,060 simulated
instructions including setup and checks. It is not a full-system timing or
stack qualification, and its unsafe raw binary was removed.

Retaining the experimental internal-clock owner in the earlier diagnostic
layout exposed a real placement failure. Source SHA-256
`a7ef300367893abbf06fe396b6dd52aedcc9cc75a3b3f5fe6db05b4b35321ebf`
produced an initialized-data load from `0xbf4b0` through `0xc048b`, extending
1,164 bytes into the protected region. `inspect-split` rejected it and the
runner deleted the raw binary. This is a synthetic, non-installable build;
the required owner cannot be claimed to fit that layout. A revised diagnostic
placement moves the standalone clock and timestamp functions to the high bank;
that layout and its target execution are being checked separately.

The same owner fixture linked without crossing the protected gap after moving
the diagnostic clock, pulse-time, and interval-queue functions to the high
bank. Its source SHA-256 remained
`a7ef300367893abbf06fe396b6dd52aedcc9cc75a3b3f5fe6db05b4b35321ebf`;
the revised diagnostic linker SHA-256 was
`ae0f04fb91e140bfc36e18f92596f383984888a3ae42ae7c595b4ba26281b969`.
Its low-bank loads total 259,180 bytes, leaving 2,964 in that bank. It used
94,940 bytes static RAM, leaving 3,364 before stack. An isolated ARM
wrapper covering 28 pulses and a deferred tempo change used 544 bytes stack
and 97,809 simulated instructions. This is not a measured full-system stack,
real-time budget, safe updater, or installable firmware. The raw binary was
removed.

A later clock-owner diagnostic includes the recoverable backlog scenario.
Its source SHA-256 was
`ca40831fd40e329532dcb6780811d971425e1b1e4185ea1deeeccb5f76ed5d66`;
the diagnostic linker SHA-256 remained
`ae0f04fb91e140bfc36e18f92596f383984888a3ae42ae7c595b4ba26281b969`.
It used 94,948 bytes static RAM, leaving 3,356 bytes before stack. The isolated
ARM wrapper used 496 bytes of stack and 133,365 simulated instructions for
its combined tempo and backlog scenarios. These are not complete system stack
or timing measurements. The raw split-bank image was removed.

The first event-boundary clock diagnostic used source SHA-256
`084652f3519f3c18facba5343f30d47e231e2de248571163f0bf89807668f278`
and diagnostic linker SHA-256
`ae0f04fb91e140bfc36e18f92596f383984888a3ae42ae7c595b4ba26281b969`.
It used 94,916 bytes static RAM, leaving 3,388 bytes before stack. The
isolated wrapper used 600 bytes stack and 300,859 simulated instructions for
its combined tempo, backlog, and event-boundary scenarios. These figures do
not qualify production stack, physical timing, or installation; the unsafe
raw binary was removed.
In that fixture the timed owner is local to the diagnostic wrapper rather than
a retained product object. The static-RAM number therefore must not be read
as including the final owner's persistent allocation; the measured wrapper
stack includes its local instance. A product layout needs a fresh link and
whole-call-chain stack analysis.

A separate, not-yet-adopted borrowed-clock prototype was also linked and
simulated. Its source SHA-256 was
`46a126f9f6b238b849776caf2e193b780f812d204d4bf05e5d6ae354be68a5a3`;
the diagnostic linker SHA-256 was
`ae0f04fb91e140bfc36e18f92596f383984888a3ae42ae7c595b4ba26281b969`.
The fixture used 94,920 bytes static RAM, leaving 3,384 before stack. Its
isolated wrapper, including attach and detach, used 624 bytes stack and
327,239 simulated instructions. This does not qualify the eventual product
lifecycle, capacity, timing, or updater. The raw binary was removed.

The diagnostic with held-pulse tempo automation used source SHA-256
`ab349bb8d68562a4939af8990148cb971584f400140d74e6a1a7b313cb459a77`
and diagnostic linker SHA-256
`ae0f04fb91e140bfc36e18f92596f383984888a3ae42ae7c595b4ba26281b969`.
It used 94,952 bytes static RAM, leaving 3,352 bytes before stack. The
isolated wrapper, including its previous scenarios and the held-pulse tempo
case, used 672 bytes of stack and 347,864 simulated instructions. It is not a
complete system stack or timing measurement, and the raw image was removed.

The experimental event broker with selected-source identity checking was
retained in a diagnostic fixture, source SHA-256
`8d717af621e692e3bb9c06e48becd103d768d2e1a8c5ba90f16cd7bedfef4de9`
and diagnostic linker SHA-256
`f595cedfc1018b09af747b541d00e629e1097275c5f9e9e9b0e1174221416257`.
The fixture used 94,960 bytes static RAM, leaving 3,344 before stack and
interrupts. A two-source isolated ordering wrapper used 296 bytes of stack and
2,060 simulated instructions. It does not measure eight sources, callbacks,
production ownership, a complete stack, or real-time behavior. The raw
split-bank binary was removed.

The broker fixture with explicit abort and pending-event rechecks used source
SHA-256 `d634ff321ea4405d4c5447b81d67aa2ba944f5c13039fc01ae29999d6a005e83`
and diagnostic linker SHA-256
`f595cedfc1018b09af747b541d00e629e1097275c5f9e9e9b0e1174221416257`.
Its low-bank loads total 259,732 bytes, leaving 2,412 in that bank. It used
94,944 bytes of static RAM, leaving 3,360 bytes before stack and interrupts.
The isolated broker wrapper used 304 bytes of stack and 3,466 simulated
instructions for its small scenarios. These figures do not qualify full-system
timing, memory, or installation; the raw split-bank image was removed.

The isolated broker/timed-clock composition fixture used source SHA-256
`2431c28a99295c7308f79f698aadbe40ff703b4a5d7e17261031497ef7fb5a0c`
and diagnostic linker SHA-256
`f595cedfc1018b09af747b541d00e629e1097275c5f9e9e9b0e1174221416257`.
It used 94,964 bytes static RAM, leaving 3,340 bytes before stack. The isolated
composition wrapper used 696 bytes stack and 23,199 simulated instructions
for its success and guard scenarios. This is not a complete system stack or
real-time measurement; the raw split-bank image was removed.

The later fixture retaining the experimental ordered resume controller had
source SHA-256 `0b5093e9527b51eb700fdcf9598f39c93bb0bc8f081d1cc5d37532f456237407`.
With the previous diagnostic linker, its initialized-data load crossed the
protected boundary by 2,076 bytes; `inspect-split` rejected it and the builder
removed the raw binary. A diagnostic-only linker selector then placed the
controller's link probe and related functions in the high code region. With
linker SHA-256 `a8429a7d9230a5624ac9e875ead0fbe963e6061634b6c274eb5f9f2fcc1074f0be`
the protected-gap inspection passes, leaving 1,564 bytes in the low bank and
31,408 bytes in the high bank. Static RAM is 95,356 bytes, leaving 2,948 before
stack. These link-only numbers include synthetic reachability and do not prove
the complete product fits, has adequate stack, or can be installed safely.
The split binary was removed and the retained ELF must not be flashed.
