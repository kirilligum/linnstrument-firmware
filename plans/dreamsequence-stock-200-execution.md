# Stock LinnStrument 200 Dreamsequence port

## 1. Title and metadata

Project: LinnStrument firmware / Dreamsequence. Version: 1.2, owner decisions and verification status recorded. Document ID: LS200-DS-EXEC-01. Date: 2026-11-26. Owners: firmware implementer for product and automated verification, repository maintainer for release configuration, instrument owner for final physical acceptance.

Deliver a separate, playable Dreamsequence mode on stock LinnStrument 200 LNL00574. The instrument edits, sequences, modulates and saves locally. An external MIDI synth generates sound. The Dreadbox Nymphes is the required physical acceptance target. The owner confirmed the Beetlecrab Audio Vector for the optional compatibility trial. The nine design packets under `plans/dreamsequence/stock-200/` give field, gesture and fault-case detail. This execution plan defines their order, tests and evidence. The software-qualified image fits the protected first flash bank and has passed the desktop, Virtual LinnStrument, serial library and demo checks. All 2,204 mutation results are verified. The required device trial supplies the final stack, timing and musical measurements. [Stock implementation record and device package](dreamsequence/progress/stock-200.md#software-qualification-and-device-package)

## 2. Design consensus and trade-offs

The owner approved D08–D11 on 2026-11-26. The [decision register](dreamsequence/DECISIONS.md#stock-200-decisions-accepted-by-the-owner-on-2026-11-26) defines each choice. The table tracks verification for the release.

| Decision | Accepted option | Verification status | Release checkpoint |
| --- | --- | --- | --- |
| D08 | 1B, four native patterns of up to 16 steps per note track | Desktop passed. Physical check pending. | `ds_stock_music_notes_queues_four_full_patterns_and_plays_edited_step_49` drives an uninterrupted A, B, C, D phrase and verifies a grid edit at phrase step 49. TEST-007 also checks all 25 note maps on the stock MIDI output and replays three independently swung tracks after a cold Save/Load. Repeat the 64-step phrase on the delivered candidate during the device trial. |
| D09 | 2B, live pattern and arrangement changes with stopped whole-song Save and Load | Desktop passed. Physical check pending. | TEST-008 runs `ds_stock_music_arrange_cues_occurrence_at_segment_boundary` for the pad-triggered jump from segment 1 to segment 3 and the live occurrence's transposed chord on MIDI. TEST-004 runs `ds_stock_mode_file_pads_save_and_recall_stopped_song` to check that Save during playback and Load while paused both request Stop, and that both operations succeed after Stop. TEST-004 also covers publication faults and preservation of saved data. |
| D10 | 3B, Dreadbox Nymphes required | Physical trial pending. | CHECK-001 runs on LNL00574 after the software-qualified candidate is delivered. |
| D11 | 4A, Beetlecrab Audio Vector confirmed | Optional trial unrun. | Use the same candidate and channel-1 base song as the Nymphes trial. Record the Vector firmware, patch, MIDI route, and any verified Vector CC assignment in its own row. CHECK-001 closes on the required Nymphes trial and instrument checks. |

[Automated test definitions](#73-test-definitions) · [Stock implementation record](dreamsequence/progress/stock-200.md) · [Physical acceptance sheet](dreamsequence/17-song-and-device-acceptance.md#acceptance-measurements-and-outcomes)

| Topic | Verdict | Design consequence |
| --- | --- | --- |
| Stock hardware | DECISION | Use the supported Due toolchain, internal flash and existing Updater layout. Keep the original sequencer, all 16 projects, calibration and boot recovery. |
| Storage capacity | DECISION | Keep every musical address. Bound occupied events/chord overrides per song. Compare 512/256 and 256/64 once. Ship one pair of constants if it fits. |
| Song ownership | FOR | One editable RAM song, dense pitch masks and two sorted sparse arrays. Front insertion has a measurable cost. One search and one set of edit functions serve all callers. |
| Persistence | FOR | One native codec, four saved songs, one full template, one spare extent and two directory generations. Save and Load require stopped transport. Pattern and arrangement changes stay available during playback. |
| Prototype compatibility | AGAINST | Retire external-memory drivers, DST5 conversion, ticket/resume commands and product switches when their callers migrate. Preserve independent musical fixtures. |
| Controls and output | DECISION | Left 16 × 8 keeps grid gestures. Right 9 × 8 uses page keys, value strip, key groups and readouts. Four internal LFOs provide local sources. Actual MIDI input remains available to the harmonizer. |
| Scheduling and transfer | DECISION | One ordered timeline, one note-lifetime owner and the existing MIDI queue. Existing backup/restore/update carry opaque native song bytes. After interruption replay the verified archive. |

## 3. PRD / stakeholder and system needs

- **Problem and users.** A musician needs the complete Dreamsequence composition and performance workflow on one instrument, with an external synth and no Norns, grid peripheral or computer on stage. A smaller-model implementer needs a reproducible software oracle before the owner tries the candidate.
- **Value and business goal.** Create, perform, save and recall a song from the pads, and preserve both libraries across a firmware update. Deliver one maintainable product image and one supported backup workflow.
- **Success metrics.** Cover all 29 rows of `plans/dreamsequence/feature-checklist.csv`, all supported parameters and adaptations, four full saved songs plus a template, zero unexplained trace differences, and the memory, timing and recovery thresholds below.
- **Scope.** The three tracks, chords, arranger, events, generators, masks, harmonizers, LFOs, transport, MIDI routes, panel, file operations and final demo use production entry points. The 128 retains its ordinary controls and excludes DS entry.
- **Non-goals.** Audio synthesis, a literal Norns screen, physical CV hardware, loading prototype songs, runtime capacity profiles, modifications to the stock board and DS performance mode on the 128.
- **Dependencies and assumptions.** The pinned source and independent fixtures reproduce upstream semantics. The selected synth receives channel-1 notes. Verify a synth's firmware and CC assignment before including a device-specific mapping. The implementer has desktop and ARM build tools. Only the owner supplies physical results.
- **Risks.** First-bank code space, SRAM ownership, flash command latency and DIN bandwidth can limit the design independently. A smaller song pool primarily helps RAM and data flash. Software execution time on the desktop cannot establish scan time on the instrument.

## 4. SRS / canonical requirements

| ID | Type | Acceptance criterion |
| --- | --- | --- |
| REQ-001 | nfr | One standard SAM image fits 262,144 executable bytes. All simultaneously live data plus the greater of estimated stack/ISR depth and 4,096 bytes plus 4,096 bytes of margin fit 98,304 SRAM bytes. Original data and FWUP remain reachable. |
| REQ-002 | data | A single native format round-trips every authored field and legal address with original numeric bits. Unsupported, truncated, corrupt, duplicate-key and over-capacity inputs fail before changing the working song. |
| REQ-003 | func | The one editable song supports full-pool replacement, immediate reuse after deletion and atomic bulk edits. Discard reloads the committed state. Cancel preserves the edit. Playback sees only committed mutations at the defined scheduler boundary. |
| REQ-004 | reliability | Four songs, template and globals coexist inside the DS flash range. A torn save exposes exactly the old or new committed version. Other slots, all original projects and calibration remain byte-intact. Whole-song Save and Load require stopped transport. A request during playback or Pause shows `STOP REQUIRED` and preserves transport and song state. Busy, playing, unsupported and corrupt states are distinguishable. |
| REQ-005 | int | The pad below Sequencer enters DS on 200. Enter, settings overlay, exit, serial entry and return resolve dirty state and release admitted notes and held gestures. The same binary preserves ordinary 200/128 operation and excludes DS on 128. |
| REQ-006 | perf | Internal 48 PPQN and incoming MIDI 24 PPQN share ordered transport, swing, SPP, Start/Continue/Stop and rollover. MIDI and virtual notes retain retrigger and release order under backpressure. Report rejected work and separate wire serialization from scheduler lateness. |
| REQ-007 | func | Nine scales, 25 note maps, eight masks per scale, custom chords, voicing and timed strum match the reference. Three independent sequencers share track logic with four patterns of up to 16 steps each, 12 pitches, independent division, pool, probability, accent and start/reset/queue rules. Queue B, C and D while A and subsequent patterns are playing at full length to produce an uninterrupted 64-step phrase. Step 1 of D is phrase step 49. |
| REQ-008 | func | A 64-segment arrangement supports per-occurrence automation, all 15 lanes, both event orders, Set/Increment/Wander/Random/Trigger, boundaries and probability. During playback an arrangement cue selects an occurrence in the active song and takes effect at the current segment boundary. Generators and transforms preserve reference results, random draw order and complete edits when interrupted. |
| REQ-009 | int | The MIDI harmonizer, virtual CV quantizer and four sync/free LFOs support independent phase, reset, routing, sample-and-hold, clocks/pulses/envelopes and CC output. Route all writes through the same parameter semantics and gate physical output by selected route. |
| REQ-010 | int | All grid and panel gestures, nine pages, exact Info values, deferred edits and File operations are reachable on the 200. Panel feedback shows dirty, saving, saved, pool full, free capacity, busy, corrupt, unsupported and canceled results. |
| REQ-011 | reliability | One backup includes all ordinary data and DS objects. Preflight the archive before restore or flash. Commit each native object once per request, report the failed identity, retry from the start and compare complete readback. Reject invalid musical data before publishing its slot. |
| REQ-012 | reliability | The identified release passes full suites, mutation, demo, 24 simulated hours and 1,000 mode transitions with zero stuck notes, unexplained drops or data damage. On the same candidate the required 30-minute Dreadbox Nymphes demo on LNL00574 meets p95 scan regression ≤10%, scheduler lateness ≤1 ms p95 and ≤5 ms maximum. Supply hashes, diagnostics, guide, demo and backup/rollback procedure. |

```mermaid
flowchart LR
  Pads[200 pads] --> UI[Grid and panel]
  UI --> Song[One editable song]
  Song --> Engine[Ordered musical engine]
  Clocks[Internal clock and MIDI input] --> Engine
  Engine --> Queue[MIDI output queue]
  Queue --> Synth[External MIDI synth]
  Engine --> Mod[Internal modulation]
  Mod --> Engine
  Song <--> Codec[Native codec]
  Codec <--> Store[Stopped flash writer and library]
  Host[Backup and updater] <--> Serial[Existing serial session]
  Serial <--> Store
```

```text
Person: musician
  -> Stock LinnStrument firmware
     -> grid/panel -> song edits -> musical engine -> MIDI -> external synth
     -> File -> codec + flash owner -> four slots, template, directory
Person: owner -> existing host tool -> serial session -> same flash owner
Desktop tests substitute the clock, touch, flash and MIDI hardware boundaries.
```

## 5. Iterative implementation and test plan

Execute phases serially. Start a behavior change with a compiling assertion that fails on the stock call path for the expected reason. A missing case, build error or unmatched test filter does not count. If the intended observation already passes, retain that implementation and record the existing coverage. A GREEN product edit requires a genuine RED. Where a packet covers several cases, obtain the failing observation for each affected behavior before editing its owner. The same named command supplies both observations. Add `// TEST-###` with the actual ID in every touched test file, including fixture drivers, and a discriminating `tests/mutations.tsv` row for each new or changed desktop firmware test as required by `CLAUDE.md`. Remove a prototype-only test when its last caller leaves and retain the independent behavior oracle.

For each firmware change, follow the focused case with `go run ./tools/linnstrument test`, its focused mutation and `go run ./tools/linnstrument build`. Use the selected firmware test filter literally for mutation. Use an isolated sketch folder named `linnstrument-firmware` for mutation and confirm input hashes after restoration. If a review finds duplicate logic, confusing structure or avoidable interfaces, refactor under the same green command before exiting. Record “No refactor needed” only after that review. Never move to the next subtask with an unexplained failure.

At **every phase boundary**, record source identity including dirty/untracked inputs, commands, assertions, result, map or trace, assumptions and open decisions in the execution log. A checkpoint is a recoverable source snapshot and evidence digest. Commits, tags, publishing and flashing require the owner's word. Proceed when all phase controls pass. Escalate an ambiguous contract, unstable oracle or missing evidence. Stop if a hard limit requires changing scope. Resume at the first failed control from the same inputs or a documented replacement. A threshold change requires a dated ADR, prior result, justification and requalification of affected requirements.

Compute controls: `branch_limits=1` implementation path; allow two sizing measurements of that path in P02. `reflection_passes=2` for evidence and cross-caller review. `early_stop%=100` of mandatory software controls passing for software handoff; a proven hard-limit miss suspends immediately. Hardware acceptance has a separate status. These are engineering controls for a musical instrument, informed by requirements, test documentation and lifecycle standards. No certification claim.

| Risk | Observable trigger | Mitigation and resumption evidence |
| --- | --- | --- |
| Program or SRAM overflow | Map exceeds a bank or live-state ledger breaches reserve | Attribute bytes, remove displaced owners, repeat the same build. Suspend if neither approved capacity fits. |
| Save damages another object | Fault injection changes a protected byte or loses both directory generations | Fix publication order/ranges and replay that boundary plus the complete matrix. |
| Timing or output overload | A scan stalls, accepted off disappears or order differs | Trace source, queue and wire separately, bound the actual operation, repeat the same input. |
| Parity or test drift | Random draws, reference hash or independently expected MIDI changes | Reproduce against pinned source before editing expectations. Report an unresolved adaptation explicitly. |
| Unavailable hardware or GUI | Physical evidence or virtual route unavailable | Finish independent software work, run the virtual suite on a supported desktop, label the candidate awaiting device until measured. |

Metrics below are planning estimates. C = confidence, R = long-term robustness, I/X = interacting internal components/external contracts, K = complexity, F = feature-creep risk, D = debt risk, Y = YAGNI risk (0–100, higher means more speculative), M = MoSCoW, A = count of planned architectural changes. Percentages are estimates, never acceptance thresholds.

### Phase P00: A measured stock budget bounds the port

- Goal and scope: the control image, the live-ownership ledger and the two capacity estimates. Requirements evidence: REQ-001.
- Design/code surfaces: tools/linnstrument/build.go, tools/linnstrument/build_test.go, linnstrument-firmware.ino.
- Lifecycle evidence: Control ELF, section map, protected ranges and hashed working inputs. Verification: TEST-001, EVAL-001. Validation purpose: a measured stock budget bounds the port. Checkpoint: P00 input and result digests. Risk/assumption: target MCU and stock linker remain fixed.
- Phase metrics: C75 R90 I3/X1 K55 F5 D10 Y5 M Must local/build A0. The toolchain is known and reclaimed bytes still need proof.

- P00.S01 Establish the ordinary control
  - Action: Capture input hashes, flags and stock callers. Run the existing alignment case and ordinary desktop suite.
  - Why now: No product edit precedes the control.
  - Files/surfaces: tools/linnstrument/build_test.go, CLAUDE.md.
  - Requirement link: REQ-001
  - Verification link: TEST-001
  - Verification mode: VERIFY
  - Command/procedure: `go test ./tools/linnstrument -run TestStaticRAMIncludesRelocatedDataAndAlignment -count=1`
  - Expected result: Passing control or an independently reproduced baseline defect.
  - Evidence produced: Control log and source digest.
  - Stop/escalate condition: Unexplained baseline difference.
  - Unlocks: P00.S02.

- P00.S02 Account for live bytes and first-bank code
  - Action: Compare retained symbols, real exclusive lifetimes, stack and both six-extent estimates in §8. Record candidate DS-only functions and what can actually leave the image.
  - Why now: The control fixes the starting point.
  - Files/surfaces: tools/linnstrument/build.go, linnstrument-firmware.ino.
  - Requirement link: REQ-001
  - Verification link: EVAL-001
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument build`
  - Expected result: A credible path fits at least 256/64 with both reserves; estimates are labeled.
  - Evidence produced: ELF, byte ledger and map attribution.
  - Stop/escalate condition: Unexplained deficit or executable overlap.
  - Unlocks: P00.S03.

- P00.S03 Review the control calculation
  - Action: No refactor needed if the independent size test agrees with the map and the control changes no product code.
  - Why now: Capacity arithmetic now has measured inputs.
  - Files/surfaces: tools/linnstrument/build_test.go.
  - Requirement link: REQ-001
  - Verification link: TEST-001
  - Verification mode: VERIFY
  - Command/procedure: `go test ./tools/linnstrument -run TestStaticRAMIncludesRelocatedDataAndAlignment -count=1`
  - Expected result: Each credited region has one owner per lifetime.
  - Evidence produced: Reviewed ledger.
  - Stop/escalate condition: Double-counted reclaim.
  - Unlocks: Phase exit.


### Phase P01: One codec represents every authored value

- Goal and scope: native song schema, key formulas, streaming validation and apply. Requirements evidence: REQ-002.
- Design/code surfaces: ls_ds_store.h, ls_z_ds_event_store.ino, ls_zzz_ds_chord_store.ino, tests/test_ds_store.cpp.
- Lifecycle evidence: Golden bytes, decode rejection trace and exact serialized sizes. Verification: TEST-002, EVAL-001. Validation purpose: one codec represents every authored value. Checkpoint: P01 input and result digests. Risk/assumption: an upstream-valid value may exceed a provisional codec bound.
- Phase metrics: C85 R90 I3/X1 K45 F5 D10 Y10 M Must local/codec A1. Fixed records bound complexity and expose field omissions.

- P01.S01 Add native song rejection and round-trip cases
  - Action: Plant independent header/last-key bytes, fractional values, empty overrides, malformed counts and CRC failures; drive the current stock entry.
  - Why now: The format must have a stable oracle before replacement.
  - Files/surfaces: tests/test_ds_store.cpp.
  - Requirement link: REQ-002
  - Verification link: TEST-002
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_codec`
  - Expected result: A compiling case fails on native format or state preservation.
  - Evidence produced: Golden bytes and failing assertion.
  - Stop/escalate condition: Self-generated expectations.
  - Unlocks: P01.S02.

- P01.S02 Implement the fixed native codec
  - Action: Define the §8 fields and keys once; stream fixed records, validate the complete immutable extent, then apply with the same reader. Share registry validation and preserve bits.
  - Why now: Golden boundaries are fixed.
  - Files/surfaces: ls_ds_store.h, ls_z_ds_event_store.ino, ls_zzz_ds_chord_store.ino.
  - Requirement link: REQ-002
  - Verification link: TEST-002
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_codec`
  - Expected result: All accepted values round-trip; malformed input changes nothing.
  - Evidence produced: Codec diff, golden trace and size breakdown.
  - Stop/escalate condition: A required value cannot be represented.
  - Unlocks: P01.S03.

- P01.S03 Audit codec callers and sizes
  - Action: No refactor needed when save, load and inspect share field logic; rerun the case and compare minimum/maximum emitted lengths to §8.
  - Why now: One schema now serves all callers.
  - Files/surfaces: ls_ds_store.h, tests/test_ds_store.cpp.
  - Requirement link: REQ-002
  - Verification link: TEST-002
  - Verification mode: VERIFY
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_codec`
  - Expected result: One definition per persisted field and both measured sizes explained.
  - Evidence produced: Schema review and byte counts.
  - Stop/escalate condition: Duplicate decoder or unexplained byte.
  - Unlocks: P01.S04.

- P01.S04 Charge the codec to the target
  - Action: Rebuild and record ARM code, scratch, stack and which codec symbols the current image retains.
  - Why now: Host layout cannot settle target cost.
  - Files/surfaces: tools/linnstrument/build.go, ls_ds_store.h.
  - Requirement link: REQ-002
  - Verification link: EVAL-001
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument build`
  - Expected result: Delta attributed; omitted symbols marked unmeasured.
  - Evidence produced: ELF and ledger delta.
  - Stop/escalate condition: Overrun without identified cause.
  - Unlocks: Phase exit.


### Phase P02: A complete live song fits one capacity

- Goal and scope: all-dirty RAM, one sparse editor and bulk mutation publication. Requirements evidence: REQ-003.
- Design/code surfaces: ls_z_ds_events.ino, ls_z_ds_engine.ino, ls_ds_store.h, tests/test_ds_events.cpp.
- Lifecycle evidence: ARM sizes, overlapping-move trace and chosen constants. Verification: TEST-003, EVAL-002. Validation purpose: a complete live song fits one capacity. Checkpoint: P02 input and result digests. Risk/assumption: full-pool shifts and simultaneous stack use may exceed budget.
- Phase metrics: C55 R80 I5/X1 K80 F10 D15 Y10 M Must non-local/engine A1. Ownership and deadlines depend on target measurements.

- P02.S01 Add saturated edit and overlap cases
  - Action: Fill the pools, replace/delete/reinsert, cross the last address, copy overlapping segments and inject an intervening edit.
  - Why now: The codec fixes the representation.
  - Files/surfaces: tests/test_ds_events.cpp.
  - Requirement link: REQ-003
  - Verification link: TEST-003
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_edit`
  - Expected result: First failed stock edit names a visibility or occupancy error.
  - Evidence produced: Before/after snapshots and RED log.
  - Stop/escalate condition: Failure from a test-only capacity.
  - Unlocks: P02.S02.

- P02.S02 Implement in-place edits on sorted records
  - Action: Use shared lower-bound lookup, per-array counts, checked final counts and bounded scratch. Decide randomness once; move in overlap-safe order and publish at a scheduler boundary.
  - Why now: Edit contracts now fail observably.
  - Files/surfaces: ls_z_ds_events.ino, ls_z_ds_engine.ino, ls_ds_store.h.
  - Requirement link: REQ-003
  - Verification link: TEST-003
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_edit`
  - Expected result: Full replacement succeeds; overfill leaves the complete prior song.
  - Evidence produced: Edit diff and replay trace.
  - Stop/escalate condition: Unbounded scratch or partial publication.
  - Unlocks: P02.S03.

- P02.S03 Select the capacity from worst dirty state
  - Action: Exercise maximum shifts and step lookup; use the ARM ledger and six extents to select 512/256 if it fits, otherwise evaluate 256/64 in the same code. Include note history, clocks and reentrant service.
  - Why now: The actual record arrays now exist.
  - Files/surfaces: tests/test_ds_events.cpp, tools/linnstrument/build.go.
  - Requirement link: REQ-003
  - Verification link: EVAL-002
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_edit`
  - Expected result: One selected pair, maximal move and stack/scan exposure recorded.
  - Evidence produced: Occupancy counters, ARM ledger and capacity decision.
  - Stop/escalate condition: Neither bound fits or worst operation lacks a credible timing bound.
  - Unlocks: P02.S04.

- P02.S04 Review live ownership
  - Action: No refactor needed when views store coordinates, every writer calls the same edits and Discard reads a saved fixture independently of RAM.
  - Why now: Ownership is visible at the chosen limit.
  - Files/surfaces: ls_z_ds_engine.ino, tests/test_ds_events.cpp.
  - Requirement link: REQ-003
  - Verification link: TEST-003
  - Verification mode: VERIFY
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_edit`
  - Expected result: One live copy; stale drafts have no side effects.
  - Evidence produced: Caller and lifetime review.
  - Stop/escalate condition: Second authoritative copy.
  - Unlocks: Phase exit.


### Phase P03: A stopped save survives an interrupted commit

- Goal and scope: six flash extents, boot selection, directory-only changes and one stopped writer. Requirements evidence: REQ-004.
- Design/code surfaces: ls_settings.ino, libraries/DueFlashStorage/src/DueFlashStorage.cpp, tests/support/DueFlashStorage.h, tests/test_settings.cpp.
- Lifecycle evidence: Page map, fault matrix and protected-region hashes. Verification: TEST-004, EVAL-003. Validation purpose: a stopped save survives an interrupted commit. Checkpoint: P03 input and result digests. Risk/assumption: a flash command may stall within one page.
- Phase metrics: C70 R90 I4/X1 K70 F5 D10 Y10 M Must non-local/storage A1. One publication boundary concentrates recovery work.

- P03.S01 Inject failures at flash publication
  - Action: Start with distinct protected bytes and a full library; tear a page and reset on each side of directory publication.
  - Why now: Recovery needs an observable old/new boundary.
  - Files/surfaces: tests/support/DueFlashStorage.h, tests/test_settings.cpp.
  - Requirement link: REQ-004
  - Verification link: TEST-004
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_flash`
  - Expected result: A modeled stock write violates recovery, slot isolation or write bounds.
  - Evidence produced: Fault schedule and failing hash.
  - Stop/escalate condition: Fake fails without exercising the writer.
  - Unlocks: P03.S02.

- P03.S02 Publish through one stopped writer
  - Action: Allocate six extents and two disjoint directories. Program and verify the spare, publish the inactive directory, then release the old extent. Route Delete/globals through directory-only publication. Handle Busy, dirty, blank, invalid and cancel explicitly.
  - Why now: The fault schedule defines valid outcomes.
  - Files/surfaces: ls_settings.ino, libraries/DueFlashStorage/src/DueFlashStorage.cpp.
  - Requirement link: REQ-004
  - Verification link: TEST-004
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_flash`
  - Expected result: Each cut exposes one complete generation; cancellation and Busy preserve data.
  - Evidence produced: Writer diff and page map.
  - Stop/escalate condition: A write can cross a protected boundary.
  - Unlocks: P03.S03.

- P03.S03 Enumerate torn writes and wrap
  - Action: Exercise publication wrap, fourth slot, template, malformed slot and repeated reboot. Record real primitive busy behavior separately from emulator results.
  - Why now: One writer now serves all cases.
  - Files/surfaces: tests/test_settings.cpp, tests/support/DueFlashStorage.h.
  - Requirement link: REQ-004
  - Verification link: EVAL-003
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_flash`
  - Expected result: All injected boundaries covered and zero collateral byte changes.
  - Evidence produced: Fault matrix and hashes.
  - Stop/escalate condition: A slot error rolls back another slot.
  - Unlocks: P03.S04.

- P03.S04 Review every persistence entry
  - Action: No refactor needed when Save, Save As and template use the common replacement operation that P07 will also call, and a second transaction cannot interleave.
  - Why now: The commit primitive is stable.
  - Files/surfaces: ls_settings.ino, tests/test_settings.cpp.
  - Requirement link: REQ-004
  - Verification link: TEST-004
  - Verification mode: VERIFY
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_flash`
  - Expected result: Single publication path and shared range rules.
  - Evidence produced: Write-caller inventory.
  - Stop/escalate condition: Bypass or unbounded in-page wait.
  - Unlocks: Phase exit.


### Phase P04: The selector plays and reloads a first song

- Goal and scope: normal 200 selector-to-MIDI flow and ordinary 128 behavior. Requirements evidence: REQ-005.
- Design/code surfaces: ls_ds_selector.ino, ls_settings.ino, ls_zz_ds_mode.ino, ls_rtos.ino, tests/test_ds_mode.cpp.
- Lifecycle evidence: Cold-reload LED/MIDI trace and an ARM image retaining production callbacks. Verification: TEST-005, EVAL-001. Validation purpose: the selector plays and reloads a first song. Checkpoint: P04 input and result digests. Risk/assumption: a desktop path could be absent from the normal link.
- Phase metrics: C70 R85 I6/X2 K65 F5 D10 Y5 M Must non-local/instrument A1. This milestone crosses ownership, clock and storage.

- P04.S01 Drive the first song from the selector
  - Action: Inject real settings touches, author the two A occurrences, play, save, reboot with only flash retained and reenter. Include held notes and the 128 selector.
  - Why now: A complete workflow detects unbound components.
  - Files/surfaces: tests/test_ds_mode.cpp.
  - Requirement link: REQ-005
  - Verification link: TEST-005
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_mode`
  - Expected result: Reproducible failure at entry, output, recall or cleanup.
  - Evidence produced: LED/MIDI trace at first difference.
  - Stop/escalate condition: Direct engine calls bypass the selector.
  - Unlocks: P04.S02.

- P04.S02 Bind stock mode to the ordinary loop
  - Action: Install the selector at (14,3) below (14,4) after confirming settings coordinates. Wire only this workflow through release grid/file/timeline handlers. Resolve dirty exit and drain all producers before workspace reuse. Retire displaced product switches.
  - Why now: The real path has a failing trace.
  - Files/surfaces: ls_ds_selector.ino, ls_zz_ds_mode.ino, ls_settings.ino, ls_rtos.ino.
  - Requirement link: REQ-005
  - Verification link: TEST-005
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_mode`
  - Expected result: Two distinct occurrences survive reboot and ordinary playing resumes on both models.
  - Evidence produced: Integrated trace and callback diff.
  - Stop/escalate condition: Any demo-only path.
  - Unlocks: P04.S03.

- P04.S03 Link the first playable stock path
  - Action: Inspect the standard ELF for selector, engine, writer, MIDI and exit callbacks and repeat the ownership ledger.
  - Why now: The first playable flow is now linked.
  - Files/surfaces: tools/linnstrument/build.go, linnstrument-firmware.ino.
  - Requirement link: REQ-005
  - Verification link: EVAL-001
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument build`
  - Expected result: A retained stock image fits the protected boundaries.
  - Evidence produced: Map, symbols, hash and resource report.
  - Stop/escalate condition: Synthetic link or omitted callback.
  - Unlocks: P04.S04.

- P04.S04 Review mode transitions
  - Action: No refactor needed when the first-song controls are permanent handlers, overlay keeps ownership and true exit releases it.
  - Why now: Entry and reload now work end to end.
  - Files/surfaces: ls_zz_ds_mode.ino, tests/test_ds_mode.cpp.
  - Requirement link: REQ-005
  - Verification link: TEST-005
  - Verification mode: VERIFY
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_mode`
  - Expected result: Normal selector, serial entry and model-128 behavior remain reachable.
  - Evidence produced: Transition matrix.
  - Stop/escalate condition: Held audition survives exit.
  - Unlocks: Phase exit.


### Phase P05: The stock engine reproduces the musical reference

- Goal and scope: registered parameters, transport, notes, three tracks, arrangement, generators, harmonizers and modulation. Requirements evidence: REQ-006, REQ-007, REQ-008, REQ-009.
- Design/code surfaces: ls_zzz_ds_parameters.ino, ls_ds_timeline.ino, ls_ds_midi.ino, ls_ds_sequences.ino, ls_ds_arranger.ino, ls_ds_generators.ino, ls_ds_lfo.ino.
- Lifecycle evidence: Four independent golden trace families, retained symbols and one dispatch order. Verification: TEST-006, TEST-007, TEST-008, TEST-009, EVAL-004. Validation purpose: the stock engine reproduces the musical reference. Checkpoint: P05 input and result digests. Risk/assumption: dense workloads can saturate physical MIDI and change observable order.
- Phase metrics: C65 R85 I8/X2 K85 F10 D15 Y10 M Must non-local/music A1. Source semantics interact at shared tick and release boundaries.

- P05.S01 Pin coincident clock and release order
  - Action: Capture source order at simultaneous tempo, chord and track boundaries, clock wrap, saturated note-off and a stopped audition.
  - Why now: The playable route exists.
  - Files/surfaces: tests/test_ds_timeline.cpp and the stock parser cases in tests/test_ds_mode.cpp.
  - Requirement link: REQ-006
  - Verification link: TEST-006
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_clock`
  - Expected result: One stock ordering mismatch is reproducible.
  - Evidence produced: Ordered expected/actual trace.
  - Stop/escalate condition: Unpinned ordering oracle.
  - Unlocks: P05.S02.

- P05.S02 Unify timeline and note lifetime
  - Action: Feed both clocks into the stock timeline; track physical/virtual note identities in admitted order and deliver physical MIDI through the existing queue.
  - Why now: The same mixed trace constrains both sources.
  - Files/surfaces: ls_ds_timeline.ino, ls_ds_midi.ino.
  - Requirement link: REQ-006
  - Verification link: TEST-006
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_clock`
  - Expected result: Clock and release traces match including queue pressure.
  - Evidence produced: Dispatch diff and MIDI bytes.
  - Stop/escalate condition: An admitted note can lose its off.
  - Unlocks: P05.S03.

- P05.S03 Pin pitches and independent track playheads
  - Action: Compare the source mappings, custom chord, voicing/strum and three differently clocked tracks. Include fractional values and reload. Start on A and queue B, C and D one at a time during playback. Capture the boundaries of the resulting 64-step phrase. Edit D step 1 and repeat the phrase to verify the edit at step 49.
  - Why now: Clock ordering is fixed.
  - Files/surfaces: tests/test_ds_sequences.cpp and the stock pad-driven phrase case in tests/test_ds_mode.cpp.
  - Requirement link: REQ-007
  - Verification link: TEST-007
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_notes`
  - Expected result: A pitch, draw, velocity or playhead diverges at a known tick.
  - Evidence produced: Reference mismatch.
  - Stop/escalate condition: Expected values copied from firmware.
  - Unlocks: P05.S04.

- P05.S04 Bind harmony and indexed tracks
  - Action: Wire shared map, mask, voicing and strum operations to the song. Bind the same track advance/edit functions across three instances; registry metadata owns base values and bounds.
  - Why now: Pitch and track expectations are independent.
  - Files/surfaces: ls_ds_chords.ino, ls_ds_sequences.ino, ls_zzz_ds_parameters.ino.
  - Requirement link: REQ-007
  - Verification link: TEST-007
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_notes`
  - Expected result: All maps and three independent tracks match at reset, change and recall.
  - Evidence produced: Engine diff and per-track trace.
  - Stop/escalate condition: Track-local edits alter another playhead.
  - Unlocks: P05.S05.

- P05.S05 Pin occurrence automation and generator draws
  - Action: Compare repeated pattern occurrences in different segments, a cue issued during playback, event orders, generator transforms and interruption before publication.
  - Why now: Stable notes make event differences visible.
  - Files/surfaces: tests/test_ds_arranger.cpp.
  - Requirement link: REQ-008
  - Verification link: TEST-008
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_arrange`
  - Expected result: The first wrong lane, random draw or committed field is identified.
  - Evidence produced: Reference trace and failing case.
  - Stop/escalate condition: Global RNG order varies between repeats.
  - Unlocks: P05.S06.

- P05.S06 Connect arranger and generators to song edits
  - Action: Use segment keys for all 15 lanes. Apply raw/padded arrangement, cues, set/increment/wander/random/trigger and bounds; publish seeded generators and rotate/transpose/Euclidean transforms through the preflighted editor.
  - Why now: The reference fixes musical order.
  - Files/surfaces: ls_ds_arranger.ino, ls_ds_generators.ino, ls_z_ds_events.ino.
  - Requirement link: REQ-008
  - Verification link: TEST-008
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_arrange`
  - Expected result: Per-occurrence results match; stale preparation cannot leak partial edits.
  - Evidence produced: Edit and RNG traces.
  - Stop/escalate condition: Retries repeat an observable effect.
  - Unlocks: P05.S07.

- P05.S07 Capture four-source and harmonizer routing
  - Action: Drive MIDI, virtual sampling and LFO phases simultaneously, then change depth by event, switch routes and stop.
  - Why now: Event changes are now observable.
  - Files/surfaces: tests/test_ds_lfo.cpp.
  - Requirement link: REQ-009
  - Verification link: TEST-009
  - Verification mode: RED
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_mod`
  - Expected result: A deterministic route, phase, CC or gate result differs.
  - Evidence produced: Golden routing trace.
  - Stop/escalate condition: Harness loops output into input.
  - Unlocks: P05.S08.

- P05.S08 Bind internal modulation and harmonizers
  - Action: Use one indexed oscillator evaluator, registry actions and route selector. Connect filtering, note-off, virtual quantization, auto-rest, sync/free phase and sample-and-hold. Persist definitions; compute samples at runtime.
  - Why now: All four sources share the same semantics.
  - Files/surfaces: ls_ds_lfo.ino, ls_ds_virtual_cv.ino, ls_zzz_ds_parameters.ino.
  - Requirement link: REQ-009
  - Verification link: TEST-009
  - Verification mode: GREEN
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_mod`
  - Expected result: Expected MIDI, gate and phase traces across both routes.
  - Evidence produced: Routing diff and output capture.
  - Stop/escalate condition: Lost release or unexpected program change.
  - Unlocks: P05.S09.

- P05.S09 Compare all musical traces together
  - Action: Exercise the four test groups on the stock path and count missing releases, unexplained drops and ordered-trace differences. Rebuild for changes in hot-path or soft-float cost.
  - Why now: Every musical producer is connected.
  - Files/surfaces: tests/test_ds_timeline.cpp, tests/test_ds_sequences.cpp, tests/test_ds_arranger.cpp, tests/test_ds_lfo.cpp.
  - Requirement link: REQ-006, REQ-007, REQ-008, REQ-009
  - Verification link: EVAL-004
  - Verification mode: MEASURE
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_`
  - Expected result: Zero unexplained differences; overload rejections accounted for.
  - Evidence produced: Combined traces and linked size delta.
  - Stop/escalate condition: Any mismatch or unaffordable product link.
  - Unlocks: P05.S10.

- P05.S10 Review producer ownership
  - Action: No refactor needed when repeated tracks/LFOs share functions, parameters share bounds and every producer reaches the same lifetime owner.
  - Why now: Cross-producer duplication is now visible.
  - Files/surfaces: ls_ds_midi.ino, ls_zzz_ds_parameters.ino.
  - Requirement link: REQ-006, REQ-007, REQ-008, REQ-009
  - Verification link: EVAL-004
  - Verification mode: VERIFY
  - Command/procedure: `go run ./tools/linnstrument test ds_stock_music_`
  - Expected result: One owner for each shared behavior.
  - Evidence produced: Caller review and replay log.
  - Stop/escalate condition: Alternate unqualified dispatch path.
  - Unlocks: Phase exit.


### Phase P06: All editing and file actions are reachable from pads

- Goal and scope: the 16 × 8 grid and the right 9 × 8 panel. Requirements evidence: REQ-010.
- Design/code surfaces: ls_ds_grid.h, ls_ds_panel.ino, ls_displayModes.ino, ls_zzzzzzzz_ds_surface.ino, tools/virtual/Tests/VirtualTests.cpp.
- Lifecycle evidence: Reachability census, LED matrices, screenshots and printable legend. Verification: TEST-010, EVAL-005. Validation purpose: all editing and file actions are reachable from pads. Checkpoint: P06 input and result digests. Risk/assumption: the registry alone cannot reveal a missing parameter.
- Phase metrics: C80 R85 I4/X1 K55 F10 D10 Y10 M Must non-local/surface A0. Existing handlers cover both panel and grid.

- P06.S01 Add independent surface routes
  - Action: Add tagged JUCE integration cases for grid edges, all panel pages, multi-touch, deferred changes, full/dirty File and 128 exclusion. Configure the virtual build using §7.1.
  - Why now: Musical outputs give each edit an observable effect.
  - Files/surfaces: tools/virtual/Tests/VirtualTests.cpp.
  - Requirement link: REQ-010
  - Verification link: TEST-010
  - Verification mode: RED
  - Command/procedure: `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface`
  - Expected result: Virtual test executes and fails on a specific route, LED or value.
  - Evidence produced: Touch script and failing screen state.
  - Stop/escalate condition: Unmatched JUCE filter or registry-only oracle.
  - Unlocks: P06.S02.

- P06.S02 Complete grid and right-panel bindings
  - Action: Use one coordinate conversion and shared edits. Bind page keys, Info, relative strip, K1/K2/K3, file commands and capacity/error readouts. Keep touch ownership through page changes.
  - Why now: Independent routes identify missing controls.
  - Files/surfaces: ls_ds_grid.h, ls_ds_panel.ino, ls_zzzzzzzz_ds_surface.ino, ls_displayModes.ino.
  - Requirement link: REQ-010
  - Verification link: TEST-010
  - Verification mode: GREEN
  - Command/procedure: `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface`
  - Expected result: Every supported action has the expected state, output and readout.
  - Evidence produced: Bindings and LED matrices.
  - Stop/escalate condition: A control silently ignores input.
  - Unlocks: P06.S03.

- P06.S03 Count reachable controls and capture screens
  - Action: Compare enumerated routes with the independent parameter and adaptation inventory. Capture all nine pages and the dirty/full screens through the app script interface.
  - Why now: All pages are wired.
  - Files/surfaces: tools/virtual/Tests/VirtualTests.cpp, tools/virtual/README.md.
  - Requirement link: REQ-010
  - Verification link: EVAL-005
  - Verification mode: MEASURE
  - Command/procedure: `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface`
  - Expected result: 100% reachable and zero invalid model routes.
  - Evidence produced: Census, screenshots and printable legend.
  - Stop/escalate condition: Missing parameter or GUI evidence.
  - Unlocks: P06.S04.

- P06.S04 Review shared page behavior
  - Action: No refactor needed when the three Seq pages and four LFO instances share handlers and Info formats values from the registry.
  - Why now: The full surface can now be compared.
  - Files/surfaces: ls_ds_panel.ino, tools/virtual/Tests/VirtualTests.cpp.
  - Requirement link: REQ-010
  - Verification link: TEST-010
  - Verification mode: VERIFY
  - Command/procedure: `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface`
  - Expected result: Legend and rendered values agree.
  - Evidence produced: Screen/handler review.
  - Stop/escalate condition: A second parameter table.
  - Unlocks: Phase exit.


### Phase P07: One backup restores the complete instrument

- Goal and scope: serial DS objects, archive integrity, normal update and readback. Requirements evidence: REQ-011.
- Design/code surfaces: ls_serial.ino, tools/linnstrument/main.go, tools/linnstrument/device.go, tools/linnstrument/restore_test.go.
- Lifecycle evidence: Checksummed archive, simulated erase and interrupted-restore transcripts. Verification: TEST-011, EVAL-006. Validation purpose: one backup restores the complete instrument. Checkpoint: P07 input and result digests. Risk/assumption: a reset can occur between slot commit and host acknowledgment.
- Phase metrics: C80 R90 I4/X2 K60 F5 D10 Y5 M Must non-local/tool and firmware A1. Existing framing and the single writer bound rework.

- P07.S01 Exercise update and repeated restore
  - Action: Extend the host test through real desktop serial dispatch; corrupt an envelope, corrupt native bytes with a valid envelope, and disconnect before/after publication.
  - Why now: The native writer is stable.
  - Files/surfaces: `tools/linnstrument/stock_library_test.go`, `tools/dreamsequence-reference/stock_library_serial_bridge.cpp` and `tests/test_ds_mode.cpp`.
  - Requirement link: REQ-011
  - Verification link: TEST-011
  - Verification mode: RED
  - Command/procedure: `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1`
  - Expected result: A concrete archive, preflight, commit or readback assertion fails.
  - Evidence produced: Failing archive fixture and transcript.
  - Stop/escalate condition: Host stub bypasses firmware validation.
  - Unlocks: P07.S02.

- P07.S02 Extend existing backup and restore
  - Action: Use existing chunk framing, one DS library section and opaque payloads. Preserve the existing ordinary backup on first installation from factory firmware. Preflight envelope, stage one slot in the spare, validate/commit on device, restore globals last and compare readback. Remove DST5 and ticket paths after their last caller migrates.
  - Why now: Recovery behavior is executable.
  - Files/surfaces: ls_serial.ino, tools/linnstrument/device.go, tools/linnstrument/main.go.
  - Requirement link: REQ-011
  - Verification link: TEST-011
  - Verification mode: GREEN
  - Command/procedure: `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1`
  - Expected result: Retry restores all logical contents and every original project.
  - Evidence produced: Protocol diff and transcript.
  - Stop/escalate condition: Host duplicates native field semantics.
  - Unlocks: P07.S03.

- P07.S03 Compare the entire restored archive
  - Action: Simulate erasure during update, restore four populated slots plus template and globals, repeat with empty markers and both disconnect points.
  - Why now: Both ends now use the final contract.
  - Files/surfaces: tools/linnstrument/restore_test.go.
  - Requirement link: REQ-011
  - Verification link: EVAL-006
  - Verification mode: MEASURE
  - Command/procedure: `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1`
  - Expected result: Zero collateral differences and zero preflight writes on invalid archives.
  - Evidence produced: Object digests and retry results.
  - Stop/escalate condition: Partial success reported as complete.
  - Unlocks: P07.S04.

- P07.S04 Review transfer entry points
  - Action: No refactor needed when ordinary backup/restore/update share archive traversal and all native validation is in firmware.
  - Why now: End-to-end parity is measured.
  - Files/surfaces: tools/linnstrument/main.go, ls_serial.ino.
  - Requirement link: REQ-011
  - Verification link: TEST-011
  - Verification mode: VERIFY
  - Command/procedure: `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1`
  - Expected result: One workflow; errors identify logical object.
  - Evidence produced: CLI/caller inventory.
  - Stop/escalate condition: Residual ticket dependency.
  - Unlocks: Phase exit.


### Phase P08: An identified candidate is ready for the final instrument run

- Goal and scope: demo, independent software qualification, packaging and owner acceptance. Requirements evidence: REQ-012.
- Design/code surfaces: tools/linnstrument/stock_qualification_test.go (new), tools/linnstrument/build.go, plans/dreamsequence/feature-checklist.csv, CONTRIBUTING.md.
- Lifecycle evidence: Full suite and mutation reports, candidate hashes, demo, legend, backup instructions and device sheet. Verification: TEST-012, EVAL-007, CHECK-001. Validation purpose: an identified candidate is ready for the final instrument run. Checkpoint: P08 input and result digests. Risk/assumption: desktop clocks do not establish physical scan or flash latency.
- Phase metrics: C65 R90 I7/X3 K70 F5 D10 Y5 M Must non-local/release A0. Several independent observations have to describe the same binary.

- P08.S01 Add the release qualification case
  - Action: Create the tagged Go test and its deterministic driving fixtures under the existing tool test package; execute the existing product, verify exact candidate identity and report the first failing requirement. Return product fixes to their owning RED/GREEN packet.
  - Why now: The complete product and short regression cases exist.
  - Files/surfaces: tools/linnstrument/stock_qualification_test.go, plans/dreamsequence/evidence/test-song-spec.json.
  - Requirement link: REQ-012
  - Verification link: TEST-012
  - Verification mode: VERIFY
  - Command/procedure: `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m`
  - Expected result: A real executed qualification case on the identified build, with every initial failure assigned.
  - Evidence produced: Tagged test, golden MIDI, case log.
  - Stop/escalate condition: Absent binary, skipped test or self-derived golden.
  - Unlocks: P08.S02.

- P08.S02 Qualify the full candidate under stress
  - Action: Run the §7.2 release suites, then play the maximum-dirty workload and demo on the merged product. Cross clock rollover and perform 1,000 transitions. Compare four full saves, template, reference trace and virtual captures.
  - Why now: All evidence must identify one candidate.
  - Files/surfaces: tools/linnstrument/stock_qualification_test.go, plans/dreamsequence/feature-checklist.csv.
  - Requirement link: REQ-012
  - Verification link: EVAL-007
  - Verification mode: MEASURE
  - Command/procedure: `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m`
  - Expected result: 24 simulated hours, 29/29 rows, zero unexplained defects, and no skipped required suite.
  - Evidence produced: Qualification log, counts, traces and digests.
  - Stop/escalate condition: Any software failure.
  - Unlocks: P08.S03.

- P08.S03 Package the software-qualified image
  - Action: No refactor needed when the standard build has one production path and the manifest matches the tested bytes. Include the named binary, native demo, legend, install/backup/rollback instructions and acceptance sheet.
  - Why now: The owner receives only the qualified candidate.
  - Files/surfaces: tools/linnstrument/build.go, CONTRIBUTING.md, plans/dreamsequence/feature-checklist.csv.
  - Requirement link: REQ-012
  - Verification link: TEST-012
  - Verification mode: VERIFY
  - Command/procedure: `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m`
  - Expected result: Manifest identifies the exact delivered image and open physical gate.
  - Evidence produced: Local candidate package and checklist.
  - Stop/escalate condition: Hash mismatch or missing software evidence.
  - Unlocks: P08.S04.

- P08.S04 Record the owner’s final instrument run
  - Action: Owner performs §7.4 on LNL00574 with the Dreadbox Nymphes and records scan and scheduler distributions, audible output and saved/ordinary-state recovery. Follow the optional Vector procedure in plan 17 if the owner runs the separate Beetlecrab Audio Vector trial.
  - Why now: Software handoff is complete.
  - Files/surfaces: CONTRIBUTING.md, plans/dreamsequence/17-song-and-device-acceptance.md.
  - Requirement link: REQ-012
  - Verification link: CHECK-001
  - Verification mode: MEASURE
  - Command/procedure: Follow CHECK-001 in §7.4 on the delivered image for 30 minutes; collect ordinary and DS diagnostics on the same unit.
  - Expected result: Physical limits and musical/recall checks pass on the delivered hash.
  - Evidence produced: Device sheet, raw diagnostics and synth setup.
  - Stop/escalate condition: Await device evidence; reproduce a defect in its owning phase.
  - Unlocks: Phase exit.

## 6. Evaluations

Commands run against the implementation introduced by the associated phase. For EVAL-001 use the ELF, ownership and stack ledger alongside the build output. A control build counts only symbols it retains.

```yaml
evaluations:
  - id: EVAL-001
    purpose: dev
    command: "go run ./tools/linnstrument build"
    metrics: [image_bytes, static_ram, live_workspace, stack_isr_bound, free_margin]
    thresholds: "image <= 262144; live plus stack plus margin <= 98304; stack allowance >= 4096; additional margin >= 4096"
    seeds: "none"
    runtime_budget: "5 min plus map review"
  - id: EVAL-002
    purpose: adversarial
    command: "go run ./tools/linnstrument test ds_stock_edit"
    metrics: [occupied_counts, bytes_moved, touched_records, partial_edits]
    thresholds: "capacity reached; rejected edits change 0 records; step iteration <= 15 occupied lanes after lookup"
    seeds: "200"
    runtime_budget: "60 s"
  - id: EVAL-003
    purpose: adversarial
    command: "go run ./tools/linnstrument test ds_stock_flash"
    metrics: [fault_boundaries_exercised, protected_bytes_changed, mixed_publications]
    thresholds: "all modeled boundaries exercised; 0 protected bytes changed; 0 mixed publications"
    seeds: "enumerated boundaries"
    runtime_budget: "90 s"
  - id: EVAL-004
    purpose: dev
    command: "go run ./tools/linnstrument test ds_stock_music_"
    metrics: [trace_mismatches, missing_note_offs, unexplained_drops]
    thresholds: "0 in each category across all four musical test families"
    seeds: "200 plus pinned draw tapes"
    runtime_budget: "2 min"
  - id: EVAL-005
    purpose: dev
    command: "cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface"
    metrics: [reachable_supported_controls, bad_model_routes]
    thresholds: "100% of independent inventory; 0 bad model routes"
    seeds: "fixed touch scripts"
    runtime_budget: "5 min warm"
  - id: EVAL-006
    purpose: adversarial
    command: "DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1"
    metrics: [archive_differences, preflight_writes, retry_differences]
    thresholds: "0 in each category after full readback"
    seeds: "enumerated disconnect points"
    runtime_budget: "2 min"
  - id: EVAL-007
    purpose: holdout
    command: "go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m"
    metrics: [simulated_hours, mode_transitions, feature_rows, trace_errors, artifact_mismatches]
    thresholds: ">=24 hours; >=1000 transitions; 29/29; 0 errors and mismatches"
    seeds: "200 demo, 574 holdout"
    runtime_budget: "30 min"
```

## 7. Tests

### 7.1 Test inventory

- Firmware uses `TEST(name)` in `tests/test_*.cpp`, the merged sketch, `tests/framework.h` and `tests/support/`. Filtered tests use the existing Go command. Add case names in the indicated files before invoking new filters. Keep each individual fast assertion small. The stated budgets include compilation.
- Go tool tests use `tools/linnstrument/*_test.go` and the standard Go runner. Add the P08 opt-in `//go:build dsqualification` test before invoking its Go filter. It invokes the merged firmware for long campaigns outside the default suite. Reuse the bridge pattern in `tools/dreamsequence-reference/serial_export_bridge.cpp` for real serial dispatch.
- Virtual tests use JUCE in `tools/virtual/Tests/VirtualTests.cpp`. Configure using `cmake -S tools/virtual -B build/virtual -DCMAKE_BUILD_TYPE=Release`. Build the app using `cmake --build build/virtual --config Release`. Register the new named case with the existing filter. The app supports `--script FILE` for scripted touches, LEDs, MIDI and screenshots. End scripts with `quit`. Use the CLI integration in `.github/workflows/build.yml` as the launch reference on the selected OS.
- Use checked source fixtures in `tools/dreamsequence-reference/` and the source manifest for independent expectations. Test edits carry a literal ID comment, e.g. `// TEST-006`; a test file that spans two cases carries both. All commands run from the repo root. Runtime budgets are planning estimates for a provisioned host.

### 7.2 Test suites overview

| Suite | Purpose and runner | Exact command | Budget | Cadence |
| --- | --- | --- | --- | --- |
| Unit | Merged firmware assertions, Go test driver | `go run ./tools/linnstrument test` | 5 min | Each firmware change, CI |
| Integration | Archive and Go companion regressions | `go test ./tools/linnstrument` | 5 min | Each tool change, CI |
| E2E | Built JUCE suite, production firmware | `build/virtual/VirtualTests_artefacts/Release/VirtualTests` | 5 min warm | UI phase, CI, candidate |
| Perf/reliability | Opt-in deterministic qualification | `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m` | 30 min | Candidate and scheduled long campaign |
| Static/resource | Pinned SAM compiler and image guard | `go run ./tools/linnstrument build && go run ./tools/linnstrument check-image build/linnstrument-firmware.ino.bin` | 5 min | Each firmware change, CI |
| Adversarial | Address/undefined behavior sanitizers | `LINN_TEST_SANITIZERS=1 go run ./tools/linnstrument test` | 15 min | Integration and candidate |
| Mutation | Firmware source substitutions with restoration | `go run ./tools/linnstrument mutate` | 8 h allocated; record actual | Focused during implementation, full candidate |
| Reference drift | Frozen musical expectations vs four integrated families | `go run ./tools/linnstrument test ds_stock_music_` | 2 min | Musical changes and candidate |

### 7.3 Test definitions

TEST-001 exists. TEST-002 through TEST-012 designate new assertions or extensions to existing cases during implementation. Add the case first. Each listed command is the smallest required suite for that control. Require a positive executed case count; a missing filter match or skipped test is a failed control.

| ID / name | Type | Verifies | Location | Exact command | Fixtures/data | Deterministic controls | Pass criteria | Expected runtime |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| TEST-001 Account for initialized ARM data | static | REQ-001 | `tools/linnstrument/build_test.go` | `go test ./tools/linnstrument -run TestStaticRAMIncludesRelocatedDataAndAlignment -count=1` | Existing synthetic ELF sections and alignments. | Fixed section addresses. | Allocated RAM includes initialized data and alignment exactly once. | 20 s |
| TEST-002 Round-trip native fields | unit | REQ-002 | `tests/test_ds_store.cpp` | `go run ./tools/linnstrument test ds_stock_codec` | Golden header, last event/override, fractional settings, present-empty chord, duplicate/reversed keys, damaged CRC, bad length/version and count. | Fixed bytes, all 15 lanes, all nine scales. | Exact round trip; invalid input leaves prior values and revision intact. | 60 s |
| TEST-003 Edit the full working song | integration | REQ-003 | `tests/test_ds_events.cpp` | `go run ./tools/linnstrument test ds_stock_edit` | Full arrays, first-key shift, overlapping segment copies, overfill, stale edit, jump to segment 64; fixed saved input for Discard. | Seed 200, fixed interrupt points and fake ticks. | Replacement succeeds, overflow changes zero bytes, deletion admits one insert, readers see complete state. Emit move bytes and maximum supported occupancy. | 60 s |
| TEST-004 Interrupt publication and enforce stopped File operations | integration | REQ-004 | `tests/test_settings.cpp`, `tests/test_ds_zzzzzzzzzzzz_surface.cpp` | `go run ./tools/linnstrument test ds_stock_flash` and `go run ./tools/linnstrument test ds_stock_mode_file_pads_save_and_recall_stopped_song` | Four distinct songs and template, global masks, all 16 ordinary projects and calibration, partial page, directory wrap and slot corruption. Confirm Save on the File page during playback and Load while paused. Repeat after Stop. | Inject once before/after each actual erase/program/publication boundary. Reuse the same slot and File controls across transport states. | Zero collateral byte changes, complete old/new publication, and unrelated slots readable. Save during playback and Load while paused report Stop required and preserve the working and saved songs. After Stop, Save publishes and Load recalls the saved tonic and chord. Busy policy holds. | 90 s |
| TEST-005 Play and recall from the selector | e2e | REQ-005 | `tests/test_ds_mode.cpp` | `go run ./tools/linnstrument test ds_stock_mode` | 200/128 scanner, A twice with a tonic event on second A, one track and LFO CC, original project, held note, dirty exit and cold flash reload. | Seed 200, mock MIDI drain and fixed clock. | The 200 emits reference bytes before and after reload; cancel preserves edits; exit drains; 128 keeps original controls. | 60 s |
| TEST-006 Order transport and releases | integration | REQ-006 | `tests/test_ds_mode.cpp`, `tests/test_ds_timeline.cpp` | `go run ./tools/linnstrument test ds_stock_music_clock` | Pinned lattice and mixed release traces; coincident tempo/chord/track hits, SPP, wrap, paused audition, saturated queues, route changes. Send harmonizer notes on both sides of a chord boundary with internal and external clock. Include a realtime clock byte between running-status data bytes and a previous chord release that cannot enter the output queue yet. Tap the channel increment pad while two earlier notes are still being dispatched. | Fixed pulse deadlines and enqueue failure points. | Exact action, release and MIDI byte order; zero admitted notes missing an off; record lateness and rejected work. Confirm the harmonizer chooses the chord that was current when the Note On completed. The two earlier notes use the original channel and a note received after the edit uses the new channel. | 60 s |
| TEST-007 Replay harmony and three tracks | integration | REQ-007 | `tests/test_ds_mode.cpp`, `tests/test_ds_sequences.cpp`, `tests/test_ds_theory.cpp` | `go run ./tools/linnstrument test ds_stock_music_notes` and `go run ./tools/linnstrument test ds_stock_music_chord` | Pinned maps, chord/strum, mask and sequence fixtures. Include independent track lengths and swing, named and empty chords, fractional accents and live pattern changes. Sweep 25 maps with one custom chord and altered scale masks, then save and cold reload a three-track song with an extended-chord, a custom-mask and a transposed-mask map. | Pinned draw stream, fixed song and ticks, reference MIDI through each external clock edge. Test both strum directions and change tempo after the first note. | Pitches, draw count, velocity and playheads match. Start on full-length A and queue B, C and D one at a time. Transport keeps running, and phrase steps 1, 17, 33 and 49 play step 1 of A, B, C and D respectively. Editing D step 1 changes the note at phrase step 49 on the next pass and preserves the other three pattern entries. The three-track trace matches each scheduled onset and release across 24 clock edges before and after cold reload. All three strum notes match the reference voicing, velocity, direction and timing. Stop cancels the remaining strum onsets and releases the sounding note at its programmed length. | 60 s |
| TEST-008 Replay occurrence edits and generation | integration | REQ-008 | `tests/test_ds_mode.cpp`, `tests/test_ds_arranger.cpp`, `tests/test_ds_generator_session.cpp` | `go run ./tools/linnstrument test ds_stock_music_arrange` | Repeated A with distinct events, an arrangement cue during playback, first/last lanes, both event orders, seeded chord/sequence/combined generation, overlap and stale draft. Drive generator pads with the internal clock and arranger generator events with incoming MIDI clock. Pause and stop a generation while notes are sounding. | Pinned draws, fixed simulated time, inject user edit before publish. | A live cue becomes active at its scheduled boundary. Check exact lanes, transforms, random results and once-only side effects. Combined internal-clock generation applies the reference tempo and restarts the playhead. A MIDI-clock event keeps the external timing. An interrupted generation leaves the original song intact. Stop resets the playhead while each sounding note finishes at its programmed length. A stale draft leaves the full prior or valid final state. | 60 s |
| TEST-009 Route harmonizers and four sources | integration | REQ-009 | `tests/test_ds_lfo.cpp`, `tests/test_ds_mode.cpp` | `go run ./tools/linnstrument test ds_stock_music_mod`, `go run ./tools/linnstrument test ds_stock_music_route_` and `go run ./tools/linnstrument test ds_stock_music_harmonizer_` | All 128 MIDI pitches on DIN and USB in Kit mode, all 16 input channels, running status, interleaved clock, velocity zero, early off and clipped octave transposition. Four independently routed LFOs, virtual quantizer, pulse, envelope and sample-and-hold. Use Global Settings to request the alternate route while a chord is sounding and again with its releases at the UART. | Fixed phase, seed 200, repeatable clock loss and saturation. Hold the mocked UART busy across mode exit. | Reference note/CC order, resets, gate lows, base/effective separation and no unintended echo. Preserve the selected output through the last Note Off and UART drain. Enter again on the alternate output and play the same chord. | 90 s |
| TEST-010 Operate every surface page | e2e | REQ-010 | `tools/virtual/Tests/VirtualTests.cpp` | `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface` | Production firmware with scripted 200/128 touches; source-parameter inventory, adaptation ledger, panel coordinate and expected LED matrices. | Configure CMake first; fixed touch sequences and model resets; compare settled screens. | Every supported control reachable; value, LED and operation agree; deferred change once; release ownership survives overlay; 128 exclusion holds. | 5 min warm |
| TEST-011 Round-trip the whole library | integration | REQ-011 | `tools/linnstrument/stock_library_test.go` | `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1` | Real desktop serial dispatcher via existing bridge pattern; four slots, template, globals, original data and calibration; empty slot variant, invalid envelopes/song, disconnect before/after commit. | Synthetic endpoint, deterministic chunk offsets, reboot and ordinary-only first-install archive. | Reject bad archive before writes; reject bad song before slot publication; repeat restore and compare exact logical readback after simulated erase. | 3 min |
| TEST-012 Qualify a retained candidate | e2e | REQ-012 | `tools/linnstrument/stock_qualification_test.go` | `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m` | Opt-in stock soak drives merged firmware across rollover and repeated mode transitions. Candidate qualification also covers the three demo songs and golden traces, maximum songs, scripted edits, both models, candidate binaries and virtual captures. | Stock probability seed 1, 574 reserved stress seed, fake clock across rollover. | Executed cases, 24 simulated hours, 1,000 transitions, all 29 evidence rows, zero unexplained losses or corruptions, matching artifact hashes. | 30 min |

### 7.4 Physical acceptance

**CHECK-001.** The owner follows the [device procedure](dreamsequence/17-song-and-device-acceptance.md#users-physical-test-sequence) on LNL00574 after software qualification. Verify the ordinary backup before first installation and the DS-aware backup before later DS updates. Retain the DS archive through a downgrade. Verify the candidate SHA-256 and the displayed firmware name before using the Updater. Sign off after the required Dreadbox Nymphes run and instrument checks meet REQ-012. Record any Beetlecrab Audio Vector results in the optional row of the same [device sheet](dreamsequence/17-song-and-device-acceptance.md#acceptance-measurements-and-outcomes).

## 8. Data contract

- Native header has magic, version, bounded total length, counts, fixed section order, stable parameter IDs and image CRC. P01 records the exact byte offsets and existing CRC convention in a golden fixture. Encode little-endian. Persist authored parameter bases, pattern lengths/masks, scales, arrangement, transforms/history, overrides, generator settings and LFO definitions/routes. Keep playheads, touches, active notes, phases, pending output and effective modulation transient.
- Dense note data has three tracks × four patterns × 16 steps of 12-bit pitch masks. Four chord patterns have 16 steps. An event key is `((segment*16)+step)*15+lane`, 0..15359. An override key is `(((scale*4)+pattern)*14+degree)*16+step`, 0..8063. An occupied record is a two-byte key plus 31 event bytes or four override bytes. Keys must be increasing and unique. An absent override differs from a present empty mask and a named chord.
- Current song bytes are `2003 + 33*events + 6*overrides` using the initial authored block inventory, a 14-byte `LDSQ` header and a four-byte CRC-32 trailer. At 256/64, six page-rounded 11,008-byte extents use 66,048 bytes. At 512/256, six 20,480-byte extents use 122,880 bytes. Of the 131,072-byte DS range, 65,024 or 8,192 bytes remain for both directories and other persistent overhead. Count global defaults once in the directories and per-song masks in each song. Recompute the fixed block after the schema freezes.
- Physical half-open ranges are firmware `[0x80000,0xC0000)`, protected ordinary data `[0xC0000,0xE0000)`, DS candidate range `[0xE0000,0x100000)`. Verify 256-byte erase pages and 16 KiB lock regions against the target. Each directory carries version, generation, logical-to-physical map, lengths, globals and CRC. Only one mapping is authoritative after publication. Validate slot contents on load. An unreadable slot does not invalidate neighboring slots.
- The recorded control of 256,876 executable and 81,784 static RAM bytes leaves 5,268 executable bytes and 8,328 SRAM bytes after both reserves. Sparse arrays alone cost 8,832 or 18,432 bytes. Reclaim at least the corresponding 504 or 10,104-byte deficit **plus** other simultaneously live additions. Verify these estimates in `plans/dreamsequence/evidence/probability-hotpath-root-target.log` against a fresh target map. No physical upgrade or alternative linker is assumed.
- The host archive carries object identity/empty marker, lengths, version and integrity checks. Logical globals are portable; physical offsets remain device-local. Restore globals last. Invalid input must not overwrite a committed object. Use generated songs and synthetic calibration/projects for automated evidence. Keep owners' real calibration and backups local; publish only synthetic fixtures or hashes.
- Physical grid uses columns 1..16 and converts top-origin y to firmware row `8-y`; panel uses 17..25; column 0 remains instrument controls. Panel row 3 selects Song, Chord, Seq1, Seq2, Seq3, MIDI, Mod, Events, File. Row 2 selects/scrolls/Info, row 1 edits relatively, row 0 groups K1/K2/K3, rows 4..7 render status/value. File covers New, Load, Save, Save As, Delete, template and defaults, with explicit Save/Discard/Cancel on dirty exit.

## 9. Reproducibility

- Pin DS `c279ac2f43a428b52c28e191958da1eb7c3b318e` and Norns helper `42961b9cf7e986933663e8e084c924e6caee3132` from `plans/dreamsequence/evidence/source-manifest.json`. Record the actual firmware revision, working file hashes, generated fixtures, tool versions, source notices and ELF/map/bin SHA-256.
- Target SAM3X8E, 84 MHz, 96 KiB SRAM, stock Arduino SAM 1.6.12 and the repository LTO flags. Use the repository's Linux/amd64 `ubuntu:24.04` control in `tools/ci-linux.sh` and the CI-supported JUCE configuration for virtual tests. Record OS, compiler, Arduino CLI version, JUCE revision, selected MIDI driver and hardware firmware versions. Respect stock C++ mode and fixed storage. Keep sensor thresholds, startup FWUP sequence and OS version fields intact.
- Record `CXX` when set, `LINN_TEST_SANITIZERS=1` for sanitizer runs and effective sanitizer options. Reset mock time, model, flash, MIDI queues and RNG at start. Reboot cases preserve only flash. Seed 200 drives the A-natural-minor, 120 BPM, 4/4, channel-1 demo. A,B,A,C,D take 20 bars and 3,840 pulses. Initial chord 45/48/52 and track onsets 33/57/69 are reference anchors. Hold at most six notes in the base demo. Seed 574 and maximum-entropy songs are separate stress inputs. Report CPU scheduling and DIN wire occupancy separately.

## 10. Requirements Traceability Matrix

| Phase | REQ-### | TEST-### | Test Path | Command |
| --- | --- | --- | --- | --- |
| P00 | REQ-001 | TEST-001 | `tools/linnstrument/build_test.go` | `go test ./tools/linnstrument -run TestStaticRAMIncludesRelocatedDataAndAlignment -count=1` |
| P01 | REQ-002 | TEST-002 | `tests/test_ds_store.cpp` | `go run ./tools/linnstrument test ds_stock_codec` |
| P02 | REQ-003 | TEST-003 | `tests/test_ds_events.cpp` | `go run ./tools/linnstrument test ds_stock_edit` |
| P03 | REQ-004 | TEST-004 | `tests/test_settings.cpp`, `tests/test_ds_zzzzzzzzzzzz_surface.cpp` | `go run ./tools/linnstrument test ds_stock_flash` and `go run ./tools/linnstrument test ds_stock_mode_file_pads_save_and_recall_stopped_song` |
| P04 | REQ-005 | TEST-005 | `tests/test_ds_mode.cpp` | `go run ./tools/linnstrument test ds_stock_mode` |
| P05 | REQ-006 | TEST-006 | `tests/test_ds_mode.cpp`, `tests/test_ds_timeline.cpp` | `go run ./tools/linnstrument test ds_stock_music_clock` |
| P05 | REQ-007 | TEST-007 | `tests/test_ds_mode.cpp`, `tests/test_ds_sequences.cpp` | `go run ./tools/linnstrument test ds_stock_music_notes` and `go run ./tools/linnstrument test ds_stock_music_chord` |
| P05 | REQ-008 | TEST-008 | `tests/test_ds_mode.cpp`, `tests/test_ds_arranger.cpp` | `go run ./tools/linnstrument test ds_stock_music_arrange` |
| P05 | REQ-009 | TEST-009 | `tests/test_ds_lfo.cpp`, `tests/test_ds_mode.cpp` | `go run ./tools/linnstrument test ds_stock_music_mod` |
| P06 | REQ-010 | TEST-010 | `tools/virtual/Tests/VirtualTests.cpp` | `cmake --build build/virtual --config Release --target VirtualTests && build/virtual/VirtualTests_artefacts/Release/VirtualTests ds_stock_surface` |
| P07 | REQ-011 | TEST-011 | `tools/linnstrument/stock_library_test.go` | `DS_TEST_FIRMWARE_BRIDGE=1 go test ./tools/linnstrument -run '^TestStockLibraryRoundTrip$' -count=1` |
| P08 | REQ-012 | TEST-012 | `tools/linnstrument/stock_qualification_test.go` | `go test -tags dsqualification ./tools/linnstrument -run TestStockCandidate -count=1 -v -timeout 30m` |

## 11. Execution log template

| Field | Entry |
| --- | --- |
| Phase Status (Pending/Done) | |
| Completed Steps | |
| Configuration checkpoint / source and artifact digests | |
| Quantitative Results (mean ± SD, 95% CI, n, units) | |
| Deterministic counts, p95/max and evidence paths | |
| Issues/Resolutions | |
| Failed Attempts | |
| Deviations | |
| Lessons Learned | |
| ADR Updates | |
| Owner, physical acceptance status and next control | |

For repeated timings retain raw observations, trial count and sampling method. For exact deterministic counts record the count and mark the CI inapplicable. Keep the device gate pending while software results are complete.

## 12. Appendix: ADR index

These decision records are contained in this plan. Append a dated successor before changing a threshold or reopening an architectural choice.

- ADR-001. Preserve stock board, first bank, original instrument data and Updater access.
- ADR-002. Ship one measured capacity, one in-RAM song and one fixed native codec.
- ADR-003. Commit stopped saves through the spare extent and alternate directory.
- ADR-004. Use the 16 × 8 grid and 9 × 8 panel, one scheduler, shared note ownership and four internal LFOs.
- ADR-005. Extend the ordinary backup workflow with opaque DS objects and idempotent logical restore.
- ADR-006. Qualify software before the owner's physical run and bind both to the same candidate hash.

- ADR-007. [Owner-accepted D08–D11, 2026-11-26](dreamsequence/DECISIONS.md#stock-200-decisions-accepted-by-the-owner-on-2026-11-26) govern phrase length, whole-song file actions and the synth acceptance roles.

## 13. Consistency check

- All 12 requirements have automated controls, one canonical path/command pair per test, and an RTM entry. Physical CHECK-001 supplements automated qualification and stays outside the RTM.
- The nine phases carry ordered subtasks, verification modes, dependencies, surfaces, evidence, stop conditions and planning metrics. Each product behavior change follows failing coverage using the identical command. P00 measures existing behavior; P08 adds qualification and packaging. Behavioral defects found there return to their owning phase.
- The 29-feature cross-check groups DS-01/27/29 with mode ownership; DS-02–05 with surface; DS-06–15 with harmony/tracks; DS-16–18 with arrangement/generation; DS-19–21/28 with harmonizers/modulation; DS-22–23 with transport/output; DS-24 with codec, flash and transfer; DS-25–26 with resources, qualification and physical acceptance. The independent parameter and adaptation inventories catch omissions within these groups.
- Document validation covers IDs, commands, paths, phase order and arithmetic. Software and device results are recorded only during execution.
