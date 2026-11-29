/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Experimental pedal CC delivery. Its owner must finish all admitted actions,
// including releases, before changing the MIDI route or releasing the task.
static boolean dsSwitchChannelSnapshot(byte split, byte* channels, byte& count) {
  if (split >= NUMSPLITS || !channels) return false;
  count = 0;
  switch (Split[split].midiMode) {
    case oneChannel:
      if (Split[split].midiChanMain < 1 || Split[split].midiChanMain > 16) return false;
      channels[count++] = Split[split].midiChanMain;
      break;
    case channelPerNote:
      if (Split[split].midiChanMainEnabled) {
        if (Split[split].midiChanMain < 1 || Split[split].midiChanMain > 16) return false;
        channels[count++] = Split[split].midiChanMain;
      }
      else {
        for (byte ch = 0; ch < 16; ++ch)
          if (Split[split].midiChanSet[ch]) channels[count++] = ch + 1;
      }
      break;
    case channelPerRow:
      if (Split[split].midiChanMainEnabled) {
        if (Split[split].midiChanMain < 1 || Split[split].midiChanMain > 16) return false;
        channels[count++] = Split[split].midiChanMain;
      }
      else {
        if (Split[split].midiChanPerRow < 1 || Split[split].midiChanPerRow > 16) return false;
        for (byte row = 0; row < NUMROWS; ++row) {
          byte ch = Split[split].midiChanPerRow + row;
          channels[count++] = ch > 16 ? ch - 16 : ch;
        }
      }
      break;
    default: return false;
  }
  return true;
}

boolean dsSwitchCcBegin(DsSwitchCcTask& task, byte split, byte control, byte value) {
  if (task.active || split >= NUMSPLITS || control > 127 || value > 127) return false;
  byte channels[16]; byte count = 0;
  if (!dsSwitchChannelSnapshot(split, channels, count)) return false;
  memcpy(task.channels, channels, count);
  task.count = count; task.cursor = 0; task.control = control; task.value = value; task.active = true;
  return true;
}

DsMidiResult dsSwitchCcService(DsSwitchCcTask& task, byte budget) {
  if (!task.active || task.count > 16 || task.cursor > task.count || !budget || budget > 16 ||
      task.control > 127 || task.value > 127) return DS_MIDI_INVALID;
  for (byte i = task.cursor; i < task.count; ++i)
    if (task.channels[i] < 1 || task.channels[i] > 16) return DS_MIDI_INVALID;
  while (task.cursor < task.count && budget) {
    if (Device.serialMode || !midiQueueHasRoom(4)) return DS_MIDI_BUSY;
    midiSendControlChange(task.control, task.value, task.channels[task.cursor], true);
    ++task.cursor; --budget;
  }
  if (task.cursor < task.count) return DS_MIDI_BUSY;
  task.active = false;
  return DS_MIDI_ACCEPTED;
}

// Program output uses the same ordered route, but retains its own continuation.
boolean dsSwitchProgramBegin(DsSwitchProgramTask& task, byte split, byte value) {
  if (task.active || value > 127) return false;
  byte channels[16]; byte count = 0;
  if (!dsSwitchChannelSnapshot(split, channels, count)) return false;
  memcpy(task.channels, channels, count);
  task.count = count; task.cursor = 0; task.value = value; task.active = true;
  return true;
}

DsMidiResult dsSwitchProgramService(DsSwitchProgramTask& task, byte budget) {
  if (!task.active || task.count > 16 || task.cursor > task.count || !budget || budget > 16 || task.value > 127)
    return DS_MIDI_INVALID;
  for (byte i = task.cursor; i < task.count; ++i)
    if (task.channels[i] < 1 || task.channels[i] > 16) return DS_MIDI_INVALID;
  while (task.cursor < task.count && budget) {
    if (Device.serialMode || !midiQueueHasRoom(4)) return DS_MIDI_BUSY;
    midiSendProgramChange(task.value, task.channels[task.cursor]);
    ++task.cursor; --budget;
  }
  if (task.cursor < task.count) return DS_MIDI_BUSY;
  task.active = false;
  return DS_MIDI_ACCEPTED;
}
