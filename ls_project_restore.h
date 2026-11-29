/* LinnStrument project restore transaction, Apache-2.0. */
#ifndef LINN_PROJECT_RESTORE_H
#define LINN_PROJECT_RESTORE_H
#include <stdint.h>

const uint8_t LINN_PROJECT_MAP_SLOTS = 20;
enum LinnProjectRestoreStatus { LINN_RESTORE_IDLE, LINN_RESTORE_WRITING, LINN_RESTORE_READY,
  LINN_RESTORE_DONE, LINN_RESTORE_FAILED, LINN_RESTORE_CONFLICT, LINN_RESTORE_UNCONFIRMED,
  LINN_RESTORE_CANCELLED };
struct LinnProjectRestore {
  uint32_t written;
  uint8_t indexes[LINN_PROJECT_MAP_SLOTS];
  uint8_t marker, project, spare;
  LinnProjectRestoreStatus status;
  bool servicing;
};
#endif
