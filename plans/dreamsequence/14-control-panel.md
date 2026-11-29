# 14: right-hand 9 by 8 control panel

Prerequisites: 13. Owns DS-03 and DS-05, plus parameter/editor reachability.
Option B is the working recommendation, not a recorded final user selection.

## Layout options and chosen default

| Option | Use | Tradeoff |
| --- | --- | --- |
| A: three virtual encoders | Dedicated E1/E2/E3 strips and K1/K2/K3 | Most direct mapping from Norns tutorials; many actions need menu navigation. |
| B: direct pages | Nine page keys, relative edit strip, navigation and contextual keys | Recommended: faster access to three tracks and modulation, while retaining all encoder/key actions. |
| C: performance faders | Several live parameter strips, page-dependent assignments | Useful later for performance; poor as the only complete event/song editor. |

Only B is required by this implementation plan. The engines and command layer
remain independent of layout, so a later choice of A does not rewrite playback.
See [concept drawing](assets/layout-options.svg); the precise table below wins
if an illustrative drawing differs. No labels are assumed to fit inside one LED.

## Exact firmware coordinates

Rows use firmware bottom=0. The right panel exists only on model 200.

| Row(s) | Col17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 | 25 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7..4 | Value/status readout spanning all 9 columns; four rows high | | | | | | | | |
| 3 | Song | Chord | Seq1 | Seq2 | Seq3 | MIDI | Mod | Events | File |
| 2 | Prev parameter, grouped17..19 | | | Grid up/E1- | Grid down/E1+ | Info | Next parameter, grouped23..25 | | |
| 1 | Minus/E3- | Relative value strip18..24 | | | | | | | Plus/E3+ |
| 0 | Alt/K1, grouped17..19 | | | Context K2, grouped20..22 | | | Context K3, grouped23..25 | | |

Group pads emit one logical key down on the first owned touch and one key up
on the last release. Two fingers within one group do not double-trigger.
Never require four simultaneous touches in a column. Prev/Next provide E2;
Grid up/down provide E1; Minus/Plus/strip provide E3. Context modifiers from
held Grid view keys retain their E1/E2/E3 alternate meanings.

## Work packets

1. Implement panel hit testing and grouped-key ownership in `ls_ds_panel.ino`.
   Page selection changes focus; selecting Seq1/2/3 also chooses the edited
   track. Sync views controls whether this changes Grid view. E2 can traverse
   every parameter in the page and nested subpage without losing its value.
2. Implement relative value editing. Touch-down captures position and current
   edit value; it does not jump to an absolute value. Convert horizontal movement
   to accumulated signed delta with a documented sensitivity, discarding only
   the used integer portion. Minus/Plus always gives exact one-step edits;
   held repeat uses a bounded timer. Release resets the gesture. Adapt the
   three source encoder speed/acceleration preferences to these virtual E1/E2/E3
   controls and test them; no pressure required for exact numeric access.
3. Implement K1 deferred edits across multiple parameters and pages. Stage
   values without musical side effects, show pending state, and apply on final
   K1 release in the source's observed order. The staging store must fit the
   complete set of deferrable parameters from 02, not an arbitrary eight-entry
   array that drops the ninth edit. Mode exit cancels and releases modifiers;
   view changes preserve a valid deferred transaction. Event quick actions
   use their distinct K1-select-K3-release flow.
4. Map context actions with explicit precedence matching key(): held chord,
   chord/mask editor, held Grid view, timeline hold, event editor, then transport.
   Display the current K2/K3 action using color/state and the Info label. Default
   K2 is Pause/Stop, K3 is Play/Continue. Internal third-stop arranger reset,
   pending-pause cancellation and K1+K3 Sync views remain reachable. A short
   K1 tap opens File/Preferences instead of nonexistent Norns system menus.
5. Implement event field navigation: target category/subcategory/name, lane,
   operation, value, probability, limit mode and min/max. Show only legal fields
   for the target's type without deleting hidden stored values accidentally.
   K2 Delete and K3 Save/Exit act on explicit editor state; plain Play must not
   run instead of Save. Retapping the selected Grid event restores saved state.
6. Provide complete page routes. Song includes tonic/scale/tempo/meter/arranger/
   clock/dedupe/generator selection. Chord and each Seq include all registered
   musical parameters. MIDI includes harmonizer, output routing and bank/program
   actions. Mod includes CV harmonizer, four LFOs and four virtual buses with
   envelope subpages. File includes New/Save/Load/Delete, slot selection,
   template/global masks, default-song choice, preview/notifications/sync,
   encoder preferences and dashboards. Every supported parameter in the source
   inventory must have a reachable route; internal-only history has no UI.
7. Implement honest readouts. The9x4 area supports only compact numerals and
   status, usually two digits, not long text. Hold Info to overlay the left
   16x8 Grid with a clipped scrolling label then full formatted value using
   an existing readable font. Right-panel navigation and K2/K3 remain available.
   Info never stops playback. New hidden Grid presses are ignored; releases of
   old touches still clean up their owners. Release Info restores the Grid.
   A value that does not fit shows an overflow/info cue, never a misleading
   truncated value. Signs, decimals, percentages, option names and 3+ digits
   are covered. Do not paint over col 0 or right-hand transport controls.
8. Adapt the four configurable dashboards as selectable status views: Off,
   Arranger chart, Chord name, Chord keyboard, Chord progress, Metro T-, Metro T+.
   Their information remains available via compact readout plus Info, not four
   simultaneous Norns-sized graphics. Estimated remaining time with tempo/events
   is labeled an estimate. Notifications follow Off/Momentary/Brief/Extended
   preference without blocking touches or permanently hiding errors.
   Metro T+ must preserve elapsed time across pause/resume and reset it when a
   stopped start reaches its sync point; upstream counts in tenths while the
   transport is playing. Cover these cases in the dashboard and transport
   traces, including delayed display refresh.
9. Build a printable pad legend and concise interaction guide alongside actual
   virtual screenshots. The legend explains fixed page positions and context
   actions; firmware must remain usable to reach exact values without a computer.

## Tests and exit

`ds_panel_*`, `ds_deferred_*`: every physical control, multi-touch grouping,
relative no-jump, exact minus/plus, negative values, long repeats, slider crossing,
all page/subpage reachability, contextual K2/K3, mixed-page deferred edits,
K1 release during events/LFO changes and mode exit cancellation. Enumerate
registry UI routes and traverse them in an automated reachability test.

`ds_readout_*`: full names/values for -12,0,99,100,128, fractional rates and long
chord names; no clipping into control/transport cells; Info while playing,
press/release around overlay changes, and restored Grid. Assert LED states
and virtual screenshots from actual firmware. Model 128 never paints the panel.
Mutations: apply absolute position on touch-down, commit a deferred value early,
drop a second grouped touch release, hide a page's last parameter, or interpret
K3 as Play in event-edit context.

Exit after complete parameter/command reachability and UI integration tests,
resource/Due checks and prepared legend. Final readability/feel remains 17.

Refinement applied: replaced an impossible tiny text display with a defined
16x8 Info overlay, retained every E1/E2/E3 context, and budgeted all deferred edits.
