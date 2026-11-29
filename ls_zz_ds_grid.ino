/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

boolean dsGridSetView(DsGridState& grid, byte view, byte track, byte offset) {
  if (view > DS_GRID_ARRANGER || track > 2 || offset > 8) return false;
  grid.view = view;
  grid.track = track;
  grid.offset = offset;
  return true;
}

void dsGridCancel(DsGridState& grid) {
  memset(grid.owner, 0, sizeof(grid.owner));
  grid.patternHeld = 0;
  grid.viewHeld = 0;
  grid.viewCount = 0;
  grid.timelineSegment = 0;
  grid.timelineShift = 0;
  grid.timelineHeld = grid.timelinePending = grid.timelineShiftMode = false;
  grid.patternConflict = grid.patternLinked = false;
  grid.maskEditing = false;
  grid.maskSelected = 1;
  grid.maskPreset = 0;
  grid.maskPresetFocus = false;
}

boolean dsGridKeepChord(DsGridState& grid, byte column, byte row) {
  if (column < 1 || column > 16 || row > 7) return false;
  uint16_t& owner = grid.owner[(column - 1) * 8 + row];
  if ((owner & 7u) != 2) return false;
  owner = (owner & ~7u) | 1u;
  return true;
}

DsGridResult dsGridTouch(DsGridState& grid, DsEngine& engine, uint16_t model,
                          byte column, byte row, boolean down) {
  byte x, y;
  if (!dsGridCoordinates(model, column, row, x, y)) return DS_GRID_INVALID;
  uint16_t& owner = grid.owner[(column - 1) * 8 + row];
  if (!down) {
    if (!owner) return DS_GRID_IGNORED;
    byte kind = owner & 7u;
    if (kind == 2) {
      byte pattern = (owner >> 3) & 3;
      byte step = (owner >> 5) & 15;
      if (engine.chord.steps[pattern][step] == x) engine.chord.steps[pattern][step] = 0;
    }
    else if (kind == 6) {
      byte selected = (owner >> 3) & 3u;
      grid.viewHeld &= ~(1u << selected);
      for (byte i = 0; i < grid.viewCount; ++i) if (grid.viewOrder[i] == selected) {
        for (byte j = i + 1; j < grid.viewCount; ++j) grid.viewOrder[j - 1] = grid.viewOrder[j];
        --grid.viewCount;
        break;
      }
      if (grid.viewCount) grid.view = grid.viewOrder[0];
    }
    else if (kind == 7) {
      grid.timelineHeld = false;
      grid.timelinePending = grid.timelineShift != 0;
      if (!grid.timelinePending) { grid.timelineSegment = 0; grid.timelineShiftMode = false; }
    }
    else if (kind >= 3 && kind <= 5) {
      if (grid.patternHeld) --grid.patternHeld;
      if (!grid.patternConflict && kind == 3) {
        engine.arrangerEnabled = false;
        engine.chord.queuedPattern = (owner >> 3) & 3;
      }
      else if (kind == 4 && (!grid.patternConflict || grid.patternLinked)) {
        byte track = (owner >> 9) & 3;
        if (track > 2) return DS_GRID_INVALID;
        byte pattern = grid.patternLinked ? grid.patternChoices[track] : (owner >> 3) & 3;
        if (pattern < 4) {
          DsEngineTrack& player = engine.tracks[track];
          DsSeqTrack& sequence = player.sequence;
          DsSeqCursor cursor = sequence.cursor;
          if (!dsSeqValid(cursor, sequence.lengths)) return DS_GRID_INVALID;
          if (cursor.changeMode != 1 && cursor.queuedPattern == pattern) {
            cursor.activePattern = pattern;
            cursor.queuedPattern = 255;
          }
          else if (cursor.changeMode != 1 && cursor.activePattern == pattern) {
            cursor.queuedPattern = 255;
          }
          else if (!dsSeqRequestPattern(cursor, sequence.lengths, pattern)) return DS_GRID_INVALID;
          if (!dsEngineSeqCommitCursor(player, cursor)) return DS_GRID_INVALID;
          if (!grid.patternLinked) {
            grid.track = track;
            engine.selectedTrack = track;
            grid.view = DS_GRID_SEQUENCE;
          }
        }
      }
      if (!grid.patternHeld) grid.patternConflict = grid.patternLinked = false;
    }
    owner = 0;
    return DS_GRID_APPLIED;
  }
  if (owner) return DS_GRID_IGNORED;
  if (grid.view > DS_GRID_ARRANGER || grid.track > 2 || grid.offset > 8 ||
      grid.arrangerOffset > 48 || grid.viewCount > 3) return DS_GRID_INVALID;
  if (x == 16 && y >= 6) {
    if (grid.timelineHeld) return DS_GRID_UNSUPPORTED;
    byte selected = y == 6 ? DS_GRID_ARRANGER : y == 7 ? DS_GRID_CHORD : DS_GRID_SEQUENCE;
    if (grid.viewCount >= 3 || (grid.viewHeld & (1u << selected))) return DS_GRID_INVALID;
    if (!grid.viewHeld) grid.view = selected;
    grid.viewHeld |= 1u << selected;
    grid.viewOrder[grid.viewCount++] = selected;
    owner = 6 | (selected << 3);
    return DS_GRID_APPLIED;
  }
  if (grid.view == DS_GRID_ARRANGER) {
    if (y == 5) {
      byte segment = x + grid.arrangerOffset;
      if (grid.timelineHeld || (grid.timelinePending && grid.timelineSegment != segment)) return DS_GRID_UNSUPPORTED;
      if (!grid.timelinePending) {
        grid.timelineSegment = segment;
        grid.timelineShift = 0;
        grid.timelineShiftMode = false;
      }
      grid.timelineHeld = true;
      grid.timelinePending = false;
      owner = 7;
      return DS_GRID_APPLIED;
    }
    if (y == 8 && x >= 7 && x <= 10) {
      grid.arrangerOffset = (x - 7) * 16;
      owner = 1;
      return DS_GRID_APPLIED;
    }
    if (y == 8 && (x == 1 || x == 2)) {
      if (engine.runtime.lattice.pulsing) return DS_GRID_BUSY;
      if (x == 1 && !engine.arrangerEnabled && !engine.runtime.asyncOwned && !engine.arrangerEvents)
        return DS_GRID_UNSUPPORTED;
      if (x == 1) engine.arrangerEnabled = !engine.arrangerEnabled;
      else engine.arranger.loop = !engine.arranger.loop;
      owner = 1;
      return DS_GRID_APPLIED;
    }
    if (y <= 4) {
      if (grid.timelineHeld && grid.timelineShiftMode) return DS_GRID_UNSUPPORTED;
      if (engine.runtime.lattice.pulsing) return DS_GRID_BUSY;
      DsArranger candidate = engine.arranger;
      if (!dsArrangerTogglePattern(candidate, engine.chord.activePattern + 1, x + grid.arrangerOffset, y))
        return DS_GRID_INVALID;
      engine.arranger = candidate;
      owner = 1;
      return DS_GRID_APPLIED;
    }
    return DS_GRID_UNSUPPORTED;
  }
  boolean chordPatternKey = grid.view == DS_GRID_CHORD && x == 16 && y <= 4;
  boolean seqPatternKey = grid.view == DS_GRID_SEQUENCE && x >= 14 && y <= 4;
  if (chordPatternKey || seqPatternKey) {
    if (grid.viewHeld) {
      if (engine.runtime.lattice.pulsing) return DS_GRID_BUSY;
      if (chordPatternKey) engine.chord.muted = !engine.chord.muted;
      else {
        bool& muted = engine.tracks[x - 14].sequence.muted;
        muted = !muted;
      }
      owner = 1;
      return DS_GRID_APPLIED;
    }
    byte kind = chordPatternKey ? 3 : 4;
    byte track = chordPatternKey ? 0 : x - 14;
    if (grid.patternHeld) { grid.patternConflict = true; kind = 5; }
    ++grid.patternHeld;
    owner = kind | ((y - 1) << 3) | (track << 9);
    return kind == 5 ? DS_GRID_UNSUPPORTED : DS_GRID_APPLIED;
  }
  byte step = y + grid.offset;
  if (grid.view == DS_GRID_CHORD) {
    byte pattern = engine.chord.activePattern;
    if (pattern > 3) return DS_GRID_INVALID;
    if (x <= 14) {
      byte& current = engine.chord.steps[pattern][step - 1];
      byte kind = current == x ? 2 : 1;
      if (kind == 1) current = x;
      owner = kind | (pattern << 3) | ((step - 1) << 5);
      return DS_GRID_APPLIED;
    }
    if (x == 15) {
      engine.chord.lengths[pattern] = step;
      owner = 1;
      return DS_GRID_APPLIED;
    }
  }
  else {
    DsSeqTrack& track = engine.tracks[grid.track].sequence;
    byte pattern = track.cursor.activePattern;
    if (pattern > 3 || track.poolMode < 1 || track.poolMode > 4) return DS_GRID_INVALID;
    if (x <= 12) {
      uint16_t bit = 1u << (x - 1);
      uint16_t& current = track.rows[pattern][step - 1];
      current = track.poolMode == 1 ? (current & bit ? 0 : bit) : current ^ bit;
      owner = 1;
      return DS_GRID_APPLIED;
    }
    if (x == 13) {
      track.lengths[pattern] = step;
      owner = 1;
      return DS_GRID_APPLIED;
    }
  }
  return DS_GRID_UNSUPPORTED;
}

static boolean dsGridPaintView(const DsGridState& grid, const DsEngine& engine, uint16_t model, byte view) {
  if (model != 200 || NUMCOLS != MAXCOLS || view > DS_GRID_ARRANGER || grid.track > 2 || grid.offset > 8 ||
      grid.arrangerOffset > 48 ||
      engine.chord.activePattern > 3) return false;
  for (byte i = 0; i < 3; ++i) {
    if (engine.tracks[i].sequence.cursor.activePattern > 3) return false;
  }
  for (byte row = 0; row < 8; ++row) {
    byte y = 8 - row;
    byte step = y + grid.offset;
    for (byte column = 1; column <= 16; ++column) {
      byte color = COLOR_OFF;
      CellDisplay display = cellOn;
      if (view == DS_GRID_ARRANGER) {
        byte segment = grid.arrangerOffset + column;
        if (y <= 4) {
          const DsArranger& arranger = engine.arranger;
          if (arranger.raw[segment - 1] == y) color = COLOR_GREEN;
          else if (segment <= arranger.length && arranger.padded[segment - 1] == y) color = COLOR_BLUE;
          if (segment == arranger.position && color != COLOR_OFF) color = COLOR_WHITE;
          if (segment == arranger.queued && color != COLOR_OFF) { color = COLOR_YELLOW; display = cellSlowPulse; }
        }
        else if (y == 5) {
          color = COLOR_YELLOW;
          if (segment == grid.timelineSegment && (grid.timelineHeld || grid.timelinePending)) {
            color = grid.timelinePending ? COLOR_RED : COLOR_WHITE;
            if (grid.timelineShiftMode) display = cellSlowPulse;
          }
        }
        else if (y == 8 && column == 1) color = engine.arrangerEnabled ? COLOR_GREEN : COLOR_BLUE;
        else if (y == 8 && column == 2) color = engine.arranger.loop ? COLOR_GREEN : COLOR_BLUE;
        else if (y == 8 && column >= 7 && column <= 10)
          color = grid.arrangerOffset == (column - 7) * 16 ? COLOR_WHITE : COLOR_BLUE;
        else if (column == 16 && y == 6) color = COLOR_WHITE;
      }
      else if (view == DS_GRID_CHORD) {
        const DsEngineChord& chord = engine.chord;
        byte selected = chord.steps[chord.activePattern][step - 1];
        boolean playing = chord.position == step;
        if (column <= 14) {
          if (column == selected) color = playing ? COLOR_WHITE : COLOR_GREEN;
          else if (playing) color = COLOR_BLUE;
        }
        else if (column == 15) {
          if (step <= chord.lengths[chord.activePattern]) color = COLOR_CYAN;
          if ((y == 8 && chord.lengths[chord.activePattern] > grid.offset + 8) ||
              (y == 1 && grid.offset > 0)) { color = COLOR_CYAN; display = cellSlowPulse; }
        }
        else if (y <= 4) {
          byte pattern = y - 1;
          if (pattern == chord.activePattern) {
            color = COLOR_GREEN;
            if (chord.muted) display = cellSlowPulse;
          }
          else if (pattern == chord.queuedPattern) { color = COLOR_YELLOW; display = cellSlowPulse; }
        }
        else if (y == 7) color = COLOR_WHITE;
      }
      else {
        const DsSeqTrack& track = engine.tracks[grid.track].sequence;
        byte pattern = track.cursor.activePattern;
        boolean playing = track.cursor.position == step;
        if (column <= 12) {
          boolean selected = track.rows[pattern][step - 1] & (1u << (column - 1));
          if (selected) color = playing ? COLOR_WHITE : COLOR_GREEN;
          else if (playing) color = COLOR_BLUE;
        }
        else if (column == 13) {
          if (step <= track.lengths[pattern]) color = COLOR_CYAN;
          if ((y == 8 && track.lengths[pattern] > grid.offset + 8) ||
              (y == 1 && grid.offset > 0)) { color = COLOR_CYAN; display = cellSlowPulse; }
        }
        else if (y <= 4) {
          const DsSeqCursor& cursor = engine.tracks[column - 14].sequence.cursor;
          if (cursor.activePattern == y - 1) {
            color = column - 14 == grid.track ? COLOR_GREEN : COLOR_CYAN;
            if (engine.tracks[column - 14].sequence.muted) display = cellSlowPulse;
          }
          else if (cursor.queuedPattern == y - 1) { color = COLOR_YELLOW; display = cellSlowPulse; }
        }
        else if (column == 16 && y == 8) color = COLOR_WHITE;
      }
      setLed(column, row, color, display, LED_LAYER_MAIN);
    }
  }
  return true;
}

boolean dsGridPaint(const DsGridState& grid, const DsEngine& engine, uint16_t model) {
  return dsGridPaintView(grid, engine, model, grid.view);
}
