/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */
#ifndef LS_DS_VIRTUAL_BANK_CLEAR_H
#define LS_DS_VIRTUAL_BANK_CLEAR_H
#include "ls_ds_virtual_cv.h"
#include "ls_ds_virtual_clock_bus.h"
#include "ls_ds_clock_cc.h"
#include "ls_ds_timeline.h"

// Experimental bank-wide cleanup. Zero-initialize once; keep the bank, engine,
// clock, routes and task alive, keep the MIDI destination unchanged, and stop
// every producer until completion.
struct DsVirtualBankClearTask {
  DsVirtualCvBank* bank;
  DsEngine* engine;
  DsVirtualClockBus* clock;
  DsVirtualDeadlineSource* deadline;
  DsVirtualClockQueue* queue;
  DsClockCcSink* clockSink;
  uint64_t deadlineSerial;
  DsClockCcSink sinkSnapshot;
  DsVirtualCvBus buses[4];
  DsVirtualCvCcRoute routes[4];
  uint32_t timestamp;
  uint8_t next, sent, abortNext, abortSent;
  bool active, servicing, fault, aborting, abortClockSent;
};
bool dsVirtualBankClearAllows(const DsVirtualCvBank& bank);
bool dsVirtualBankClearAllowsBus(const DsVirtualCvBus& bus);
bool dsVirtualBankClearAllowsEnvelope(const DsVirtualEnvelope& envelope);
bool dsVirtualBankClearAllowsClock(const DsVirtualClockBus& clock);
bool dsVirtualBankClearAllowsSink(const DsClockCcSink& sink);
bool dsVirtualBankClearAllowsQueue(const DsVirtualClockQueue& queue);
bool dsVirtualBankClearBegin(DsVirtualBankClearTask& task, DsVirtualCvBank& bank,
  DsVirtualClockBus* clock, uint32_t timestamp, bool producersStopped);
DsTimelineDispatch dsVirtualBankClearPoll(DsVirtualBankClearTask& task);
// With the broker stopped, resend lows to the originally captured routes and
// wait for the MIDI queue to drain before releasing the bank fence.
// Starts emergency cleanup after the clock owner has been detached. The caller
// must have fenced bank and route writers before capturing these destinations.
bool dsVirtualBankClearAbortBegin(DsVirtualBankClearTask& task, DsVirtualCvBank& bank,
  const DsVirtualCvCcRoute* savedRoutes, uint32_t timestamp, bool producersStopped);
DsTimelineDispatch dsVirtualBankClearAbortPoll(DsVirtualBankClearTask& task, bool brokerStopped);
// Abandon only after the broker stops and all original external routes are
// independently quiet; an admitted MIDI message is not proof of delivery.
bool dsVirtualBankClearAbandon(DsVirtualBankClearTask& task, bool brokerStopped, bool outputsQuiet);
#endif
