# 11: MIDI and internal-source harmonizers

Prerequisites: 09. Owns DS-19 and DS-20. Plan 12 supplies live internal sources.

## Sources and files

Read midi_event, sample_crow, init_sprocket_cv_harm, input/voice parameters and
transform_note. Local integration is handleMidiInput in ls_midi.ino. Target
`ls_ds_harmonizers.ino`; receive complete parsed MIDI messages through a
guarded DS hook rather than another raw byte parser.

## MIDI harmonizer work packets

1. Preserve input note mapping: transform(incomingNote-35, midiOctave)+36,
   selected map, configured dynamics, duration and output channel/destination.
   Upstream uses configured dynamics rather than input velocity. Do not add
   velocity passthrough as an unnoticed parity change.
2. Preserve timed-note behavior. Positive-velocity note-on starts a timed
   output through the shared note manager. Incoming note-off does not shorten
   that configured duration. Normalize velocity-zero note-on as note-off and
   do not create a new harmonized note. If the pinned parser differs, record
   this as the MIDI-correctness adaptation and retain a fixture.
3. Input can be the selected existing DIN/USB path; port selection is adapted
   from Norns' many ports. Existing MIDI-through remains an explicit separate
   setting, defaulting to a configuration that does not duplicate harmonized
   output. Do not feed the instrument's own output internally back into DS.
   Preserve external NRPN/settings/control messages and ordinary input behavior
   when DS is inactive. Avoid incoming note lights corrupting DS views.
4. Test filtering and routing as user-visible choices. A proposed input channel
   filter All/1..16 is an addition, not an upstream requirement; if included,
   register, persist and test it explicitly. It must not reduce the original
   all-channel input capability.

## Internal-source harmonizer work packets

5. Define `dsSampleModSource` as a signed fixed-point virtual-voltage value
   with explicit units. Preserve reference note index floor(v*12+0.5)+1,
   including negative half-step behavior, before the selected note map.
   Do not use round-to-even or C++ rounding away from zero by accident.
6. Preserve Auto-rest: repeated mapped notes are suppressed until the note
   changes or a chord-step retrigger occurs; when Off, every sample may sound.
   Empty chord steps also reset the chord-step retrigger flag as source does.
   Keep previous-note state separate from dedupe and note lifetime.
7. Preserve clocked trigger division, swing, duration-follow-trigger where
   present, octave, dynamics and output. Physical trigger input becomes a
   registered internal trigger action plus selectable clock/LFO edge source.
   Trigger0's physical-Crow meaning is labeled adapted in the UI. Avoid reading
   an uninitialized source; Off is silent, not an arbitrary0V note.
8. Integrate stop/reset/mute, preview and source changes. A changed map/scale
   affects future samples, not note-offs of already sounding notes. Add source
   fixtures now; rerun them through real LFO service after plan 12.

## Tests and exit

`ds_harmonizer_*`: all notes0..127 across25 maps and octave edges, channel
routing, running status as handled by the existing parser, velocity 0, timed
expiry after early input off, repeated input/dedupe and unrelated MIDI messages.
Example Kit map, octave 0: input60 transforms index 25 then returns60 after
adding36; changing tonic must not change that Kit output.

`ds_cv_harmonizer_*`: virtual0V -> index 1, 1V ->13, negative half-semitone
ties per floor(x+0.5), waveform sample sequence, Auto-rest repeats, chord-step
reset, manual versus clocked trigger, swing and duration. Inject fixed source
samples via the production source interface, not a duplicate quantizer.

Mutations: release output on incoming off, use input velocity, omit -35 or+36,
round negative ties incorrectly, or fail to clear Auto-rest on a chord step.
Exit after reference and MIDI parser integration tests, then revisit with 12.
No test of physical MIDI input or synth output is claimed until17.

Refinement applied: corrected the original assumption about missing MIDI input
and fixed the timed-output and negative-quantization contracts.
