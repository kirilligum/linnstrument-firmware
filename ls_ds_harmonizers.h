/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_HARMONIZERS_H
#define LS_DS_HARMONIZERS_H

struct DsHarmonizerConfig {
  double dynamics;
  uint16_t duration;
  uint8_t map;
  uint8_t channel;
  uint8_t dedupeTicks;
  int8_t octave;
  bool enabled;
};

struct DsCvHarmonizer {
  DsHarmonizerConfig config;
  int16_t previousNote;
  bool hasPrevious;
  bool autoRest;
  bool chordRetrigger;
};

enum DsHarmonizerResult { DS_HARM_PLAYED, DS_HARM_SILENT, DS_HARM_BUSY, DS_HARM_INVALID };

struct DsCvPending {
  uint16_t duration;
  uint8_t channel;
  uint8_t dedupeTicks;
  uint8_t velocity;
  uint8_t note;
  uint8_t voice;
  bool active;
};

boolean dsHarmonizerValid(const DsHarmonizerConfig& config);
DsHarmonizerResult dsHarmonizerPlay(const DsHarmonizerConfig& config, DsMidiNotes& notes, int32_t mappedNote);
int32_t dsHarmonizerVoltageIndex(int32_t voltage);
boolean dsHarmonizerLfoVoltage(const DsLfo& lfo, int32_t center, int32_t amplitude, int32_t& voltage);
DsHarmonizerResult dsHarmonizerCvSample(DsCvHarmonizer& cv, const DsNoteMapContext& harmony,
                                       DsMidiNotes& notes, int32_t voltage);

#endif
