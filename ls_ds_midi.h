/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_MIDI_H
#define LS_DS_MIDI_H

#include <stdint.h>

enum DsMidiResult { DS_MIDI_ACCEPTED, DS_MIDI_DEDUPED, DS_MIDI_BUSY, DS_MIDI_INVALID };

struct DsNoteRequestRouter;
struct DsVirtualCvBank;
struct DsMidiOrder;
struct DsMidiNotes {
  uint16_t packed[2048];
  uint8_t elapsedHigh[256];
  uint8_t active[256];
  uint16_t activeCount;
  uint16_t serviceCursor;
  bool panic;
  DsMidiOrder* order;
};

struct DsMidiOrder {
  uint8_t nextLow[4096];
  uint8_t nextHigh[2048];
  DsMidiNotes* physical;
  DsMidiNotes* virtualNotes;
  DsVirtualCvBank* bank;
  uint16_t head, cursor, previous;
};

enum DsNoteDrainResult { DS_NOTE_DRAIN_READY, DS_NOTE_DRAIN_WAIT, DS_NOTE_DRAIN_ERROR };

struct DsNoteRequestRouter {
  DsMidiNotes* physical;
  DsMidiNotes* virtualNotes;
  DsVirtualCvBank* bank;
  void* context;
  DsMidiResult (*request)(void*, uint16_t, byte, uint16_t, byte, uint32_t);
  bool (*quiescent)(void*);
  DsNoteDrainResult (*drain)(void*, uint32_t);
  bool (*resume)(void*);
  bool servicing, draining, drained;
};

struct DsMidiClockOutput {
  bool secondHalf;
};

#endif
