/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_SWITCH_CC_H
#define LS_DS_SWITCH_CC_H
#include <stdint.h>

// Zero-initialize before first use; keep the task and MIDI route stable until complete.
struct DsSwitchCcTask {
  uint8_t channels[16];
  uint8_t count, cursor, control, value;
  bool active;
};
// Zero-initialize and retain the route and task until delivery completes.
struct DsSwitchProgramTask {
  uint8_t channels[16];
  uint8_t count, cursor, value;
  bool active;
};
#endif
