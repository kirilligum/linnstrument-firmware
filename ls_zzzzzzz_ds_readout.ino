/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

static const char* dsReadoutTextAt(const char* table, byte index) {
  while (index--) table += strlen(table) + 1;
  return table;
}

static const char dsReadoutSongNames[] =
  "TONIC\0" "SCALE\0" "TEMPO\0" "CROW OUT 1\0" "CROW OUT 2\0" "CROW OUT 3\0" "CROW OUT 4\0"
  "CROW CLOCK\0" "CROW SWING\0" "NEXT ARRANGER POSITION\0" "CHORD GENERATOR\0" "SEQ GENERATOR\0"
  "GENERATE CHORD\0" "GENERATE SEQUENCE\0" "GENERATE BOTH";
static const char dsReadoutChordNames[] =
  "STEP LENGTH\0" "PATTERN LENGTH\0" "PLAY MUTE\0" "VOICE\0" "CHANNEL\0"
  "OCTAVE\0" "RANGE\0" "NOTES\0" "INVERSION\0" "DURATION\0"
  "SWING\0" "DYNAMICS\0" "DYNAMICS RAMP\0" "STRUM\0" "STRUM LENGTH\0"
  "STRUM CURVE";
static const char dsReadoutSeqNames[] =
  "PLAY MUTE\0" "VOICE\0" "CHANNEL\0" "GRID\0" "POLYPHONY\0" "START\0" "RESET\0" "CHANGE\0" "PATTERN\0"
  "PATTERN LENGTH\0" "TRIGGER START\0" "TRIGGER RESET\0" "STEP LENGTH\0" "PATTERN ROTATE\0"
  "LOOP ROTATE\0" "SHIFT\0" "PATTERN SHUFFLE\0" "LOOP SHUFFLE\0" "NOTES\0" "OCTAVE\0" "DURATION\0"
  "SWING\0" "ACCENT\0" "DYNAMICS\0" "PROBABILITY";
static const char dsReadoutOtherNames[] =
  "VOICE\0" "CHANNEL\0" "INPUT PORT\0" "NOTES\0" "OCTAVE\0" "DURATION\0"
  "DYNAMICS\0" "VOICE\0" "CHANNEL\0" "TRIGGER\0" "AUTO REST\0" "NOTES\0"
  "OCTAVE\0" "DURATION\0" "SWING\0" "DYNAMICS";
static bool dsPanelDivisionText(byte index, char* output, size_t capacity) {
  static const char* const shortDivisions[] = {
    "1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T"
  };
  uint16_t ticks;
  if (!dsDivisionLookup(index, ticks)) return false;
  int length;
  if (index <= sizeof(shortDivisions) / sizeof(shortDivisions[0]))
    length = lsFormat(output, capacity, "%s", shortDivisions[index - 1]);
  else {
    const unsigned int measure = 192;
    unsigned int whole = ticks / measure;
    unsigned int numerator = ticks % measure;
    if (!numerator) length = lsFormat(output, capacity, "%u", whole);
    else {
      unsigned int divisor = numerator, remainder = measure % divisor;
      while (remainder) {
        unsigned int next = divisor % remainder;
        divisor = remainder;
        remainder = next;
      }
      length = whole ? lsFormat(output, capacity, "%u %u/%u", whole, numerator / divisor, measure / divisor) :
        lsFormat(output, capacity, "%u/%u", numerator / divisor, measure / divisor);
    }
  }
  return length >= 0 && (size_t)length < capacity;
}

// Compact deterministic decimal display without libc floating-point printf.
// A tilde indicates values rounded to six decimal places for the display.
boolean dsPanelFormatNumber(double value, char* output, size_t capacity) {
  if (!output || !capacity || value != value || value < -1000000 || value > 1000000) return false;
  boolean negative = value < 0;
  double magnitude = negative ? -value : value;
  uint64_t scaled = (uint64_t)(magnitude * 1000000.0 + 0.5);
  uint32_t whole = scaled / 1000000u;
  uint32_t fractional = scaled % 1000000u;
  boolean approximate = (double)scaled / 1000000.0 != magnitude;
  int result;
  if (!fractional) result = lsFormat(output, capacity, "%s%s%lu", approximate ? "~" : "", negative ? "-" : "", (unsigned long)whole);
  else {
    char digits[7];
    lsFormat(digits, sizeof(digits), "%06lu", (unsigned long)fractional);
    int end = 5;
    while (end >= 0 && digits[end] == '0') digits[end--] = 0;
    result = lsFormat(output, capacity, "%s%s%lu.%s", approximate ? "~" : "", negative ? "-" : "", (unsigned long)whole, digits);
  }
  return result >= 0 && (size_t)result < capacity;
}

boolean dsPanelTargetLabel(uint16_t target, char* output, size_t capacity) {
  if (!output || !capacity) return false;
  int length = -1;
  if (target >= 1 && target <= 15) length = lsFormat(output, capacity, "%s", dsReadoutTextAt(dsReadoutSongNames, target - 1));
  else if (target >= 16 && target <= 31) length = lsFormat(output, capacity, "CHORD %s", dsReadoutTextAt(dsReadoutChordNames, target - 16));
  else if (target >= 32 && target <= 106) {
    byte track = (target - 32) / 25;
    byte offset = (target - 32) % 25;
    length = lsFormat(output, capacity, "SEQ %u %s", track + 1, dsReadoutTextAt(dsReadoutSeqNames, offset));
  }
  else if (target >= 107 && target <= 122) length = lsFormat(output, capacity, "%s %s", target < DS_TARGET_CV_VOICE ? "MIDI" : "CV", dsReadoutTextAt(dsReadoutOtherNames, target - 107));
  else if (target >= 123 && target <= 150) {
    static const char names[] =
      "TRIGGER\0" "GATE\0" "1/10 V\0" "1/12 V\0" "1/100 V\0" "1/1000 V\0" "5 V STEPS";
    length = lsFormat(output, capacity, "VIRTUAL %u %s", (target - 123) / 7 + 1, dsReadoutTextAt(names, (target - 123) % 7));
  }
  else if (target >= DS_TARGET_MIDI_EVENT_BASE && target < DS_TARGET_MIDI_EVENT_END) {
    static const char names[] =
      "BANK MSB\0" "BANK LSB\0" "PROGRAM";
    uint16_t offset = target - DS_TARGET_MIDI_EVENT_BASE;
    length = lsFormat(output, capacity, "CH %u %s", offset / 3 + 1, dsReadoutTextAt(names, offset % 3));
  }
  else if (target == DS_TARGET_MIDI_CLOCK_OUTPUT) length = lsFormat(output, capacity, "MIDI CLOCK OUT");
  else if (target == DS_TARGET_MIDI_CONTINUE_MODE) length = lsFormat(output, capacity, "MIDI CONTINUE");
  else if (target == DS_TARGET_METER_NUMERATOR) length = lsFormat(output, capacity, "BEATS PER BAR");
  else if (target == DS_TARGET_METER_DENOMINATOR) length = lsFormat(output, capacity, "BEAT LENGTH");
  else if (target == DS_TARGET_DEDUPE) length = lsFormat(output, capacity, "DEDUPE");
  return length >= 0 && (size_t)length < capacity;
}

boolean dsPanelOptionText(uint16_t target, int value, char* output, size_t capacity) {
  if (!output || !capacity) return false;
  const byte offset = target >= DS_TARGET_SEQ_MUTE_1 && target < DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE ?
    (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE : 255;
  const bool voice = target == DS_TARGET_CHORD_VOICE || target == DS_TARGET_CV_VOICE ||
    target == DS_TARGET_MIDI_VOICE || offset == 1;
  if (voice && value == DS_VOICE_SILENT) {
    int length = lsFormat(output, capacity, "NONE");
    return length >= 0 && (size_t)length < capacity;
  }
  if (voice && value >= 1 && value < DS_VOICE_SILENT) {
    if (value == 1) {
      int length = lsFormat(output, capacity, "MIDI");
      return length >= 0 && (size_t)length < capacity;
    }
    byte player = value - 2;
    byte pitch = player / 4 + 1;
    byte envelope = player % 4;
    if (envelope >= pitch) ++envelope;
    int length = envelope ? lsFormat(output, capacity, "VIRTUAL CV %u ENV %u", pitch, envelope) :
                            lsFormat(output, capacity, "VIRTUAL CV %u", pitch);
    return length >= 0 && (size_t)length < capacity;
  }
  const char* text = NULL;
  if (target >= DS_TARGET_CROW_OUTPUT_1 && target < DS_TARGET_CROW_OUTPUT_1 + 4) {
    static const char modes[] =
      "OFF\0" "CV\0" "ENV\0" "EVENTS\0" "CLOCK";
    byte maximum = target == DS_TARGET_CROW_OUTPUT_1 + 3 ? 5 : 4;
    if (value >= 1 && value <= maximum) text = dsReadoutTextAt(modes, value - 1);
  }
  else if (target == DS_TARGET_SCALE) {
    static const char scales[] =
      "MAJOR\0" "NATURAL MIN\0" "HARMONIC MIN\0" "MELODIC MIN\0" "DORIAN\0" "PHRYGIAN\0" "LYDIAN\0"
      "MIXOLYDIAN\0" "LOCRIAN";
    if (value >= 1 && value <= 9) text = dsReadoutTextAt(scales, value - 1);
  }
  else if (target == DS_TARGET_MIDI_CLOCK_OUTPUT || target == DS_TARGET_CV_AUTO_REST) {
    if (value == 1) text = "OFF";
    else if (value == 2) text = "ON";
  }
  else if (target == DS_TARGET_MIDI_CONTINUE_MODE) {
    if (value == 1) text = "PATTERN";
    else if (value == 2) text = "SONG";
  }
  else if (target == DS_TARGET_METER_DENOMINATOR) {
    static const char names[] =
      "1\0" "1/2\0" "1/4\0" "1/8\0" "1/16";
    if (value >= 1 && value <= 5) text = dsReadoutTextAt(names, value - 1);
  }
  else if (target == DS_TARGET_CHORD_ALGORITHM) {
    static const char names[] =
      "RANDOM\0" "4-PASSING\0" "I-VI STAGGER\0" "2-CHORD+";
    if (value >= 1 && value <= 4) text = dsReadoutTextAt(names, value - 1);
  }
  else if (target == DS_TARGET_CHORD_STRUM) {
    static const char names[] =
      "OFF\0" "LOW-HIGH\0" "HIGH-LOW";
    if (value >= 1 && value <= 3) text = dsReadoutTextAt(names, value - 1);
  }
  else if (target == DS_TARGET_CV_MAP || target == DS_TARGET_MIDI_MAP ||
           offset == DS_TARGET_SEQ_NOTE_MAP_1 - DS_TARGET_SEQ_MUTE_1) {
    static const char maps[] =
      "TRIAD\0" "CHORD RAW\0" "CHORD EXTD.\0" "CHORD DENSE\0" "SCALE\0" "SCALE+TR.\0" "CHROMATIC\0"
      "CHROMATIC+TR.\0" "KIT";
    if (value >= 1 && value <= 9) text = dsReadoutTextAt(maps, value - 1);
    else if (value >= 10 && value <= 25) {
      int length = lsFormat(output, capacity, "MASK %d%s", (value - 10) / 2 + 1, ((value - 10) & 1) ? "+TR." : "");
      return length >= 0 && (size_t)length < capacity;
    }
  }
  else if (target == DS_TARGET_SEQ_ALGORITHM) {
    static const char names[] =
      "RANDOM\0" "SEQ. UP\0" "SEQ. DOWN\0" "SEQ UP-DOWN\0" "SEQ DOWN-UP\0" "ER 1-NOTE\0" "ER 2-NOTE\0"
      "STRUM UP\0" "STRUM DOWN\0" "DUAL SEQ";
    if (value >= 1 && value <= 10) text = dsReadoutTextAt(names, value - 1);
  }
  else if (target == DS_TARGET_CHORD_MUTE || offset == 0) {
    if (value == 1) text = "PLAY";
    else if (value == 2) text = "MUTE";
  }
  else if (offset < DS_TARGET_SEQ_STRIDE) {
    static const char grid[] =
      "MONO\0" "POOL LEFT\0" "POOL RIGHT\0" "POOL RANDOM";
    static const char start[] =
      "LOOP\0" "EVERY STEP\0" "CHORD STEPS\0" "EMPTY STEPS\0" "MEASURE\0" "OFF TRIGGER";
    static const char change[] =
      "INSTANTLY\0" "ON LOOP\0" "ON RESET";
    static const char pattern[] =
      "A\0" "B\0" "C\0" "D";
    if (offset == 3 && value >= 1 && value <= 4) text = dsReadoutTextAt(grid, value - 1);
    else if (offset == 5 && value >= 1 && value <= 6) text = dsReadoutTextAt(start, value - 1);
    else if (offset == 6 && value >= 1 && value <= 5) text = dsReadoutTextAt(start, value);
    else if (offset == 7 && value >= 1 && value <= 3) text = dsReadoutTextAt(change, value - 1);
    else if (offset == 8 && value >= 1 && value <= 4) text = dsReadoutTextAt(pattern, value - 1);
  }
  if (!text) return false;
  int result = lsFormat(output, capacity, "%s", text);
  return result >= 0 && (size_t)result < capacity;
}

boolean dsPanelIsPercent(uint16_t target) {
  if (target == DS_TARGET_CROW_CLOCK_SWING || target == DS_TARGET_CHORD_SWING ||
      target == DS_TARGET_CHORD_DYNAMICS || target == DS_TARGET_CHORD_RAMP || target == DS_TARGET_CHORD_STRUM_CURVE ||
      target == DS_TARGET_CV_SWING || target == DS_TARGET_CV_DYNAMICS || target == DS_TARGET_MIDI_DYNAMICS) return true;
  if (target < DS_TARGET_SEQ_MUTE_1 || target >= DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE) return false;
  byte offset = (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE;
  return offset >= 21 && offset <= 24;
}

boolean dsPanelIsDivision(uint16_t target, boolean& duration) {
  duration = target == DS_TARGET_CHORD_DURATION || target == DS_TARGET_CV_DURATION || target == DS_TARGET_MIDI_DURATION;
  if (target == DS_TARGET_CROW_CLOCK_DIVISION || target == DS_TARGET_CHORD_DIVISION || target == DS_TARGET_CV_DIVISION || target == DS_TARGET_DEDUPE || duration) return true;
  if (target < DS_TARGET_SEQ_MUTE_1 || target >= DS_TARGET_SEQ_MUTE_1 + 3 * DS_TARGET_SEQ_STRIDE) return false;
  byte offset = (target - DS_TARGET_SEQ_MUTE_1) % DS_TARGET_SEQ_STRIDE;
  duration = offset == 20;
  return offset == 12 || duration;
}

static const char DS_DASHBOARD_NAMES[] =
  "OFF\0ARRANGER CHART\0CHORD NAME\0CHORD KEYS\0CHORD PROGRESS\0METRO T- EST\0METRO T+";

static void dsPanelFormatRate(DsPanelReadout& readout, uint32_t milliHz) {
  lsFormat(readout.value, sizeof(readout.value), "%lu.%03lu HZ",
           (unsigned long)(milliHz / 1000), (unsigned long)(milliHz % 1000));
}

static boolean dsPanelDescribeValue(const DsPanelState& panel, DsEngine& engine, DsPanelReadout& readout, const double* staged) {
  memset(&readout, 0, sizeof(readout));
  if (panel.page >= DS_PAGE_COUNT) return false;
  DsMode* active = dsSurfaceActive() && dsSurfaceMode->panel == &panel ? dsSurfaceMode : NULL;
  if (panel.songExit) {
    const char* label = panel.songExit == DS_SONG_EXIT_CHOOSE ? "UNSAVED SONG" :
      panel.songExit == DS_SONG_EXIT_SAVE ? "SAVING SONG" : "CHECKING SONG";
    if (panel.songExit == DS_SONG_EXIT_CHOOSE && panel.fileConfirm) {
      if (panel.fileSlot == DS_STOCK_TEMPLATE_SLOT) strcpy(readout.label, "SAVE TEMPLATE");
      else lsFormat(readout.label, sizeof(readout.label), "SAVE SONG %d", panel.fileSlot + 1);
      strcpy(readout.value, "K3 CONFIRM");
    }
    else {
      strcpy(readout.label, label);
      strcpy(readout.value, panel.songExit != DS_SONG_EXIT_CHOOSE ? "WAIT" :
        panel.fileResult == DS_PANEL_ERROR ||
        (dsSurfaceMode && dsFileActionsProgress(*dsSurfaceMode) == DS_FILE_FAILED) ? "SAVE FAILED" : "CANCEL DISCARD SAVE");
    }
    readout.integer = panel.fileSlot + 1;
    readout.supported = readout.compact = readout.option = true;
    return true;
  }
  if (active && active->chordEditor) return dsChordEditorDescribe(*active, readout);
  if (active && active->grid->maskEditing) {
    DsGridState& grid = *active->grid;
    const DsMaskPreset* preset = dsMaskPreset(grid.maskPreset);
    strcpy(readout.label, grid.maskPresetFocus ? "MASK PRESET" : "SCALE MASK");
    if (grid.maskPresetFocus) lsFormat(readout.value, sizeof(readout.value), "%s", preset ? preset->name : "CUSTOM");
    else lsFormat(readout.value, sizeof(readout.value), "MASK %u", grid.maskSelected);
    readout.integer = grid.maskPresetFocus ? grid.maskPreset : grid.maskSelected;
    readout.supported = readout.compact = readout.option = true;
    return true;
  }
  if (panel.page == DS_PAGE_EVENTS && active && active->mappedEventGrid && active->mappedEventGrid->active)
    return dsEventViewDescribe(*active, readout);
  if (panel.page == DS_PAGE_FILE && active) {
    DsMode& mode = *active;
    byte selected = panel.selection[DS_PAGE_FILE];
    if (selected >= DS_FILE_DIAGNOSTICS_SELECTION && selected <= DS_FILE_DIAGNOSTICS_MAXIMA && mode.stockRecords)
      return dsDiagnosticsDescribe(readout, selected == DS_FILE_DIAGNOSTICS_MAXIMA);
    if (selected == DS_FILE_CAPACITY_SELECTION && mode.stockRecords) {
      const DsStockSongRecords& records = *mode.stockRecords;
      lsFormat(readout.label, sizeof(readout.label), "FREE EVENTS %u/%u",
        (unsigned)(records.capacity.events - records.counts.events), (unsigned)records.capacity.events);
      lsFormat(readout.value, sizeof(readout.value), "FREE CHORDS %u/%u",
        (unsigned)(records.capacity.chords - records.counts.chords), (unsigned)records.capacity.chords);
      readout.supported = true;
      return true;
    }
    const bool preference = dsPanelFileIsPreference(selected);
    if (selected >= DS_FILE_ACTION_START && (selected <= DS_FILE_NEW_SELECTION || preference)) {
      byte action = selected - DS_FILE_ACTION_START;
      const byte destination = preference ? dsStockFileChoice(mode, selected) : panel.fileSlot;
      char optionText[16];
      const char* ready = panel.fileResult == DS_PANEL_APPLIED ? "STARTED" : "READY";
      if (action == DS_FILE_SET_STARTUP) {
        static const char choices[] =
          "UNAVAILABLE\0" "BLANK\0" "LAST SAVED\0" "TEMPLATE";
        strcpy(readout.label, "STARTUP SONG");
        ready = dsReadoutTextAt(choices, destination <= DS_STOCK_STARTUP_TEMPLATE ? destination : 0);
      }
      else if (selected >= DS_FILE_DASHBOARD_FIRST) {
        lsFormat(readout.label, sizeof(readout.label), "DASHBOARD %u", (unsigned)(selected - DS_FILE_DASHBOARD_FIRST + 1));
        if (destination && destination <= DS_DASH_METRO_ELAPSED) ready = dsReadoutTextAt(DS_DASHBOARD_NAMES, destination - 1);
      }
      else if (selected >= DS_FILE_ENCODER_FIRST) {
        lsFormat(readout.label, sizeof(readout.label), "ENCODER %u", (unsigned)(selected - DS_FILE_ENCODER_FIRST + 1));
        if (destination && destination <= 8) {
          static const char speeds[] = "SLOWER\0SLOW\0NORMAL\0FAST";
          lsFormat(optionText, sizeof(optionText), "%s %s", dsReadoutTextAt(speeds, (destination - 1) / 2),
                   destination & 1 ? "-ACCEL" : "+ACCEL");
          ready = optionText;
        }
      }
      else if (selected == DS_FILE_NOTIFICATION_SELECTION) {
        strcpy(readout.label, "NOTIFICATIONS");
        static const char choices[] = "OFF\0MOMENTARY\0BRIEF\0EXTENDED";
        if (destination && destination <= 4) ready = dsReadoutTextAt(choices, destination - 1);
      }
      else if (preference) {
        strcpy(readout.label, selected == DS_FILE_SYNC_SELECTION ? "SYNC VIEWS" : "PREVIEW NOTES");
        ready = destination == 2 ? "ON" : "OFF";
      }
      else if (action == DS_FILE_NEW) strcpy(readout.label, "NEW SONG");
      else {
        const char* verb = action == DS_FILE_SAVE ? "SAVE" : action == DS_FILE_LOAD ? "LOAD" : "DELETE";
        if (mode.stockRecords && destination == DS_STOCK_TEMPLATE_SLOT)
          lsFormat(readout.label, sizeof(readout.label), "%s TEMPLATE", verb);
        else lsFormat(readout.label, sizeof(readout.label), "%s SONG %d", verb, destination + 1);
      }
      boolean available = dsFileActionsAvailable(mode, action);
      DsFileProgress progress = dsFileActionsProgress(mode);
      boolean match = dsFileActionsMatch(mode, action, destination);
      boolean otherBusy = !match && (progress == DS_FILE_PENDING || progress == DS_FILE_WORKING);
      if (!match && progress != DS_FILE_RECOVERY) progress = DS_FILE_READY;
      const char* text = progress == DS_FILE_RECOVERY ? "RECOVERY" : !available ? "UNAVAILABLE" :
        otherBusy ? "BUSY" : panel.fileConfirm ? "CONFIRM" :
        panel.fileResult == DS_PANEL_BUSY ? "BUSY" : panel.fileResult == DS_PANEL_ERROR ? "FAILED" :
        panel.fileResult == DS_PANEL_STOP_REQUIRED ? "STOP REQUIRED" :
        progress == DS_FILE_PENDING ? (dsSurfacePlayback == DS_SURFACE_STOPPED ? "PENDING" : "WAIT FOR STOP") :
        progress == DS_FILE_WORKING ? "WORKING" : progress == DS_FILE_DONE ? "DONE" :
        progress == DS_FILE_EMPTY ? "EMPTY" : progress == DS_FILE_INVALID ? "INVALID FILE" :
        progress == DS_FILE_UNSUPPORTED ? "UNSUPPORTED FILE" :
        progress == DS_FILE_CANCELLED ? "CANCELLED" : progress == DS_FILE_FAILED ? "FAILED" :
        ready;
      strcpy(readout.value, text);
      readout.supported = available || progress == DS_FILE_RECOVERY;
      readout.integer = preference ? destination : destination + 1;
      readout.compact = readout.option = true;
      return true;
    }
    const byte action = selected;
    lsFormat(readout.label, sizeof(readout.label), "%s MASKS", action == 2 ? "DISCARD" : action == 1 ? "LOAD" : "SAVE");
    if (mode.stockRecords) {
      DsFileProgress progress = action == 0 ? dsStockFileSurfaceMaskSaveProgress(mode) : DS_FILE_READY;
      const char* value = progress == DS_FILE_WORKING ? "SAVING" :
        panel.fileConfirm ? (action == 2 ? "CONFIRM DISCARD" : "CONFIRM LOAD") :
        panel.fileResult == DS_PANEL_STOP_REQUIRED ? "STOP REQUIRED" :
        panel.fileResult == DS_PANEL_PARTIAL ? "UNSAVED MASKS" :
        panel.fileResult == DS_PANEL_BUSY ? "BUSY" :
        panel.fileResult == DS_PANEL_ERROR || progress == DS_FILE_FAILED ? "FAILED" :
        progress == DS_FILE_CANCELLED ? "CANCELLED" : panel.fileResult == DS_PANEL_UNSUPPORTED ? "EMPTY" :
        panel.fileResult == DS_PANEL_APPLIED || progress == DS_FILE_DONE ? "DONE" : "READY";
      strcpy(readout.value, value);
      readout.integer = action + 1;
      readout.supported = readout.compact = readout.option = true;
      return true;
    }
#if defined(LINN_DESKTOP) || defined(DS_INTEGRATION_RUNNER_ENABLED)
    const char* text = action != 2 && (!mode.maskStore || !mode.maskTransfer) ? "UNAVAILABLE" :
      panel.fileConfirm ? "CONFIRM LOAD" : "READY";
    if (mode.maskTransfer) {
      DsMaskTransferStatus status = mode.maskTransfer->status;
      boolean match = action < 2 && mode.maskTransfer->loading == (action == 1);
      boolean busy = status >= DS_MASK_TRANSFER_READING && status <= DS_MASK_TRANSFER_CANCELLING;
      if (busy) text = !match ? "BUSY" : mode.maskTransfer->loading ? "LOADING" : "SAVING";
      else if (match && status == DS_MASK_TRANSFER_DONE) text = "DONE";
      else if (match && status == DS_MASK_TRANSFER_CANCELLED) text = "CANCELLED";
      else if (match && status == DS_MASK_TRANSFER_FAILED) text = "FAILED";
    }
    if (panel.fileConfirm && !dsModeMaskTransferBusy(mode)) text = action == 2 ? "CONFIRM DISCARD" : "CONFIRM LOAD";
    else if (panel.fileResult == DS_PANEL_ERROR) text = "FAILED";
    else if (panel.fileResult == DS_PANEL_BUSY) text = "BUSY";
    else if (panel.fileResult == DS_PANEL_PARTIAL) text = "UNSAVED MASKS";
    else if (action == 2 && panel.fileResult == DS_PANEL_APPLIED) text = "DONE";
    lsFormat(readout.value, sizeof(readout.value), "%s", text);
    readout.supported = action == 2 || (mode.maskStore && mode.maskTransfer);
    readout.integer = action + 1;
    readout.compact = readout.option = readout.supported;
    return true;
#else
    return false;
#endif
  }
  uint16_t target = 0;
  if (!dsPanelCurrentTarget(panel, target)) {
    if (panel.page != DS_PAGE_EVENTS && panel.page != DS_PAGE_FILE) return false;
    const bool events = panel.page == DS_PAGE_EVENTS;
    readout.supported = events && active && active->stockRecords;
    strcpy(readout.label, events ? "EVENTS" : "FILE");
    strcpy(readout.value, readout.supported ? "HOLD SEGMENT + K3" : "UNAVAILABLE");
    return true;
  }
  byte lfoIndex, lfoField;
  if (staged && (*staged != *staged || *staged < -100000 || *staged > 4000000)) return false;
  if (dsPanelBusTarget(target, lfoIndex, lfoField)) {
    static const char names[] =
      "CC ENABLE\0" "CC CHANNEL\0" "CC NUMBER\0" "CC MIN\0" "CC MAX\0" "SLEW\0" "TUNING\0" "ATTACK\0"
      "DECAY\0" "SUSTAIN\0" "RELEASE\0" "LEGATO\0" "ATTACK SHAPE\0" "DECAY SHAPE\0" "RELEASE SHAPE";
    static const char shapes[] =
      "LINEAR\0" "SINE\0" "LOG\0" "EXP\0" "NOW";
    lsFormat(readout.label, sizeof(readout.label), "BUS %u %s", lfoIndex + 1, dsReadoutTextAt(names, lfoField));
    if (!engine.virtualCv || engine.virtualCv->owner != &engine) {
      strcpy(readout.value, "UNAVAILABLE");
      return true;
    }
    int32_t number;
    if (staged ? !dsPanelBusNumber(lfoField, *staged, number) :
        !dsPanelBusValue(engine, target, number)) return false;
    int32_t value = number;
    if (lfoField == 0 || lfoField == 11) {
      strcpy(readout.value, number ? "ON" : "OFF");
      readout.option = true;
      value = 0;
    }
    else if (lfoField >= 12) {
      if (number < 0 || number > DS_CV_NOW) return false;
      strcpy(readout.value, dsReadoutTextAt(shapes, number));
      readout.option = true;
      value = 0;
    }
    else if (lfoField == 3 || lfoField == 4) {
      int32_t magnitude = value < 0 ? -value : value;
      lsFormat(readout.value, sizeof(readout.value), "%s%ld.%ld V", value < 0 ? "-" : "",
               (long)(magnitude / 10), (long)(magnitude % 10));
    }
    else if (lfoField == 6) {
      dsPanelFormatRate(readout, number);
      value = 0;
    }
    else if (lfoField == 5 || lfoField == 7 || lfoField == 8 || lfoField == 10) {
      uint32_t tenths = lfoField != 5 ? number :
        staged ? (uint32_t)number * 10 : engine.virtualCv->portamentoMicros[lfoIndex] / 100;
      value = tenths / 10;
      lsFormat(readout.value, sizeof(readout.value), "%lu.%lu MS", (unsigned long)value, (unsigned long)(tenths % 10));
    }
    else {
      lsFormat(readout.value, sizeof(readout.value), lfoField == 9 ? "%ld%%" : "%ld", (long)value);
    }
    readout.integer = value;
    readout.compact = (lfoField == 1 || lfoField == 2 || lfoField == 9) && value >= -99 && value <= 99;
    readout.percent = lfoField == 9;
    readout.supported = true;
    return true;
  }
  if (dsPanelCvTarget(target, lfoField)) {
    int32_t value;
    if (staged) {
      double clamped;
      if (!dsPanelCvPreviewDelta(target, *staged, 0, clamped) || clamped != *staged) return false;
      value = clamped;
    }
    else if (!dsPanelCvValue(engine, target, value)) return false;
    static const char names[] =
      "HARM SOURCE\0" "HARM ENABLE\0" "HARM CENTER\0" "HARM RANGE";
    lsFormat(readout.label, sizeof(readout.label), "%s", dsReadoutTextAt(names, lfoField));
    if (lfoField == 0) {
      if (value < 0 || value > 4) return false;
      if (!value) strcpy(readout.value, "OFF");
      else lsFormat(readout.value, sizeof(readout.value), "LFO %u", (unsigned)value);
    }
    else if (lfoField == 1) strcpy(readout.value, value ? "ON" : "OFF");
    else {
      readout.integer = value;
      readout.compact = value >= -99 && value <= 99;
      lsFormat(readout.value, sizeof(readout.value), "%ld SEMI", (long)value);
    }
    readout.supported = true;
    readout.option = lfoField < 2;
    return true;
  }
  if (dsPanelLfoTarget(target, lfoIndex, lfoField)) {
    static const char names[] =
      "WAVE\0" "RATE\0" "SYNC\0" "PHASE\0" "RESET\0" "DESTINATION\0" "DEPTH\0" "AMOUNT\0" "OFFSET\0"
      "CC CHANNEL\0" "CC NUMBER\0" "CC BASE";
    static const char waves[] =
      "SINE\0" "TRIANGLE\0" "RISE\0" "FALL\0" "SQUARE\0" "RANDOM STEP\0" "RANDOM GLIDE";
    static const char resets[] =
      "FREE\0" "START\0" "MEASURE";
    static const char destinations[] =
      "OFF\0" "SEQ 1 DYNAMICS\0" "SEQ 2 DYNAMICS\0" "SEQ 3 DYNAMICS\0" "CHORD DYNAMICS\0" "MIDI CC\0"
      "MIDI HARM DYNAMICS\0" "CV HARM DYNAMICS";
    const DsLfo& lfo = engine.lfos[lfoIndex];
    if (lfo.wave > DS_LFO_RANDOM_GLIDE || lfo.resetPolicy > DS_LFO_RESET_MEASURE) return false;
    lsFormat(readout.label, sizeof(readout.label), "LFO %u %s", lfoIndex + 1, dsReadoutTextAt(names, lfoField));
    int32_t value;
    if (staged ? !dsPanelLfoNumber(lfoField, *staged, value) :
        !dsPanelLfoValue(engine, target, value)) return false;
    if (lfoField == 0) strcpy(readout.value, dsReadoutTextAt(waves, value));
    else if (lfoField == 1) {
      dsPanelFormatRate(readout, value);
    }
    else if (lfoField == 2 && !value) strcpy(readout.value, "FREE");
    else if (lfoField == 2) {
      uint16_t pulses = value;
      byte division = dsDivisionIndex(pulses);
      if (division) dsPanelDivisionText(division, readout.value, sizeof(readout.value));
      else lsFormat(readout.value, sizeof(readout.value), "%u PULSES", (unsigned)pulses);
    }
    else if (lfoField == 4) strcpy(readout.value, dsReadoutTextAt(resets, value));
    else if (lfoField == 5) {
      if (value > DS_MOD_CV_HARM_DYNAMICS) return false;
      strcpy(readout.value, dsReadoutTextAt(destinations, value));
    }
    else {
      readout.integer = value;
      readout.compact = value >= -99 && value <= 99;
      lsFormat(readout.value, sizeof(readout.value), "%ld", (long)value);
    }
    readout.supported = true;
    readout.option = lfoField == 0 || lfoField == 4 || lfoField == 5;
    return true;
  }
  if (!dsPanelTargetLabel(target, readout.label, sizeof(readout.label))) return false;
  byte triggerTrack = 0; DsSeqSignal triggerSignal = DS_SEQ_TRIGGER_START;
  if (dsEngineTriggerTarget(target, triggerTrack, triggerSignal)) {
    readout.supported = dsSurfaceActive() && dsSurfaceMode->panel == &panel && dsSurfaceMode->engine == &engine;
    lsFormat(readout.value, sizeof(readout.value), "%s", readout.supported ? "+/- TRIGGER" : "UNAVAILABLE");
    return true;
  }
  if (target >= DS_TARGET_CHORD_GENERATE && target <= DS_TARGET_GENERATE) {
    readout.supported = dsSurfaceActive() && dsSurfaceMode->panel == &panel && dsSurfaceMode->engine == &engine &&
      engine.generator && engine.generator->bound && engine.generator->adapter;
    const char* gesture = target == DS_TARGET_CHORD_GENERATE ? "HOLD CHORD + K3" :
      target == DS_TARGET_SEQ_GENERATE ? "HOLD SEQUENCE + K3" : "HOLD CHORD + SEQUENCE + K3";
    lsFormat(readout.value, sizeof(readout.value), "%s", readout.supported ? gesture : "UNAVAILABLE");
    return true;
  }
  if (dsSurfaceShuffleTarget(target)) {
    readout.supported = engine.generator && engine.generator->bound && engine.generator->adapter;
    lsFormat(readout.value, sizeof(readout.value), "%s", readout.supported ? "+/- SHUFFLE" : "UNAVAILABLE");
    return true;
  }
  if ((target == DS_TARGET_TEMPO || target == DS_TARGET_NEXT_ARRANGER) && panel.decimalPlaces)
    lsFormat(readout.label, sizeof(readout.label), "%s STEP %s", target == DS_TARGET_TEMPO ? "TEMPO" : "NEXT POSITION",
             dsPanelDecimalStepText(panel.decimalPlaces));
  double current = 0;
  if (dsEngineParamGet(&engine, target, false, current) != DS_PARAM_READY) {
    strcpy(readout.value, "UNAVAILABLE");
    return true;
  }
  if (staged) current = *staged;
  if (current < -32768 || current > 32767) return false;
  if (current != (int)current) {
    readout.supported = true;
    readout.compact = false;
    return dsPanelFormatNumber(current, readout.value, sizeof(readout.value));
  }
  int value = (int)current;
  if (target == DS_TARGET_MIDI_PORT) {
    readout.supported = true;
    readout.compact = false;
    strcpy(readout.value, "DIN OR USB");
    return true;
  }
  readout.integer = value;
  readout.supported = true;
  byte maximum = 0;
  byte* number = NULL;
  bool* muted = NULL;
  readout.option = dsEngineOptionTarget(engine, target, maximum, number, muted);
  readout.compact = value >= -99 && value <= 99;
  if (readout.option) {
    byte* voice = NULL;
    if (dsEngineVoiceTarget(engine, target, voice)) {
      byte rawVoice = 0;
      if (!dsVirtualCvOptionToVoice(engine.crowOutputMode, value, rawVoice)) return false;
      return dsPanelOptionText(target, rawVoice, readout.value, sizeof(readout.value));
    }
    return dsPanelOptionText(target, value, readout.value, sizeof(readout.value));
  }
  if (target == DS_TARGET_CHORD_STRUM_LENGTH && value >= 1 && value <= 15) {
    static const char lengths[] =
      "1/96\0" "1/64\0" "1/48\0" "1/32\0" "1/24\0" "1/16\0" "1/12\0" "1/8\0" "1/6\0" "1/4\0" "1/3\0"
      "1/2\0" "2/3\0" "3/4\0" "1";
    int written = lsFormat(readout.value, sizeof(readout.value), "%s", dsReadoutTextAt(lengths, value - 1));
    return written >= 0 && (size_t)written < sizeof(readout.value);
  }
  boolean duration = false;
  if (dsPanelIsDivision(target, duration)) {
    // A division's index is not its musical value; show the Info cue instead.
    readout.compact = false;
    static const char crowFast[] =
      "1/192 (48)\0" "1/64T (24)\0" "1/64 (16)\0" "1/32T (12)\0" "1/32 (8)\0" "1/16T (6)\0" "1/16 (4)\0"
      "1/8T (3)\0" "1/8 (2)\0" "1/4T\0" "1/4 (1)";
    const char* text = NULL;
    if (target == DS_TARGET_CROW_CLOCK_DIVISION && value >= 1 && value <= 11) text = dsReadoutTextAt(crowFast, value - 1);
    else if (value == 0)
      text = target == DS_TARGET_DEDUPE ? "OFF" : target == DS_TARGET_CV_DIVISION ? "MANUAL" : duration ? "STEP" : NULL;
    if (text) return lsFormat(readout.value, sizeof(readout.value), "%s", text) < (int)sizeof(readout.value);
    if (target == DS_TARGET_CROW_CLOCK_DIVISION) --value;
    return value >= 1 && value <= 57 && dsPanelDivisionText(value, readout.value, sizeof(readout.value));
  }
  readout.percent = dsPanelIsPercent(target);
  return lsFormat(readout.value, sizeof(readout.value), readout.percent ? "%d%%" : "%d", value) < (int)sizeof(readout.value);
}

// A session is read only while its owner keeps the engine and pending store alive.
boolean dsPanelDescribeDeferred(const DsPanelState& panel, DsEngine& engine, const DsPanelDeferredSession& session, DsPanelReadout& readout) {
  if (session.engine != &engine || (session.state != DS_DEFER_SESSION_EDITING &&
      session.state != DS_DEFER_SESSION_COMMITTING)) return false;
  double staged;
  boolean hasStaged = panel.page < DS_PAGE_COUNT &&
    dsPanelDeferredHas(session.pending, panel.page, panel.selection[panel.page]);
  if (hasStaged && !dsPanelDeferredGet(session.pending, panel.page, panel.selection[panel.page], staged)) return false;
  return dsPanelDescribeValue(panel, engine, readout, hasStaged ? &staged : NULL);
}

static boolean dsPanelMessage(DsPanelReadout& readout, const char* label, const char* value) {
  memset(&readout, 0, sizeof(readout));
  strcpy(readout.label, label);
  strcpy(readout.value, value);
  readout.supported = true;
  return true;
}

static bool dsPanelNoticeVisible(const DsPanelState& panel, uint32_t now) {
  return panel.noticeKind && (panel.noticeCell || (int32_t)(panel.noticeExpiry - now) > 0);
}

static byte dsPanelDashboard(const DsPanelState& panel) {
  if (!panel.dashboardHeld || panel.dashboardHeld > 4 || panel.songExit || panel.page == DS_PAGE_FILE ||
      dsSurfacePlayback == DS_SURFACE_FAULT) return DS_DASH_OFF;
  if (dsSurfaceMode && dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.midiRestartRequired)
    return DS_DASH_OFF;
  return panel.dashboards[panel.dashboardHeld - 1];
}

static uint32_t dsPanelMetroRemaining(const DsEngine& engine) {
  const DsArranger& arranger = engine.arranger;
  const byte first = arranger.position ? arranger.position : 1;
  uint16_t steps = 0;
  for (byte segment = first; segment <= arranger.length; ++segment) {
    byte pattern = arranger.padded[segment - 1];
    if (pattern >= 1 && pattern <= 4) steps += engine.chord.lengths[pattern - 1];
  }
  const DsSprocket& part = engine.runtime.lattice.parts[DS_LATTICE_CHORD];
  if (arranger.position && engine.chord.position && steps >= engine.chord.position)
    steps -= engine.chord.position - 1;
  uint32_t ticks = (uint32_t)steps * part.division;
  if (arranger.position && part.phase > 0) {
    uint32_t progress = part.phase;
    ticks = progress < ticks ? ticks - progress : 0;
  }
  const DsMidiClockInput* ext = engine.asyncEngine ? engine.asyncEngine->runtime.midiClock : NULL;
  uint32_t beatMicros = ext && ext->intervalMicros ? ext->intervalMicros * 24u : engine.runtime.clock.beatMicros;
  return ((uint64_t)ticks * beatMicros + 47999999u) / 48000000u;
}

static uint16_t dsPanelDashboardKeys(const DsEngine& engine) {
  int16_t notes[64];
  byte count;
  const DsEngineChord& chord = engine.chord;
  if (!dsTransformChord(engine.harmony, chord.range, chord.maxNotes, chord.inversion, notes, 64, count)) return 0;
  uint16_t pitches = 0;
  for (byte i = 0; i < count; ++i) {
    int pitch = (notes[i] + engine.harmony.tonic) % 12;
    pitches |= 1u << (pitch < 0 ? pitch + 12 : pitch);
  }
  return pitches;
}

static bool dsPanelDescribeDashboard(const DsPanelState& panel, DsEngine& engine, DsPanelReadout& readout) {
  byte view = dsPanelDashboard(panel);
  if (view <= DS_DASH_OFF || view > DS_DASH_METRO_ELAPSED) return false;
  dsPanelMessage(readout, dsReadoutTextAt(DS_DASHBOARD_NAMES, view - 1), "");
  const DsEngineChord& chord = engine.chord;
  if (view == DS_DASH_ARRANGER) {
    const DsArranger& arranger = engine.arranger;
    lsFormat(readout.value, sizeof(readout.value), "%u/%u Q%u", (unsigned)arranger.position,
      (unsigned)arranger.length, (unsigned)arranger.queued);
    readout.integer = arranger.position;
  }
  else if (view == DS_DASH_CHORD_NAME) {
    byte tag = 0;
    uint32_t intervals;
    if (chord.hasCurrentChord && dsSurfaceMode->stockRecords)
      dsStockSongReadChord(*dsSurfaceMode->stockRecords, engine.harmony.scale, chord.lastPattern,
        engine.harmony.degree, chord.lastStep, tag, intervals);
    if (!dsCustomChordLabel(engine.harmony.scale, engine.harmony.tonic, engine.harmony.degree, tag,
                            readout.value, sizeof(readout.value))) return false;
    for (char* p = readout.value; *p; ++p) if (*p >= 'a' && *p <= 'z') *p -= 'a' - 'A';
    return true;
  }
  else if (view == DS_DASH_KEYBOARD) {
    strcpy(readout.value, "HOLD INFO");
    return true;
  }
  else if (view == DS_DASH_CHORD_PROGRESS) {
    char pattern[] = {(char)('A' + chord.activePattern), 0};
    lsFormat(readout.value, sizeof(readout.value), "%s %u/%u", pattern, (unsigned)chord.position,
      (unsigned)chord.lengths[chord.activePattern]);
    readout.integer = chord.position;
  }
  else {
    if (view == DS_DASH_METRO_REMAINING && !engine.arrangerEnabled) {
      strcpy(readout.value, "OFF");
      return true;
    }
    uint32_t seconds = view == DS_DASH_METRO_ELAPSED ? panel.metroElapsed / 1000 : dsPanelMetroRemaining(engine);
    lsFormat(readout.value, sizeof(readout.value), "%02lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
    if (seconds > 99) return true;
    readout.integer = seconds;
  }
  readout.compact = true;
  return true;
}

boolean dsPanelDescribe(const DsPanelState& panel, DsEngine& engine, DsPanelReadout& readout) {
  if (panel.infoHeld && dsSurfaceActive() && dsSurfaceMode->panel == &panel &&
      dsSurfaceMode->engine == &engine && dsSurfaceMode->grid->timelineHeld &&
      dsSurfaceMode->rotationFeedback == DS_PANEL_EVENT_POOL_FULL)
    return dsPanelMessage(readout, "EVENT POOL", "FULL");
  if (panel.infoHeld && dsSurfaceActive() && dsSurfaceMode->panel == &panel &&
      dsSurfaceMode->engine == &engine && dsSurfaceMode->grid->view == DS_GRID_CHORD &&
      dsSurfaceMode->rotationFeedback == DS_PANEL_CHORD_POOL_FULL)
    return dsPanelMessage(readout, "CHORD POOL", "FULL");
  if (panel.infoHeld && dsSurfaceActive() && dsSurfaceMode->panel == &panel &&
      dsSurfaceMode->engine == &engine && dsIntegrationRunnerFaulted(*dsSurfaceMode))
    return dsPanelMessage(readout, "PLAYBACK FAULT", dsSurfaceMode->rotationFeedback == DS_PANEL_BUSY ?
      "RECOVERY BUSY" : dsSurfaceMode->faultExitConfirm ? "K3 CONFIRM K2 CANCEL" : "K3 DISCARD UNSAVED K2 CANCEL");
  if (panel.infoHeld && dsSurfaceActive() && dsSurfaceMode->panel == &panel && dsSurfaceMode->engine == &engine &&
      dsSurfaceMode->midiInputSelected && (dsSurfaceMode->midiInputClock.status == DS_MIDI_CLOCK_INPUT_LOST ||
      (dsSurfaceMode->asyncEngine && dsSurfaceMode->asyncEngine->runtime.midiRestartRequired)))
    return dsPanelMessage(readout, "MIDI CLOCK", "SYNC LOST");
  if (dsSurfaceActive() && dsSurfaceMode->panel == &panel && dsSurfaceMode->engine == &engine &&
      dsSurfaceMode->deferredPanel && (dsSurfaceMode->deferredPanel->state == DS_DEFER_SESSION_EDITING ||
      dsSurfaceMode->deferredPanel->state == DS_DEFER_SESSION_COMMITTING)) {
    if (dsPanelDescribeDeferred(panel, engine, *dsSurfaceMode->deferredPanel, readout)) return true;
    dsPanelMessage(readout, "STORAGE", "ERR");
    readout.supported = false;
    return true;
  }
  if (dsSurfaceActive() && dsSurfaceMode->panel == &panel && dsPanelDescribeDashboard(panel, engine, readout)) return true;
  if (panel.infoHeld && !panel.songExit && panel.page != DS_PAGE_FILE && dsPanelNoticeVisible(panel, millis())) {
    if (panel.noticeKind == DS_NOTICE_COPY) return dsPanelMessage(readout, "COPIED", "OK");
    const bool sync = panel.noticeKind == DS_NOTICE_SYNC;
    const bool arranger = panel.noticeKind == DS_NOTICE_ARRANGER;
    return dsPanelMessage(readout, sync ? "SYNC VIEWS" : arranger ? "ARRANGER" : "LOOP",
                          (sync ? panel.syncViews : arranger ? engine.arrangerEnabled : engine.arranger.loop) ? "ON" : "OFF");
  }
  return dsPanelDescribeValue(panel, engine, readout, NULL);
}

// Pixel clipped to a caller-supplied rectangular viewport, independently of
// the firmware-wide font clipping, so overlays never touch the control column.
void dsPanelDrawClipped(const char* text, boolean tiny, int32_t origin, byte rowBottom,
                        byte left, byte right, byte color) {
  Font& font = tiny ? tinyFont : smallFont;
  int32_t cursor = origin;
  for (const char* p = text; *p; ++p) {
    const char* index = strchr(font.chars, *p);
    if (!index) continue;
    const Character* ch = &font.data[index - font.chars];
    for (byte r = 0; r < font.height; ++r) for (byte c = 0; c < ch->width; ++c) {
      int32_t column = cursor + c;
      byte row = rowBottom + font.height - 1 - r;
      if (column >= left && column <= right && row < 8 && (ch->rows[r] & (1u << c)) != 0)
        setLed(column, row, color, cellOn, LED_LAYER_MAIN);
    }
    cursor += ch->width + 1;
  }
}

boolean dsPanelPaintReadout(const DsPanelState& panel, DsEngine& engine, uint16_t model) {
  if (model != 200 || NUMCOLS != MAXCOLS) return false;
  DsPanelReadout readout;
  if (!dsPanelDescribe(panel, engine, readout)) return false;
  for (byte row = 4; row < 8; ++row) for (byte column = 17; column <= 25; ++column)
    setLed(column, row, COLOR_OFF, cellOff, LED_LAYER_MAIN);
  if (!readout.supported) {
    for (byte row = 5; row <= 6; ++row) for (byte column = 20; column <= 22; ++column)
      setLed(column, row, COLOR_RED, cellOn, LED_LAYER_MAIN);
    return true;
  }
  if (!readout.compact) {
    for (byte column = 21; column <= 23; ++column) setLed(column, 5, COLOR_YELLOW, cellSlowPulse, LED_LAYER_MAIN);
    return true;
  }
  if (readout.integer < 0) {
    setLed(17, 5, COLOR_WHITE, cellOn, LED_LAYER_MAIN);
    setLed(18, 5, COLOR_WHITE, cellOn, LED_LAYER_MAIN);
  }
  else if (readout.option) setLed(17, 5, COLOR_YELLOW, cellOn, LED_LAYER_MAIN);
  else if (readout.percent) setLed(17, 5, COLOR_CYAN, cellOn, LED_LAYER_MAIN);
  char digits[4];
  int magnitude = readout.integer < 0 ? -readout.integer : readout.integer;
  lsFormat(digits, sizeof(digits), "%d", magnitude);
  dsPanelDrawClipped(digits, true, 19, 4, 19, 25, COLOR_WHITE);
  return true;
}

uint16_t dsPanelTextWidth(const char* text) {
  return text ? font_width_string(text, &smallFont) : 0;
}

boolean dsPanelPaintInfo(const DsPanelState& panel, DsEngine& engine, uint16_t model,
                         boolean showValue, uint16_t scroll) {
  if (model != 200 || NUMCOLS != MAXCOLS || (!panel.infoHeld && !panel.songExit)) return false;
  DsPanelReadout readout;
  if (!dsPanelDescribe(panel, engine, readout)) return false;
  for (byte row = 0; row < 8; ++row) for (byte column = 1; column <= 16; ++column)
    setLed(column, row, COLOR_OFF, cellOff, LED_LAYER_MAIN);
  dsPanelDrawClipped(showValue ? readout.value : readout.label, false, 1 - (int32_t)scroll, 0, 1, 16,
                     readout.supported ? COLOR_WHITE : COLOR_YELLOW);
  return true;
}

DsGridResult dsPanelGridTouch(const DsPanelState& panel, DsGridState& grid, DsEngine& engine,
                              uint16_t model, byte column, byte row, boolean down) {
  byte x = 0, y = 0;
  if (!dsGridCoordinates(model, column, row, x, y)) return DS_GRID_INVALID;
  if (panel.infoHeld && down) return DS_GRID_IGNORED;
  return dsGridTouch(grid, engine, model, column, row, down);
}

boolean dsPanelPaintGrid(const DsPanelState& panel, const DsGridState& grid, DsEngine& engine,
                         uint16_t model, boolean showValue, uint16_t scroll) {
  return panel.infoHeld ? dsPanelPaintInfo(panel, engine, model, showValue, scroll) : dsGridPaint(grid, engine, model);
}

// Hold each end for 700 ms; scroll at one column per 160 ms. Unsigned
// subtraction keeps the animation stable across the millisecond wrap.
boolean dsPanelInfoFrame(const DsPanelState& panel, DsEngine& engine, uint32_t now,
                         boolean& showValue, uint16_t& scroll) {
  if (!panel.infoHeld && !panel.songExit) return false;
  DsPanelReadout readout;
  if (!dsPanelDescribe(panel, engine, readout)) return false;
  uint16_t labelWidth = dsPanelTextWidth(readout.label);
  uint16_t valueWidth = dsPanelTextWidth(readout.value);
  uint16_t labelScroll = labelWidth > 16 ? labelWidth - 16 : 0;
  uint16_t valueScroll = valueWidth > 16 ? valueWidth - 16 : 0;
  uint32_t labelDuration = 1400u + (uint32_t)labelScroll * 160u;
  uint32_t valueDuration = 1400u + (uint32_t)valueScroll * 160u;
  uint32_t elapsed = (uint32_t)(now - panel.infoStartMillis) % (labelDuration + valueDuration);
  showValue = elapsed >= labelDuration;
  if (showValue) elapsed -= labelDuration;
  uint16_t maximum = showValue ? valueScroll : labelScroll;
  uint32_t movement = elapsed > 700 ? (elapsed - 700) / 160 : 0;
  scroll = movement < maximum ? movement : maximum;
  return true;
}

boolean dsPanelPaintGridTimed(const DsPanelState& panel, const DsGridState& grid,
                              DsEngine& engine, uint16_t model, uint32_t now) {
  if (!panel.infoHeld && !panel.songExit) return dsGridPaint(grid, engine, model);
  byte dashboard = dsPanelDashboard(panel);
  if (dashboard == DS_DASH_ARRANGER) return dsGridPaintView(grid, engine, model, DS_GRID_ARRANGER);
  if (dashboard == DS_DASH_KEYBOARD) {
    uint16_t pitches = dsPanelDashboardKeys(engine);
    for (byte row = 0; row < 8; ++row) for (byte column = 1; column <= 16; ++column) {
      byte color = row == 3 && column <= 12 ? ((pitches & (1u << (column - 1))) ? COLOR_CYAN : COLOR_BLUE) : COLOR_OFF;
      setLed(column, row, color, cellOn, LED_LAYER_MAIN);
    }
    return true;
  }
  boolean showValue = false;
  uint16_t scroll = 0;
  return dsPanelInfoFrame(panel, engine, now, showValue, scroll) &&
    dsPanelPaintInfo(panel, engine, model, showValue, scroll);
}
