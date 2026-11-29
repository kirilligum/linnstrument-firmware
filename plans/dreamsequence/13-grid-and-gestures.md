# 13: 16 by 8 Grid and touch gestures

Prerequisites: 10, 12. Owns DS-02, DS-04 and Grid parts of DS-08/DS-13/DS-16/DS-17.

## Sources and files

Read g.key, grid_redraw, set_page, set_grid_view, view/pattern-key handling,
chord/mask editor and event-editor branches, plus the pinned README's Grid
sections. Target `ls_ds_grid.ino` and tests/test_ds_grid.cpp. Use real touch
dispatch and LED helpers, not a second virtual-only surface implementation.

## Coordinate and view contract

Translate Grid(x,y) to firmware(col=x,row=8-y), exactly once. Columns1..16
are the Grid; col 0 and cols17..25 are not Grid coordinates. For a 16-step
pattern, visible step is y+patternOffset, with offset0..8. E1 may scroll one
row at a time, not just jump two pages. Arranger offset0..48 shows16 segments;
page buttons select offsets0/16/32/48.

| View | Grid responsibilities |
| --- | --- |
| Chord | cols1..14 degrees, col 15 length, col 16 top4 rows patternsA..D; bottom3 view selectors |
| Seq | cols1..12 note choices; upper-right pattern/track matrix from source; col 15 length; bottom3 view selectors |
| Arranger | rows1..4 patternsA..D; row 5 event timeline; lower controls enable/loop/pages/views exactly as source |
| Events | cols1..15 lanes; col 16 length indication only; rows are visible chord steps including stored inactive steps |
| Chord editor | cols1..12 bottom Grid row intervals0..11; row above intervals12..23; contextual preview/exit |
| Mask editor | cols1..12 interval bits; rows1..8 masks; col 16 row selection |

Render source brightness states using distinct existing RGB colors and bounded
pulsing. Monome intensity0..15 does not map directly to the LinnStrument LED
API. Specify selected/playing/queued/padded/disabled colors in one palette.
Queued and playing states need a temporal or shape distinction, not just a
color difference. Do not let repaint timing drive musical timing.

## Work packets

1. Implement view state and dirty-region paint using bounds-checked adapters.
   Render offscreen playhead indicators and explicit current page/track/pattern.
   Upstream arranger does not auto-follow an offscreen playhead; preserve that.
2. Implement per-touch ownership and gesture state. A press belongs to the view
   and action where it started; release is delivered to that owner even if
   the view changes. Repeated press/release, interrupted settings overlays,
   slide transfer, physical touch rejection and mode exit cannot leave counters
   or modifiers stuck. No release may accidentally edit a new view.
3. Port chord step toggle/hold, length, pattern queue, stopped/paused double-
   selection immediate jump, copy and view-key modifiers. A held chord plus
   K2 propagates its custom chord (or default/no override) across all patterns
   and steps for that scale/degree. Held chord plus K3 opens the chord editor.
   Copying chord patterns also copies all scales' custom chords and lengths.
4. Port sequence cell edits and cross-pattern/cross-track copy. Distinguish
   simultaneous multi-track pattern changes from hold-and-copy. The source
   comment says '<2ms', but pattern_key_timer increments then sleeps0.1s;
   capture the actual roughly100ms window in a fixture and use its behavior,
   not the comment. Test just inside/outside the chosen boundary. Expose the
   alternate action before committing a destructive copy.
5. Port arranger pattern assignment, event timeline hold, event-only copy,
   pattern+event paste, cue, segment shift, enable/loop and paging. Map E1/E2/E3
   context actions from 14 to the same commands. Keep current gesture selection
   stable when a playhead advances behind it.
6. Port event create/edit/copy/empty-paste-delete, selected-slot undo to stored
   state, K2 delete, K3 save/exit and K1 quick actions. Editing a value does not
   affect playback until saved. Edits beyond pattern length remain possible.
   Pending storage operations have a visible busy state and are cancellable
   according to the proven transaction contract.
7. Port custom chord interval/preset editing, recognition/preview and mask
   interval/preset selection. Source root-relative intervals and global mask
   save use the same model as06/15. Do not invent independent UI chord arrays.
8. Add virtual scripts for every view and a fixed screenshot/LED-state manifest.
   Model 128 refuses DS; its ordinary UI must still paint within NUMCOLS.

## Tests and exit

`ds_grid_*`, `ds_gesture_*`: all 200 cells' Grid/panel/control classification,
top/bottom inversion, step 16, segment 64, lane 15, hidden-step editing, copy
with lengths/custom chords/events, simultaneous versus delayed presses, held
view combinations, duplicates, slide, canceled holds and settings transitions.
Run representative tests via linn::press/hold/release so sensor dispatch is
exercised, not only direct dsHandlePress calls. Test <=3 touches per column;
never raise the physical limit to make gestures possible.

Mutation examples: invert y twice, forget offset on release, omit custom chords
from copy, treat Grid col 16 as event lane 16, or decrement a hold count twice.
Verify output MIDI for auditions and no MIDI note-on when touching UI controls.

Exit after gesture/reference traces, virtual LED evidence, both-model bounds
tests and Due build pass. Real pressure/slide feel and gesture timing remain
plan 17 acceptance, with diagnostics already available in the final candidate.

Refinement applied: preserved the source's actual copy timing, chord propagation,
event undo and per-touch release ownership across overlays.
