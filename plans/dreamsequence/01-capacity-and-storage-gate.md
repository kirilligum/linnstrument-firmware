# 01: stock-hardware capacity and storage gate

Prerequisites: 00. Owns DS-26 and the capacity part of DS-08, DS-17 and DS-24.
This is an executable feasibility experiment when implementation is authorized.
Later feature implementation is blocked until it passes.

Current result: the baseline executable and fixed legacy flash layout fail the
saved-plus-arbitrary-live-state requirement under the stronger 53-bit increment
bound in [capacity-lower-bound.md](evidence/capacity-lower-bound.md). Even if
all SRAM is assigned to the two song states and no memory is reserved for the
port, the deficit is 50,557 bytes. This does not prove that a smaller complete
firmware or a different, fully compatible legacy layout cannot work. The gate
remains open for those alternatives and for any separately scoped hardware
design; passing unit tests for isolated features does not resolve it.

## What must be proved

One maximum-populated song, all runtime state, editing workspace, a recoverable
save mechanism, original settings/calibration and all original sequencer projects
must fit simultaneously. Code growth, flash bank boundaries and stack count too.
Report song-slot and template capacity separately. No required external storage
or companion is authorized. The CPU's suitability is not settled by a RAM sum.

## Baseline arithmetic

| Quantity | Bytes / derivation |
| --- | --- |
| SRAM total | 98,304 |
| Baseline `.relocate` plus `.bss` | 86,308 |
| Unallocated before stack | 11,996 |
| Complete flash binary | 164,464 |
| Second flash bank | 262,144 |
| Existing bank use | 4 + 44 + 17*6,216 + 4 + 2*11,720 = 129,164 |
| Bank remainder | 132,980 |
| Code growth before second bank | 97,680 |
| Sequence grids | 3*4*16*2 = 384 |
| Other compact base grids/lengths/masks | 288; combined base 672 |
| Event addresses | 64*16*15 = 15,360 |
| Events with 16-byte records | 245,760 |
| Events with 28-byte serialized records | 430,080 |
| Custom chord addresses | 9*4*14*16 = 8,064 |
| Custom chords at 4 bytes each | 32,256 |
| Full song, 16-byte events, before settings | 278,688 |
| Full song, 28-byte events, before settings | 463,008 |

The 16-byte candidate uses three int32 values. The 28-byte candidate uses
three serialized doubles. Neither is a lower bound, and int32 is not an
automatic substitute for Lua numeric/controlspec behavior. Compression may
help repetitive songs; it does not guarantee that arbitrary populated songs
fit. Static dimensions also do not establish how many bits every target needs.

The illustrative streamed runtime in evidence/resource-budget.json totals
24,844 bytes. Reusing 17,580 bytes of exclusive ordinary-mode mapping/sequencer
state plus a 4,096-byte stack reserve gives 97,668 bytes used, 636 remaining.
This is an allocation model, not measured firmware. It omits any newly
discovered dirty overlays, additional players, UI transactions and save workspace
until measured. The 4,096 reserve is a minimum planning allowance, not proof of
worst-case stack use.

## Work packets

1. Produce the baseline Due ELF/map, sizes of Configuration, project slots,
   mapping/sequence runtime, linker boundaries and flash addresses. Check
   ls_settings.ino's actual offset equations and DueFlashStorage's erase/write
   granularity. Assert all reserved ranges are disjoint. Read the linker script;
   the compiler's advertised 512 KiB program limit is not permission to overwrite
   bank 1 settings. Include duplicated config and working/saved project slots.
2. Expand the complete target registry from 00. Compute minimum/maximum encoded
   sizes per parameter and event operation, including limit operands, triggers,
   presence bits, references and index tables. Separate raw/normalized control
   semantics. Give an explicit precision contract for every adapted parameter.
   Calculate worst-case bits from the reachable value domains where possible.
3. Prototype at least packed fixed records and variable records with interning.
   Use actual codecs intended for production, not compression of a JSON export
   that will never run on the Due. Generate empty, typical, all-unique,
   full-random/high-entropy, maximum numeric and full-custom-chord songs.
   Exercise every address, including segment 63/step 15/lane 14. Round trips must
   preserve all logical values. No content-dependent truncation or slot limit.
4. Design backing storage plus an edit transaction scheme. Account for a live
   song, previous valid save/recovery journal, allocator/index metadata, wear,
   template/global masks and compaction workspace. An A/B save of an entire
   song costs two copies unless a proven alternative is used. Measure maximum
   journal growth and prove recovery at each write boundary. RAM-only editing
   plus streamed read-only flash is insufficient for unlimited live edits.
5. Demonstrate bounded arbitrary playback reads and edits: event-step prefetch,
   chord lookups after scale changes, queued jumps from segment 1 to 64, edits
   to a noncached segment, copy/insert/shuffle and generators while playing.
   Identify every operation that writes or erases flash. If flash stalls
   executing code or blocks scanning, do not call it asynchronous merely
   because it is behind a service function. Establish an idle-only save design
   with enough RAM for all unsaved changes, or a genuinely safe alternative.
6. Audit possible runtime reuse. List every access to noteTouchMapping and
   seqState across all .ino files, MIDI cleanup, settings and serial handlers.
   Prototype a fixed exclusive arena/union only after proving lifecycle guards.
   Do not repurpose calibration, sensor arrays, MIDI queues or expression caches
   that are still used in DS. Use the actual types to measure union size and
   alignment. Include chord scratch up to 64 tones and pending output state.
   The current diagnostic ELF contains two 8,192-byte per-channel/per-number
   timestamp tables, `lastMomentMidiCC` and `lastMomentMidiPP`, used by ordinary
   MIDI decimation. They are candidates for an access audit, not free memory:
   serial, user firmware, MIDI, reset and background paths can also touch them.
   Before considering an overlay, prove exclusive ownership through entry,
   exit and recovery, preserve ordinary MIDI state and behavior, and test every
   remaining caller. The timestamps use microseconds, so simply truncating them
   to 16 bits wraps about every 65.5 ms and changes decimation behavior; user
   firmware can set the decimation interval to 127 ms.
   In particular, expression initialization clears both tables while calling
   `performContinuousTasks`, and the normal switch CC/sustain path reaches the
   CC table. Any proposed ownership guard must account for those paths, not just
   the Dreamsequence source files. Incoming NRPN changes can invoke expression
   initialization, and the ordinary all-notes-off path sends CC through the
   same tracking code. Saving and restoring the arrays alone is insufficient
   if one of these paths runs while the memory is borrowed. No overlay has been
   established.
   Storage save, delete and load appear sequential in the file service, but
   `dsFileStorageInstall` explicitly retains and validates all three as
   nonoverlapping live objects. A union of those tasks would require redesign
   of installation, transition, cancellation, recovery and pointer lifetimes;
   merely overlapping their current fields violates the existing contract.
   Likewise, the startup task retains and services the blank-initialization task,
   so those two members are not interchangeable simply because both occur at
   startup.
   The [ARM workspace ledger](evidence/arm-workspace-ledger.md) records measured
   sizes, including the limited theoretical saving from the three file tasks and
   the remaining space for the experimental ordered timeline.
7. Build the prototype for Due. Measure static allocation and compiler stack
   reports/call-depth estimates; prepare a high-water diagnostic for final-device
   qualification. Estimate bounded per-call cost, including integer-width and
   software floating-point surprises. Treat the 84 MHz tick calculation only
   as a gross ceiling: at 120 BPM, 48 PPQN gives 96 pulses/sec, not exclusive
   CPU ownership. Sensor/LED/MIDI work remains live.
8. Write a decision with a byte ledger, codec specifications, data-access bounds,
   flash map, resource assertions and failure results. Update CONTRACTS before
   dependent code. Keep successful prototype code only if it is production
   quality and tested; temporary build products stay ignored.

## Tests and required evidence

Tests `ds_capacity_*` and `ds_storage_core_*` call the real codec/store. Mutations
must detect a missing last lane, an aliased chord address, dropped high bits,
incorrect lengths and overlap with legacy flash. Inject torn writes and verify
old or new valid state, never a partially decoded song. Validate malformed data
without reading out of bounds. Desktop flash fakes need the real erase/page
semantics where correctness depends on them; a byte array alone is not proof.

Pass requires the worst case to fit with all protected data and workspace,
minimum 4 KiB stack reserve plus an explicit unallocated margin, code below
its proven partition boundary, and no unexplained allocation allowance. Record
an engineering target of at least 4 KiB unallocated beyond the reserve; lowering
it requires evidence and a planning review. Physical maximum stack and latency
remain final-candidate gates in 17, not claims made here.

Fail if only typical songs fit, if numeric values are silently quantized, if
live edits cannot be retained, if writes can clobber existing user data, or if
recovery/stack/notes are omitted from the sum. Return exact deficit and rejected
designs. Do not implement the other 16 plans as a reduced product. Hardware
replacement or added memory would require a separately scoped plan and the user.

Refinement applied: added full edit workspace, crash-safe save overhead,
firmware growth into the settings bank and numeric-domain limits. A small
playback cache alone cannot satisfy this gate.
