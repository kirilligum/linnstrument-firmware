# 17: reproducible song and final instrument acceptance

Prerequisites: 16 passed. Owns DS-25 and physical acceptance for all other rows.
The user tests a complete candidate. Nothing here authorizes the assistant to
flash, erase, commit or publish. No diagnostic-only intermediate flash is needed.

## Generate the software test song first

Use evidence/test-song-spec.json as intent and produce a real native song,
expected trace and a concise musical score through the production song model.
Do this during software qualification, before requesting any physical trial.
No upstream song import is required.

The stock firmware writer generates all three native songs on the desktop.
The tests compare each 20-bar song with the reference MIDI stream before and
after a simulated cold load. The reference covers notes, velocities, releases
and retriggers. The modulation test also checks the ordered cutoff values.

```sh
mkdir -p build/dreamsequence-acceptance
DS_STOCK_DEMO_OUTPUT="$PWD/build/dreamsequence-acceptance/base.ldsq" \
DS_STOCK_EVENT_DEMO_OUTPUT="$PWD/build/dreamsequence-acceptance/events.ldsq" \
DS_STOCK_MOD_DEMO_OUTPUT="$PWD/build/dreamsequence-acceptance/modulation.ldsq" \
  go run ./tools/linnstrument test ds_stock_demo_
```

The generated `LDSQ` bytes are the song objects used inside the native library
archive. The desktop bridge stages them in empty slots 1–3, then restores and
verifies the complete archive after reboot. Slot 4, the template, global
preferences, calibration and original sequencer projects remain in the archive.

```sh
DS_TEST_FIRMWARE_BRIDGE=1 \
DS_TEST_STOCK_DEMO_DIR="$PWD/build/dreamsequence-acceptance" \
  go test -count=1 -run '^TestStockLibraryRoundTrip$' ./tools/linnstrument
```

The [installation procedure](../../CONTRIBUTING.md#add-dreamsequence-songs-to-a-backup) uses an offline copy of the latest backup and the existing restore command.

Base version:120 BPM,4/4, internal clock, A natural minor,
one active MIDI output/channel1, no programs or synth-specific CCs. Chord step
length 1bar (division index 15=192 DS pulses), four steps per chord pattern:

| Pattern | Degrees | Bars when used |
| --- | --- | --- |
| A | i, VI, III, VII | 1..4 and 9..12 |
| B | i, iv, VI, VII | 5..8 |
| C | VI, III, iv, VII | 13..16 |
| D | i, VII, VI, i | 17..20 |

Arranger A,B,A,C,D lasts20 bars,3,840 DS pulses,40 seconds at 120 BPM.
Chord triads use octave-1, so the first A-minor chord is MIDI[45,48,52].
Seq1 is monophonic triad-root bass at octave-1, step 1/4 (index 10), duration 1/8
(index 8); first note 33. Seq2 is monophonic Triad map arpeggio with columns
1,2,3,2, octave+1, step 1/8 (index 8), duration 1/16 (index 6); first note 57.
Seq3 is monophonic Scale melody at octave+2, step 1/4, duration 1/8, with
columns 1,2,3,4 repeating; its first note is 69. Confirm all values with the reference fixture
and source note-map conventions before freezing the native file.

All three tracks use Loop, fixed dynamics, probability 100 and swing 50 for the
base trace. Keep at most3 chord+3 monophonic held notes at any instant; verify
the complete trace, not just the first tick. Chord duration follows its step,
and the source note-aging order releases old notes before boundary onsets.
Release tails and the synth's voice allocator may still affect perceived sound.

Make separate deterministic variants, not one song with unknown expected output:

- Event variant. At step 1 of segment 2, lane 1 sets inversion to 1. At
  segment 3, lanes 1 and 2 restore inversion to 0 and set Seq2 swing to 60.
  At segment 4, lanes 1 and 2 restore swing to 50 and lower Seq3 by an octave.
  At segment 5, lane 1 restores Seq3 to octave +2. A second automated trace
  sets both inversion events to 75% probability. The stock seed is 1. It draws
  20 at draw 65 and 93 at draw 130, including the preceding sequencer draws.
- Modulation variant. LFO 1 uses an eight-second triangle to vary Seq1's
  effective dynamics. LFO 2 uses the same period to send channel 1 CC 74
  values 58–82 to the Nymphes low-pass cutoff. LFO 3 holds a seeded value for
  each bar. The quarter-note virtual CV harmonizer maps it to A natural minor
  and plays in place of Seq3. Auto-rest holds the pitch selection across
  repeated samples and leaves rests between bar starts. [Dreadbox Nymphes V2 owner’s manual, §8](https://dreadbox-fx.com/wp-content/uploads/2025/04/Nymhes_User_Manual.pdf#page=23)
- Editing/stress fixtures: custom chord/mask, all events and maximum-density
  songs for code tests. Do not begin physical audition with a saturation fixture.

## Prepare the candidate package

Include exact firmware filename/hash, baseline version ancestry, native demo
song/hash, software reports, [printed control legend](control-reference.md),
installation and rollback instructions, and a device-results form. Record that this development firmware
contains master changes beyond the older stable release. Follow the current
CONTRIBUTING.md Updater instructions, including firmware-name verification and
backup/calibration preservation. If DS data is not supported by that Updater,
use the tested DS backup/update procedure from 15. Do not suggest a raw bossac
upload or Arduino IDE upload as a convenient substitute.

[Accepted synth decisions D10 and D11](DECISIONS.md#stock-200-decisions-accepted-by-the-owner-on-2026-11-26)

### Connect the Nymphes for the required trial

Connect **LinnStrument MIDI OUT** to **Nymphes MIDI IN** through the adapter
supplied with the Nymphes. With Dreamsequence closed, open **Global Settings**
and select **MIDI Jacks** at playing column 15, row 1 (second from the bottom).
Select the route before entering Dreamsequence. The firmware keeps that route
through playback and the final note release on exit. [LinnStrument connection guide]( https://www.rogerlinndesign.com/support/support-linnstrument-hooking-it-up )

Use a short-release patch in **Poly** mode and set the Nymphes to receive on
channel 1. On Nymphes V2, open **Menu**, turn the selector to **7 MIDI C**,
tap **Menu** again, select channel 1 with the rotary selector, and tap **Menu**
to confirm. Use Dreamsequence's internal clock for the three demos. For the
modulation demo on Nymphes V2, enable **CC In** in global setting 5 using the
**LFO Rate** slider. Record the synth firmware, patch, MIDI channel, route and
clock source with the trial. [Nymphes V2 manual, sections 5.1, 5.8 and 6]( https://dreadbox-fx.com/wp-content/uploads/2025/04/Nymhes_User_Manual.pdf )

## User's physical test sequence

1. Back up settings/calibration and normal projects using the proven procedure.
   Install only the named complete candidate and verify its identity. Confirm
   Global Settings and OS Update are accessible. Keep the recovery instructions
   available. Connect and configure the synth before entering Dreamsequence.
   [Nymphes setup](#connect-the-nymphes-for-the-required-trial)
2. In Per-Split Settings, tap the DS pad at column14,row 3, below Sequencer14,4.
   Confirm left16x8 Grid and right9x8 panel. Test each page and Info; confirm
   names, signs, long values and current K2/K3 action are readable. Edit a
   parameter by relative slide and exact +/- without a jump on touch-down.
   Stop, turn **Sync Views** off in File and confirm with K3 twice. Open
   **Seq1** from the Chord grid and verify the grid stays on Chord. Reboot,
   repeat the page change to verify persistence, then set **Sync Views** on
   for the remaining checks. On a blank song, turn **Preview Notes** on in
   File and save the setting. Audition a chord degree and a sequence pitch
   while stopped. Tap a selected pitch again and listen for the audition as
   the grid removes it. Release the grid pad and tap K3 before a preview
   chord ends. Check that the preview notes end before the first playback
   notes. Pause and audition a sequence pitch again. Stop before saving
   **Preview Notes** off for a silence check after reboot, then turn it back
   on for the remaining tests. Change **Notifications** in File and test
   **K1 + K3** on the Chord page. The cyan pad at column 17, row 4 should
   clear on K3 release in Momentary, remain briefly in Brief, last longer in
   Extended, and stay dark in Off. Check that the shortcut still changes
   Sync Views in all four settings. Set **Encoder 2** to **Slower -Accel**
   and hold **Next** on the Chord page. Repeat with **Fast +Accel** and
   compare the repeat rates. Hold two Next pads and lift them in order.
   The first lift should preserve repetition and the last lift should stop
   it. Change **Encoder 1** and check Grid scrolling. Change **Encoder 3**
   and compare the same slide on the value strip. A tap of **−** or **+**
   still changes one increment. On the Chord page, hold Dashboard 2 at
   column 18, row 7 and hold **Info**. With the default assignment, the
   arranger chart appears while both are held. Release them and confirm the
   Chord grid returns. From File, assign **Chord Keys** to Dashboard 4 and
   save with two **K3** taps. Play a C major chord and hold that pad and
   **Info** to confirm C, E and G at columns 1, 5 and 8 of row 3. Confirm
   the assignment again after reboot. Open **File**, move one entry beyond
   **Dashboard 4** and hold **Info**. Confirm that `FREE EVENTS` and
   `FREE CHORDS` show the remaining records out of 512 and 256. [File controls](control-reference.md#dreamsequence-controls-for-linnstrument-200) · [Printable pad legend](assets/pad-legend.pdf)
3. With transport stopped, load the base song, press K3 and listen through all 20 bars on the Dreadbox Nymphes. Capture output
   MIDI if available and compare notes/velocities/order/counts with the software
   trace. Pause and continue during a phrase. Then pause again and press K2 to
   stop while notes are sounding. Confirm that the playhead returns to the
   start and the notes finish at their programmed lengths. On a test chord,
   use a one-bar step and set Strum to Low-high and Strum Length to a full
   step (shown as `1` in Info). Pause and stop after the first tone. It
   should finish sounding while the
   remaining tones stay silent. Load the event variant while stopped and
   start it. While segment 1 plays, open the Arranger with column 16,
   row 2. Hold segment 3 in column 3, row 3 and tap **K2**. Confirm that
   segment 1 finishes and segment 3 begins without stopping transport
   (D09). Listen for Seq2's swing to change from 50 to 60 at the boundary.
4. Edit steps1/16, segments1/64 and lane 15. Create a custom chord, change
   pattern A's length, then hold A and tap B on the Chord grid. Select B
   and verify its length, step and custom voicing. On the Seq grid, hold
   Seq1 A and wait at least a tenth of a second before tapping Seq2 B.
   Select Seq2 B and verify it contains the source notes and length. Press
   Seq1 C and Seq2 D together and release both. Confirm both track
   selections change and the current editing track stays selected. Edit a
   scale mask, then try a deferred multi-parameter change. For the deferred check, hold
   two pads in the K1 group. Use **+** on **Song → Tonic**, then on **Chord →
   Channel**. Hold **Info** on each page to check the staged value. Release one
   K1 pad and listen for unchanged playback, then release the last pad. After
   the commit finishes, the next chord uses the new tonic and channel, and
   earlier notes release on their original channel. On **Mod**, start at
   its first entry and hold K1. Tap Next to reach LFO 1 Wave, press **+**
   to stage its value, then tap Next and verify Info shows LFO 1 Rate.
   Stage the rate and release K1 to apply both. On one note track, make A,
   B, C and D 16 steps long and give the first step of each a distinct note.
   Start A and queue B, C and D during playback, one at a time. Check that
   their opening notes sound at phrase steps 1, 17, 33 and 49. Edit D step 1
   and replay the phrase to hear the change at step 49 (D08). While the phrase
   plays, confirm a Save to a test slot and read `STOP REQUIRED` on Info.
   Pause, confirm a Load from the base-song slot and check for the same
   result. Verify playback can continue from the paused point, then Stop
   before using whole-song Save or Load (D09). Confirm Grid gesture timing
   with actual fingers, including multi-track selection versus copy and the
   three-touch-per-column limit. Capture diagnostics for any error.
5. Enable CC In on the Nymphes for the modulation variant and listen for the
   channel-1 CC 74 cutoff sweep. Use the routing instructions below for any
   optional Vector modulation trial.
   On a test song at 120 BPM with the internal clock, connect a MIDI monitor.
   Set **Song → Crow Out 4** to **Clock**. Set **Crow Clock** to one bar
   (shown as `1` in Info) and **Crow Swing** to 50%.
   Set **Mod → Bus 4** to send CC 109 on channel 1
   with its range at 0–10 V. Start playback. Expect 127 at the bar boundary
   and 0 about a second later. While another gate is high, press **K2**
   twice and check for a low and silence on that controller. Restart and
   change the address to CC 110 while CC 109 is high. In the MIDI capture,
   CC 109 must return low before CC 110 takes over.
   Feed MIDI notes into the harmonizer and verify timed duration. Set a chord
   pattern to D minor then E minor, clocked at sixteenth-note intervals. Route
   the harmonizer to MIDI channel 2. Send Note On for note 36 just before the
   clock edge for the second chord and check for note 38 on channel 2. Send
   the same note just after that edge and check for note 40. Repeat from
   the first chord using running status, and insert the edge between the
   repeated note's pitch and velocity bytes. Check that the repeated note
   uses E minor. Send a Note Off and a velocity-zero Note On for a held input
   pitch before its configured duration elapses. Expect a single output Note
   Off on the original channel when the duration ends. While sending a short
   stream of distinct notes, increase the harmonizer channel using the plus pad.
   Confirm that every sounding
   note ends on the channel where it started and subsequent notes use the
   new channel. With external transport stopped, send MIDI Song Position
   Pointer `F2 01 00`.
   Wait for the locate indicator to clear, then send Continue `FB` and
   Timing Clock `F8`. The first live clock should play the second chord.
   Use the MIDI capture to check that the skipped chord and any program
   event on its step stayed silent. Repeat with a longer locate
   and clocks arriving during it. Check that playback joins the sender's
   current position. Interrupt the clock and check that the transport
   indicator turns yellow and sounding notes end. Send Start and Timing
   Clock to confirm that playback restarts at the first step.
6. Stop transport and Save. After Save reports success, power-cycle,
   re-enter DS, load the slot and verify the edits. Change a chord and use
   the mode selector. Check the unsaved-song prompt. Tap K1 to cancel and
   check the edit is still there. Open the prompt again and use K3 to review
   the destination and K3 again to save and leave. Confirm that reloading
   the slot brings back the edit. Repeat with K2 to discard a different edit.
   With transport stopped, select New Song in File and confirm with K3.
   Check that the blank working song opens and the previously saved slot loads.
   Start playback and
   exit DS with notes and touches active. Verify note release, then play
   ordinary LinnStrument and the original sequencer and verify the preserved
   projects and calibration. Software fault injection covers interruptions
   during flash writes.
7. Power-cycle to start a fresh measurement after the functional checks. Spend
   one minute in ordinary performance mode playing on the MIDI route used for
   the demo. Enter Dreamsequence and run Base, Events and Modulation in that
   order for ten minutes of playback each. After each Load, open the Arranger
   with column 16, row 2. Tap column 2, row 0 to enable **Loop**. The pad changes
   from blue to green. Tap **K3** to start and check that the arrangement
   returns to bar 1 after bar 20. Tap **K2** twice to stop before loading the
   next song. Discard any pending Loop edit when prompted so the saved demo
   remains the original one-pass version. After the final Stop, record the
   diagnostics before powering off. Report any 128 trial under its own device
   identity. [Device result sheet](#acceptance-measurements-and-outcomes)

### Read the candidate diagnostics

After stopping, tap **File** and use **Previous** or **Next** to reach the entry
after **New Song**. Hold **Info** and record both scrolling lines. Release
**Info**, tap **Next** once more, then hold **Info** and record the two lines
on that entry. The counters cover the current power cycle. The stack watermark
starts at the end of normal boot.

| Readout | Meaning |
| --- | --- |
| `SCAN <ordinary> <DS> S<bytes>` | Full-surface scan p95 bounds in microseconds during ordinary performance and during Dreamsequence playback. `S` is the stack high-water estimate in bytes. |
| `P<p95>/<max> Q<bytes> D<count>` | Start-of-dispatch lateness for internal 48 PPQN pulses, in microseconds. `Q` is the peak number of bytes in the software MIDI queue during Dreamsequence. `D` counts messages dropped by the sender since boot. |
| `SCAN MAX <ordinary>/<DS>` | Longest observed full-surface scan in each mode, in microseconds. |
| `SVC<max> B<pulses> L<count>` | Longest Dreamsequence surface-runtime service pass in microseconds. `B` is the most live pulses waiting for dispatch, across internal and external clock sources. `L` counts external clock-loss transitions. |

Scan percentiles report the upper limit of a 128-microsecond bucket. For each
nonzero scan reading below `65535`, subtract 127 to get its lower bound.
Divide the Dreamsequence upper bound by the ordinary lower bound to find the
highest possible ratio. A result at or below 1.10 meets the scan target. If the
Dreamsequence lower bound divided by the ordinary upper bound exceeds 1.10,
the measurement misses the target. If the two ratios straddle 1.10, record
that the readout could not resolve the result. Pulse percentiles use 50-microsecond
buckets and report their upper bounds. A zero percentile means the run produced
no samples for that field. `65535` marks a percentile outside the histogram or
a maximum above the display range. Measure serialized MIDI separately with a
capture.

### Optional Vector compatibility trial

Use the same candidate and channel-1 base song on the owner-confirmed
Beetlecrab Audio Vector. Record its firmware version, patch and MIDI route.
Repeat the note playback, routing and held-note Stop checks. If testing the
modulation song, verify its MIDI CC assignment against the documentation for
the Vector firmware under test. The v2.8 manual documents CC 74 as the
routable Brightness input. To audition cutoff modulation on v2.8, assign
Brightness to Filter Cutoff in the test patch's Routing table and record
the operator and range. Record the Vector result in its own row. The
Dreadbox Nymphes is the required synth for physical acceptance.
[Vector v2.8 routing manual]( https://docs.beetlecrab.audio/vector/configuration.html#routable-controllers-and-parameters )

## Acceptance measurements and outcomes

| Synth | Role on LNL00574 | Status | Evidence to record |
| --- | --- | --- | --- |
| Dreadbox Nymphes | Required (D10) | Software qualified. Device trial pending. | Candidate and song SHA-256, synth setup, musical results, timing counters and instrument checks |
| Beetlecrab Audio Vector | Optional (D11, model owner-confirmed) | Trial unrun | Candidate and song SHA-256, synth setup, note and routing results, and any verified modulation result and CC assignment |

Fill one copy of this table per synth trial. Capture the readout strings as
displayed so the reported values can be checked against the timing targets.

| Record | Result or evidence |
| --- | --- |
| Date, LinnStrument model and serial | |
| Firmware filename and SHA-256, Base/Events/Modulation SHA-256 used | |
| Synth, synth firmware, patch, MIDI route and channel, clock source | |
| Ordinary baseline time and total Dreamsequence playback time | |
| Raw `SCAN …` and `P…` lines | |
| Raw `SCAN MAX …` and `SVC…` lines | |
| Scan p95 ratio range, pulse p95 and maximum, stack high-water estimate | |
| MIDI capture if taken, stuck notes, resets, drops and unexpected programs | |
| Settings, calibration, ordinary projects, Dreamsequence Save and cold Load | |
| Findings by checklist ID and any deviations from the test sequence | |
| Final result and owner | |

Require zero stuck notes, unexpected resets, corrupted data, unexpected program
changes and unexplained event loss in the demo workload. Measure stack against
01's reserve and margin. Compare full-surface scan timing with a measured
ordinary-mode baseline in the same candidate; target no more than 10% p95
regression for the musical demo. Target scheduler deadline lateness <=1ms p95,
<=5ms maximum under that workload. These are proposed engineering thresholds,
not prior measurements; a miss is a reported defect/design issue, not a silent
change of the limit. Dense MIDI onset skew is evaluated separately against the
actual sender/serialization budget from 05, so wire time is not mislabeled CPU
jitter. Report physical gesture usability separately from timing counters.

Record Passed/Failed/Not tested for every [feature checklist row](feature-checklist.csv)
with model, synth, firmware hash, steps and evidence. Include raw timing
observations and any deviations. A user-reported touch or timing fault needs the
candidate diagnostics first, then a code fix and repeated software qualification
before another complete candidate. Final acceptance requires all in-scope
physical checks to pass. A successful compile and an audible song alone are
insufficient to call the full port finished.

Recording manual results creates no new firmware mutation requirement. Any
code fix prompted by a physical failure needs a reproducible desktop test and
meaningful mutation where host-reachable, plus the repeated physical check.

Refinement applied: made the first trial software-qualified, supplied exact
demo timing/pitch anchors, and kept physical proof distinct from desktop proof.
