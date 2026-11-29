/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_LFO_H
#define LS_DS_LFO_H
#include <stdint.h>
enum DsLfoWave { DS_LFO_SINE, DS_LFO_TRIANGLE, DS_LFO_RISE, DS_LFO_FALL,
                 DS_LFO_SQUARE, DS_LFO_RANDOM_STEP, DS_LFO_RANDOM_GLIDE };
enum DsLfoReset { DS_LFO_RESET_FREE, DS_LFO_RESET_START, DS_LFO_RESET_MEASURE };
enum DsLfoSignal { DS_LFO_SIGNAL_START, DS_LFO_SIGNAL_MEASURE };
struct DsLfo {
  uint32_t phase;
  uint32_t remainder;
  uint32_t lastMicros;
  uint32_t randomState;
  uint32_t phaseOffset;
  uint16_t rateMilliHz;
  uint16_t syncDivision;
  uint16_t syncRemainder;
  uint8_t wave;
  uint8_t resetPolicy;
};
enum DsModTarget { DS_MOD_OFF, DS_MOD_SEQ1_DYNAMICS, DS_MOD_SEQ2_DYNAMICS,
                   DS_MOD_SEQ3_DYNAMICS, DS_MOD_CHORD_DYNAMICS, DS_MOD_MIDI_CC,
                   DS_MOD_MIDI_HARM_DYNAMICS, DS_MOD_CV_HARM_DYNAMICS };
static inline bool dsModTargetValid(uint8_t target) {
  return target <= DS_MOD_CV_HARM_DYNAMICS && target != DS_MOD_MIDI_CC;
}
struct DsModRoute {
  int16_t offset;
  int8_t amount;
  uint8_t depth;
  uint8_t target;
  bool enabled;
};
struct DsCcRoute {
  int16_t offset;
  int8_t amount;
  uint8_t depth;
  uint8_t channel;
  uint8_t control;
  uint8_t base;
  bool enabled;
};
struct DsCcOutputState {
  uint32_t lastSentMicros;
  uint8_t lastValue;
  bool sent;
};
#endif
