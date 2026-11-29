/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

void dsSequencerCleanupInit(DsSequencerCleanup& cleanup) {
  cleanup.phase = DS_SEQ_CLEANUP_IDLE;
  cleanup.cursor = 0;
  cleanup.enabledMask = 0;
  cleanup.runningMask = 0;
}

// The caller reserves the ordinary workspace and excludes in-flight sequencer
// advancement first. This freezes scheduling without calling turnOff(), which
// discards ownership even if a note-off cannot enter the output queue.
boolean dsSequencerCleanupBegin(DsSequencerCleanup& cleanup) {
  if (cleanup.phase != DS_SEQ_CLEANUP_IDLE || dsWorkspaceOwner != DS_WORKSPACE_RESERVED ||
      dsOrdinarySequencerServicing || seqState[LEFT].isBeingTurnedOff || seqState[RIGHT].isBeingTurnedOff ||
      Device.serialMode) return false;
  bool pending = false;
  for (byte split = 0; split < NUMSPLITS; ++split) {
    if (Split[split].sequencer) cleanup.enabledMask |= 1u << split;
    if (Split[split].sequencer && seqState[split].running) cleanup.runningMask |= 1u << split;
    seqState[split].running = false;
    Split[split].sequencer = false;
    if (seqState[split].previewEvent.note >= 0) pending = true;
    for (byte step = 0; step < MAX_SEQUENCER_STEPS; ++step)
      for (byte event = 0; event < MAX_SEQUENCER_STEP_EVENTS; ++event)
        if (seqState[split].steps[step].events[event].note >= 0) pending = true;
  }
  cleanup.cursor = 0;
  cleanup.phase = pending ? DS_SEQ_CLEANUP_RUNNING : DS_SEQ_CLEANUP_DONE;
  return true;
}

// A budget unit scans one event or admits its tracked note-off. No event's
// channel allocation or state is released until any required note-off is queued.
boolean dsSequencerCleanupService(DsSequencerCleanup& cleanup, uint16_t budget) {
  const uint16_t perSplit = 1 + MAX_SEQUENCER_STEPS * MAX_SEQUENCER_STEP_EVENTS;
  const uint16_t total = NUMSPLITS * perSplit;
  if (cleanup.phase != DS_SEQ_CLEANUP_RUNNING || !budget || budget > 4096 || Device.serialMode ||
      dsWorkspaceOwner != DS_WORKSPACE_RESERVED || dsOrdinarySequencerServicing) return false;
  for (uint16_t work = 0; work < budget && cleanup.cursor < total; ++work) {
    byte split = cleanup.cursor / perSplit;
    uint16_t index = cleanup.cursor % perSplit;
    StepEventState& state = index == 0 ? seqState[split].previewEvent :
      seqState[split].steps[(index - 1) / MAX_SEQUENCER_STEP_EVENTS].events[(index - 1) % MAX_SEQUENCER_STEP_EVENTS];
    if (state.note >= 0) {
      byte channel = state.channel;
      byte eventSplit = state.split;
      byte note = state.note;
      if (channel < 1 || channel > 16 || eventSplit >= NUMSPLITS) return false;
      byte& count = lastValueMidiNotesOn[eventSplit][note][channel - 1];
      if (count) {
        if (!dsMidiQueueNote(false, note, 64, channel)) return false;
        --count;
      }
      releaseChannel(eventSplit, channel);
      if (Split[eventSplit].sequencerView == sequencerNotes) state.unhighlightCell();
      state.note = -1;
      state.reset();
    }
    ++cleanup.cursor;
  }
  if (cleanup.cursor == total) cleanup.phase = DS_SEQ_CLEANUP_DONE;
  return true;
}

// Restore saved mode and running flags only after ordinary ownership returns.
// The caller keeps the MIDI route unchanged until queued note-offs are delivered.
boolean dsSequencerCleanupRestore(DsSequencerCleanup& cleanup) {
  if (cleanup.phase == DS_SEQ_CLEANUP_IDLE) return true;
  if (cleanup.phase != DS_SEQ_CLEANUP_DONE || !dsOrdinaryMappingsAvailable()) return false;
  for (byte split = 0; split < NUMSPLITS; ++split) {
    Split[split].sequencer = (cleanup.enabledMask & (1u << split)) != 0;
    seqState[split].running = (cleanup.runningMask & (1u << split)) != 0;
  }
  cleanup.phase = DS_SEQ_CLEANUP_IDLE;
  return true;
}
