/*
Derived from Dreamsequence by Dan Stroud, revision
c279ac2f43a428b52c28e191958da1eb7c3b318e, dreamsequence.lua.
Licensed under GNU General Public License version 3. See
licenses/dreamsequence-GPL-3.0.txt.
*/

void dsSeqInitTrack(DsSeqTrack& track) {
  memset(&track, 0, sizeof(track));
  for (byte i = 0; i < 4; ++i) track.lengths[i] = 8;
  track.cursor.queuedPattern = 255;
  track.cursor.startMode = 1;
  track.cursor.resetMode = 4;
  track.cursor.changeMode = 1;
  track.noteMap = 1;
  track.poolMode = 1;
  track.polyphony = 1;
  track.probability = 100;
}

// Random draws are one-based and supplied in Fisher-Yates order, from N down to 2.
boolean dsSelectSeqNotes(uint16_t row, byte mode, byte polyphony, const byte* draws,
                         byte drawCount, byte* output, byte capacity, byte& count) {
  if ((row & 0xf000u) || mode < 1 || mode > 4 || polyphony < 1 || polyphony > 12) return false;
  byte pool[12];
  byte length = 0;
  for (byte i = 0; i < 12; ++i) if (row & (1u << i)) pool[length++] = i + 1;
  byte needed = mode == 1 ? (length ? 1 : 0) : (length < polyphony ? length : polyphony);
  if (capacity < needed || (needed && !output)) return false;
  if (mode == 4 && length > 1) {
    if (!draws || drawCount < length - 1) return false;
    for (byte i = length; i > 1; --i) {
      byte draw = draws[length - i];
      if (draw < 1 || draw > i) return false;
    }
    for (byte i = length; i > 1; --i) {
      byte index = draws[length - i] - 1;
      byte swap = pool[i - 1];
      pool[i - 1] = pool[index];
      pool[index] = swap;
    }
  }
  for (byte i = 0; i < needed; ++i) output[i] = mode == 3 ? pool[length - i - 1] : pool[i];
  count = needed;
  return true;
}

boolean dsSeqValid(const DsSeqCursor& cursor, const byte* lengths) {
  if (!lengths || cursor.activePattern > 3 || (cursor.queuedPattern > 3 && cursor.queuedPattern != 255) ||
      cursor.position > 16 || cursor.startMode < 1 || cursor.startMode > 6 ||
      cursor.resetMode < 1 || cursor.resetMode > 5 || cursor.changeMode < 1 || cursor.changeMode > 3) return false;
  for (byte i = 0; i < 4; ++i) if (lengths[i] < 1 || lengths[i] > 16) return false;
  return true;
}

void dsSeqResetCursor(DsSeqCursor& cursor) {
  if (cursor.queuedPattern != 255) {
    cursor.activePattern = cursor.queuedPattern;
    cursor.queuedPattern = 255;
  }
  cursor.position = 0;
}

boolean dsSeqRequestPattern(DsSeqCursor& cursor, const byte* lengths, byte pattern) {
  if (!dsSeqValid(cursor, lengths) || pattern > 3) return false;
  if (cursor.changeMode == 1) {
    cursor.activePattern = pattern;
    cursor.queuedPattern = 255;
  }
  else cursor.queuedPattern = pattern;
  return true;
}

boolean dsSeqSetChangeMode(DsSeqCursor& cursor, const byte* lengths, byte mode) {
  if (!dsSeqValid(cursor, lengths) || mode < 1 || mode > 3) return false;
  cursor.changeMode = mode;
  if (mode == 1 && cursor.queuedPattern != 255) {
    cursor.activePattern = cursor.queuedPattern;
    cursor.queuedPattern = 255;
  }
  return true;
}

boolean dsSeqApplySignal(DsSeqCursor& cursor, const byte* lengths, DsSeqSignal signal) {
  if (!dsSeqValid(cursor, lengths) || signal < DS_SEQ_CHORD_STEP || signal > DS_SEQ_TRANSPORT_START) return false;
  boolean reset = signal == DS_SEQ_TRIGGER_RESET ||
    (signal == DS_SEQ_CHORD_STEP && (cursor.resetMode == 1 || cursor.resetMode == 2)) ||
    (signal == DS_SEQ_EMPTY_STEP && (cursor.resetMode == 1 || cursor.resetMode == 3)) ||
    (signal == DS_SEQ_MEASURE && cursor.resetMode == 4);
  boolean start = signal == DS_SEQ_TRIGGER_START ||
    (signal == DS_SEQ_CHORD_STEP && (cursor.startMode == 2 || cursor.startMode == 3)) ||
    (signal == DS_SEQ_EMPTY_STEP && (cursor.startMode == 2 || cursor.startMode == 4)) ||
    (signal == DS_SEQ_MEASURE && cursor.startMode == 5) ||
    (signal == DS_SEQ_TRANSPORT_START && cursor.startMode == 1);
  if (reset) dsSeqResetCursor(cursor);
  if (start) cursor.playing = true;
  return true;
}

boolean dsSeqAdvanceCursor(DsSeqCursor& cursor, const byte* lengths, boolean arrangerRetrig, boolean& stepReady) {
  if (!dsSeqValid(cursor, lengths)) return false;
  stepReady = false;
  if (!cursor.playing) return true;
  if (cursor.position >= lengths[cursor.activePattern] || arrangerRetrig) {
    if (cursor.changeMode == 2) dsSeqResetCursor(cursor);
    else cursor.position = 0;
  }
  byte length = lengths[cursor.activePattern];
  cursor.position = cursor.position % length + 1;
  stepReady = true;
  if (cursor.position >= length && cursor.startMode != 1) cursor.playing = false;
  return true;
}

boolean dsSeqRenderStep(DsSeqTrack& track, const DsNoteMapContext& harmony, boolean arrangerRetrig,
                        byte probabilityDraw, const byte* poolDraws, byte drawCount, DsSeqStep& result) {
  byte probabilityThreshold = 0;
  boolean probabilityFractional = false;
  if (!dsChordDynamicsParts(track.probability, probabilityThreshold, probabilityFractional) ||
      track.noteMap < 1 || track.noteMap > 25 || track.poolMode < 1 || track.poolMode > 4 ||
      track.polyphony < 1 || track.polyphony > 12 ||
      track.octave < -4 || track.octave > 4) return false;
  DsSeqCursor cursor = track.cursor;
  boolean ready = false;
  if (!dsSeqAdvanceCursor(cursor, track.lengths, arrangerRetrig, ready)) return false;
  DsSeqStep step = {};
  step.ready = ready;
  if (ready && !track.muted) {
    if (probabilityDraw < 1 || probabilityDraw > 100) return false;
    step.probabilityDrawUsed = true;
    if (probabilityDraw <= probabilityThreshold) {
      uint16_t row = track.rows[cursor.activePattern][cursor.position - 1];
      byte selected[12];
      byte selectedCount = 0;
      if (!dsSelectSeqNotes(row, track.poolMode, track.polyphony, poolDraws, drawCount, selected, 12, selectedCount)) return false;
      for (byte i = 0; i < selectedCount; ++i) {
        int32_t note;
        if (!dsMapNote(harmony, track.noteMap, selected[i], track.octave, note) || note < -36 || note > 91) {
          ++step.rejected;
          continue;
        }
        step.notes[step.count++] = note + 36;
      }
    }
  }
  track.cursor = cursor;
  result = step;
  return true;
}

DsSeqPlaybackResult dsSeqFlushPending(DsSeqPending& pending, DsMidiNotes& notes) {
  if (pending.count > 12 || pending.next > pending.count) return DS_SEQ_INVALID;
  while (pending.next < pending.count) {
    DsMidiResult result = dsMidiRequest(notes, pending.notes[pending.next], pending.velocity,
                                        pending.channel, pending.duration, pending.dedupeTicks);
    if (result == DS_MIDI_BUSY) return DS_SEQ_PENDING;
    if (result == DS_MIDI_INVALID) return DS_SEQ_INVALID;
    ++pending.next;
  }
  pending.count = 0;
  pending.next = 0;
  return DS_SEQ_PLAYED;
}

DsSeqPlaybackResult dsSeqPrepareVelocityStep(DsSeqTrack& track, const DsNoteMapContext& harmony,
                                     DsSeqPending& pending, boolean arrangerRetrig, byte probabilityDraw,
                                     const byte* poolDraws, byte drawCount, byte channel,
                                     byte velocity, uint16_t duration, byte dedupeTicks) {
  if (pending.count) return DS_SEQ_PENDING;
  if (channel < 1 || channel > 16 || velocity > 127 ||
      duration < 1 || duration > 1536 || dedupeTicks > 48) return DS_SEQ_INVALID;
  DsSeqStep step;
  if (!dsSeqRenderStep(track, harmony, arrangerRetrig, probabilityDraw, poolDraws, drawCount, step)) return DS_SEQ_INVALID;
  if (!velocity || !step.count) return DS_SEQ_PLAYED;
  memcpy(pending.notes, step.notes, step.count);
  pending.count = step.count;
  pending.next = 0;
  pending.velocity = velocity;
  pending.channel = channel;
  pending.duration = duration;
  pending.dedupeTicks = dedupeTicks;
  pending.voice = 1;
  return DS_SEQ_PLAYED;
}

DsSeqPlaybackResult dsSeqPrepareStep(DsSeqTrack& track, const DsNoteMapContext& harmony,
                                     DsSeqPending& pending, boolean arrangerRetrig, byte probabilityDraw,
                                     const byte* poolDraws, byte drawCount, byte channel,
                                     byte dynamics, int accent, boolean downbeat,
                                     uint16_t duration, byte dedupeTicks) {
  if (pending.count) return DS_SEQ_PENDING;
  if (dynamics > 100 || accent < -100 || accent > 100) return DS_SEQ_INVALID;
  uint32_t scaled = (uint32_t)dynamics * (downbeat ? 100 + accent : 100);
  if (scaled > 10000) scaled = 10000;
  byte velocity = (scaled * 127) / 10000;
  return dsSeqPrepareVelocityStep(track, harmony, pending, arrangerRetrig, probabilityDraw,
    poolDraws, drawCount, channel, velocity, duration, dedupeTicks);
}

DsSeqPlaybackResult dsSeqPlayStep(DsSeqTrack& track, const DsNoteMapContext& harmony,
                                  DsSeqPending& pending, DsMidiNotes& notes,
                                  boolean arrangerRetrig, byte probabilityDraw,
                                  const byte* poolDraws, byte drawCount, byte channel,
                                  byte dynamics, int accent, boolean downbeat,
                                  uint16_t duration, byte dedupeTicks) {
  DsSeqPlaybackResult result = dsSeqPrepareStep(track, harmony, pending, arrangerRetrig, probabilityDraw,
    poolDraws, drawCount, channel, dynamics, accent, downbeat, duration, dedupeTicks);
  if (result != DS_SEQ_PLAYED || !pending.count) return result;
  return dsSeqFlushPending(pending, notes);
}
