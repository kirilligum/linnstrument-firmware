# 04: clock, transport and bounded scheduling

Prerequisites: 03. Owns DS-22 and timing portions of DS-10/DS-15/DS-26.

## Sources and files

Read lib/lattice.lua in full, lib/divisions.lua, upstream init_sprocket_*,
reset_sprockets, clock.transport.start/stop, transport_multi_* and the K2/K3
branches. Local integration: ls_clock.ino, ls_midi.ino clock/start/continue/
stop/SPP parsing, ls_rtos.ino's reentrant continuous service. Target
`ls_ds_clock.ino` and small dispatch adapters. Keep existing ordinary clock
semantics intact when DS is inactive.

## Timing contract

DS uses 48 pulses per quarter; MIDI clock uses 24. A quarter is 48 DS pulses,
a sixteenth/SPP unit is 12, and a 4/4 measure is 192. Tables include triplet
and dotted divisions; do not round all events to the old 24-pulse clock.
Port the pinned lattice's phase comparison, swing and division-change rules.

Internal clock uses an integer/fixed-point accumulator to avoid cumulative
rounding drift. Deadline units and overflow horizon must be recorded. Tempo
changes preserve musical phase and take effect at the same boundary as the
reference. Derive time-signature measure length from numerator/denominator;
meter edits are stopped-only as upstream specifies.

MIDI-slave timing requires one half-pulse between incoming clocks. Use a
bounded interval estimator and interpolation, resynchronizing at real clock
edges without double firing or reversing musical time. This is an adaptation
of Norns' clock service; test jitter and missing pulses explicitly. No unlimited
free-running guess after clock loss. Proposed loss policy: stop new onsets
after max(500 ms, 8 estimated incoming-clock intervals), mark sync lost, let
tracked notes expire from the last good tempo, and require explicit restart/
continue to resume. Validate against supported slow tempos before freezing it.

## Work packets

1. Port divisions and strum-length units into flash tables with compile-time
   bounds. Add pure conversions among ticks, MIDI SPP and wall time. Verify
   first/last division and index-zero semantics per parameter family.
2. Implement internal phase accumulation and bounded `dsClockService`. Separate
   continuous note-aging pulses from transport advancement so pause/stop cannot
   leave notes alive forever. Keep pending callbacks in fixed storage sized
   from the maximum simultaneous jobs, not an arbitrary small queue.
3. Preserve callback ordering: source note-aging and sixteenth transport tasks
   are order 1, measure/metro order 2, chord order 3. Read all sequence/CV orders
   and ID order from the pinned initialization. The lattice runs pre-actions
   separately; a chord-division event must affect the upcoming step. Use an
   explicit ordered schedule verified by REF-CLOCK, not accidental file order.
4. Implement transport states Stopped/Starting/Playing/PausePending/Paused/
   StopPending plus SyncLost. With internal clock, K2 requests pause on the
   source's sixteenth boundary; a second K2 stops/resets. K3 resumes a pause
   or starts from stopped. External MIDI transport uses the source's full-stop
   behavior. Record exact transport bytes and SPP for song versus pattern
   clock-output preference. Mode exit is a separate immediate cleanup request.
5. Route incoming MIDI F8/FA/FB/FC/F2 correctly without also advancing the
   normal sequencer. Handle SPP before Start/Continue, repeated messages and
   malformed partial messages. Avoid echoing MIDI clock back to its source
   unless the existing routing preference explicitly requests it.
6. Handle service delays, micros rollover, tempo changes, missing clock and
   long playback. Bound catch-up work per service pass. If the backlog exceeds
   the proven recovery horizon, raise a visible timing fault and safe-stop;
   do not silently drop ticks or burst thousands of old notes into MIDI.
7. Add counters for maximum deadline lateness, backlog, service time and sync
   loss. Counters are accessible in the final candidate diagnostic view or
   stop-time transfer. No serial debug printing in the performance hot path.

## Tests and exit

`ds_clock_*`, `ds_transport_*`: 120 BPM quarter=500,000 us; 96 pulses/sec;
24 outgoing clocks per quarter; start/pause/continue/stop/SPP sequences; all
division/swing pairs with deterministic fake time; mixed lengths; tempo ramps;
1/16 boundaries; numerator 1/99; rollover near UINT32_MAX; simulated stalls;
duplicate/irregular/missing MIDI clocks and recovery. Use production dispatch
for input MIDI and continuous-service integration tests.

Discrete ordering and pulse counts match reference exactly. Internal fixed-
point arithmetic should stay within 1 us of its ideal accumulated deadline
before service jitter; measure and document any justified alternative. Strum
interpolation has its own budget in 07. Host scheduled timestamps are not
claims about the physical sender. No unexpected backlog in the defined
software stress workload; measure real scheduler lateness in 17.

Mutation examples: use 24 instead of 48, swap pre/action order, stop aging notes
when paused, truncate fractional periods, or double count an interpolated edge.
Exit after timing fixtures, mutations, old clock tests and Due build pass.

Refinement applied: retained source pause semantics, separated note aging from
transport, and specified the otherwise missing 24-to-48 interpolation policy.

## MIDI-input owner integration constraints

The parser, bounded event queue, timestamp horizon and asynchronous timeline
are implemented as opt-in pieces. The remaining owner must serialize reset,
source attachment, surface start, Stop cleanup, detachment and sync-loss
recovery around those pieces. It must consume an accepted Start before any
later clock edge and attach the new source before starting the lattice. The
parser samples `micros()` when it reads each relevant serial byte, not the physical
wire-arrival time. UART buffering and loop delays can distort measured clock
intervals, especially when bytes accumulate; no hardware jitter bound has
been established. Edges read less than 6 ms apart are currently treated as
duplicates, so buffered legitimate edges may be discarded. The owner and
physical qualification must address this.
The installed SAM 1.6.12 UART receive ring has 128 slots with one reserved;
its `store_char` silently omits a byte when full. Its UART handler also clears
overrun and framing status without reporting them outside the interrupt.
Thus the Dreamsequence queue's overflow fault cannot detect every upstream
serial loss. A full MIDI-slave implementation needs observable receive errors
and an explicitly qualified timestamping and buffering strategy.
Starting empty, 127 consecutive 8-N-1 bytes represent about 40.6 ms at the
DIN UART's 31,250 baud or 11.0 ms at 115,200 baud. These are arithmetic
buffer capacities, not measured safe service intervals.
The installed Arduino Due variant defines `UART_Handler` and delegates it to
`Serial.IrqHandler()`; it is not a weak sketch hook. Adding receive timestamps
or reliable overflow reporting therefore needs an explicit core integration or
equivalent design, with regression tests for ordinary serial and MIDI use.
In the retained `6d2a72...` diagnostic ELF, receive-ring insertion is inlined
into `UARTClass::IrqHandler` and the RX buffer is a local symbol. A linker
wrapper around `RingBuffer::store_char` alone would therefore not intercept
this build; any proposed hook must be checked against the actual final link.
The Start timestamp must not be earlier than the most recent engine or LFO service
time: while an input event is queued, stopped-mode internal note aging must
not run past that event and then attempt to start the external timeline in the
past. If notes are still active, the owner needs a bounded cleanup and output
delivery fence before resetting or attaching. It must not simply freeze note
aging indefinitely while waiting for those notes.

The timeline's `previous` value is a monotonic timestamp watermark even
while the input source is detached. A future queued event waits until its
timestamp, and a stale event faults. Each accepted detached event advances
the watermark. The owner must initialize it at capture or recovery and
maintain it across long idle periods; intervals of half the 32-bit microsecond
cycle or more are ambiguous.
The timeline rechecks the queue after engine service because callbacks can
append input after the original horizon calculation.

On Stop, finish any pulse preceding the Stop timestamp, stop generating new
notes, drain note-offs and outgoing Stop, and detach only after the DIN delivery
fence. The mode-level loss resolver handles completed-pulse aging and flags a
partial pulse as a panic; the owner still needs to invoke it and coordinate
explicit rearm. While loss is latched, clock edges are ignored and transport
commands stay queued until an explicit recovery choice. Continue and SPP are
native extensions that the pinned Norns MIDI clock handler does not implement;
their song-state reconstruction and restart semantics are not yet implemented.
Do not expose the external-clock selection as a completed feature until these
paths, scheduling order and device timing have been qualified.

After recovery, pre-restart clock edges remain ignored. Once Start or Continue
is queued, following edges are retained until a later queued Stop. This keeps
the initial edges even if dispatch and source attachment take multiple loop
iterations; queue overflow still faults rather than silently dropping them.

The incoming harmonizer note queue is separate from the timestamped clock
queue and does not currently retain arrival times. An owner that batches
transport input must also preserve the intended order of interleaved MIDI notes
and transport commands, or explicitly specify and test a different behavior.
Simply capping the engine's clock at a queued Start is insufficient if later
note messages can be flushed as though they arrived before it.
Any unified input queue also has to preserve each note's captured route and
configuration across later panel edits, resolve harmony and modulation after
the preceding clock events, and wait for pending note admission when output
is backpressured before committing a later Stop. These properties need an
end-to-end test through the parser, timeline and MIDI output.

Crow-clock integration requires individual logical pulse times, not only the
latest service time. The current internal clock stores an aggregate phase; a
backlog spanning tempo changes cannot be reconstructed by dividing that phase
by the current tempo. A possible implementation is a bounded timestamped
pulse queue fed as each elapsed time interval is accumulated, with fractional
phase carried across tempo changes. It must preserve the existing 48-PPQN
phase and overflow rules, define rounding and wrap behavior, bound work per
service, and serialize pulse, tempo-change, stop, and timer-expiry events.
Alternatively, drain to an explicitly verified horizon before every tempo
change. Neither approach has been selected or qualified yet. Reference tests
must include sparse service, multiple tempos while pulses are pending, equal
timestamps, wrap, backlog overflow, and no duplicate or stranded pulse.

Candidate continuation contract for review and implementation:

1. Capture each interval's start, end, tempo, starting integer phase, and
   fractional remainder before committing the corresponding clock update.
   Intervals are contiguous and ordered, including zero-pulse intervals.
2. Reserve space before accepting a tempo or transport event that would create
   another pending interval. When storage is full, return backpressure while
   retaining the triggering event and prior interval; never overwrite either.
3. Generate at most the owner's pulse budget from the oldest interval. Keep
   the next timestamp pending until the owner has ordered it against transport,
   UI, MIDI input, and expired Crow timers. A callback that yields must resume
   without emitting the pulse or its side effects twice.
4. Retire an interval only after every generated crossing and its associated
   event work have committed. Stop, panic, loss, and restart must explicitly
   cancel or drain both pending events and any virtual-clock output.
5. Size the storage and measure the producer, consumer, interrupt, and output
   paths on the target. A caller-provided capacity is not by itself proof that
   the product can sustain all upstream inputs or recover from backpressure.

These rules describe an unimplemented candidate; the isolated interval helper
cannot serve as the production timeline on its own.

For a standalone internal-clock owner, preflight both the clock accumulation
and the new interval on temporary values. Before publication, verify that the
interval's crossing count equals the change in the clock's whole-pulse count.
Only then reserve and publish the interval and clock state. Maintain
`pending == clock.phase / 60000000`; a successful token commit decrements
`pending` and subtracts one quantum exactly once. An exhausted queue slot may
need retiring before retrying a FULL result. A tempo command cannot safely be
committed ahead of older pending pulses without a proven total event order.
FULL or a busy callback must leave the triggering command available for retry.
The separate transport and UI timelines, reentrancy, aliasing, stop/panic
cleanup, and any physical output still require their own contracts and tests.

Proposed native tie policy for the future broker: process stop and panic first;
while running, finish the current pulse and all of its ordered side effects
before accepting another event. At an otherwise equal timestamp, dispatch the
pulse before a newly arriving tempo command, and order a Crow clock high before
an expiring Crow clock low. This is a deterministic adaptation, not a claim
that Norns always resolves ties this way. Start, continue, seek, UI actions,
other automation, output backpressure, and late-event handling still require a
complete priority table before implementation. Tests must cover both normal
order and every interrupted/resumed boundary, including stop during a pending
pulse. Do not wire a partial ordering into the instrument.

Broker implementation constraint: a source that is temporarily unavailable
cannot be treated as empty, because it may contain an earlier event. A service
pass must either obtain a stable peek from every relevant source or return
backpressure before dispatch. It must hold the chosen source token across any
resumable dispatch, commit that token exactly once after its side effects are
accepted, and enter a fail-safe state if commit fails after side effects. Source
callbacks need an explicit reentrancy and ownership contract. All compared
timestamps must lie in the same unambiguous half-cycle window. These are
requirements for the future integration, not evidence that the current mode
already provides them.

The pinned `transport_start.csv` now narrows the internal K3 implementation:

1. On a paused or stopped start, apply the loop-start sequence signals and
   schedule one quarter-beat sync against the continuously running system beat.
   A stopped start also resets the sprockets. Preserve the original touch token
   until all synchronous start preparation is committed.
2. Keep the scheduled source alive through the wait. K2 during this interval
   sends MIDI Stop and sets the pending stop flag without cancelling the start;
   K3 during the wait clears that flag without scheduling a second start.
   MIDI backpressure must retain the K2 token without replaying its side effects.
3. At the selected sync timestamp, enable the sprockets and start the lattice;
   if K2 set the stop flag, preserve it for the next quantized pause. Publish
   state only with the source commit, and fault safely if a commit fails after
   irreversible output. Select equal-timestamp ordering explicitly; the Norns
   scheduler fixture alone does not establish the native tie order.
   The pinned sixteenth callback rolls back lattice transport and its own phase
   on the pending-stop path. When K3 cleared that stop, it instead calls the
   Continue routine once; actual MIDI bytes depend on the configured port mode.
4. Test paused and stopped starts, tempo changes, K2 and K3 during the wait,
   output backpressure, cancellation on mode exit, equal-time pulse ordering,
   clock wrap, and failed source commit. Reconcile the existing LFO start signal
   and outgoing MIDI Start/Continue placement with their independent semantics.

The quarter-beat source and reference fixture are experimental. The ordered
K3 control, lifecycle owner, input watermark, physical output fence, memory
budget and hardware qualification are still required.

For the standalone internal-clock product, initialize the system-beat anchor
to zero when a newly entered Dreamsequence session starts its internal clock,
then advance that clock continuously during pauses. This is a native session
origin, not a claim that it reproduces the arbitrary pre-existing beat phase
of a Norns that was already running. The owner must pin the clock and anchor
for the session and release them in order during mode exit. MIDI-slave clock
and restore/re-entry need separate phase and ownership rules; do not reuse this
internal-clock assumption for them.

Candidate integration contract for the remaining K3 work: a caller-owned start
controller wraps the existing quarter-resume source as a timeline source. Its
peek and release delegate to that source. K3 prepares the three sequence start
signals and records the starting state before scheduling one source item; the
controller retains a separate stop-during-start flag for K2 and clears it for
K3. At the item timestamp, its dispatch preflights and resumes the paused engine,
then either requests the pending pause or schedules the appropriate MIDI
transport action. The wrapper's commit first commits the source token and only
then publishes the resulting surface state. If dispatch has made side effects
and commit fails, fault the broker and clean up; never replay the dispatch.
The touch adapter must retain a K2 token across a blocked MIDI Stop and keep the
start source scheduled. Serialize all of these operations with the clock and
input watermark owner. This is a candidate contract, not a wired implementation;
prove its abort path, callback ownership, LFO timing and memory costs before
enabling the product binding.
