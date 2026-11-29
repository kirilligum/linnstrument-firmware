# Due memory measurement correction

The earlier `linnstrument build` RAM report parsed GNU `size` columns named
`data` and `bss`. On the default Arduino SAM 1.6.12 build, GNU `size` counts
the `.relocate` output section as text instead of data. The Due linker places
that section at the start of SRAM and loads its initial contents from flash.
Consequently the old report omitted 5,412 bytes of static SRAM. Arduino CLI's
printed sketch size also reports `.text`, omitting `.ARM.exidx` and the flash
load image for `.relocate` from the complete `.bin` length.

The current default build, with uncalled Dreamsequence code discarded, has:

| ELF section or image | Bytes |
| --- | ---: |
| `.text` reported by Arduino CLI | 159,044 |
| `.ARM.exidx` | 8 |
| `.relocate` in SRAM, with initial contents in flash | 5,412 |
| `.bss` in SRAM | 80,896 |
| Static SRAM extent | 86,308 |
| Complete `.bin` | 164,464 |
| SRAM remaining before stack | 11,996 |

The build tool now reads allocated ELF sections by their Due SRAM addresses,
including gaps, and reports the actual `.bin` length. Synthetic Go tests cover
relocated data, alignment, missing sections and an out-of-bounds section. The
updated figures do not include stack or unlinked Dreamsequence code.

## Link-time optimization experiment

A separate Arduino SAM 1.6.12 build in `/tmp` used `-flto` on C, C++ and link
steps and `arm-none-eabi-gcc-ar` for archives. The first attempt with the
ordinary `arm-none-eabi-ar` failed to link; the plugin-aware archiver succeeded.
The experimental `.bin` is 157,308 bytes and its `.relocate` plus `.bss`
occupy 85,488 SRAM bytes. Relative to the default build, this saves 7,156 flash
bytes and 820 static SRAM bytes. It was not flashed, promoted to the build
configuration, behaviorally tested as an optimized binary, or measured on the
instrument. The `.text` printed by Arduino CLI for this build was 152,184 bytes
and is not its complete binary length.

Under the explicitly conditional byte-identical arbitrary-project-backup
contract, the 478,945-byte lower bound for two restricted DS states and 16 raw
projects plus the LTO binary is 478,945 + 157,308 = 636,253 bytes. This
exceeds the combined 622,592 flash and
SRAM bytes by 13,661 bytes, before settings, stack, DS code or runtime. LTO
alone therefore does not satisfy that conditional contract. It could be one
part of a different design; no full-port fit conclusion follows from this
isolated baseline optimization.

Additional scratch builds used the same compiler and LTO settings:

| Additional flags | Complete binary | Static SRAM | Result |
| --- | ---: | ---: | --- |
| `-fno-inline-small-functions` | 158,004 | 85,476 | Linked, larger than plain LTO. |
| `-fno-inline` | | | Link failed: undefined `HardwareSerial` vtable. |
| `-fmerge-all-constants`, `max-inline-insns-single=20` | 156,996 | 85,480 | Linked, not behaviorally qualified. |

The smallest of these still exceeds the conditional combined raw-project and
two-DS-state bound by 13,349 bytes before omitted requirements. These builds
include no linked Dreamsequence mode; compiler flags that merge constants or
change inlining also require compatibility and real-time validation.
