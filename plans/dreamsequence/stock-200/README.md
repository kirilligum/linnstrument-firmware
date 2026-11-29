# Dreamsequence on a stock LinnStrument 200

**Software qualified. Device trial pending.** See the [stock implementation record](../progress/stock-200.md#software-qualification-and-device-package) for the candidate and verified results. Deliver a separate Dreamsequence mode on the unmodified LNL00574, alongside ordinary playing and the original sequencer. The instrument owns editing, song storage, clocking, and modulation. An external synth supplies sound via the selected MIDI output. The Dreadbox Nymphes is required for physical acceptance. The owner-confirmed Beetlecrab Audio Vector is an optional compatibility trial. The musician uses the left 16 × 8 grid and right 9 × 8 panel. A computer is useful for backups and firmware updates. Physical testing begins with the final software-qualified candidate.

## Scope and precedence

The owner accepted [D08–D11 on 2026-11-26](../DECISIONS.md#stock-200-decisions-accepted-by-the-owner-on-2026-11-26). The [execution plan](../../dreamsequence-stock-200-execution.md) carries these decisions into the software and device checks.

Use this folder for implementation decisions. The [original plans](../README.md), [contracts](../CONTRACTS.md), [adaptations](../platform-adaptations.csv), and pinned fixtures supply musical behavior, coordinates, and test expectations. Earlier storage backends, compiler experiments and prototype transfer formats are historical evidence. Nothing created on those prototypes needs importing. Existing LinnStrument playing modes, the built-in sequencer and its 16 user projects, calibration, and the ordinary Updater remain supported product features.

### Ownership across the nine phases

| Owner | Responsibility and entry points |
| --- | --- |
| The current editable song | One RAM representation holds authored values. The grid, panel, generators and event editor call its edit operations. The engine reads those same patterns, parameter bases and sparse records. Playheads, active notes, LFO phase and touch gestures belong to the runtime. |
| The musical engine | One ordered dispatch path schedules touches, clock events, generated notes and modulation. Physical MIDI uses the existing output queue. The same note-lifetime owner tracks physical and virtual notes, and internal modulation feeds its destination directly. UI feedback reads the result of the operation that actually ran. |
| The song codec | One fixed schema and one firmware implementation own musical field order, keys and validation. Templates and songs use identical bytes. Flash and serial import/export use that codec; the host carries opaque song bytes. A version mismatch produces an explicit error. |
| The internal-flash store | One stopped writer publishes songs, the template and settings through the directory commit in phase 03. The File page and serial restore call it directly. The desktop substitutes the flash device, clock and MIDI endpoints at the existing hardware seams. |
| The existing updater/backup tool | One complete backup/restore workflow includes the DS objects and the instrument's existing data. The host owns archive integrity; the firmware owns musical semantics. Phase 07 replaces the prototype DS ticket workflow. |

Keep one set of capacity constants, one set of address calculations and one parameter registry. Use normal functions and existing firmware conventions. Share operations with the same semantics across callers, including the three tracks and four LFO instances. Introduce a reusable type only when actual callers share a responsibility. A common result for an edit or save can drive both UI and serial responses without a second command framework. Retire displaced prototype callers, defines, registration hooks and prototype-only tests together during implementation. Keep independent musical fixtures and their expected results.

| Product property | Planned contract |
| --- | --- |
| Patterns and arrangement | Three independent note sequencers, four 16-step patterns each, 12 pitches per row. Four 16-step chord patterns, nine scales, eight masks per scale, 64 arranger segments. A repeated pattern may have different automation on each occurrence. |
| Banks | Four independent numbered **saved songs**, plus the separate user template. Each song recalls its own parameters, patterns, overrides, modulation and arrangement. A 64-step phrase can sequence four native 16-step patterns within one song. |
| Populated records per song | Size **256 events / 64 overrides** and **512 events / 256 overrides** on paper in phase 00. In phase 02 select one pair of pool bounds using the same implementation and worst-case measurements. That pair applies to every song and template and is shown on the panel. There is one shipping build. |
| Address space | All 64 × 16 × 15 automation addresses and 9 × 4 × 14 × 16 chord addresses. At capacity, replacing an existing record still works, inserting a new one reports which pool is full, deleting frees its place. |
| Working state | One bounded editable RAM song. Edits during playback become audible at documented boundaries. Whole-song Save and Load require stopped transport. Patterns and arrangement can change during playback. Power loss discards edits since Save. Normal exit from a dirty song offers Save, Discard or Cancel. |
| Other behavior | Four internal LFOs, virtual CV adaptation, real MIDI input harmonizer, one selected physical MIDI route, panel option B, safe model-128 behavior, the original sequencer projects, instrument settings, calibration and startup recovery. |

## Work in this order

| Phase | Concrete deliverable | Exit evidence |
| --- | --- | --- |
| [00. Baseline and budgets](00-baseline.md) | Inventory of actual entry points and a byte ledger for both capacity estimates | Reproducible baseline and hard budget ledger |
| [01. Song model and codec](01-song-codec.md) | Versioned, bounded sparse song with dense note grids | Independent golden bytes, exact round trips, rejection cases |
| [02. Editable song and target fit](02-live-song.md) | Actual edit, lookup, undo-by-discard and resource ownership | Fully dirty song fits, bounded reads and atomic bulk edits |
| [03. Internal flash and recovery](03-flash.md) | Four songs, template, global records and recoverable saves | Torn writes recover old or new state and preserve legacy bytes |
| [04. First end-to-end song](04-first-song.md) | Settings pad to editing, MIDI, Save, simulated reboot and reload | One software-tested playable song through production entry points and a retained stock Due link |
| [05. Musical engines and timing](05-music.md) | All musical operations, routing and independent clocks | Pinned-reference and integrated MIDI/ordering traces |
| [06. Grid, panel and file operations](06-instrument-ui.md) | All editing, performance and file operations reachable from the pads | Automated 200 and 128 scripts, captured LEDs and MIDI |
| [07. Backup, restore and updates](07-transfer.md) | Verified transfer of the original instrument data and DS library | Archive, protocol and simulated update/rollback round trips |
| [08. Qualification and delivery](08-release.md) | Exact candidate image, guide, demo, reports and final device run | The single selected capacity passes software qualification, with physical results recorded separately |

Every phase depends on the previous phase. Phase 02 selects the capacity; phases 03 through 08 integrate and verify one product. Later code can invalidate the byte ledger. On a measured miss, locate the responsible allocation or call path, correct it once and rerun the affected checks. If the intended behavior no longer fits, reopen the capacity decision with the measured deficit. A journal, external memory, alternate codec or smaller runtime profile is outside this architecture.

## Handoff instructions for the implementing model

1. Read [CLAUDE.md](../../../CLAUDE.md), the current phase, and its linked musical specifications. Use the actual worktree including untracked inputs. Locate functions by symbol because the Arduino sketch merges many alphabetically ordered files. Some historical filenames and proposed interfaces differ from the current tree.
2. Take one numbered packet at a time. Read its current callers and tests. Reuse correct implementations from the root worktree. If an experiment demonstrates a missing behavior, reproduce it through the stock entry point and implement it there. Migrate callers to that implementation and remove superseded code in the same packet. Preserve unrelated work and the original instrument's features. Match nearby code style and keep type declarations in ordinary headers when Arduino concatenation order affects visibility.
3. For each firmware change run its focused tests, the complete desktop suite, meaningful mutations for new or changed checks, then the pinned Due build. Common commands from the repository root are `go run ./tools/linnstrument test NAME`, `go run ./tools/linnstrument test`, `go run ./tools/linnstrument mutate NAME`, and `go run ./tools/linnstrument build`. Substitute an actual test substring for NAME. Run mutations in an isolated copy whose sketch folder is named `linnstrument-firmware`. Preserve the local modifications and verify restoration. Capture the original control build once in phase 00. From phase 04 the standard target build includes DS. Exercise ordinary modes in that same image.
4. Record each run's phase/packet, changed symbols, capacity, command and result, source identity, code/static RAM and worst stack path once under `plans/dreamsequence/progress/`. Keep the handoff current with outstanding issues, the next packet and a link to that run. Link the same evidence from the feature checklist when it supports an acceptance claim. A compiled-out path, fake physical driver in a target build, old log, or passing host-only test cannot close a product integration item.
5. Audit all 29 rows of the [feature checklist](../feature-checklist.csv) and corresponding [acceptance rows](../acceptance-matrix.csv). For the stock instrument, annotate DS-08, DS-17, DS-24 and DS-26 with both legal-address and populated-capacity tests. Retain prior baselines and their labels. Deliver the final image for the user to flash. Follow repository rules on commits, publishing and the physical instrument.

### Suggested acceptance test names

These names describe tests to add or map to equivalent existing tests during implementation. Start with the failing assertion in the middle column. Use the last column to check that the assertion detects a relevant defect.

| Proposed desktop test | Observable result | Example mutation |
| --- | --- | --- |
| `ds_stock_codec_last_address` | The final legal event and override each reload at their original keys with their original values. | Decode a key using the wrong lane stride. |
| `ds_stock_full_replace_then_insert` | Updating an existing event in a full song succeeds, a new insert returns Full and deletion permits exactly one insertion. | Apply the capacity check before key lookup. |
| `ds_stock_copy_over_capacity_is_atomic` | When only the last copied entry exceeds the pool, both segments and the song revision match the pre-copy snapshot. | Publish an earlier copied entry before preflight finishes. |
| `ds_stock_torn_directory_reboot` | Reboot after a torn directory write loads an intact prior song and all other mapped objects. | Reuse the current directory's erase page for its replacement. |
| `ds_stock_second_occurrence_reload` | A touch-authored event changes only the second A occurrence before and after cold reload. | Look up automation by chord pattern instead of arranger segment. |
| `ds_stock_dirty_exit_cancel` | Cancel returns to an editable dirty song while Discard reloads the last committed state. | Clear dirty state before the user resolves the dialog. |
| `ds_stock_restore_retry_after_reboot` | After a reset during restore, retrying the same archive leaves the slot and its neighbors with the expected contents. | Select the spare as the logical destination on retry. |

Use the phase-specific failures, ledger and next packet in the handoff. For example, a phase 04 report should identify exactly which selector action produced MIDI, what persisted through simulated reboot, and whether that same set of product functions linked under the normal target rules.
