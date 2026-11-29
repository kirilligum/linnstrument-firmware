/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsOrdinaryCleanupInit(DsOrdinaryCleanup& cleanup) {
  cleanup.phase = DS_ORDINARY_CLEANUP_IDLE;
  cleanup.cursor = 0;
}

// Stop ordinary producers and mapping consumers before starting. In the mode
// transition, the separate sequencer drain freezes that producer. Keep the MIDI
// route unchanged until the admitted note-offs have left the output path.
boolean dsOrdinaryCleanupBegin(DsOrdinaryCleanup& cleanup, boolean ordinaryStopped) {
  if (cleanup.phase == DS_ORDINARY_CLEANUP_RUNNING || !ordinaryStopped || Device.serialMode || !dsOrdinaryMappingsAvailable())
    return false;
  cleanup.cursor = 0;
  cleanup.phase = DS_ORDINARY_CLEANUP_RUNNING;
  return true;
}

// One budget unit scans an empty identity or admits one note-off.
boolean dsOrdinaryCleanupService(DsOrdinaryCleanup& cleanup, uint16_t budget) {
  if (cleanup.phase != DS_ORDINARY_CLEANUP_RUNNING || !budget || budget > 4096 || Device.serialMode || !dsOrdinaryCleanupHasAccess())
    return false;
  for (uint16_t work = 0; work < budget && cleanup.cursor < 4096; ++work) {
    byte split = cleanup.cursor / 2048;
    byte note = (cleanup.cursor % 2048) / 16;
    byte channel = cleanup.cursor % 16;
    byte& count = lastValueMidiNotesOn[split][note][channel];
    if (count) {
      if (!dsMidiQueueNote(false, note, 64, channel + 1)) return false;
      --count;
    }
    else {
      NoteTouchMapping& mapping = noteTouchMapping[split];
      if (cleanup.cursor % 2048 == 0) {
        mapping.split = split;
        mapping.noteCount = 0;
        memset(mapping.musicalTouchCount, 0, sizeof(mapping.musicalTouchCount));
        mapping.firstNote = mapping.firstChannel = -1;
        mapping.lastNote = mapping.lastChannel = -1;
        resetArpeggiatorState(split);
      }
      NoteEntry& entry = mapping.mapping[note][channel];
      entry.colRow = 0;
      entry.nextNote = -1;
      entry.previousNote = -1;
      entry.nextPreviousChannel = 0;
      ++cleanup.cursor;
    }
  }
  if (cleanup.cursor == 4096) {
    // Virtual strum touches retain channel ownership independently of the note
    // map. Their tracked note-offs have already been admitted above.
    for (byte row = 0; row < MAXROWS; ++row) {
      VirtualTouchInfo& touch = virtualTouchInfo[row];
      if (touch.hasNote() && (touch.split >= NUMSPLITS || touch.channel < 1 || touch.channel > 16)) return false;
    }
    for (byte row = 0; row < MAXROWS; ++row) {
      VirtualTouchInfo& touch = virtualTouchInfo[row];
      if (touch.hasNote()) releaseChannel(touch.split, touch.channel);
      touch.clearData();
    }
    cleanup.phase = DS_ORDINARY_CLEANUP_DONE;
  }
  return true;
}
