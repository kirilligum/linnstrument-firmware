# Scope, decisions and unresolved gates

## Confirmed by the user

| ID | Decision |
| --- | --- |
| D01 | Run DS inside the LinnStrument, as a separate mode alongside the existing sequencer. |
| D02 | Primary hardware is LinnStrument 200. Use a 16 by 8 Grid and the remaining 9 by 8 area for Norns-style controls. |
| D03 | An external MIDI synth generates sound. D10 and D11 identify the instruments for acceptance. |
| D04 | Aim for the full port. No permission to silently lower event, custom-chord or arrangement capacity. |
| D05 | No existing song needs importing. Create a reproducible test song; native storage is acceptable. |
| D06 | Provide a feature checklist and automated tests. The assistant tests software; physical trials wait for a complete candidate. |
| D07 | Plan and refine before implementation. The user subsequently authorized implementation; see the current progress records. |

## Stock-200 decisions accepted by the owner on 2026-11-26

The owner approved options **1B, 2B, 3B and 4A** and confirmed the Vector
model in the same reply. “i agree with your recommendations. and yes beetlecrab
vector.” Record trial results in the [device acceptance sheet](17-song-and-device-acceptance.md#acceptance-measurements-and-outcomes).

| ID | Accepted option | Accepted decision | Verification in the execution plan |
| --- | --- | --- | --- |
| D08 | 1B | Each note track has four native patterns of up to 16 steps. A 64-step phrase can use A, B, C and D in order. Its 49th step is D, step 1 when all four patterns play at full length. | [REQ-007](../dreamsequence-stock-200-execution.md#4-srs--canonical-requirements) and [TEST-007](../dreamsequence-stock-200-execution.md#73-test-definitions) |
| D09 | 2B | Pattern changes and arrangement cues work during playback within the active song. Stop transport for whole-song Save or Load, including when the song is paused. | [REQ-004, REQ-007 and REQ-008](../dreamsequence-stock-200-execution.md#4-srs--canonical-requirements) and [TEST-004, TEST-007 and TEST-008](../dreamsequence-stock-200-execution.md#73-test-definitions) |
| D10 | 3B | The Dreadbox Nymphes is the sole required synth for physical acceptance on LNL00574. Run the trial on the software-qualified candidate. | [CHECK-001, required device trial](../dreamsequence-stock-200-execution.md#74-physical-acceptance) |
| D11 | 4A | The owner confirmed the Beetlecrab Audio Vector for the optional compatibility trial. If the trial is run, record its firmware version and any synth-specific CC assignments. | [Optional Vector compatibility trial](17-song-and-device-acceptance.md#optional-vector-compatibility-trial) |

The candidate's desktop suite passes the D08 phrase and step 49 checks and the D09 playback, cue and stopped Save/Load checks. D10 awaits the required Nymphes trial on LNL00574. D11 is confirmed as the synth choice, with its optional trial still unrun. [Software verification](progress/stock-200.md#requalify-the-build-with-the-capacity-display) · [Physical trial results](17-song-and-device-acceptance.md#acceptance-measurements-and-outcomes)

[Decision questions and rationale](../../ask_me/dreamsequence-stock-200-decisions.md) · [Stock execution plan](../dreamsequence-stock-200-execution.md)

## Working design choices, not additional user commitments

| ID | Choice | Why / revision rule |
| --- | --- | --- |
| P01 | Panel option B, direct page selection, is the planning default. | Best use of the 9 by 8 area. The user requested a recommendation, not explicitly a final selection. Can change before plan 14 without rewriting the engines. |
| P02 | Four internal LFOs, including random and sample-and-hold behavior. | Concrete starting specification for the requested internal modulation; counts remain subject to the full resource ledger, not silent reduction. |
| P03 | One active physical MIDI route, USB or DIN, using the existing firmware selection. | Do not invent simultaneous independent ports or USB-host support. Logical musical parts can share or use distinct MIDI channels. |
| P04 | Keep MIDI harmonization. | LinnStrument has MIDI input. The earlier premise that it has none must not remove this feature. |
| P05 | Internal modulation replaces physical CV input; virtual CV values may route to MIDI CC. | Logical quantization can be retained; physical voltage, Crow/i2c hardware and Norns audio cannot be supplied by software on this instrument. |
| P06 | DS starts unavailable on model 128, with a clear message and no active partial surface. | Full 128 UI was not requested. Existing 128 behavior must remain safe and unchanged. |
| P07 | Mode choice is initially session state, not an added field in Configuration. | Avoid an unnecessary calibration/settings migration. Song/default-song preferences live in the DS store. Reboot enters a safe ordinary mode. |
| P09 | User-visible schema has numbered song slots with optional generated labels. | Capacity/count must be established by plan 01; do not promise an arbitrary number of full songs or an unlimited Norns filesystem. |
| P10 | The MIDI compatibility target is Dreamsequence's selectable player and automation surface. | The pinned selector excludes generic NB MIDI players. The source audit corrected plan 05's attribution of their bend-range and pressure methods to Dreamsequence. The stock port keeps the selectable voice, per-part channels, scheduled MIDI actions and the requested LFO-to-CC routes. [MIDI source and verification](05-midi-and-note-lifetime.md) |

## Gates that plans cannot remove by assertion

**G01: full capacity on stock hardware.** Static RAM, code space and persistent
storage all need a demonstrated fit. A streamed runtime model is not a storage
solution. The measured ordinary firmware leaves 11,996 bytes of RAM before
stack and roughly 132,980 unused bytes in the current settings flash bank.
The simple full-song encodings exceed that flash remainder. See plan 01 for
calculations, compression experiments, edit-during-play constraints, crash
recovery and pass/fail criteria. General Lua numeric values and arbitrary NB
plugins cannot be assumed to fit a small fixed event record.

**G02: adaptations versus literal platform equivalence.** The target is DS's
musical workflow on MIDI hardware, not a Norns emulator. The
[adaptation ledger](platform-adaptations.csv) names unavailable physical
facilities. A requirement to retain one of those facilities literally, or to
load arbitrary third-party NB plugins, requires a new architecture decision.
Do not hide it behind a blank menu, dummy action or passing stub test.

**G03: physical performance.** Desktop time is simulated. Due compilation
proves neither scan latency nor LED readability. Plan 16 qualifies code and
build identity; plan 17 is the first physical trial. Stack high-water and
timing instrumentation must be in the candidate, without requiring a separate
diagnostic flash first. If device measurements invalidate assumptions, revisit
the implementation and qualification, not just the acceptance threshold.

**G04: storage across updates.** Existing Updater/settings/project transfers
do not know about a new DS store. Plan 15 must supply an explicit backup/restore
path before a user can keep songs through a firmware update. Never claim that
preserving old Configuration layouts automatically preserves DS songs.

## Exact scope interpretation

Preserve three sequencers, four patterns per sequencer, 16 steps per pattern,
12 note columns, four chord patterns, nine scales, eight custom masks per
scale, 64 arranger segments, 15 event lanes per step, all 15,360 event slots,
and all 8,064 custom-chord addresses. Preserve every reachable upstream
musical operation and preference, or record its concrete adaptation.

Fidelity concerns observable notes, timing rules, state transitions and editing
results. It does not require the same display pixels or Lua memory layout.
Fixed-point replacements need a stated error bound. Deterministic random
fixtures use the same draw stream, not an assumption that C++ and Lua seeds
produce identical PRNG sequences. Identified upstream defects get a fixture
and an explicit decision; do not silently reproduce crashes or silently change
musical behavior.

A finite store cannot promise an unlimited number of Norns song files. Plan 01
must separately report single-song maximum occupancy, number of resident songs,
template/global-mask overhead, editing workspace and backup space. No smaller
musical capacity should be disguised as a native format choice.
