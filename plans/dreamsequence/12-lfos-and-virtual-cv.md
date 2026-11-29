# 12: four internal LFOs and virtual CV actions

Prerequisites: 11. Owns DS-21 and adapted CV portions of DS-20/DS-28.
These are explicit LinnStrument additions/adaptations, not upstream parity.

## Sources and files

Use upstream crow.lua, crow parameter actions, crow_trigger/crow_v/crow_v_stepped
and crow_clock_out to inventory logical CV/gate/envelope actions. Target
`ls_ds_modulation.ino`, registry additions and shared scheduler/MIDI adapters.
Physical voltage, Crow pullup, i2c and analog inputs remain unavailable.

## Source specification

Four LFO instances. Each has Enabled, waveform, Free/Sync clock, rate/division,
phase 0..359 degrees, depth0..100%, signed offset, reset policy Free/Start/Each
measure, destination and destination-specific amount/range. Required waves:
sine, triangle, rising saw, falling saw, square, random step/sample-and-hold
and random glide. Use separate deterministic PRNG state per LFO. A sample-and-
hold source updates on its configured cycle/trigger, not every scanner visit.

Proposed free rates0.01..20Hz with a registry-defined fixed-point increment;
sync rates use the existing division vocabulary. Modulation-control service at
200Hz is an initial design target, not a measured hardware claim. Phase derives
from elapsed time or musical position, so a delayed UI repaint cannot alter
pitch. Free-run phase continues while paused; Start/measure reset policies
explicitly govern synced phase. Switching rate preserves phase unless reset.

## Work packets

1. Implement fixed-point phase accumulation and wave lookup/interpolation.
   Bound sine error and normalized range to[-1,+1]. Derive free-running phase
   from elapsed time, not count of callbacks. Sync phase follows the source
   clock; loss of external clock follows plan 04's policy. A large elapsed gap
   must account for crossed random cycles without an unbounded loop.
2. Define resolution from wave to virtual-voltage sampling. Proposed signed
   Q16.16 volts, configurable bounds within-5..10V, can represent upstream
   1/12,1/10,1/100 and 1/1000 virtual-volt events to a documented quantization
   error. They are internal units only, never labeled physical output.
3. Route to a whitelisted continuous musical parameter, MIDI CC, or the
   harmonizer source input. Initially one route per LFO makes ownership simple;
   combining LFOs at a target uses ascending LFO index and a summed signed
   offset clamped once. Base parameter values remain stored independently.
   Disabling a route restores its current base, including changes made by events
   while modulation was active. No routes to file operations, mode changes,
   generator actions, arbitrary IDs or other LFO rate/depth unless a separately
   bounded feedback design is added. Four sources must still be usable together.
4. Define ordering: advance phases, apply ordered base-value events, resolve
   continuous overlays, then sample harmonizer/output-dependent values at their
   source scheduler boundary. Trigger actions use base command semantics, not
   the continuous overlay. K1 deferred UI values stay separate until release.
5. For CC output, quantize to 0..127 and send only changed values, default maximum
   25 updates/sec per route, configurable within the proven MIDI budget. Use
   the shared coalescing/priority service; avoid up to 800 CCs/sec just because
   the internal source service runs at 200Hz. No CC mapping is active by default
   until chosen by the user or a verified synth profile.
   Discrete Clock edges use the same MIDI queue and bypass the 40 ms interval
   for continuous CC samples. If the queue is busy, keep the clock action at
   its scheduler position. Admit the previous low before a new high and
   start the active gate timer when the high enters the queue. MIDI wire
   serialization still governs the time between the transmitted edges.
6. Port four logical virtual-CV buses with Off/CV/Env/Events modes and Clock
   on bus 4. Bus values may feed a registered CC adapter or internal source;
   envelopes preserve upstream shape/timing parameters from crow.lua with
   fixed-point evaluation. Gate and Trigger are logical transitions with
   scheduled releases. An optional CC adapter scales/clamps to its configured
   range; a gate can map to 127/0. Document loss of physical voltage resolution.
   Expose the 16 source CV/envelope pairs (CV1..4 paired with envelope 0..4,
   excluding the same numbered output) as logical destinations. Envelope0
   means no envelope. Note-on computes source pitch voltage and velocity*10V;
   per-player active counts govern legato and final release. Shared buses
   retain source ownership/last-action rules, tested for overlapping players.
   Preserve portamento0..1s, virtual tuning reference 20..4000Hz, attack
   0.0001..3s, decay/release 0.0001..10s, sustain 0..1, legato and the five
   linear/sine/logarithmic/exponential/now shapes. The physical audio-based
   tuning action is unavailable; do not pretend to measure an oscillator.
   Include musicutil and Crow ASL curve semantics in 00's dependency pin list.
   The200Hz modulation service is insufficient to promise0.1ms envelope
   resolution; schedule envelope transitions with the finer clock service,
   and separately state the coarser resolution of a MIDI CC output adapter.
7. Audit all Crow event targets, including the pinned output 3 stepped-voltage
   action that calls output 2. Proposed correction targets bus 3 and is recorded
   as a source bug fix. Do not reproduce arbitrary Lua action strings. Event
   triggers and bus clock must fit the shared fixed scheduler capacity.
   The pinned source defaults Crow output 4 to Clock. Each sprocket action
   raises it to 10 V and starts its own timer for the low edge. The low
   interval depends on the current tempo, division and swing side. The stock
   implementation computes the same interval using the rounded beat period.
   The effective duration differs from the ideal by at most 16.34 µs before
   scanner service and MIDI transmission. The comparison against all 2,784
   pinned timing vectors had a maximum difference of 12.385 µs.
   The stock bus owns one gate. Overlapping highs share the earliest low
   deadline. That edge ends the high interval and discards the other pending
   lows from the same interval. This stock adaptation preserves the first low
   and allows the next rising edge to start a fresh pulse. It uses no clock
   storage beyond the existing bus timer. The overlap test crosses the
   microsecond clock rollover and checks that expired deadlines from an
   earlier interval cannot truncate the next pulse.
   Stop and mode exit cancel the active pulse and deliver its low. When you
   disable or retarget an active route, send the old controller its low
   before changing the route. Ordinary and K1 changes use the same
   publication function. Leaving Clock mode waits until the queue accepts
   the low. During ordinary Pause, the current pulse can finish at its
   programmed deadline. The storage-backed deadline heap remains in the
   earlier experiment record. Its independent-timer algorithm would require
   a reserved storage region, owner arbitration and bounded continuation
   time for each scan visit.
8. Persist configuration and random seeds/state according to the native song
   contract. New song/load starts in a documented phase; exact resume after
   power loss is not promised unless the state is explicitly saved. Expose all
   controls in the Mod page and virtual-bus subpages in 14.

## Tests and exit

`ds_lfo_*`: waveform extrema/quarters, sine error<=1/1024 normalized amplitude,
phase continuity, free/sync rate boundaries, four simultaneous LFOs, random
seed repeatability, trigger-held samples, pause/reset/clock loss, long elapsed
gaps and rollover. At1Hz triangle from minimum: values at 0/0.25/0.5/0.75s are
-1/0/+1/0 for the selected phase convention. Record that convention in fixtures.

`ds_mod_route_*`: combined routes, saturation, disable restores updated base,
K1 versus event/LFO collision, invalid target rejection, CC dedup/rate limit,
bus 1..4 gate/envelope/voltage/clock and full scheduler occupancy. Re-run09 and 11
with real modulation callbacks. Mutation examples: advance per callback rather
than elapsed time, change stored base, share LFO RNG unintentionally, or send
every 200Hz sample as CC.

Exit after deterministic traces, bounded CPU/storage ledger, complete adapted
Crow target inventory and Due build. If four sources or envelope coverage
cannot fit, report it to the planner; do not silently reduce the specification.

Refinement applied: separated persistent base from live overlays, fixed feedback
and output bandwidth rules, and included virtual-CV envelope/clock actions.

The experimental asynchronous heap continuation limits each poll to one store
callback, but completing a heap update still takes multiple polls. The owner
must arrange insertion before the physical rising edge at the timestamp used
for the deadline, and must account for root-read and output delay before the low
edge is delivered. After a due report, heap repair must finish before another
high edge. Do not bind this continuation to playback until these timing
constraints are demonstrated for the chosen store and output.

The pinned Norns 2.8.4 clock scheduler has 100 slots shared by all clock
coroutines. A dedicated 100-record Crow-clock timer queue would be at least as
large as the set of successfully scheduled Crow-clock sleeps, but would not
by itself reproduce shared-pool exhaustion, slot-order interleaving, or the
approximately 1 ms scheduler scan. Treat this as a capacity bound for design,
not as evidence of exact timing or full runtime parity.
