# GCC 14 and C++17 target experiment

This is research, not a release toolchain or flashable image. No instrument
was contacted. The working build continues to use Arduino SAM 1.6.12 and its
packaged GCC 4.8.3 toolchain. The separately extracted experiment used Ubuntu's
`gcc-arm-none-eabi` 14.2.1 20241119, binutils 2.45, newlib 4.6, and the
existing Arduino SAM 1.6.12 core, including its prebuilt `libsam`. Package
hashes are in `gcc14-package-sha256.txt`. The packages were extracted below
`build/arm-gcc14-toolchain`; no system package was installed. The local compiler
path, include/library paths and `-std=gnu++17` are specified by
`gcc14-rebalanced-fixture.patch`.

GCC's [C++ status](https://gcc.gnu.org/projects/cxx-status.html) describes its
C++17 mode. The [C++ union-lifetime paper](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0137r1.html)
introduces the relevant rules for certain assignments to union members. That
does not establish that this port's actual objects, layout, pointer lifetimes
or configuration serialization meet those conditions. The current overlay
constructs objects with placement `new` and is not made compliant merely by
changing compiler flags.

An ordinary build of the exact working firmware and libraries succeeded with
this experimental toolchain: `.text` was 222,204 bytes, the `.ARM.exidx` was
8, initialized `.relocate` was 3,248, and `.bss` was 81,044. The computed flash
load span was 225,460 bytes and static SRAM was 84,292. The first attempted link
failed to find `crt0.o` because the extracted Debian toolchain's library search
layout was incomplete; a local symlink to its extracted newlib fixed that
setup, and both logs are retained. All 230 firmware and library files matched
the working source. The binary was deleted. This is a compiler comparison,
not proof of boot, timing, ABI compatibility or hardware behavior.

A partial product/scanner fixture retained the same reachable routines as the
prior GCC 4.8 diagnostic, but excluded desktop-only product lifecycle code and
used unconfigured simulated storage. Its original split placement overflowed
the high region by 10,312 bytes. A diagnostic linker moved selected existing
functions into spare low flash; the resulting ELF passed the read-only split
inspector. The map reports 241,552 bytes of low `.text`, 11,184 of moved low
code, 2,556 of fixed probe code, 130,200 in the high region, and 3,256 bytes of
initialized data. Those total 388,748 bytes, leaving 4,468 within the combined
393,216-byte code regions before other omitted product components. The high
region has 872 bytes unoccupied, and 94,100 bytes of static SRAM leaves 4,204
before stack. The synthetic probe and linker placement are not a production
layout, and this result does not prove that the complete product fits.

The inspector recorded 1,022 low and 509 high 256-byte pages, including three
partial pages. The generated contiguous raw image was 523,416 bytes and filled
the protected 128 KiB gap with zeros. A conventional flash would therefore be
unsafe. The raw binary in both output and build directories was removed; the
ELF is retained only for analysis and must not be flashed or run on a device.
The fixture patch, hashes, both link logs, inspector report and retained map are
identified by `gcc14-*` in this directory and `build/ds-gcc14-rebalanced`.

Using Unicorn 2.1.4 with that ELF and simulated memory, 22 isolated ARM tests
passed; one NFC RAM test was skipped because this fixture does not use NFC.
The virtual-clock reference ran 2,784 cases with a maximum 1,110 instructions
and 84 stack bytes for that routine. The measured queue insert/expire scenarios
reached 20,985/32,649 instructions and 172/244 stack bytes respectively.
These are selected paths under emulation, not whole-program stack, CPU cycles,
SPI delays, timing, peripheral behavior or a physical instrument test.

During this experiment the diagnostic helper was found to remove the output
binary while leaving a second copy under the Arduino build directory. The copy
was removed, the helper was corrected, and tests cover successful and failed
compilation plus both cleanup paths. A repeat of the real diagnostic confirmed
no `.bin` remains. Logs are `runner-cleanup-*` and
`gcc14-cleanup-verification.log`.

A possible next step is a separately reviewed C++17 union-based design using
trivial members and the correct active-member assignment rules, with explicit
proof of the existing project layout and pointer detachment. It must still
satisfy the repository's no-`new` rule, survive power-failure/restore tests,
fit and run on the target, and preserve firmware update and the user's project
and calibration data. Do not promote the new compiler or split placement until
those and the full musical feature tests are complete.

## Union activation experiment

A separate, synthetic target probe declared a configuration-shaped union using
actual firmware types. Compile-time assertions verified C++17 mode, trivial
default construction and assignment, `sizeof(Configuration) == 11720`, and
project/preset offsets on this target. The first C-linkage attempt conflicted
with Arduino's generated prototypes, and a second version was optimized away;
only the later pointer-argument version provided meaningful generated code.
The successful code clears the 4,256-byte workspace with `memset`, with no
large stack temporary. A Unicorn run of the linked functions checked surrounding
bytes and measured 1,360 instructions and 20 stack bytes for workspace
activation, and four instructions for beginning project restoration. See
`gcc14-union-arm.py`, `gcc14-union-arm.log`, and `gcc14-union-probe-void.log`.
These instruction counts are not cycle timings and do not prove the contiguous
clear meets sensor/LED deadlines.

An isolated integration fixture (`cxx17-union.patch`, applied after
`auto-entry-trivial-copy.patch`) used an actual anonymous configuration union,
assignment to activate the workspace, and a fresh project pointer after
restoration. Its 1,137 desktop tests passed with 3,391,454 checks. A separate
GCC 14 Due compile of the fixture passed assertions for the target configuration
size and union member offsets; Dreamsequence was disabled. It used 226,404
bytes of loadable flash and 81,224 bytes static RAM. Its binaries were removed.
This fixture depends on an unqualified compiler, still contains other placement
`new` uses, and is not a product implementation. Its desktop safeguards are not
target bindings. Host success does not prove lifetime correctness, target
scheduling, physical I/O, safe updates, or upstream feature parity. No target
image from these probes is suitable for flashing.

A second actual-target compilation asserted that each of the 14 distinct
classes used in the remaining 20 placement-construction expressions is both
trivially default-constructible and trivially copy-assignable. The assertions
all compiled (`cxx17-placement-traits.ino` and `cxx17-placement-traits.log`);
the generated binary was removed. This establishes a useful necessary type
property, not that substituting assignments is correct: each expression's union
membership, nested subobject lifetime, initialization semantics, references,
stack use and incremental timing still need individual review and tests.

The isolated union integration fixture's AddressSanitizer and UBSan run also
passed all 1,137 tests and 3,391,454 checks (`cxx17-union-asan.log`). Those
instrument host operations and do not validate C++ active-member rules or
physical-device behavior.

The separate nine-site conversion (`cxx17-value-init.patch`) replaces only
value-initialized placement constructions with C++17 union assignments in an
isolated fixture. Its 1,137 desktop tests passed 3,391,454 checks. The same
partial ARM product/scanner diagnostic linked and passed its split ELF
inspector with 388,756 bytes of loadable flash and 94,108 bytes of static RAM;
both are eight bytes higher than the earlier diagnostic. Raw binaries were
removed. The comparison includes this union fixture and must not be interpreted
as nine conversions alone. The fixture excludes product components and its
4,196 remaining RAM bytes exclude stack. It is not a complete integration,
firmware update, real-time measurement, or flashable product.
The retained partial target ELF also passed 22 existing ARM emulation tests;
one NFC experiment was intentionally skipped (`cxx17-value-init-arm-tests.log`).
Those tests cover the selected clock, note, and queue paths, not the complete
nine-site conversion or physical hardware.

Seven isolated synthetic ARM functions model the distinct task types in the
nine value-initialized conversions. Under Unicorn, the generated functions used
4–305 instructions and 0–20 stack bytes, including `memset` where called;
844 bytes was the largest observed clear (`cxx17-task-init-arm.log`, script and
probe source alongside it). A 16 KiB guarded scratch area contained all observed
writes. This is not a per-object bounds proof, a cycle count, or a measurement
of surrounding task code, interrupts, or physical responsiveness. No generated
binary was kept.

A further isolated integration patch, `cxx17-owner-init.patch`, converts
eight formerly default-initialized owner/transfer sites to value initialization.
The fixture passed 1,137 desktop tests and 3,391,454 checks, but the change may
alter behavior and is not approved for production. Six synthetic
ARM probe functions for its member types used 214–663 emulated instructions and
20 stack bytes, with individual clears of 592–2,004 bytes. Their details are in
`cxx17-owner-init-arm.log`; guarded scratch checks are not object-bounds or
hardware timing proof. These extra clears could affect real-time scheduling and
must be measured and, if necessary, made incremental before adoption.
The nine-site fixture also passed 1,137 tests and 3,391,454 checks under
AddressSanitizer and UBSan (`cxx17-value-init-asan.log`).

The separate `cxx17-arena-init.patch` then removes the final three placement
expressions in the experimental sketch using a built-in scalar assignment to
activate each eligible union member. It keeps the existing incremental arena
clear and mapping restoration and requires C++17 with target type assertions.
The language design follows the nested-member and array case described by
[P0137R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0137r1.html).
The cumulative fixture passed 1,137 desktop tests and 3,391,454 checks
(`cxx17-arena-init-host.log`). The patch remains unqualified: pointer lifetimes,
the incremental byte writes, target timing, and product integration must be
reviewed before adoption.
The cumulative arena variant compiled and linked in the partial ARM fixture;
its split ELF inspection reported 388,772 bytes of loadable flash and 94,108
bytes of static RAM (`cxx17-arena-init-bound.log`). The generated binaries were
removed. The target compilation checks the arena type assertions but does not
make the omitted product paths reachable or establish device timing.
The arena variant passed 22 selected ARM-emulated checks, with one unrelated
NFC experiment skipped (`cxx17-arena-init-arm-tests.log`). These checks do not
exercise all converted transitions.

A later target probe found an important compatibility difference: the original
configuration-shaped struct has 4-byte alignment, while the proposed union
configuration has 8-byte alignment (`cxx17-config-alignment.ino` and `.log`).
The previously measured target size and project offset remain equal. Root source
inspection shows the ordinary conversion dispatcher passes `&config` as its
`Configuration*` destination, but this is not an exhaustive alignment audit of
all callers, buffers, saved-data paths or third-party integrations. The altered
alignment is an additional reason the fixture is not ready to promote.

The `cxx17-scalar-owner.patch` follow-on is a newly prepared experimental fixture. It changes those eight owner/transfer activations to scalar
assignments before their existing initialization calls, avoiding the extra
whole-object clears introduced by `cxx17-owner-init.patch`. The existing
initializers still include large contiguous `memset` operations; eliminating
one redundant clear does not establish responsiveness. Its full desktop suite passed 1,137 tests and 3,391,454 checks. ARM link,
active-union, pointer and scheduling validation for this patch remain open.
The cumulative no-placement-new arena fixture also passed all 1,137 desktop
tests and 3,391,454 checks under AddressSanitizer and UBSan
(`cxx17-arena-init-asan.log`). These tools do not prove union active-member
lifetimes or hardware scheduling.
The scalar-owner fixture's partial target ELF linked with 388,808 bytes of
loadable flash and 94,108 bytes of static RAM and passed its split inspection.
It also passed 22 selected ARM-emulated tests, with the unrelated NFC test
skipped (`cxx17-scalar-owner-bound.log`, `cxx17-scalar-owner-arm-tests.log`).
The raw binaries were removed. Neither test exercises every converted site or
qualifies full target memory, timing, or update safety.
The scalar-owner fixture also passed all 1,137 tests and 3,391,454 checks with
ASan/UBSan (`cxx17-scalar-owner-asan.log`). This remains host-only evidence.

A bounded source audit of the cumulative experimental sketch found the
`Configuration*` casts in the legacy settings conversion helpers, whose normal
dispatch passes the aligned global `&config`. The ordinary settings read/write
paths copy bytes to or from that global, and serial uses the configuration size.
This reduces the immediate alignment concern for these named paths; it does not
cover out-of-tree custom firmware, every indirect call, the new target bindings,
object lifetimes, or hardware execution. The type alignment still changes and
must be considered in compiler and compatibility qualification.
