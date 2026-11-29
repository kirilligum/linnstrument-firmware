# Evidence used to prepare the plans

Research baseline: firmware `5c86319357afba96be4702db153c38c930b8e22c` and
Dreamsequence `c279ac2f43a428b52c28e191958da1eb7c3b318e`. Checksums and primary
source URLs are in [source-manifest.json](source-manifest.json). Links into
GitHub use the pinned commit. Local source was inspected directly; line numbers
in plans refer to that snapshot and may move when implementation begins.

Measured during this conversation before these planning documents were written:

- Baseline desktop firmware tests:143 tests,4,593 checks passed.
- Due build with Arduino SAM1.6.12:164,464 bytes in the binary and 86,308 bytes static RAM.
- SRAM98,304 bytes leaves11,996 before stack. `.relocate` is included.
- [Size-report correction and LTO experiment](size-report-correction.md).
- DWARF/type and flash-layout inspection: Configuration11,720 bytes;
  SequencerProject6,214 bytes, flash slot6,216 bytes.
- Two NoteTouchMapping objects16,432 bytes; two StepSequencerState objects
  1,148 bytes. Their combined17,580 bytes are only a possible exclusive reuse,
  not memory already made available to DS.

The baseline build artifacts and earlier scratch analyses are in ignored
`build/` locally and may disappear. Future implementation must reproduce
measurements; the plans have no dependency on temporary toolchain/clone paths.
No baseline test result is a test of a DS implementation, which does not exist.

[resource-budget.json](resource-budget.json) preserves measured numbers and
candidate calculations separately. [test-song-spec.json](test-song-spec.json)
is a proposed song specification, not a loadable project. The layout SVG in
assets is an illustrative option comparison, not a screenshot of firmware.

Primary reference entry points:

- [Pinned Dreamsequence source](https://github.com/dstroud/dreamsequence/tree/c279ac2f43a428b52c28e191958da1eb7c3b318e).
- [Pinned user documentation](https://github.com/dstroud/dreamsequence/blob/c279ac2f43a428b52c28e191958da1eb7c3b318e/README.md).
- [Pinned lattice](https://github.com/dstroud/dreamsequence/blob/c279ac2f43a428b52c28e191958da1eb7c3b318e/lib/lattice.lua).
- [LinnStrument source-code hardware overview](https://www.rogerlinndesign.com/support/support-linnstrument-source-code).
- [Nymphes official product/manual entry](https://dreadbox-fx.com/nymphes/).
- [Vector official manual](https://docs.beetlecrab.audio/vector/).

The plan generation only changes this folder. The baseline tests/build need
not be rerun solely for Markdown/CSV/JSON/SVG edits. Documentation validation
checks links, JSON/CSV, plan ownership, dependencies and scope coverage instead.
