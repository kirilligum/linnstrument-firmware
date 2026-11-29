/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_GENERATORS_H
#define LS_DS_GENERATORS_H

struct DsGeneratorRandom { uint32_t state; };
struct DsSequenceGeneration {
  uint16_t rows[16];
  uint8_t length;
  uint8_t division;
  uint8_t duration;
  uint8_t noteMap;
  uint8_t poolMode;
  uint8_t startMode;
  uint8_t resetMode;
  int8_t octave;
  uint8_t algorithm;
};

struct DsSequencePreparation {
  DsSequenceGeneration song;
  uint16_t rhythm;
  uint8_t minimum;
  uint8_t maximum;
  uint8_t root;
  uint8_t offset;
};

enum DsChordGenerationResult { DS_CHORD_GEN_BUSY, DS_CHORD_GEN_DONE, DS_CHORD_GEN_INVALID, DS_CHORD_GEN_WATCHDOG };
struct DsChordGeneration {
  uint8_t rows[16];
  uint8_t length;
  uint8_t division;
  uint8_t algorithm;
  uint8_t previousThird;
};
struct DsChordGenerationTask {
  DsChordGeneration result;
  uint16_t operations;
  uint16_t watchdog;
  int8_t progression[7];
  int8_t first;
  int8_t third;
  int8_t offset;
  uint8_t safe[7];
  uint8_t safeCount;
  uint8_t scale;
  uint8_t stage;
  uint8_t index;
  uint8_t octave;
  uint8_t picked;
  bool running;
};

enum DsGeneratorScope { DS_GEN_FULL, DS_GEN_CHORD_LITE, DS_GEN_CHORD, DS_GEN_SEQUENCE };
enum DsGeneratorStatus { DS_GEN_BUSY, DS_GEN_DONE, DS_GEN_INVALID, DS_GEN_WATCHDOG, DS_GEN_CANCELLED };
struct DsGeneratorSong {
  double tempo;
  DsSequenceGeneration sequence;
  uint8_t chordRows[16];
  uint8_t scale;
  int8_t tonic;
  int8_t chordOctave;
  uint8_t chordLength;
  uint8_t chordDivision;
  uint8_t chordDuration;
  uint8_t chordAlgorithm;
  uint8_t sequenceAlgorithm;
  uint8_t selectedTrack;
  uint8_t firstTrackDivision;
  uint8_t previousThird;
  bool internalClock;
};
struct DsGeneratorSession {
  DsGeneratorSong original;
  DsGeneratorSong staged;
  DsChordGenerationTask chord;
  uint16_t watchdog;
  uint8_t scope;
  uint8_t stage;
  DsGeneratorStatus status;
};
struct DsGeneratorEngineGuard {
  uint8_t chordPattern;
  uint8_t sequencePattern;
  bool initialized;
};
enum DsGeneratorApplyResult { DS_GEN_APPLIED, DS_GEN_CONFLICT, DS_GEN_APPLY_INVALID, DS_GEN_APPLY_BUSY };

#endif
