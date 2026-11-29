# 16: complete software qualification and candidate build

Prerequisites: 15, all callback integrations and gates from 00..15 complete.
Owns software acceptance across DS-01..DS-29. Produces the first candidate
eligible for physical testing, not an already hardware-proven release.

## Qualification artifact

Create a local candidate manifest under ignored build output. Record source
commit plus working-tree content hashes, upstream/reference pins, toolchain
versions, compile flags, generated input hashes, ELF/map/bin SHA-256, flash/RAM/
storage/stack estimates, test reports and unresolved issues. The same production
sources and parameter tables must build the host tests, Virtual LinnStrument
and Due candidate. Test-only diagnostic alternatives must not replace code in
the shipped candidate. Small persistent golden fixtures stay versioned in tests.

No commit/push/flash follows automatically from a passing manifest. A build
with uncommitted changes is identified as such; never label it as clean HEAD.

## Work packets

1. Audit completeness against feature-checklist.csv, acceptance-matrix.csv,
   source-parameters.csv and platform-adaptations.csv. Expand runtime registry
   counts and action coverage. Every supported feature has real production code,
   meaningful assertions and an explicit user route. No empty stubs, skipped
   hard cases, silent caps or unsupported controls masquerading as implemented.
   The acceptance matrix lists executable test filters. Run each listed
   `ds_…` filter with `go run ./tools/linnstrument test FILTER`. Run
   `TestStockCandidate…` with the qualification commands below. Run
   `TestStockLibraryRoundTrip` with the firmware bridge enabled as shown in
   [plan 17](17-song-and-device-acceptance.md#generate-the-software-test-song-first).
   Record the executed case count with the result.
2. Run the complete normal test suite and DS tests, then all new/changed
   mutation rows and the full mutation campaign at the final integration gate.
   Keep unit cases short. Long campaigns use a separate documented qualification
   runner that compiles/calls the same firmware. Test x86 arithmetic behavior
   so divide-by-zero is not concealed by ARM behavior.
3. Add a sanitizer build of actual merged firmware where supported, with
   address/undefined-behavior checks. Use existing test-tool support if present;
   otherwise add a documented option rather than assuming CXXFLAGS is honored.
   Fuzz valid command sequences, out-of-range indices, corrupted songs and
   interrupted transactions with reproducible seeds. Any discovered bug gets
   a minimal fast regression and mutation before being fixed.

   On a host with GCC or Clang sanitizer support, use
   `LINN_TEST_SANITIZERS=1 go run ./tools/linnstrument test [NAME]` to compile
   the same merged sketch and test files with AddressSanitizer and
   UndefinedBehaviorSanitizer. This creates a separate test executable. Set
   the sanitizer runtime options explicitly for the intended campaign; a
   filtered run does not qualify the rest of the suite.
4. Run end-to-end musical traces: all 3 sequencers, chords/64-tone strums,
   harmonizers, all 15 lanes, four LFOs, virtual buses, simultaneous edits and
   arbitrary arranger jumps. Include a fully populated/high-entropy song from 01
   and sparse normal songs. Distinguish full storage capacity from physically
   impossible MIDI bandwidth: report requested and delivered events, onset
   lateness and rejected requests for every density case.

   The stock library capacity test fills all four song slots and the template
   with distinct deterministic payloads. It cold loads each maximum-size
   object through File, compares the decoded records and cues segment 64.
   The last step uses event lane 15 and a custom chord. The test compares the
   MIDI note and release with the expected pair for that slot.

   ```sh
   go test -tags dsqualification ./tools/linnstrument \
     -run '^TestStockCandidateLibraryCapacity$' -count=1 -v -timeout 30m
   ```

   Run the same workload on DIN and on the UART to the USB-MIDI bridge using
   the production scanner, sender and selected route pacing. The desktop
   fixture models 320 microseconds per DIN byte and rounds the 115200-baud
   bridge UART time up to 87 microseconds per byte. It checks that the modeled
   UART buffer stays inside the mock's write capacity. Both the chord and
   timed-strum cases play eight 64-note chords alongside three fully polyphonic
   12-note tracks at 75 BPM. Capture ordered onsets, matching releases, queue
   peak, pulse completion delay and chord onset spread. The 300 BPM DIN overload
   case must visibly fault, drain every admitted note, and let the user return
   to ordinary playing and reload the saved song. USB packet timing requires a
   device capture.

   ```sh
   go test -tags dsqualification ./tools/linnstrument \
     -run '^TestStockCandidateMIDI$' -count=1 -v -timeout 10m
   ```
5. Run long simulated playback across micros rollover and multiple loop/SPP
   boundaries, tempo changes, clock loss, queues, save/load and mode transitions.
   At least24 simulated hours and 1,000 mode transitions are qualification
   targets outside the fast suite. Check stable allocation, no live-note leak,
   no index drift, deterministic repeat of seeds and no growing queue backlog.

   The stock soak runs the merged LinnStrument 200 firmware. It drives
   24 simulated hours of playback and 500 exit/re-enter pairs. It parses
   MIDI from the real firmware queue and compares the saved song and ordinary
   flash bytes at the end.

   ```sh
   go test -tags dsqualification ./tools/linnstrument \
     -run '^TestStockCandidateSoak$' -count=1 -v -timeout 30m
   ```
6. Run flash-fault and update/backup restore campaigns using production codecs
   and serial protocol. Validate every legacy project/settings/calibration byte.
   Run Go tests for changed companion-tool code and NRPN generation checks if
   any NRPN definitions changed. Do not broaden changes into unrelated browser
   or deployment work.
7. Run Virtual LinnStrument using actual firmware for the complete scenario set:
   mode entry, every Grid/editor/page, exact-value Info, grouped controls,
   deferred edits, save/load, exit and recovery screens. Capture LED matrices,
   screenshots and MIDI for 200, and ordinary-mode regression/unavailable DS on 128.
   A missing Linux GUI/virtual build is a missing validation step; solve it on a
   supported environment before claiming this gate, not by testing a mock UI.
8. Build Due with the pinned core; inspect the final map against01's protected
   flash ranges and current store sizes. Check symbols for unexpected heap use,
   software float in hot paths and duplicate large tables. Validate resource
   assertions and compiler stack estimates. Keep final-device high-water/timing
   counters available without enabling forbidden startup debug defines.
9. Reread the whole change, audit all modified helper callers and adjacent
   ordinary-mode paths, and inspect failure/recovery behaviors. Update the
   candidate manifest only after tests and build use the final exact sources.
   Any subsequent source change invalidates affected results and the binary hash.

## Concrete pass criteria

- All host tests and meaningful mutations pass; no sanitizer or reproducible
  corruption failures remain. All expected musical fixture outputs match.
- Every DS feature row is software-passed or explicitly platform-unavailable
  with its recorded adaptation. There is no pending implementation disguised
  as a hardware test. Full maximum song capacity passed01 and 15.
- No accepted MIDI note is orphaned; no unexplained message/event loss in the
  supported demo and defined stress workloads. Deliberate over-capacity stress
  safely fails and reports its limit, without being counted as musical parity.
- Legacy ordinary playing, sequencer, settings migration, serial/update and
  128 tests pass. No sensor-limit or boot-recovery changes are hidden in the diff.
- Flash/RAM/storage/stack-estimate budgets pass, and exact candidate identity,
  test song, installation/backup/rollback and physical acceptance script exist.
- Physical scan timing, stack high-water, touch feel and synth compatibility
  are explicitly marked pending in the manifest, not inferred from the desktop.

No instrument is flashed in this plan. If capacity or throughput prevents the
agreed scope, send the measurements back to planning; a green small demo is
not a full-port acceptance result.

Refinement applied: bound the candidate to exact source/binary hashes, separated
long stress runs from the fast suite and separated safe overload from fidelity.
