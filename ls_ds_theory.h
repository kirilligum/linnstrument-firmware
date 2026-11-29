/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_THEORY_H
#define LS_DS_THEORY_H

#include <stdint.h>

struct DsMaskPreset { const char* name; const char* intervals; };
struct DsNoteMapContext {
  uint8_t scale;
  uint8_t degree;
  int8_t tonic;
  uint8_t rawCount;
  uint8_t extendedCount;
  uint8_t denseCount;
  int16_t triad[3];
  int16_t raw[24];
  int16_t extended[47];
  int16_t dense[24];
  uint16_t masks[8];
  uint8_t maskPresets[8];
};

#endif
