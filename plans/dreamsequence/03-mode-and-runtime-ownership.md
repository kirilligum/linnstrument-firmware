# 03: mode selection, runtime ownership and recovery

Prerequisites: 02. Owns DS-01, DS-27 and DS-29, and the arena proven in 01.

## Sources and integration points

Read the current special-mode branch in handlePerSplitSettingNewTouch
(ls_settings.ino), the corresponding painter in ls_displayModes.ino,
handleNewTouch/handleXYZupdate/handleTouchRelease (ls_handleTouches.ino),
resetAllTouches (ls_noteTouchMapping.ino), performContinuousTasks
(ls_rtos.ino), applySerialMode, settings writes and MIDI route changes.
The existing Sequencer pad is column 14, row 4. Proposed DS selector is
column 14, row 3, visually below it. Confirm that location remains unused at
implementation time on both models.

Target `ls_ds_mode.ino`, shared types and small guarded calls at those dispatch
sites. Do not change the special hardware sequencing marked `/*!!*/` in setup.

## Work packets

1. Add an explicit runtime state: Inactive, Entering, Active, Leaving, Fault.
   `dsCanEnter` checks model, validated storage and mode conflicts. On 128, show
   an unavailable indication without activating or painting clipped controls.
2. Entry first stops the old sequencer/arpeggiator and ordinary note sources,
   releases their notes and expression, and waits incrementally for necessary
   cleanup to enter the existing output queue. Cancel touch gestures before
   changing memory ownership. Only then activate the DS arena and initialize it.
   Hold new musical touch input during transition; keep Global Settings usable.
3. Exit stops new DS notes/strums/modulation, cancels UI/deferred actions, and
   requests note-offs through plan 05's interface. The initial implementation
   can expose these interfaces with an empty note state, but cannot claim note
   cleanup tested until 05 integrates. Finish transition only after pending
   cleanup no longer refers to DS memory. Reinitialize ordinary runtime before
   allowing ordinary input. Preserve the user's original sequencer project.
4. Audit every union/arena caller. Normal note-map reset, MIDI all-notes-off,
   settings changes, switch assignments, split changes, touch release and the
   serial path must not reinterpret DS bytes as ordinary structs. Add guards
   at ownership boundaries, not scattered assumptions based only on displayMode.
5. Route performance-area presses, moves and releases to DS before ordinary
   note/low-row logic while DS is active. Continue using the normal scanner,
   calibration, phantom handling and three-touch-per-column limit. Control
   column settings still work. Suppress ordinary MIDI-light feedback over the
   DS display while preserving MIDI input processing.
6. Define temporary settings overlays versus true mode exit. Opening Global
   Settings keeps DS runtime ownership and transport unless entering serial/
   sleep or changing a resource that requires stopping. Returning restores the
   DS screen. Selecting ordinary Sequencer exits DS safely before enabling it.
7. Add settings/save guards: existing `storeSettings()` only checks the normal
   sequencer. Never write flash during DS playback without the storage proof.
   Serial/update mode and MIDI route changes request a stop/cleanup transition.
   No blocking flush loops; if output stalls, remain recoverably Leaving and
   report the state. Firmware update access must still work.
8. Add production reset helpers to desktop fixture reset and model switching.
   Detect accidental retained pointers/flags after repeated transitions. Do
   not add a persistent Configuration mode flag unless separately designed with
   the full migration sequence from CLAUDE.md.

## Tests and expected behavior

`ds_mode_*`: enter from plain playing, each split's sequencer, arp and faders;
leave with held touches, queued notes, active preview and unfinished edit;
reenter 100 times; open/close settings during playback; request serial mode;
switch routes; reset during Entering/Leaving; run on 128. Plant distinctive
values in original projects/settings and compare after all transitions.

Use actual touch dispatch to tap (14,3) from Per-Split Settings. Confirm (14,4)
still selects the original sequencer. A release from a pad held across a mode
transition must not produce an ordinary note-off for an unrelated note.
In Global Settings, (14,3) is Tap Tempo and must remain unchanged.
Force output backpressure and prove that an arena is not reused too early.
Mutation examples: remove model guard, call resetAllTouches after arena switch,
or permit a settings write while DS owns running state.

Exit when mode/routing tests and existing regression pass on both models,
Due footprint matches 01, and Global Settings/OS Update recovery paths are
unchanged. Revisit integration tests after plan 05 introduces real DS notes.
No hardware flash is needed for this milestone.

Refinement applied: made arena ownership independent of display overlays and
made entry/exit asynchronous, including pending note-offs and late releases.
