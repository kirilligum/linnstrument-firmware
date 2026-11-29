/* Experimental indexed Dreamsequence note lifecycle, GPL-3.0. */
#ifndef DS_INDEXED_NOTE_OWNER_PROTOTYPE_H
#define DS_INDEXED_NOTE_OWNER_PROTOTYPE_H
#include "ls_ds_indexed_note_order.h"

// Callback false means no note-on/off was admitted. Callbacks must be pinned,
// non-reentrant, and serialize access to both note arrays and the output.
enum DsIndexedPairResult { DS_INDEXED_PAIR_UNSUPPORTED, DS_INDEXED_PAIR_ACCEPTED,
  DS_INDEXED_PAIR_BUSY, DS_INDEXED_PAIR_INVALID };
struct DsIndexedOwnerCallbacks {
  void* context;
  DsIndexedPairResult (*pair)(void*, uint16_t, uint8_t, uint32_t);
  bool (*on)(void*, uint16_t, uint8_t, uint32_t);
  bool (*off)(void*, uint16_t, uint32_t);
  bool (*expired)(void*, uint16_t);
  uint16_t (*remaining)(void*, uint16_t);
  uint8_t (*elapsed)(void*, uint16_t);
  bool (*age)(void*);
  void (*setLifetime)(void*, uint16_t, uint16_t);
  void (*changeCount)(void*, uint16_t, int8_t);
};
struct DsIndexedNoteOwnerPrototype {
  enum Result { ACCEPTED, DEDUPED, BUSY, INVALID };
  enum Progress { READY, WAIT, ERROR };
  enum Pending { NOTHING, INSERT, REMOVE, RETRIGGER };
  DsIndexedNoteOrder order;
  DsIndexedOwnerCallbacks callbacks;
  Pending pending;
  uint16_t pendingId, pendingDuration;
  uint8_t pendingVelocity;
  bool active, tickActive, servicing, stopRequested, stopBatch, stopped, suppressed;
  uint16_t stopSparse, suppressedId;
  uint32_t tickTime, pendingTime, stopTime;

  bool init(void* store, DsIndexedNoteOrder::Read read, DsIndexedNoteOrder::Write write,
            uint8_t* midi, uint8_t* virt, const DsIndexedOwnerCallbacks& cb) {
    if (active || !cb.on || !cb.off || !cb.expired || !cb.remaining || !cb.elapsed ||
        !cb.age || !cb.setLifetime || !cb.changeCount) return false;
    if (!order.init(store, read, write, midi, virt)) return false;
    callbacks = cb; pending = NOTHING; pendingId = pendingDuration = 0; pendingVelocity = 0; tickTime = pendingTime = 0;
    active = true; tickActive = servicing = stopRequested = stopBatch = stopped = suppressed = false;
    stopSparse = suppressedId = 0; stopTime = 0; return true;
  }
  Result requestNew(uint16_t id, uint8_t velocity, uint16_t duration, uint32_t now) {
    if (!active || id >= DsIndexedNoteOrder::COUNT || velocity < 1 || velocity > 127 ||
        duration < 1 || duration > 1536) return INVALID;
    if (servicing || tickActive || stopRequested || stopped || pending != NOTHING ||
        order.phase != DsIndexedNoteOrder::IDLE) return BUSY;
    if (order.contains(id)) return INVALID;
    servicing = true;
    if (!order.prepareInsert(id)) { servicing = false; return BUSY; }
    if (!callbacks.on(callbacks.context, id, velocity, now)) {
      bool cancelled = order.cancelInsert(); servicing = false;
      return cancelled ? BUSY : INVALID;
    }
    callbacks.setLifetime(callbacks.context, id, duration);
    if (!order.admitInsert()) { servicing = false; return INVALID; }
    pending = INSERT; pendingId = id;
    if (order.finishInsert()) {
      callbacks.changeCount(callbacks.context, id, 1); pending = NOTHING;
    }
    servicing = false; return ACCEPTED;
  }
  Result request(uint16_t id, uint8_t velocity, uint16_t duration, uint8_t dedupeTicks, uint32_t now) {
    if (!active || id >= DsIndexedNoteOrder::COUNT || velocity < 1 || velocity > 127 ||
        duration < 1 || duration > 1536 || dedupeTicks > 48) return INVALID;
    if (servicing || tickActive || stopRequested || stopped || pending != NOTHING ||
        order.phase != DsIndexedNoteOrder::IDLE) return BUSY;
    if (!order.contains(id)) return requestNew(id, velocity, duration, now);
    servicing = true;
    uint16_t remaining = callbacks.remaining(callbacks.context, id);
    uint16_t longest = duration > remaining ? duration : remaining;
    if (remaining && dedupeTicks && callbacks.elapsed(callbacks.context, id) < dedupeTicks) {
      callbacks.setLifetime(callbacks.context, id, longest); servicing = false; return DEDUPED;
    }
    if (callbacks.pair) {
      DsIndexedPairResult pair = callbacks.pair(callbacks.context, id, velocity, now);
      if (pair == DS_INDEXED_PAIR_ACCEPTED) {
        callbacks.setLifetime(callbacks.context, id, longest); servicing = false; return ACCEPTED;
      }
      if (pair == DS_INDEXED_PAIR_BUSY) { servicing = false; return BUSY; }
      if (pair != DS_INDEXED_PAIR_UNSUPPORTED) { servicing = false; return INVALID; }
    }
    if (!callbacks.off(callbacks.context, id, now)) { servicing = false; return BUSY; }
    pending = RETRIGGER; pendingId = id; pendingVelocity = velocity;
    pendingDuration = longest; pendingTime = now;
    if (callbacks.on(callbacks.context, id, velocity, now)) {
      callbacks.setLifetime(callbacks.context, id, longest); pending = NOTHING;
    }
    servicing = false; return ACCEPTED;
  }
  static bool expiredForBatch(void* raw, uint16_t id) {
    DsIndexedNoteOwnerPrototype& owner = *(DsIndexedNoteOwnerPrototype*)raw;
    return owner.stopBatch || owner.callbacks.expired(owner.callbacks.context, id);
  }
  bool requestStop(uint32_t now, uint16_t sparseLimit) {
    if (!active || servicing || !sparseLimit || sparseLimit > DsIndexedNoteOrder::COUNT) return false;
    if (stopped || stopRequested) return true;
    stopRequested = true; stopTime = now; stopSparse = sparseLimit;
    if (pending == RETRIGGER) {
      suppressed = true; suppressedId = pendingId; pending = NOTHING;
    }
    return true;
  }
  bool restart() {
    if (!active || servicing || tickActive || pending != NOTHING || !stopped || stopRequested || order.count ||
        order.phase != DsIndexedNoteOrder::IDLE) return false;
    stopped = false; return true;
  }
  bool close() {
    if (!active || servicing || tickActive || pending != NOTHING || !stopped || order.count ||
        order.phase != DsIndexedNoteOrder::IDLE) return false;
    active = false; return true;
  }
  bool beginTick(uint32_t now, uint16_t sparseLimit) {
    if (!active || servicing || tickActive || stopRequested || stopped || pending != NOTHING || order.phase != DsIndexedNoteOrder::IDLE ||
        !sparseLimit || sparseLimit > DsIndexedNoteOrder::COUNT) return false;
    servicing = true;
    bool hasExpired = callbacks.age(callbacks.context);
    tickTime = now; tickActive = true;
    if (!order.count || !hasExpired) { servicing = false; return true; }
    if (!order.beginPlan(sparseLimit)) { tickActive = false; servicing = false; return false; }
    servicing = false; return true;
  }
  Progress service(uint16_t budget) {
    if (!active || servicing || !budget || budget > DsIndexedNoteOrder::COUNT) return ERROR;
    servicing = true;
    if (pending == INSERT) {
      if (!order.finishInsert()) { servicing = false; return WAIT; }
      callbacks.changeCount(callbacks.context, pendingId, 1); pending = NOTHING;
    } else if (pending == REMOVE) {
      if (order.phase != DsIndexedNoteOrder::REMOVE_PREV && order.phase != DsIndexedNoteOrder::REMOVE_NEXT) {
        servicing = false; return ERROR;
      }
      if (!order.finishRemove()) {
        Progress result = order.phase == DsIndexedNoteOrder::FAULT ? ERROR : WAIT;
        servicing = false; return result;
      }
      callbacks.changeCount(callbacks.context, pendingId, -1); pending = NOTHING;
    } else if (pending == RETRIGGER) {
      if (!callbacks.on(callbacks.context, pendingId, pendingVelocity, pendingTime)) { servicing = false; return WAIT; }
      callbacks.setLifetime(callbacks.context, pendingId, pendingDuration); pending = NOTHING;
    }
    if (!tickActive && stopRequested) {
      if (!order.count) { stopRequested = false; stopped = true; servicing = false; return READY; }
      if (!order.beginPlan(stopSparse)) { servicing = false; return ERROR; }
      stopBatch = true; tickActive = true; tickTime = stopTime;
    }
    if (!tickActive) { servicing = false; return READY; }
    if (order.phase == DsIndexedNoteOrder::PLANNING) {
      if (!order.planStep(expiredForBatch, this, budget)) { servicing = false; return ERROR; }
    } else if (order.phase == DsIndexedNoteOrder::SELECTING) {
      if (!order.selectStep(expiredForBatch, this, budget)) {
        Progress result = order.phase == DsIndexedNoteOrder::FAULT ? ERROR : WAIT;
        servicing = false; return result;
      }
    } else if (order.phase == DsIndexedNoteOrder::WALKING) {
      if (!order.walkStep(expiredForBatch, this, budget)) { servicing = false; return WAIT; }
    } else if (order.phase == DsIndexedNoteOrder::SELECTED) {
      uint16_t id;
      if (!order.selected(id) || !order.prepareRemove()) { servicing = false; return WAIT; }
      bool alreadyOff = stopBatch && suppressed && id == suppressedId;
      if (!alreadyOff && !callbacks.off(callbacks.context, id, tickTime)) {
        bool cancelled = order.cancelRemove(); servicing = false;
        return cancelled ? WAIT : ERROR;
      }
      if (alreadyOff) suppressed = false;
      if (!order.admitRemove()) { servicing = false; return ERROR; }
      pending = REMOVE; pendingId = id;
    } else if (order.phase == DsIndexedNoteOrder::FAULT) { servicing = false; return ERROR; }
    if (order.phase == DsIndexedNoteOrder::IDLE && pending == NOTHING) {
      tickActive = false;
      if (stopBatch) {
        if (order.count || suppressed) { servicing = false; return ERROR; }
        stopBatch = stopRequested = false; stopped = true;
      } else if (stopRequested) { servicing = false; return WAIT; }
      servicing = false; return READY;
    }
    servicing = false; return WAIT;
  }
};
#endif
