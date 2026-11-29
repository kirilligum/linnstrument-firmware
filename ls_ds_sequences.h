/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_SEQUENCES_H
#define LS_DS_SEQUENCES_H

#include <stdint.h>

struct DsSeqCursor {
  uint8_t activePattern;
  uint8_t queuedPattern; // 255 means no queued pattern.
  uint8_t position;      // Zero means before the first step.
  uint8_t startMode;
  uint8_t resetMode;
  uint8_t changeMode;
  bool playing;
};

struct DsSeqTrack {
  double probability;
  uint16_t rows[4][16];
  uint8_t lengths[4];
  DsSeqCursor cursor;
  uint8_t noteMap;
  uint8_t poolMode;
  uint8_t polyphony;
  int8_t octave;
  bool muted;
};

struct DsSeqTransforms {
  int16_t patternRotation[4];
  int16_t loopRotation[4];
  int16_t shift[4];
};

struct DsSeqStep {
  bool ready;
  bool probabilityDrawUsed;
  uint8_t count;
  uint8_t rejected;
  uint8_t notes[12];
};

struct DsSeqPending {
  uint8_t notes[12];
  uint8_t count;
  uint8_t next;
  uint8_t velocity;
  uint8_t channel;
  uint8_t dedupeTicks;
  uint8_t voice; // 1 MIDI, 2..17 virtual players, 18 silent.
  uint16_t duration;
};

enum DsSeqPlaybackResult { DS_SEQ_PLAYED, DS_SEQ_PENDING, DS_SEQ_INVALID };

enum DsSeqSignal {
  DS_SEQ_CHORD_STEP = 1,
  DS_SEQ_EMPTY_STEP,
  DS_SEQ_MEASURE,
  DS_SEQ_TRIGGER_START,
  DS_SEQ_TRIGGER_RESET,
  DS_SEQ_TRANSPORT_START
};

#endif
