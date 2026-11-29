# 15: native songs, templates, backup and firmware updates

Prerequisites: 14, using the proven storage/codec from 01/02. Owns DS-24 and
persistence portions of DS-27. This is not permission to change legacy layouts.

## Sources and target files

Read source params.action_write/read/delete, save_prefs, write_global_scales
and default-song/template handling. Local sources: ls_settings.ino flash map,
ls_extstorage.ino migrations, ls_serial.ino transfer protocol,
tools/linnstrument/device.go and backup/update commands/tests. Target
`ls_ds_storage.ino`, File-page commands and explicitly versioned DS transfer
extensions. Keep legacy Configuration/project raw formats unchanged if possible.

## Work packets

1. Freeze the native format selected in 01: magic, format version, stable IDs,
   payload length, generation/commit state, checksum, deterministic byte order
   and optional migration metadata. Separate song, preferences/template and
   global mask records. File names/slot count are limited by the measured store,
   not an invented unlimited filesystem. Expose capacity in the File page.
2. Implement New, Save, Save As/slot, Load, Delete, Save Template, default
   New/Last/Template and Save Masks. Use staged verification and a commit marker
   written last. Leave a prior valid song if saving fails. No automatic overwrite
   of another slot. Make destructive selection/confirmation explicit on-device,
   with K2 cancel and K3 confirm; this is product interaction, not a request for
   assistant authorization during implementation.
3. Enforce the storage proof's playback policy. A save requiring flash erase
   waits for a deliberate stopped state; show Pending/Busy until it can finish.
   Never stop the transport unexpectedly to make a background write possible.
   Live edits continue to use the workspace proven in 01. Display unsaved/failed
   status and retain edits on ordinary mode exit only if the storage design
   accounts for them; do not overwrite the arena before preserving dirty state.
4. Load validates the entire candidate record before affecting the live song,
   cleans up existing notes, then switches atomically. Rebuild derived caches
   and hidden transform histories without firing actions. Corrupt/unknown
   records leave the old song and instrument recovery usable. Boot fallback is
   safe ordinary mode with an actionable load error, not an auto-started song.
5. Test every power-loss boundary for save, copy-on-write edit, delete, journal
   compaction and template/global-mask update. Account for flash erase granularity,
   minimum write size, worn/out-of-space failures and partially written headers.
   No checksum over compiler padding. Never share an erase page with protected
   legacy data unless atomic preservation is proved and tested.
6. Add a discoverable, versioned DS backup/restore protocol. Audit the legacy
   command set before assigning a command/capability mechanism. Old hosts must
   retain their behavior and new hosts must detect old firmware without changing
   settings. Stream bounded chunks with lengths, sequence numbers and integrity
   checks; never allocate a full maximum song on the Due just to transfer it.
7. Extend the Go tool with DS list/backup/restore operations and an update flow
   that explicitly preserves DS data as well as settings/calibration/projects.
   A combined backup records firmware/schema identity, all resident song slots,
   template/preferences/masks and checksums. Restore validates everything before
   committing; no replay of a half-completed write as a success. Generated host
   files are user-selected or local build artifacts, never committed secrets.
8. Document Updater compatibility accurately. The legacy Updater does not know
   DS storage and may erase it during firmware installation. Until integrated
   support exists, require a separate verified DS backup and restore around
   updates. A computer is optional for backup/update, not required to perform
   or edit songs. Reopening serial can reset the instrument; preserve data
   before that transition and use a single host session when possible.
9. If any Configuration/setting field must change, implement every snapshot,
   migration, default, version and regression step in CLAUDE.md. Do not change
   project struct size without a project migration. Do not bump OSVersion or
   OSVersionBuild. Record downgrade behavior before delivering the candidate.

## Tests and exit

`ds_persistence_*`: full song round trip including all 15,360 events and 8,064
custom chords, hidden histories, masks, four LFOs, templates, last-song selection,
cancel/load errors, no trigger/program on load and full store. Seed every old
project/config/calibration region with distinct values and compare exact bytes
after every DS operation. Fault injection interrupts every commit write and
representative erase/compaction steps; recovered state is exactly old or new.

`ds_serial_*` plus Go device tests: actual firmware protocol frames, legacy
client behavior, unsupported capabilities, chunk CRC, truncation, duplicate or
out-of-order chunks, disconnect/reconnect, complete update backup and restore.
Use a fake device/host bridge; no connected instrument is needed at this stage.
Mutations: publish commit before payload, skip final chunk, alias an old project
page, fire a loaded trigger, or omit template/global masks from backup.

Exit when complete offline persistence/transfer tests pass, old upgrade/project
tests pass, Due footprint still meets01, and the user has an exact data-preserving
installation/rollback procedure for 17. Failure to preserve songs through an
update is a release blocker, not a note buried in the final answer.

Refinement applied: made legacy Updater limitations explicit and included
unsaved edits when leaving the shared runtime arena.
