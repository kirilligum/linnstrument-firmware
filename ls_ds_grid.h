/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_GRID_H
#define LS_DS_GRID_H
#include <stdint.h>
enum DsGridView { DS_GRID_CHORD, DS_GRID_SEQUENCE, DS_GRID_ARRANGER };
enum DsGridResult { DS_GRID_APPLIED, DS_GRID_IGNORED, DS_GRID_UNSUPPORTED, DS_GRID_INVALID, DS_GRID_BUSY };
struct DsGridState {
  uint16_t owner[128];
  uint32_t patternStarted;
  uint16_t patternSource;
  uint8_t view;
  uint8_t track;
  uint8_t offset;
  uint8_t patternHeld, patternChoices[3];
  uint8_t viewHeld;
  uint8_t viewOrder[3], viewCount;
  uint8_t arrangerOffset;
  uint8_t maskSelected, maskPreset;
  uint8_t timelineSegment;
  int8_t timelineShift;
  bool timelineHeld, timelinePending, timelineShiftMode;
  bool patternConflict, patternLinked, maskEditing, maskPresetFocus;
};
#endif
