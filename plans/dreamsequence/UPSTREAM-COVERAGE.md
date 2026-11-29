# Upstream coverage and inventory limits

The plans use the pinned source in evidence/source-manifest.json. The
[parameter inventory](source-parameters.csv) contains **136 active source
declarations**:116 in dreamsequence.lua,13 in lib/crow.lua and 7 in
lib/nb/lib/nb.lua. These include13 groups/separators, so they are not 136
distinct runtime controls. Comments were excluded; each record retains the
original ID expression, arguments, source location, planned disposition and
owner. Loops and runtime-created controls must still be expanded in plan 00.

The [feature checklist](feature-checklist.csv) has 29 musical/product acceptance
areas. The [adaptation ledger](platform-adaptations.csv) has 28 facility-level
decisions. Neither count substitutes for the runtime parameter/action audit.
Every source declaration already has a plan owner. No implementation status
is inferred from that assignment.

## Module ownership

| Source | Behavior | Plans |
| --- | --- | --- |
| dreamsequence.lua: init/parameter actions | defaults, hidden state, preferences, routes | 00,02,05,14,15 |
| dreamsequence.lua: transport/sprockets | timing, order, pause/resume, external sync | 04 |
| dreamsequence.lua: harmony/playback | chord patterns, maps, voicing, strum, sequences | 06,07,08 |
| dreamsequence.lua: arranger/events | arrangement, pre-events, operations, editing transactions | 09 |
| dreamsequence.lua: g.key/key/enc | Grid gestures, modifiers, deferred edits, contextual actions | 13,14 |
| dreamsequence.lua: action_write/read/delete | psets, template, masks, preferences | 15 |
| lib/theory.lua | scales, chord recognition, presets, custom masks and matching | 06,13 |
| lib/divisions.lua | all 57 timing divisions,58 Crow divisions, strum lengths | 04,07,12 |
| lib/lattice.lua | modified scheduler, pre-actions, pulse/phase rules | 04 |
| lib/events.lua | static target catalog and execution order | 02,09,12 |
| lib/functions.lua | event table helpers, rotate/transpose/shuffle, virtual CV helpers | 09,10,12 |
| lib/generator.lua | all chord/sequence algorithms and side effects | 10 |
| lib/midi.lua | DS MIDI players with explicit channel properties | 05 |
| lib/crow.lua | CV/envelope player combinations and tuning | 12; physical tuning unavailable |
| lib/nb/lib/nb.lua | voice selectors, generic MIDI voices, mod registrations | 02,05; arbitrary plugins unavailable |
| lib/nb/lib/player.lua | common note lifecycle and player contract | 05,12 |
| lib/nb/nb.lua | NB packaging/bootstrap | 00,02; no Lua runtime on device |
| lib/dashboards.lua | six dashboard types and Off | 14 |
| lib/glyphs.lua | status icons | 13,14; adapted to RGB pad surface |
| lib/includes.lua | dependencies and initialization order | 00 |
| README/doc diagrams | musical/user interaction contract cross-check | 00,13,14,17 |

## Runtime expansion obligations

| Family not represented as one static literal per control | Required handling |
| --- | --- |
| `seq_*..seq_no` | Expand3 tracks; hidden previous rotate/shift values expand3x4 patterns. |
| `dash_..dash_no`, `config_enc_..i` | Expand4 dashboard preferences and 3 virtual encoder preferences. |
| MIDI clock port preference using local `id` | Source16 ports; native single selected route with song/pattern behavior. |
| Bank MSB/LSB/program using local `name` | Source connected ports x16 channels x3 actions; native one route x16 channels with explicit values. |
| `nb:add_param` raw voice selectors | Chord,3 sequences,MIDI harmonizer,CV harmonizer; expand selector/string state or replace it through stable native destination IDs. |
| `nb:add_player_params` | Instantiate supported bundled MIDI/CV adapters; no assumption that arbitrary installed mods exist or can run. |
| Generic NB MIDI voice controls | Source connected ports x voice_instances1..4; adapt logical profiles and preserve channel/modulation/bend controls. |
| Crow port controls | Shared output 1..4 controls are conditional but present in the capability audit;16 CV/envelope pair identities are separate. |
| Dynamically scraped NB event parameters | Enumerate only the supported adapter registry; third-party audio/plugin parameters explicitly unavailable. |
| System clock/source/tempo/Link parameters | Internal/MIDI clock native, Link unavailable; pin source defaults/ranges from the compatible Norns dependency. |
| Event functions versus parameters | Enumerate all static and generated action targets; functions need stable IDs too, even without a params:add declaration. |
| Added LFO/native-store controls | Separate native registry additions, not falsely counted as upstream declarations. |

## Source defects and intentional adaptations to settle with fixtures

1. MIDI bank parameters allow1..128 but the source sends them directly, unlike
   program change's subtraction. Proposed native 0..127 wire mapping is an
   explicit correction, not exact parity.
2. Crow output 3's stepped-voltage action references output 2. Proposed virtual
   bus 3 target fixes that apparent copy/paste defect.
3. Empty chord/mask paths can divide by zero. Proposed silent-note result
   preserves an explicitly empty edit safely; default/no override stays distinct.
4. Sequence generator duration pre-randomization refers to track1's division
   even when another track is selected. Capture both expectations and make the
   chosen correction explicit before generating permanent golden data.
5. The multi-track simultaneous-press source comment says 2 ms, while its timer
   sleeps 100 ms. Source execution, not that comment, defines the gesture fixture.
6. MIDI harmonizer handles note-on into timed output. Incoming off does not
   shorten it; velocity-zero note-on must not create a positive-velocity note.
7. Physical MIDI queue limits and clock loss require explicit native failure
   behavior. A safe stop is not proof that an overloaded musical stream was
   faithfully delivered.

Plan 00 records fixture-backed decisions; the implementation model must not
silently select whichever outcome is easier. The same rule applies to a new
source defect discovered later.
