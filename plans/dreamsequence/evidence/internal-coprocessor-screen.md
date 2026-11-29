# Internal coprocessor feasibility screen

This is an unselected research option, not a wiring design, approved hardware
modification, implemented backend, or qualified firmware. It was considered
because added storage alone does not solve the experimental SAM3X code and RAM
overflows. It would place a second microcontroller inside the instrument and
keep the existing SAM3X responsible for scanning, LEDs, MIDI and update recovery.
Dreamsequence execution and its storage would move to the added controller. No
external computer or sound generator would be needed beyond the user's synth.

The [Raspberry Pi Pico 2 documentation]( https://www.raspberrypi.com/documentation/microcontrollers/pico-series.html?pseSrc=pgIntroPiPico )
lists an RP2350 board with 520 kB SRAM and 4 MB onboard flash. Its
[datasheet]( https://pip-assets.raspberrypi.com/categories/1005-raspberry-pi-pico-2/documents/RP-008299-DS-3-pico-2-datasheet.pdf?disposition=inline )
describes flash execution in place and 3.3 V GPIO. The board is an example for
screening, not a selected part or proof it physically fits LNL 00574. The
manufacturer's [serial list]( https://www.rogerlinndesign.com/where-to-buy/buying-used )
places LNL 00574 in 2016, but does not establish its current circuit revision,
free pins, power headroom or internal mounting space.

The manufacturer's [repair FAQ]( https://www.rogerlinndesign.com/support/support-linnstrument-faqs )
distinguishes LinnStrument 200 units with serials LNL00699 and lower from
LNL00700 and higher for the USB connector: the earlier units use a
surface-mount jack. LNL00574 falls in the earlier serial range. This is a
service distinction, not confirmation of the installed main-board revision,
available electrical connections, or an upgrade procedure. A design based on
later-board pictures or the current disassembly video must not be presumed to
match this particular unit. The same FAQ cautions that the sensor connectors
are not intended for repeated removal. No unit has been opened or modified.

For comparison only, counting 520 KiB as 532,480 bytes, one illustrative
31-byte event representation for all 15,360 events, 8,064 four-byte chords,
and 672 bytes of basic grids total 509,088 bytes. This would leave 23,392 bytes
for everything else, including stack, runtime, buffers, parameters, indices and
interrupt state. The representation is not a complete verified codec, and no
link map or stack measurement exists for this architecture. Four MB of nominal
flash cannot all be treated as song storage: firmware, save recovery, erase
granularity and updates also require space. Flash operations while executing
from that same device need explicit scheduling and timing qualification.

Another screening candidate is ESP32-S3-WROOM-1-N16R8. Its manufacturer's
[module datasheet]( https://documentation.espressif.com/api/resource/doc/file/3yD6w5Y5/FILE/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf )
lists 16 MB flash and 8 MB PSRAM on the module. For scale only, two copies of
the experimental 510,425-byte DST5 song total 1,020,850 bytes, leaving
7,367,758 bytes out of an assumed 8 MiB before all other RAM use. This is not
a memory ledger or evidence that the current song representation, firmware,
stack, code execution and update images fit together. The module is not a
drop-in replacement for the LinnStrument controller and has not been selected
or built into the port.

The extra memory is not a real-time solution by itself. Espressif's
[external RAM documentation]( https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/external-ram.html )
says that PSRAM is inaccessible when flash cache is disabled. Its
[flash concurrency guidance]( https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/spi_flash/spi_flash_concurrency.html )
describes default flash operations suspending tasks and disabling non-IRAM-safe
interrupts; alternative execution and suspend modes have conditions and have
not been qualified here. Reliable clock, notes, communications and recovery
while saving need an actual design and measured worst-case behavior. The
[hardware guidelines]( https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html )
recommend a 3.3 V supply capable of at least 500 mA for the chip's single-supply
design. This is a supply-design recommendation, not a measured draw for the
proposed configuration. LinnStrument's available internal power headroom is
unknown, so neither USB power compatibility nor a safe connection is assumed.

The existing source runs tightly inside the SAM3X firmware and is not an
RP2350 build. A real design must split the engine from instrument adapters,
define bounded and ordered touch/LED/MIDI/clock messages with acknowledgements
and safe note-off behavior, recover from disconnection and partial resets,
provide two-device firmware updates and song backup, and pass complete host,
target and physical tests. The existing MRAM/NOR experimental software cannot
simply be declared to run there. If standalone nonvolatile workspace is needed,
the cited [Infineon 16-Mbit F-RAM]( https://www.infineon.com/assets/row/public/documents/10/49/infineon-cy15b116qn-40bkxie-datasheet-en.pdf )
is a 2 MiB SPI device in a fine-pitch BGA; it is not a demonstrated easy
hand-installable solution.

Before selecting any internal processor, establish actual board revision,
electrical connection points, independent power/reset behavior, available
current, enclosure clearance and a serviceable installation. Reading firmware
pin names or an Arduino Due pinout does not establish a free physical pad on
this LinnStrument. The user has not approved opening or modifying the unit.

## Cross-compilation screen, 2026-11-25

An isolated Arduino ESP32 3.3.12 build used selected sequence, theory, mask
and transform files from the panel-trigger candidate, with a stub MIDI sink.
It is a probe, not the complete engine or instrument firmware. An initial
successful link did not establish a memory fit: the compiler optimized away
the nominal 510,425-byte song buffer. When the buffer was made volatile so
that it must be retained, the link failed with internal DRAM overflow by
244,664 bytes (`esp32-probe-static-retained.log`).

The installed core's PSRAM-enabled configuration does not enable
`CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY`; consequently its
`EXT_RAM_BSS_ATTR` expands to nothing and this buffer lands in internal BSS.
This is a limitation of this core configuration, not proof that the hardware
cannot use external RAM. A custom ESP-IDF configuration is being evaluated.
The probe has not run on any hardware, and no connection, timing or complete
product memory budget has been verified.

The follow-on ESP-IDF 5.5.5 cross-build (commit
`b774170ff46c393eeb5e495ea37936038d3f4f4f`) succeeded with octal PSRAM and
`CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y`. The linker map places the
retained `probeSong` at `0x3c030000` in `.ext_ram.bss`, with size `0x7c9d9`
(510,425 bytes). The entire external BSS section is 510,428 bytes. The probe
application image is 204,128 bytes, and its `.dram0.data` and `.dram0.bss`
sections are 13,244 and 7,424 bytes respectively; these are not a complete
internal-memory or stack budget. See `esp32-idf-psram-build.log`; the source,
configuration, ELF and linker map are under `build/esp32-probe/idf-project/`.
The generated `main/src/probe.cpp` SHA-256 is
`1ab57cb2b3312f8648ea61a712a2f47f387f5978e2d3446e0d19db91809b3bf6` and
the generated `sdkconfig` SHA-256 is
`79e8d32671df7011638814f95e0185467f35c387d7e695b8f437c9cc51c80a2f`.
This confirms link-time placement for a small selected-code probe only. It does
not demonstrate PSRAM initialization, note timing, actual save behavior,
full-port fit, or two-processor integration. Do not flash the probe.

## Larger engine cross-build

An Arduino ESP32 3.3.12 sketch in
`build/esp32-probe/sketch/ds_engine_probe/` compiles a larger selection of the
root engine, including its clock, runtime, sequence, harmonizer, MIDI note
handling and LFO sources. Its MIDI queue and device mode are deliberately
stubbed; the selected virtual-bank-clear source is truncated to the guard
functions needed by this probe. This is not a complete engine, a functioning
MIDI route or a product. The compile succeeded with 288,307 reported program
bytes and 28,964 reported static RAM bytes (`esp32-engine-probe-fourth.log`).
Symbol inspection confirms the 6,896-byte `probeEngine`, `dsEngineInit`,
`dsEngineService` and `dsRuntimeService` are present in the linked ELF. The
engine and MIDI source copies match the corresponding root files; their
SHA-256 hashes are `eb302fefb37b1d13b1d10b5d26bec6afa7c144745bea66c363efda126c9cebcd`
and `07fa211d2c59a401c97ed7e982f1eb5aade8f4944047813cc4940450012e9a73`.

This build uses the Arduino configuration and has no large external-RAM song
buffer. The separate ESP-IDF PSRAM result above cannot be added to its reported
sizes as though they were a combined link. Neither sketch has been run on
hardware, and neither demonstrates storage, UI, communication, real-time
behavior or full feature parity. Do not flash either probe.

## Combined engine and external-RAM link

Using the generated translation unit from the larger Arduino sketch, an
isolated ESP-IDF build now links the same selected engine code with two
retained 510,425-byte buffers in external BSS. The generated probe substitutes
ESP-IDF timing and retains the same stub MIDI queue; it is not a full port.
The link succeeds (`esp32-idf-engine-psram-build.log`). Symbol inspection shows
`probeSongs` is 1,020,850 bytes at `0x3c030000`, `probeEngine` is 6,896 bytes,
and `dsEngineInit`, `dsEngineService` and `dsRuntimeService` are retained.
The external BSS section is 1,020,852 bytes, internal `.dram0.data` is 13,244
bytes, `.dram0.bss` is 9,288 bytes, and the probe application image is 226,864
bytes. These section figures do not include all stack, framework and runtime
requirements. Source and configuration are in
`build/esp32-probe/idf-engine-project/`; SHA-256 for `main/src/probe.cpp` is
`ec98c1192e51be65ad184b1780c33f9a1cc3903ea833669bae8b337e8f2d281c`.

The buffers are only arrays of the right size; they are not connected to the
song implementation and do not provide persistence. The build has not run on
an ESP32 or LinnStrument, and its stub queue cannot output MIDI. Full feature
fit, clock behavior, nonvolatile storage, interprocessor communication and
physical integration remain unproven. Do not flash this probe.

## ESP32-S3 emulated playback

Espressif's [QEMU documentation]( https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/esp32s3/README.md )
describes octal PSRAM emulation and the `-m` memory-size argument. An isolated
ESP-IDF 5.5.5 test build ran under the Espressif QEMU fork with 8 MiB of
emulated octal PSRAM. The log reports PSRAM initialization and its built-in
memory test passing. The test wrote and read the first and last byte of each of
two 510,425-byte buffers. It then initialized the selected engine, configured
three sequence tracks and advanced the simulated clock twice. A capturing
queue stub observed the expected three note-on and three note-off messages;
the engine reported zero active notes. The test emitted `DS_ENGINE_QEMU_PASS`
(`esp32-qemu-engine-run.log`).

This exercises actual Xtensa instructions and emulated external memory, but
not an ESP32 board, physical MIDI or LinnStrument. The queue accepts messages
unconditionally and is not a production bridge. It covers one playback trace
and four buffer locations, not full RAM, song storage, timing, recovery or
feature parity. The test source is in `build/esp32-probe/idf-engine-qemu/`;
`esp32-qemu-engine-test.patch` and its hash manifest reproduce the source
delta against the combined-link probe. No instrument was connected.

As a sensitivity check, setting the three sequence rows to zero made the same
emulated test report `DS_ENGINE_QEMU_FAIL count=0`
(`esp32-qemu-engine-mutant-run.log`). The original source was restored to the
manifest hash, rebuilt, and reported `DS_ENGINE_QEMU_PASS count=6` again
(`esp32-qemu-engine-restored-run.log`). QEMU remains running after the test
application returns; both bounded runs ended with the expected timeout status
124 after their reported results. This mutation checks the presence of the
notes, not timing, every note value, or full instrument behavior.

The follow-on emulated test uses the root's actual 31-byte event and 4-byte
chord codecs with the external buffers. It writes and reads two independently
populated copies of all 15,360 event slots and 8,064 chord slots, checking the
selected record fields and masks, and repeats the six-message playback trace.
QEMU emitted `DS_CAPACITY_QEMU_PASS events=15360 chords=8064 copies=2` and
`DS_ENGINE_QEMU_PASS count=6` (`esp32-qemu-capacity-run.log`). The test source
delta and hashes are `esp32-qemu-capacity-test.patch` and its manifest.
This is a codec and volatile-memory test: it does not exercise the actual song
store, all possible event values, semantic parameter validation, saving,
recovery, real-time playback during this loop, or physical hardware.
An injected write alias that directed both event copies to the first buffer
made the capacity check fail (`esp32-qemu-capacity-mutant-run.log`). After
restoring the manifest-matched test source, rebuilding, and rerunning, both
capacity and playback checks passed (`esp32-qemu-capacity-restored-run.log`).
Both QEMU processes were stopped by their configured timeout after the test
result; exit status 124 reflects that timeout.

## Emulated NOR save and interrupted-write recovery

An isolated ESP-IDF test binds the root's existing `dsNorWrite`, `dsNorScan`
and header code to synchronous `esp_partition` callbacks for a dedicated
1 MiB test partition in the QEMU flash image. It saves a 510,425-byte
record-filled test buffer, scans it, starts saving a different buffer to the
other bank, and abandons the in-memory write state after at least 255,212
payload bytes, before the commit marker. A fresh scanner selects the first
generation. The test then completes the second save, rescans both banks, and
selects generation 1 with the second buffer's CRC. QEMU emitted
`DS_NOR_QEMU_PASS` after the existing capacity and playback checks
(`esp32-qemu-nor-run.log`). The source and custom partition changes are
`esp32-qemu-nor-test.patch` and its hash manifest; the patch dry-runs against
the capacity-test project.

This test abandons software state within one emulated boot; it is not an
actual reset or power cut. The buffers contain event/chord test records, not a
complete valid DST5 song, and the partition adapter is synchronous test code,
not a production driver. Flash erases and writes can suspend time-critical
work; no concurrent playback, timing, wear, physical flash or board wiring
is validated here. The two-bank mechanism is promising evidence for this
scenario, not proof of product persistence or release readiness. The QEMU
process was stopped by its timeout after reporting the result.

The follow-on `idf-nor-reboot-qemu` test performs actual `esp_restart()` calls
inside the emulator. On a fresh emulated flash image, it commits the first
510,425-byte test buffer, abandons the second write after its completed
payload programs but before its header/commit, and restarts. On the next boot
the existing scanner validates and selects generation 0; the test also checks
that the second bank has programmed payload and an erased commit byte. It then
completes the second write and restarts again. The third boot validates and
selects generation 1. The log shows `DS_REBOOT_STAGE1_INTERRUPTED`,
`DS_REBOOT_STAGE2_RECOVERED`, `DS_REBOOT_STAGE2_COMMITTED`,
`DS_REBOOT_STAGE3_RECOVERED`, and `DS_NOR_QEMU_PASS`
(`esp32-qemu-nor-reboot-run.log`). The source delta and hashes are
`esp32-qemu-nor-reboot-test.patch` and its manifest, dry-run against the
previous test project. The emulator was stopped by its timeout after success.

These are software resets in emulation after completed flash operations, not
physical power cuts during program/erase or testing of analog brownout. The
payload still is not a complete song, the flash callbacks are synchronous,
and neither playback continuity nor device integration is demonstrated.

## Provisional DST5 fixtures across emulated restarts

The existing `ds_song_event_lease_pins_backing_and_metadata_until_release`
desktop integration test generated two distinct 510,425-byte DST5 fixtures.
Both runs completed 79,625 checks, including `dsSongInspectService` accepting
the generated song (`qemu-dst5-{fixture,alternate}-test.log`). The fixtures
differ in MIDI harmonizer dynamics, 31.25 versus 32.25. They are stored as
`qemu-dst5-{fixture,alternate}.bin.gz`; the test-only fixture generator delta
and hashes are `dst5-fixture-generator.patch` and its manifest. DST5 is the
current provisional schema, not proof of full upstream song parity.

An ESP32-S3 QEMU test embedded those two fixtures and used the preceding NOR
writer, partition and two-restart recovery flow. It reports each fixture's
presence, recovery of the first after the incomplete write and recovery of
the second after its completed write (`esp32-qemu-dst5-run.log`). After QEMU
stopped, an independent host read of each bank's committed payload found an
exact byte-for-byte match to its corresponding inspector-accepted fixture
(`esp32-qemu-dst5-recovered-hashes.txt`). The test source/configuration delta
and hashes are `esp32-qemu-dst5-test.patch` and its manifest; the compressed
fixtures must be expanded into the test component as `fixture.bin` and
`alternate.bin` when reproducing it. The process ended via its timeout after
reporting success.

This verifies recovery and exact byte persistence of two generated provisional
song images in emulated flash. Song inspection was performed in the desktop
test before the emulated save; the complete inspector and song application do
not run on the ESP32 test. Physical power interruption, real-time playback
during flash operations, the final song schema and hardware integration remain
unproven.

## Recovered harmonizer setting and emulated output

A follow-on QEMU test reads the MIDI harmonizer block from each recovered DST5
bank, uses the root's `dsMidiHarmonizerSettingsDecode`, and assigns that block
to the selected engine fields. A synthetic MIDI input note is passed through
the engine and its captured output is checked, including a note-off. After the
interrupted-save restart the recovered 31.25 dynamics produced velocity 39;
after committing the alternate song and restarting, 32.25 produced velocity 40
(`esp32-qemu-dst5-midi-final-run.log`). The source delta and hashes are
`esp32-qemu-dst5-midi-test.patch` and its manifest, dry-run against the prior
fixture test. The emulator ended via timeout after reporting success.

The first assertion expected output note 36 and failed. The trace showed note
31; inspection of `dsMapNote` confirms that its one-based index wraps input
index zero to the previous octave's third, giving 31 for this test's default
triad. The corrected check passes for both saved settings. This is a test of
one decoded component with a simulated MIDI queue and synthetic input, not the
complete inspector, song apply transaction, external synthesizer or real MIDI
hardware. It does not change the user's requested internal LFO inputs.

## Recovered pattern with an internal LFO

Two additional provisional DST5 fixtures contain different first sequence
rows. Both were generated by the instrument's desktop song path and accepted
by its inspector; each selected integration test passed 79,625 checks
(`qemu-pattern-{fixture,alternate}-test.log`). Their compressed bytes,
generator patch and hashes use the `qemu-pattern-` and
`pattern-fixture-generator` prefixes in this evidence directory.

In the `idf-pattern-qemu` experiment, after each flash recovery the test reads
and validates the DSP1 pattern block with the root `dsPatternBankDecode`,
manually copies the first track's rows, lengths and transforms into a fresh
engine, selects pattern zero and configures an internal square LFO. The
original recovered row 1 produced note 36; the replacement row 2 produced note
40. Both had LFO-modulated velocity 101 and a captured note-off
(`esp32-qemu-pattern-restored-run.log`). Disabling the LFO route made the
first result velocity 88 and failed the assertion
(`esp32-qemu-pattern-mutant-run.log`). After restoration the source matches its
manifest hash and both results passed again. The emulator processes ended by
their configured timeout after reporting results. The source delta and hash
manifest are `esp32-qemu-pattern-test.patch` and
`esp32-qemu-pattern-test-manifest.json`.

The pattern, selection and LFO setup are applied manually for this test; it is
not the complete song apply transaction or a test of saved LFO settings. MIDI
uses a capturing stub, and scan timing, uninterrupted playback during saves,
physical power failure and hardware integration remain unproven.

## Saved LFO configuration in emulated playback

The follow-on fixtures store different LFO modulation amounts alongside the
two pattern rows. The root desktop song integration test generated and
inspected both (`qemu-lfo-{fixture,alternate}-test.log`); compressed fixtures
and the generator patch are saved under `qemu-lfo-` and
`lfo-fixture-generator` in this directory.

After each QEMU flash recovery, the test reads the DSL1 block using the
root `dsLfoConfigDecode`, initializes the four LFOs and manually applies their
decoded fields and routes to a fresh engine. The recovered original pattern
produced note 36 at velocity 101; the replacement produced note 40 at velocity
114. Both note-offs were captured (`esp32-qemu-lfo-restored-run.log`). A fault
that skipped applying the decoded route produced unmodulated velocity 88 and
failed (`esp32-qemu-lfo-mutant-run.log`). The original source was restored to
its manifest hash, rebuilt, and passed again. The source delta and hashes are
`esp32-qemu-lfo-test.patch` and its manifest, dry-run against the preceding
pattern project. The emulator ended by timeout after each reported result.

Only the pattern and LFO portions are manually applied in this test. The full
song inspector, quarantined apply transaction, actual MIDI transport, saved
state beyond these fixtures, concurrent save timing and physical instrument
remain unqualified.

## Full provisional song inspection on the emulated processor

The `idf-inspect-qemu` experiment cross-compiles and runs the root's actual
`dsSongInspectBegin`, `dsSongInspectService` and `dsSongProofMatches`, along
with their event and settings validation dependencies. After each NOR scan,
a **test-only read-only adapter** constructs snapshot metadata from the
scanner's verified bank, length, generation and CRC. The two formats both
place the payload after a 24-byte header; the adapter does not establish a
production-compatible snapshot or write path.

Across the two emulated restarts, the inspector accepted the recovered
provisional DST5 fixtures and verified their full payload CRC and supported
event/settings records. It reported the expected dynamics and pattern row for
each (`esp32-qemu-inspector-corrupt-run.log`). A separate read callback flipped
one event byte during inspection; the inspector reported `DS_INSPECT_CORRUPT`
and the test reported `DS_INSPECT_CORRUPT_PASS`. The callback did not modify
flash. After the run, independent reads of both committed flash payloads
matched their original fixtures byte for byte
(`esp32-qemu-inspector-flash-hashes.txt`). The test includes partial manual
pattern, LFO and harmonizer application and a captured MIDI stub; it does not
execute the complete song-apply transaction.

The complete isolated test source, headers, fixtures and build configuration
are archived in `esp32-qemu-inspector-corrupt-source.tar.gz`, with SHA-256
entries in the adjacent manifest. The QEMU process was stopped by its timeout
after reporting success. This covers two generated provisional songs and one
injected read corruption in emulation; physical reset, flash timing, a safe
production adapter, full upstream schema and instrument integration remain open.

## Provisional settings apply on the emulated processor

The isolated `idf-apply-qemu` experiment also cross-compiled and executed the
root `dsSongApplyBegin` and `dsSongApplyService` against both inspected song
fixtures. It checked restored MIDI dynamics, the first pattern row and an
internal LFO route (`esp32-qemu-apply-run.log`, `DS_APPLY_QEMU_PASS`). This
uses the same test-only read adapter described above, stubs out the physical
surface and async clock-output setter, and does not restore the separate event
and chord stores or qualify the full song transaction.

A subsequent attempted playback directly from the applied candidate failed:
`esp32-qemu-apply-play-run.log` reports `DS_APPLIED_PLAY_FAIL count=0` for the
first fixture. The cause has not yet been established. The earlier captured
MIDI playback used manually applied settings and does not establish that the
applied candidate plays successfully. Neither test used a physical device.

Follow-up instrumentation showed that the saved fixture enables the arranger,
while this emulator probe never binds an arranger-events callback. The engine
rejects an enabled arranger without that callback. After explicitly simulating
the user disabling the arranger and selecting pattern zero, the restored
candidate produced note-on/off pairs for both fixtures, at note/velocity
36/101 and 40/114 (`esp32-qemu-apply-arranger-off-run.log`). The LFO route came
from the actual settings apply. This exercises only that manually selected
sequence path: it does not test the saved enabled arranger, event and chord
store restoration, physical MIDI, or real-time flash behavior. The complete
isolated test source and fixture files are in
`esp32-qemu-apply-arranger-off-source.tar.gz`, with an adjacent SHA-256 manifest.

## Enabled arranger and saved event subset in emulation

A separate isolated `idf-arranger-qemu` probe retains the fixtures' enabled
arranger and binds the root `dsEventSnapshotRead` and `dsEventRunStep` to it.
A test-only adapter points the reader at the inspected song's contiguous event
region with identity segment mapping. Its deterministic draw and apply callback
support only the fixture's tonic-set operations and reject other operations; it
is not the asynchronous production event adapter. The test also explicitly
selects pattern zero and mutes chord output and the other two sequence tracks.

For each recovered fixture, the arranger dispatched both event orders: 30
record reads and five applications produced tonic +1. Captured MIDI contained
note-on/off for notes 37 and 41, respectively, with LFO velocities 101 and
114. Exact checks also covered segment, channel and released-note count
(`esp32-qemu-arranger-exact-run.log`). This does not validate arbitrary event
operations, nonidentity maps, separate event-store restoration, custom chords,
the production async owner or physical MIDI/flash timing. The test source,
fixtures and headers are archived in `esp32-qemu-arranger-exact-source.tar.gz`
with a SHA-256 manifest; QEMU is terminated by timeout after its reported
results.

## Asynchronous arranger event path in emulation

The `idf-async-qemu` probe cross-compiles the root asynchronous engine,
event scheduler, parameter-event adapter and generator dependencies. The
previously inspected snapshot supplies its event records through a pinned,
test-only identity reader; the actual `dsEngineEventOperations` and
`dsAsyncEngineService` execute them. A deterministic test draw selects the
fixture's tonic-set events. Each fixture produced the expected tonic +1,
MIDI note-on/off (37/101 and 41/114), no active notes and no retained random
owner. The scheduler made 60 reads because its validation and execution
passes both read the 15 populated lanes in each of two event phases. The
async engine was released and the snapshot reader unpinned after playback
(`esp32-qemu-async-exact-run.log`).

This is not the full production mapped-phase owner: the test pins a direct
identity-mapped snapshot throughout the probe and tests only the fixture's
parameter-set events. It uses a stub MIDI queue and fail-closed virtual pulse,
virtual clock and touch-capture paths; no timing or physical I/O is qualified.
The assembled test source, fixtures, headers and configuration are archived in
`esp32-qemu-async-exact-source.tar.gz` with a SHA-256 manifest. QEMU stops by
timeout after reporting the test outcome.
