# Dreamsequence on LinnStrument: implementation plans

**Current implementation plan** [Stock LinnStrument 200 implementation sequence](stock-200/README.md).
Use the [stock execution plan](../dreamsequence-stock-200-execution.md) for requirements and tests.
It incorporates the [four owner-approved decisions](DECISIONS.md#stock-200-decisions-accepted-by-the-owner-on-2026-11-26).
The stock sequence documents the finite-pool design and the musical and qualification
requirements carried forward from the original work. See the
[stock implementation record](progress/stock-200.md) for the latest verified work.

## Original full-occupancy study and supporting specifications

The plans below were prepared and refined on 2026-11-03. Their full-occupancy
study includes an experiment with two added memory devices. Use the
[capacity evidence](evidence/internal-memory-options.md) for that study and the
[feature checklist](feature-checklist.csv) for current stock qualification status.

## Target

A separate Dreamsequence (DS) mode on LinnStrument 200, selected using the pad
below the existing Sequencer selector. Columns 1 to 16 provide the Monome Grid
surface; columns 17 to 25 provide controls and readouts. Sound comes from an
external MIDI synth. The Dreadbox Nymphes is the required physical trial. The
owner-confirmed Beetlecrab Audio Vector is an optional compatibility trial. The
instrument runs the musical engine, editing, modulation and song storage.
No computer or companion box is required during performance.

Preserve the upstream musical features and maximum arrangement dimensions.
The stock plan preserves the full event and chord address spaces and documents
the measured limits on simultaneous occupancy. See [scope and decisions](DECISIONS.md)
and the [platform adaptation ledger](platform-adaptations.csv) for the boundaries
around Norns audio, network and physical CV facilities.

## Read before implementing

1. Read the repository's [CLAUDE.md](../../CLAUDE.md) in full.
2. Read [scope and decisions](DECISIONS.md), [shared contracts](CONTRACTS.md),
   and [handoff instructions](HANDOFF.md).
3. Follow the stock implementation sequence above. The numbered plans below
   supply the original musical behavior, source anchors, integration points
   and tests referenced by the stock phases.
4. Track progress in [the feature checklist](feature-checklist.csv) and
   [the acceptance matrix](acceptance-matrix.csv). A checked planning document
   is not a passing implementation or physical acceptance test.

## Ordered plans

| Plan | Deliverable | Prerequisites |
| --- | --- | --- |
| [00](00-reference-and-oracles.md) | Pinned reference, behavior fixtures and attribution | None |
| [01](01-capacity-and-storage-gate.md) | Measured full-capacity feasibility decision | 00 |
| [02](02-song-and-parameters.md) | Song model, parameter registry and codecs | 01 pass |
| [03](03-mode-and-runtime-ownership.md) | Mode lifecycle, runtime ownership and recovery | 02 |
| [04](04-clock-and-transport.md) | Clock, transport and bounded scheduler | 03 |
| [05](05-midi-and-note-lifetime.md) | MIDI adapter and reliable note lifecycle | 04 |
| [06](06-harmony-and-maps.md) | Scales, chords, masks and note mapping | 02 |
| [07](07-chords-and-strumming.md) | Chord playback, voicing and strumming | 04, 05, 06 |
| [08](08-three-sequencers.md) | Three independent sequencers | 07 |
| [09](09-arranger-and-events.md) | Arranger and full automation engine | 08 |
| [10](10-generators-and-transforms.md) | All upstream generators and pattern transforms | 09 |
| [11](11-harmonizers.md) | MIDI and internal-source harmonizers | 09 |
| [12](12-lfos-and-virtual-cv.md) | Four LFOs and virtual CV/event adapters | 11 |
| [13](13-grid-and-gestures.md) | Grid views, paging and touch gestures | 10, 12 |
| [14](14-control-panel.md) | Right-hand panel, editor and readable status | 13 |
| [15](15-persistence-and-updates.md) | Songs, templates, backup and update compatibility | 14 |
| [16](16-software-qualification.md) | Complete software-qualified firmware candidate | 15 |
| [17](17-song-and-device-acceptance.md) | Test song and final instrument acceptance | 16 |

Numeric order is the recommended execution order even where the dependency
graph permits another order. Do not open several implementation fronts at once.
The low-level storage proof in 01 is required before 02; plan 15 builds the
user-facing persistence workflow on that already-proven storage mechanism.

## Testing agreement

The implementation assistant runs desktop tests against the actual merged
firmware after each work packet, followed by a Due build. It adds meaningful
mutation checks, reference comparisons and Virtual LinnStrument tests where
appropriate. It then runs a complete qualification campaign in plan 16.
Testing only after implementing every feature would make integration failures
much harder to isolate, so incremental software testing is the planned workflow.

The user is not asked to flash incomplete milestones. Only the complete,
passing candidate proceeds to physical testing in plan 17. No flash, commit or
push is authorized by these plans. Real sensor behavior, feel, timing and synth
interoperability remain unproven until that final physical acceptance. If a
physical defect appears, fix it and repeat software qualification before the
next candidate; do not call the first candidate hardware-proven in advance.

## Supporting material

- [Source and measurement evidence](evidence/README.md) and
  [resource budget](evidence/resource-budget.json).
- [Source parameter inventory](source-parameters.csv), including hidden and
  platform parameters; runtime-generated parameters are separately accounted for.
- [Upstream coverage audit](UPSTREAM-COVERAGE.md), with the 136 declaration
  records, module ownership and runtime expansion obligations.
- [Platform adaptation ledger](platform-adaptations.csv).
- [Control layout comparison](assets/layout-options.svg) and the exact layout
  contract in plan 14. The drawing is a concept, not firmware output.
- [Proposed acceptance song](evidence/test-song-spec.json).
- [Refinement record](REFINEMENT.md): findings resolved during the second pass
  over every plan, including cross-plan checks.

