/* Dreamsequence-derived interfaces, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_CLOCK_H
#define LS_DS_CLOCK_H

#include <stdint.h>

struct DsSprocket {
  int32_t phase;
  uint64_t pulseTransport;
  uint16_t division;
  uint16_t queuedDivision;
  uint8_t swing;
  bool downbeat;
  bool enabled;
  bool pulsePending;
  bool prePending;
};

struct DsInternalClock {
  uint64_t phase;
  uint32_t lastMicros;
  uint32_t beatMicros;
  double tempo;
  double phaseFraction;
  bool started;
  bool fault;
};

// A bounded 24-to-48 PPQN input clock. The owner controls transport and
// consumes pending pulses; this object does not produce notes by itself.
enum DsMidiClockInputStatus { DS_MIDI_CLOCK_INPUT_STOPPED, DS_MIDI_CLOCK_INPUT_RUNNING,
  DS_MIDI_CLOCK_INPUT_LOST, DS_MIDI_CLOCK_INPUT_FAULT };
struct DsMidiClockInput {
  uint32_t lastMicros, intervalMicros, midpointMicros;
  uint16_t pending, maxBacklog;
  DsMidiClockInputStatus status;
  bool seenEdge, halfPending;
};
bool dsMidiClockInputStart(DsMidiClockInput& clock, uint32_t now, uint16_t maxBacklog);
bool dsMidiClockInputEdge(DsMidiClockInput& clock, uint32_t now);
bool dsMidiClockInputService(DsMidiClockInput& clock, uint32_t now);
uint16_t dsMidiClockInputTake(DsMidiClockInput& clock, uint16_t budget);
void dsMidiClockInputStop(DsMidiClockInput& clock);

enum DsMidiTransportEventKind { DS_MIDI_INPUT_CLOCK = 1, DS_MIDI_INPUT_START,
  DS_MIDI_INPUT_CONTINUE, DS_MIDI_INPUT_STOP, DS_MIDI_INPUT_SPP, DS_MIDI_INPUT_NOTE,
  DS_INPUT_TOUCH_DOWN, DS_INPUT_TOUCH_MOVE, DS_INPUT_TOUCH_UP };
const uint8_t DS_MIDI_INPUT_QUEUE_CAPACITY = 32;
struct DsMidiTransportEvent {
  uint32_t timestamp;
  uint16_t data;
  uint8_t kind, cell;
  uint32_t touchMillis;
};
struct DsMidiTransportQueue {
  DsMidiTransportEvent events[DS_MIDI_INPUT_QUEUE_CAPACITY];
  uint64_t readSerial;
  uint8_t head, count;
  bool active, fault, servicing;
};
enum DsMidiTransportDispatch { DS_MIDI_TRANSPORT_ACCEPTED, DS_MIDI_TRANSPORT_BUSY,
  DS_MIDI_TRANSPORT_ERROR };
enum DsMidiTransportService { DS_MIDI_TRANSPORT_READY, DS_MIDI_TRANSPORT_WAIT,
  DS_MIDI_TRANSPORT_FAULT, DS_MIDI_TRANSPORT_INVALID };
typedef DsMidiTransportDispatch (*DsMidiTransportCallback)(void*, const DsMidiTransportEvent&);
enum DsMidiTransportCommand { DS_MIDI_COMMAND_START, DS_MIDI_COMMAND_CONTINUE,
  DS_MIDI_COMMAND_STOP, DS_MIDI_COMMAND_SEEK };
typedef DsMidiTransportDispatch (*DsMidiTransportCommandCallback)(void*, uint8_t, uint32_t);
struct DsMidiTransportDriver {
  DsMidiClockInput* clock;
  DsMidiTransportCommandCallback command;
  void* context;
  uint16_t maxBacklog;
  bool running, failed, servicing;
};
void dsMidiTransportQueueInit(DsMidiTransportQueue& queue);
bool dsMidiTransportQueuePush(DsMidiTransportQueue& queue, uint8_t kind, uint16_t data, uint32_t now,
                              uint8_t cell = 0, uint32_t touchMillis = 0);
bool dsMidiTransportQueuePeek(const DsMidiTransportQueue& queue, DsMidiTransportEvent& event, uint64_t& token);
bool dsMidiTransportQueueCommit(DsMidiTransportQueue& queue, uint64_t token);
bool dsMidiTransportServiceHorizon(const DsMidiTransportQueue& queue, uint32_t previous,
                                   uint32_t now, uint32_t& horizon);
DsMidiTransportService dsMidiTransportQueueService(DsMidiTransportQueue& queue, uint8_t budget,
                                                  DsMidiTransportCallback callback, void* context);
bool dsMidiTransportSppTicks(uint16_t position, uint32_t& ticks);
bool dsMidiTransportDriverInit(DsMidiTransportDriver& driver, DsMidiClockInput& clock,
                               uint16_t maxBacklog, DsMidiTransportCommandCallback command, void* context);
DsMidiTransportDispatch dsMidiTransportDriverDispatch(void* context, const DsMidiTransportEvent& event);

struct DsStrumScheduler {
  uint64_t remainder;
  uint32_t deadline, previousOffset;
  uint16_t division;
  int8_t curve;
  uint8_t count, ordinal, style, length;
  bool active;
};

enum DsLatticePart {
  DS_LATTICE_NOTES, DS_LATTICE_SIXTEENTH, DS_LATTICE_MEASURE,
  DS_LATTICE_METRO, DS_LATTICE_CHORD, DS_LATTICE_CROW_CLOCK,
  DS_LATTICE_SEQ_1, DS_LATTICE_SEQ_2, DS_LATTICE_SEQ_3,
  DS_LATTICE_CV_HARM, DS_LATTICE_PARTS
};

constexpr uint16_t DS_DEFAULT_DIVISIONS[DS_LATTICE_PARTS] = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2};
constexpr uint8_t DS_DEFAULT_SWINGS[DS_LATTICE_PARTS] = {50, 50, 50, 50, 50, 50, 50, 50, 50, 50};

struct DsLattice {
  DsSprocket parts[DS_LATTICE_PARTS];
  uint64_t transport;
  bool enabled;
  bool pulsing;
  bool fault;
};

typedef bool (*DsLatticeCallback)(void*, DsLattice&, DsLatticePart, bool, uint64_t);

enum DsLatticeAsyncResult { DS_LATTICE_ASYNC_READY, DS_LATTICE_ASYNC_PENDING,
  DS_LATTICE_ASYNC_ERROR, DS_LATTICE_ASYNC_INVALID };
typedef DsLatticeAsyncResult (*DsLatticeAsyncCallback)(void*, DsLattice&, DsLatticePart,
                                                      bool, uint64_t, bool);
struct DsLatticeContinuation {
  DsLattice* lattice;
  DsLatticeAsyncCallback callback;
  void* context;
  uint8_t part;
  uint8_t stage;
  bool active;
  bool paused;
  bool resuming;
  bool servicing;
};

#endif
