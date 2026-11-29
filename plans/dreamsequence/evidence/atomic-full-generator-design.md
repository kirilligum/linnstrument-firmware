# Full-generation atomic commit: next implementation experiment

Status: design only. The existing `background-full-experiment.patch` publishes
the song before a potentially busy reset, and must not be promoted as parity.

At an ordered idle horizon, the background task has a staged song and an
engine snapshot guard. The desired operation must perform no live musical
state or MIDI transport change while its dependencies are busy. If admission
succeeds, the new tempo, generated chord and sequence, position reset and
MIDI transport transition must be ordered at one timestamp.

A possible implementation is a prepared transaction:

1. Validate the staged song and engine guard, including the selected track,
   active patterns, current clock, random lease and transport owner.
2. Build reset candidates using the staged selected-track rows, lengths,
   start/reset modes and queued divisions, plus the live other tracks,
   arranger, active pattern and current harmony. Validate all cursor and
   transform transitions without changing the live engine. A single reusable
   track scratch can bound memory, but the inputs must remain pinned or be
   compared again after callbacks.
3. Resolve the generated first chord for the staged scale and pattern. Resolve
   the current-chord lookup needed by a scale change as well. BUSY leaves the
   song, tempo, cursors, MIDI transport and random owner unchanged. Pin or copy
   the results and verify lookup callbacks did not change the instrument mode,
   owner, relevant tracks, pattern, arranger, clock or staged song.
4. Validate MIDI Stop admission without losing or duplicating a command. Only
   after all preconditions are fixed, send Stop if needed, commit the generated
   fields and tempo, apply the already-prepared reset without any further
   external lookup, then schedule Start. The code must guarantee that no
   routine after Stop can return BUSY or fail after a partial musical commit;
   otherwise it needs an explicit recoverable journal and safe fault behavior.
5. If any source edit, pattern switch, callback, mode transition or stop
   invalidates the plan, discard or recompute it without releasing somebody
   else's random lease. A later Stop must not schedule a stale Start.

This is not yet a complete algorithm. In particular, preflight must account for
`dsGeneratorEngineApply` and `dsGeneratorResetPattern` making separate custom
chord lookups, the selected track changing during asynchronous generation,
and a callback changing nonselected tracks. Avoid comparing padded object bytes
without first establishing initialization, and do not assume hash equality
proves unchanged state. Measure actual stack and static storage under the ARM
toolchain before reserving candidate copies.

Required host tests include a BUSY first-chord lookup before publication, BUSY
current-chord lookup, blocked MIDI Stop, multiple retries, callback mode and
owner changes, changed selected and nonselected tracks, queued patterns,
clock and note-off progress while waiting, exact output order, stop and abort at
each state, and reference comparisons. Every regression must detect a real
fault injection. This software evidence still does not qualify physical timing,
external memory, the protected flash gap, or the final updater.
