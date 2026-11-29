# Dreamsequence on LinnStrument 200: four decisions

**Resolved by the instrument owner on 2026-11-26.** The selections are **1B, 2B, 3B (Dreadbox Nymphes), 4A (Beetlecrab Audio Vector)**. The alternatives below document the choices considered. The [decision register](../plans/dreamsequence/DECISIONS.md) records the outcomes as D08 through D11.

The software has exercised four saved songs and a template with 512 populated automation events and 256 custom-chord overrides each. Stack high-water, scan timing, and panel feel still require the final instrument trial. The current build's flash and SRAM measurements are in the [stock qualification record](../plans/dreamsequence/progress/stock-200.md#show-free-song-capacity-on-the-file-page).

**Reading the rubrics.** Confidence estimates the evidence for the approach, not your preference or which synth you own. The other ranks compare options within one question. Rank `i` means greatest engineering investment, widest impact, hardest reversal, closest architectural fit, greatest reuse, strongest observability, smallest interface, or strongest measured performance posture on the respective axis. Ties indicate equivalent effects. `Perf:na` means performance is immaterial or a ranking lacks evidence. **SSoT** means the authoritative place where a value or rule lives.

### 1.1 Question

For a 64-step musical phrase, do you need one pattern with a step numbered **49**, or is **pattern D, step 1** a natural place to edit that note?

### 1.2 Context & clarification

A *pattern* is a reusable sequence of steps on one note track. A *phrase* is what you hear across those steps, including changes of pattern. A *saved song* holds all three tracks, their patterns, arrangement and settings. The four save slots hold four complete songs. In the local code, `DsPatternBank::sequence[3][4][16]` stores three tracks, four patterns per track and 16 note masks per pattern. `dsSeqRequestPattern()` changes or queues the active pattern. The 64 arranger positions are a separate dimension. [Pattern data](../ls_ds_store.h) · [Pattern selection](../ls_ds_sequences.ino)

### 1.3 Options

- **Option A: Make 64 steps one native note pattern.**
  - **Rubrics**: `Conf:60% | Invest:i | Blast:i | Reversal:i | Fit:ii | Reuse:ii | Obs:i | Surface:ii | Perf:na`
  - **Approach**: Keep four patterns per track and give each a length up to 64.
  - **Example**: Open A, go to step 49, change the note and continue playing A.
  - **Architecture**: Change the note-pattern shape, cursor bounds, grid paging, transforms and song codec together. Chord patterns and arranger addresses keep their own meanings.
  - **SSoT**: One 64-step note array and one length per pattern. Each page edits that array directly.
  - **System limits**: With the current two-byte note masks, the note-grid block alone grows from 384 to 1,536 bytes per song: 1,152 additional bytes before other changes. Whole-product fit: Unknown - not available in local context.
  - **Trade-offs**: Direct long-pattern editing. It extends the port's musical model and consumes scarce working RAM and song storage.
- **Option B: Compose the phrase from four native 16-step patterns.**
  - **Rubrics**: `Conf:90% | Invest:ii | Blast:ii | Reversal:ii | Fit:i | Reuse:i | Obs:i | Surface:i | Perf:na`
  - **Approach**: Select A, B, C and D at the desired boundaries using the existing pattern-change rules.
  - **Example**: For four full patterns played once in that order, phrase step 49 is D, step 1. Reusing D later also reuses that edit.
  - **Architecture**: Keep the existing note-grid dimensions, per-pattern lengths and cursor semantics.
  - **SSoT**: The selected pattern owns the notes. The arrangement or performance action determines when it plays.
  - **System limits**: Four patterns of up to 16 steps per track. The 64-step example uses all four patterns on that track.
  - **Trade-offs**: Preserves native Dreamsequence editing and permits reuse of individual sections. A phrase-wide edit requires navigating its component patterns.

### 1.4 Recommendation

**Accepted 1B (D08).** Four native 16-step patterns per note track. A 64-step phrase can play A, B, C and D in sequence.

**Rationale.** B gives a 64-step musical result using the native pattern storage. A would enable editing one uninterrupted pattern by absolute step number.

### 2.1 Question

At a boundary between two **saved songs**, must the beat continue while the next song takes over, or can you press Stop, load the next slot and press Play?

### 2.2 Context & clarification

Changing a pattern inside the current song can happen while playing. Loading another song replaces patterns, automation, routes and modulation together. Saving writes the current edits to flash. The stock design uses one editable song in RAM and performs file operations while stopped. The local File entry point is `dsFileActionsStart()`. Active pattern requests go through `dsSeqRequestPattern()`. These are different operations. Both choices below keep explicit Save while stopped. [File actions](../ls_zzzzzzz_ds_file_actions.ino) · [Flash design](../plans/dreamsequence/stock-200/03-flash.md)

### 2.3 Options

- **Option A: Require gapless transitions between saved songs.**
  - **Rubrics**: `Conf:40% | Invest:i | Blast:i | Reversal:i | Fit:ii | Reuse:ii | Obs:ii | Surface:ii | Perf:na`
  - **Approach**: Select the next saved song in advance. Validate it and switch at a defined musical boundary while transport continues.
  - **Example**: Queue slot 2 during slot 1's last bar. Its first downbeat arrives on time, and every note still sounding from slot 1 receives the intended release.
  - **Architecture**: The file reader and scheduler need a bounded handoff. Prove read time, temporary memory and outgoing note ownership before accepting this requirement.
  - **SSoT**: One active song identity and one pending slot request. The engine owns the instant the selection changes.
  - **System limits**: The next song must be ready before the boundary at maximum supported occupancy. Proven transition time and spare RAM: Unknown - not available in local context.
  - **Trade-offs**: Supports an unbroken set across independent songs. A missed handoff is audible, and the stock hardware budget is already tight.
- **Option B: Keep live transitions within a song; stop for Save or Load.**
  - **Rubrics**: `Conf:80% | Invest:ii | Blast:ii | Reversal:ii | Fit:i | Reuse:i | Obs:i | Surface:i | Perf:na`
  - **Approach**: Build continuous passages using patterns and arranger segments. Stop transport when replacing or saving the whole song.
  - **Example**: Move from verse to chorus without stopping. At the end of the piece, stop, load slot 2 and play it.
  - **Architecture**: Use the existing distinction between transport and File. The stopped operation has exclusive access to the one working song.
  - **SSoT**: The RAM song owns current edits. Its committed flash slot owns the last save.
  - **System limits**: One editable song. Save and Load require stopped transport. Edits since the last Save are lost on power removal.
  - **Trade-offs**: A clear save boundary and lower memory demand. Your set needs a pause between separate song files.

### 2.4 Recommendation

**Accepted 2B (D09).** Change patterns and arrangement during playback. Stop transport to save or load a whole song.

**Rationale.** B retains live pattern, arrangement and modulation changes within a song. Gapless transitions across *independent saved songs* would require a separate feasibility measurement for handoff timing and memory.

### 3.1 Question

Does one successful physical run on your **Nymphes** satisfy final musical acceptance, or must the same candidate pass on **both Nymphes and Vector**?

### 3.2 Context & clarification

*Physical acceptance* is your final trial of the software-qualified firmware on LNL00574. The proposed demo sends notes on channel 1 and holds at most six at once. `dsMidiQueueNote()` and `dsMidiQueueCc()` feed the shared output queue. A CC is a MIDI Control Change message; the receiving synth defines what the control changes. Captured bytes establish what the instrument sends. The audition establishes what your synth actually plays. [Demo specification](../plans/dreamsequence/evidence/test-song-spec.json) · [MIDI output functions](../ls_ds_midi.ino)

### 3.3 Options

- **Option A: Require both named synths for sign-off.**
  - **Rubrics**: `Conf:80% | Invest:i | Blast:i | Reversal:i | Fit:i | Reuse:i | Obs:i | Surface:i | Perf:na`
  - **Approach**: Use the same firmware, saved song and expected MIDI trace on both devices. Record each synth's identity, route, audible result and any verified CC assignment.
  - **Example**: Stop with held notes on the Nymphes, repeat on the Vector and record both outcomes.
  - **Architecture**: Two physical endpoints exercise one MIDI implementation.
  - **SSoT**: One demo and expected trace, with one observation per synth.
  - **System limits**: Both devices must be available to close physical acceptance. Trials can run sequentially.
  - **Trade-offs**: Establishes behavior on both specific setups. Availability of either synth can delay sign-off.
- **Option B: Require one named synth and record the other when available.**
  - **Rubrics**: `Conf:90% | Invest:ii | Blast:ii | Reversal:ii | Fit:i | Reuse:i | Obs:ii | Surface:i | Perf:na`
  - **Approach**: Name the primary synth. Complete the full musical trial on it and report the second device separately.
  - **Example**: Sign off on Nymphes after the demo, held-note stop, LFO, save and reload pass. Mark Vector “untested” until it is auditioned.
  - **Architecture**: The same MIDI implementation and complete software suite apply.
  - **SSoT**: One demo, one expected trace and a device result identified by synth.
  - **System limits**: The physical result applies only to the setup actually tested.
  - **Trade-offs**: Gives you a usable acceptance criterion with one instrument. Compatibility with the second synth remains an open claim.

### 3.4 Recommendation

**Accepted 3B (D10).** The Dreadbox Nymphes is the required synth for physical acceptance. A Beetlecrab Audio Vector trial is optional.

**Rationale.** The requested sound source was “Nymphes or Vector,” and the demo already targets Nymphes first. Vector results may be added whenever the owner runs the compatibility trial.

### 4.1 Question

Is your “Vector” the **Beetlecrab Audio Vector**? If it is another instrument, what make and model should the acceptance sheet name?

### 4.2 Context & clarification

The owner's confirmation of Beetlecrab Audio Vector resolves the model in the demo's `secondary_synth` field. The generic note demo uses the shared MIDI output. Any synth-specific CC expectation depends on the firmware version recorded during the optional Vector trial. `dsMidiQueueCc()` accepts a channel, control number and value. [Demo specification](../plans/dreamsequence/evidence/test-song-spec.json) · [Optional Vector compatibility trial](../plans/dreamsequence/17-song-and-device-acceptance.md#optional-vector-compatibility-trial)

### 4.3 Options

- **Option A: Identify the unit now.**
  - **Rubrics**: `Conf:90% | Invest:i | Blast:i | Reversal:i | Fit:i | Reuse:i | Obs:i | Surface:i | Perf:na`
  - **Approach**: Reply “Beetlecrab Vector” if the label matches, or give the actual make/model. Firmware version can wait until the trial.
  - **Example**: “4A, Beetlecrab Audio Vector.”
  - **Architecture**: Use the matching manufacturer's MIDI documentation when choosing a demo CC. Keep device identity in the test setup.
  - **SSoT**: Your unit identifies the model. Its applicable manufacturer documentation defines the CC.
  - **System limits**: Model identity alone cannot establish a firmware-specific control assignment. No additional on-instrument storage is required for this decision.
  - **Trade-offs**: Resolves which manual and trial apply, at the cost of reading the label once.
- **Option B: Defer identification until the physical trial.**
  - **Rubrics**: `Conf:90% | Invest:ii | Blast:ii | Reversal:ii | Fit:i | Reuse:i | Obs:ii | Surface:i | Perf:na`
  - **Approach**: Keep Vector unconfirmed and use the generic note demo. Record make/model before claiming a device-specific result.
  - **Example**: “4B, I only have the Nymphes here.”
  - **Architecture**: The shared note-output path and internal LFO tests remain sufficient for software qualification.
  - **SSoT**: The acceptance sheet carries the open identity until it can be read from the unit.
  - **System limits**: A Vector-specific CC expectation stays open until the unit is identified.
  - **Trade-offs**: No interruption if the synth is elsewhere. Device-specific preparation waits.

### 4.4 Recommendation

**Accepted 4A (D11).** The owner confirmed the secondary synth is a Beetlecrab Audio Vector.

**Rationale.** The confirmed make and model identify the manual. The optional trial can record the unit's firmware version and confirm any CC used there.
