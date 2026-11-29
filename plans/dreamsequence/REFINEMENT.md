# Planning review and refinements

Reviewed on 2026-11-03 by the current planning model after drafting all 18 plans.
This records a planning review, not a code review or passing implementation.

## Per-plan second pass

| Plan | Gap found in the first design / source review | Refinement incorporated |
| --- | --- | --- |
| 00 | Script pin alone does not pin Norns er/util/params; seed equality is not PRNG equality. | Pin dependency semantics; record draw streams and source runtime expansion; add musicutil/ASL for adapters. |
| 01 | A streamed playback cache ignores dirty edits, saved copies and code/storage overlap. | One worst-case ledger includes edit transactions, recovery, virtual players, pending MIDI and code partition; hard failure before feature work. |
| 02 | Small event fields can change controlspec semantics; hidden rotation fields appear disposable. | Typed registry/codec and stable IDs; preserve action history; distinguish stored/deferred/effective values. |
| 03 | Display changes can expose an exclusive union to ordinary cleanup while DS still runs. | Independent mode/ownership state machine; guarded callers; incremental entry/exit and overlay ownership. |
| 04 | Existing24-PPQN clock cannot directly supply DS48; paused notes still age upstream. |48-pulse scheduler, interpolation policy, source callback ordering, independent note aging and explicit clock loss. |
| 05 | queueMidiMessage drops without returning success; physical output merges player identities. | Enqueue acknowledgment, reliable pending offs, defined destination identity and actual sender-delay tests; separate virtual lifetimes. |
| 06 | There are 25 maps, not only 9; negative input and empty masks are real inputs. | All16 custom-mask variants, floor/modulo arithmetic and explicit empty-versus-absent behavior. |
| 07 | Max notes25 means unthinned, potentially64 tones; naive exponent tables can overflow. | Derived normalized curve with small fixed table,64-tone sizing, interruption tokens and per-interval tempo sampling. |
| 08 | Queued pattern changes can retain the old length; probability and accent are not per-note/global. | All6x5x3 start/reset/change cases, queue-length refresh, step probability and per-track swing phase. |
| 09 | Event actions are distinct from parameter assignments; nonlinear wrap is not modulo. | Ordered pre/post event execution, same-value actions, target-specific deltas, stored inactive-step events and full occupancy. |
| 10 | Porting only named note shapes misses generator parameter side effects and unbounded retries. | Complete3+9 algorithm list, wrappers/helpers/draw order, atomic output and explicit deadline/watchdog failure. |
| 11 | Harmonizer input is available, and output follows a timer rather than incoming note-off. | Preserve actual timed-note semantics and configured dynamics; exact signed virtual-voltage rounding and Auto-rest. |
| 12 | LFO overlays could overwrite saved values or flood MIDI; Crow adapter state was omitted. | Separate base/effective state, acyclic routes, coalesced CCs,16 virtual pairs and all envelope parameters/shape resolution. |
| 13 | Grid copy timing comment disagrees with code; held touch releases can reach a different view. | Timer behavior fixtures, touch ownership, chord propagation/custom-copy and hidden-step/page coverage. |
| 14 |9x4 cannot display ordinary Norns text; deferred edits might exceed a small buffer. | Exact coordinate map, relative strip,16x8 Info overlay, all-parameter staging and context/reachability tests. |
| 15 | Legacy update backup does not include new DS flash, and mode exit can lose unsaved arena data. | Versioned streaming backup/restore/update, dirty-state policy, old-data fault tests and no default layout migration. |
| 16 | A passing host test can refer to different source than the delivered binary. | Exact content/binary manifest, actual merged firmware throughout, full feature/capacity audit and final-build identity. |
| 17 | A first complete build cannot already be proven on hardware; demo voices/timing were vague. | Software-qualified candidate first, explicit20-bar/40-second song, physical metrics and acceptance results separate from host results. |

## Cross-plan checks

- Dependencies are acyclic. Shared contracts precede implementation. Storage
  feasibility happens before engines/UI; File-page persistence later uses that
  proven backend. Later adapter implementations trigger reruns of earlier
  integration tests, without pretending those callbacks already existed.
- MIDI owns physical note lifetime; virtual destinations retain separate
  logical lifetime. Mode cleanup cannot discard either. All new states feed
  the resource gate; the earlier24,844-byte illustration is not a final ledger.
- Event actions, UI changes and generator side effects use the same parameter
  registry. Deferred values and modulation overlays cannot corrupt base values.
- Grid coordinates convert once. The Info overlay stays in the left Grid and
  leaves the right transport controls and physical control column accessible.
- Every high-level feature has a primary plan and acceptance record. All136
  active source declarations and 28 platform facilities have plan owners;
  runtime-expanded counts remain an explicit plan 00 deliverable.
- Every plan names actual source anchors, intended production boundaries,
  test cases and mutation ideas. Planned tests are not marked implemented.
- The user tests no incomplete hardware milestone. Code tests and Due builds
  run during implementation;16 qualifies a complete candidate;17 handles the
  first physical trial and any subsequent complete corrected candidate.
- No firmware file, existing test, build tool or repository instruction was
  changed by this planning work. No commit, push or device flash was performed.

## Remaining evidence gates, not missing feature plans

Stock hardware fit remains unresolved. Plan 01 may demonstrate that the full
scope cannot fit; it may not turn that result into a reduced port. The precise
physical codec and allocations follow that measured decision. External Norns
helper pins/oracle generation belong to 00. Panel B and four LFOs are documented
design defaults. The owner subsequently confirmed the Beetlecrab Audio Vector
([D11](DECISIONS.md)). Verify any synth-specific CC mapping before physical use.
No hardware timing, stack high-water, touch feel or final synth compatibility
has been established. All are assigned explicit acceptance work.

The initial document integrity results are recorded in
evidence/planning-validation.json. That snapshot predates implementation work
and source-manifest updates; it is not a validation of the current worktree or
a firmware test result.
