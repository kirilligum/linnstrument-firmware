# Dreamsequence controls for LinnStrument 200

In **Per-Split Settings**, tap the pad directly below **Sequencer** at column
14, row 3. Use that pad again to leave Dreamsequence. The left 16 × 8 grid is
for musical editing. The nine playing columns on the right are the control
panel. Count rows from the bottom, starting at 0, and playing columns from the
left, starting at 1.

[Printable pad legend](assets/pad-legend.pdf)

| Row | Pads from left to right |
| --- | --- |
| 7 | **Dashboard 1** (17) · **Dashboard 2** (18) · Status and compact value readout (19–25) |
| 6 | **Dashboard 3** (17) · **Dashboard 4** (18) · Status and compact value readout (19–25) |
| 5 | Value sign or type (17–18) · Status and compact value readout (19–25) |
| 4 | Notification (17) · Status and compact value readout (19–25) |
| 3 | **Song** · **Chord** · **Seq1** · **Seq2** · **Seq3** · **MIDI** · **Mod** · **Events** · **File** |
| 2 | **Previous** (17–19) · **Grid up** (20) · **Grid down** (21) · **Info** (22) · **Next** (23–25) |
| 1 | **−** (17) · **Value strip** (18–24) · **+** (25) |
| 0 | **K1 / Alt** (17–19) · **K2** (20–22) · **K3** (23–25) |

Tap any pad in a key group to use that key. Tap a page, then use Previous or
Next to select a setting. Hold **Info** to see its full name and value across
the grid. Tap **−** or **+** to change the value by one increment, or touch the
strip and slide left or right. Hold **K1** while making deferred edits and
release K1 to apply them. A tap on K1 opens File.

On **Mod**, hold **K1** and tap Previous or Next to jump between groups
before staging a value. Once you stage a value, Previous and Next move one
field at a time until you release K1. You can stage adjacent LFO fields and
edits on other pages in the same hold.

For a virtual clock gate, set **Song → Crow Out 4** to **Clock**. Use
**Crow Clock** and **Crow Swing** to set the division and swing. To send the
gate to a synth or MIDI monitor, enable **Mod → Bus 4 CC Enable** and choose
the channel and controller. Set **CC Min** to 0 V and **CC Max** to 10 V for
CC values 0 and 127. The low edge ends the current gate. Overlapping pulses
keep the earliest low. Stop sends the gate low and cancels pending clock
activity. Standard MIDI Timing Clock uses its own setting on the MIDI page.

On a regular playing page, **K3** starts or continues. With the internal
clock, **K2** pauses and a second press stops. A further press while stopped
clears the arranger position and cue. When following an active external MIDI
clock, K2 stops. An editor or held grid pad may give K2 and K3 a local action.
To cue an arranger segment, open the arranger with column 16, row 2. Hold
the target segment in row 3 and tap **K2**. The cue takes effect at the end
of the playing segment.
Hold the same segment pad and tap **K3** to open its event slots. If you open
**Events** first, **Info** shows the segment gesture.

The chord pattern pads are in column 16, rows 7 through 4 for A through D.
The three note tracks use those same rows in columns 14, 15 and 16. Hold a
source pattern and tap the destination to copy its steps and length. A
chord copy includes its custom chords across all nine scales. To copy
between note tracks, wait at least a tenth of a second after pressing the
source. Press pattern pads on different tracks within a tenth of a second
and release them to change both tracks' selections while keeping your
current editing track. Hold **Info** to read `CHORD POOL FULL` if a copy
would exceed the custom-chord pool.

For **Save** or **Load**, stop transport and open **File**. Navigate to the
action with Previous or Next. Use **−** or **+** to select one of the four
songs or the template, then press **K3** to review and again to confirm. Hold
Info to read the selected action and destination. On the unsaved-song prompt,
**K1** cancels, **K2** discards and **K3** reviews or confirms the save.

The selected page pad is green. On File, cyan navigation pads indicate a
previous or next entry. **−** and **+** light for a song destination or a
preference value.

With transport stopped, open **File** and navigate to **Sync Views**, just
after the two diagnostic entries. Set **Off** or **On** with **−** or **+**,
then tap **K3** twice to save the preference across reboots. With Sync Views
off, opening a Chord or Seq page leaves the left grid on its current view.
On a playing page, hold **K1** and tap **K3** to toggle it for the session.

The next File entry is **Preview Notes**. With the option on, press a chord
degree or sequence pitch while stopped or paused to audition it through its
configured voice and channel. The pad also auditions when the edit removes
the note. While playing, the step sounds when the playhead reaches it. Stop
before changing the option, then tap **K3** twice to save it across reboots.

The next entry, **Notifications**, controls the cyan status pad at column 17,
row 4. It marks Sync Views changes, arranger and loop
changes, and successful arranger copies. **Momentary** clears it when the
trigger pad is released. **Brief** keeps it for about 0.7 seconds and
**Extended** for about 1.5 seconds after release. **Off** hides these cues.
Hold **Info** during a cue to read its message. File, storage and clock
errors keep their own status and messages.

The **Encoder 1–3** settings in File control Grid Up/Down, Previous/Next,
and −/+/the value strip, respectively. Each has four speeds with acceleration
on or off. A tap always advances one step. Hold a pad to repeat after about
320 milliseconds. With acceleration enabled, the interval halves after four
repeats. Encoder 3 also sets how far your finger moves on the strip per step.
Tap **K3** twice to save each setting while stopped.

The four **Dashboard 1–4** entries follow the encoder settings. Choose **Off**,
**Arranger Chart**, **Chord Name**, **Chord Keys**, **Chord Progress**,
**Metro T− Est**, or **Metro T+**. Tap **K3** twice while stopped to save an
assignment. On a playing page, hold a blue dashboard pad to see the compact
reading. Hold **Info** at the same time for the full result. The arranger
chart uses the current arranger window. Chord Keys lights the voicing's
pitch classes from C through B. Metro T+ shows elapsed playing time and
freezes during Pause. Metro T− Est estimates how much of the arrangement
remains at the current tempo and chord division.

The final File entry shows remaining song capacity. Hold **Info** to read
`FREE EVENTS` and `FREE CHORDS`. Each line gives the number of free records
followed by the total for the working song. An empty song shows `512/512`
events and `256/256` chord overrides.

To read the performance counters after playback, stop, open **File**, move
past **New Song** and hold **Info**. Release **Info**, tap **Next** once and
hold **Info** for the maximum scan and service times, pulse backlog and clock
loss count. [Diagnostic readout key](17-song-and-device-acceptance.md#read-the-candidate-diagnostics)
