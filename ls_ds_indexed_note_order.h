/* Experimental indexed Dreamsequence note history, GPL-3.0. */
#ifndef DS_INDEXED_NOTE_ORDER_H
#define DS_INDEXED_NOTE_ORDER_H
#include <stdint.h>

// Fixed external records: previous handle (2), next handle (2), insertion
// sequence (8), all little-endian. A handle is identity + 1, zero is none.
// A single owner must serialize storage, output and expiration scans.
struct DsIndexedNoteOrder {
  typedef bool (*Read)(void*, uint32_t, uint8_t*, uint16_t);
  typedef bool (*Write)(void*, uint32_t, const uint8_t*, uint16_t);
  typedef bool (*Expired)(void*, uint16_t);
  enum { COUNT = 4096, RECORD = 12 };
  enum Phase { IDLE, INSERT_READY, INSERT_ADMITTED, REMOVE_READY,
               REMOVE_PREV, REMOVE_NEXT, SELECTING, SELECTED, WALKING, PLANNING, FAULT };
  struct Record { uint16_t prev, next; uint64_t sequence; };
  void* context;
  Read read;
  Write write;
  uint8_t* active[2];
  uint16_t head, count, index, next, prev, scan, best, walk, walkNext, planned, sparseLimit;
  bool walking, autoSparse;
  uint64_t nextSequence, bestSequence;
  Phase phase;

  bool init(void* ctx, Read rd, Write wr, uint8_t* midi, uint8_t* virt) {
    if (!rd || !wr || !midi || !virt) return false;
    uintptr_t a = (uintptr_t)midi, b = (uintptr_t)virt;
    if ((a < b ? b - a : a - b) < 256) return false;
    for (unsigned i = 0; i < 256; ++i) if (midi[i] || virt[i]) return false;
    context = ctx; read = rd; write = wr; active[0] = midi; active[1] = virt;
    head = count = index = next = prev = scan = best = walk = walkNext = planned = sparseLimit = 0;
    walking = autoSparse = false;
    nextSequence = 1; bestSequence = 0; phase = IDLE;
    return true;
  }
  bool contains(uint16_t id) const {
    return id < COUNT && (active[id >> 11][(id & 2047) >> 3] & (1u << (id & 7)));
  }
  void setActive(uint16_t id, bool value) {
    uint8_t& byte = active[id >> 11][(id & 2047) >> 3];
    uint8_t mask = 1u << (id & 7);
    if (value) byte |= mask; else byte &= ~mask;
  }
  static uint16_t get16(const uint8_t* b) { return (uint16_t)b[0] | ((uint16_t)b[1] << 8); }
  static void put16(uint8_t* b, uint16_t v) { b[0] = v; b[1] = v >> 8; }
  bool readRecord(uint16_t handle, Record& record) const {
    if (!handle || handle > COUNT) return false;
    uint8_t b[RECORD];
    if (!read(context, (uint32_t)(handle - 1) * RECORD, b, RECORD)) return false;
    record.prev = get16(b); record.next = get16(b + 2); record.sequence = 0;
    for (uint8_t i = 0; i < 8; ++i) record.sequence |= (uint64_t)b[4 + i] << (8 * i);
    return record.prev <= COUNT && record.next <= COUNT && record.sequence != 0;
  }
  bool readSequence(uint16_t id, uint64_t& sequence) const {
    if (id >= COUNT) return false;
    uint8_t b[8];
    if (!read(context, (uint32_t)id * RECORD + 4, b, 8)) return false;
    sequence = 0;
    for (uint8_t i = 0; i < 8; ++i) sequence |= (uint64_t)b[i] << (8 * i);
    return sequence != 0;
  }
  bool writeRecord(uint16_t id, uint16_t previous, uint16_t following, uint64_t sequence) {
    uint8_t b[RECORD]; put16(b, previous); put16(b + 2, following);
    for (uint8_t i = 0; i < 8; ++i) b[4 + i] = sequence >> (8 * i);
    return write(context, (uint32_t)id * RECORD, b, RECORD);
  }
  bool writeLink(uint16_t handle, bool following, uint16_t value) {
    if (!handle || handle > COUNT || value > COUNT) return false;
    uint8_t b[2]; put16(b, value);
    return write(context, (uint32_t)(handle - 1) * RECORD + (following ? 2 : 0), b, 2);
  }
  bool prepareInsert(uint16_t id) {
    if (phase != IDLE || id >= COUNT || contains(id) || count >= COUNT || !nextSequence ||
        (head && (head > COUNT || !contains(head - 1)))) return false;
    if (!writeRecord(id, 0, head, nextSequence)) return false;
    index = id; phase = INSERT_READY; return true;
  }
  bool cancelInsert() { if (phase != INSERT_READY) return false; phase = IDLE; return true; }
  bool admitInsert() { if (phase != INSERT_READY) return false; phase = INSERT_ADMITTED; return true; }
  bool finishInsert() {
    if (phase != INSERT_ADMITTED) return false;
    if (head && !writeLink(head, false, index + 1)) return false;
    setActive(index, true); head = index + 1; ++count; ++nextSequence;
    phase = IDLE; return true;
  }
  // The caller supplies the sparse threshold until target timing is measured.
  // The predicate is pinned until this planned batch completes or is cancelled.
  bool beginPlan(uint16_t limit) {
    if (phase != IDLE || !limit || limit > COUNT) return false;
    scan = planned = 0; sparseLimit = limit; autoSparse = false; phase = PLANNING; return true;
  }
  bool cancelPlan() {
    if (phase != PLANNING) return false;
    planned = sparseLimit = 0; phase = IDLE; return true;
  }
  bool planStep(Expired expired, void* raw, uint16_t budget) {
    if (phase != PLANNING || !expired || !budget) return false;
    while (budget-- && scan < COUNT) {
      if (contains(scan) && expired(raw, scan)) ++planned;
      ++scan;
    }
    if (scan != COUNT) return true;
    if (!planned) { phase = IDLE; return true; }
    if (!head || head > COUNT || !contains(head - 1)) { phase = FAULT; return false; }
    if (planned <= sparseLimit) {
      scan = best = 0; bestSequence = 0; autoSparse = true; phase = SELECTING;
    } else { walk = head; walking = true; phase = WALKING; }
    return true;
  }
  // Expiry predicate must remain stable from beginSelect until its result is
  // consumed or cancelled. Scan work is bounded by the supplied identity budget.
  bool beginSelect() {
    if (phase != IDLE) return false;
    scan = best = 0; bestSequence = 0; phase = SELECTING; return true;
  }
  bool selectStep(Expired expired, void* raw, uint16_t budget) {
    if (phase != SELECTING || !expired || !budget) return false;
    while (budget-- && scan < COUNT) {
      if (contains(scan) && expired(raw, scan)) {
        uint64_t sequence;
        if (!readSequence(scan, sequence)) return false;
        if (sequence > bestSequence) { bestSequence = sequence; best = scan + 1; }
      }
      ++scan;
    }
    if (scan == COUNT) {
      if (autoSparse && !best) { phase = FAULT; return false; }
      phase = SELECTED;
    }
    return true;
  }
  // Walk gives a linear fallback for dense expirations. The expiry predicate
  // and history must remain stable while walking, except for admitted removals.
  bool beginWalk() {
    if (phase != IDLE) return false;
    walk = head; walking = walk != 0; phase = walking ? WALKING : IDLE; return true;
  }
  bool walkStep(Expired expired, void* raw, uint16_t budget) {
    if (phase != WALKING || !walking || !expired || !budget) return false;
    while (budget-- && walk) {
      Record record;
      if (walk > COUNT || !contains(walk - 1) || !readRecord(walk, record) ||
          (record.next && !contains(record.next - 1))) return false;
      if (expired(raw, walk - 1)) {
        best = walk; walkNext = record.next; phase = SELECTED; return true;
      }
      walk = record.next;
    }
    if (!walk) { walking = false; phase = IDLE; }
    return true;
  }
  bool cancelWalk() {
    if (!walking || (phase != WALKING && phase != SELECTED)) return false;
    walk = walkNext = best = 0; walking = false; phase = IDLE; return true;
  }
  bool cancelSelect() {
    if (walking || (phase != SELECTING && phase != SELECTED)) return false;
    autoSparse = false; planned = 0; phase = IDLE; return true;
  }
  bool selected(uint16_t& id) const {
    if (phase != SELECTED || !best) return false;
    id = best - 1; return true;
  }
  bool prepareRemove() {
    if (phase != SELECTED || !best || !contains(best - 1)) return false;
    Record record, neighbor;
    if (!readRecord(best, record)) return false;
    if (record.prev) {
      if (!contains(record.prev - 1) || !readRecord(record.prev, neighbor) || neighbor.next != best) return false;
    } else if (head != best) return false;
    if (record.next && (!contains(record.next - 1) || !readRecord(record.next, neighbor) || neighbor.prev != best)) return false;
    index = best - 1; prev = record.prev; next = record.next; phase = REMOVE_READY; return true;
  }
  bool cancelRemove() {
    if (phase != REMOVE_READY) return false;
    phase = walking ? WALKING : (autoSparse ? SELECTED : IDLE); return true;
  }
  bool admitRemove() { if (phase != REMOVE_READY) return false; phase = REMOVE_PREV; return true; }
  bool finishRemove() {
    if (phase == REMOVE_PREV) {
      if (prev && !writeLink(prev, true, next)) return false;
      phase = REMOVE_NEXT;
    }
    if (phase != REMOVE_NEXT) return false;
    if (next && !writeLink(next, false, prev)) return false;
    if (!prev) head = next;
    setActive(index, false); --count;
    if (!count) { head = 0; nextSequence = 1; }
    if (walking) {
      walk = walkNext;
      if (walk) phase = WALKING;
      else { walking = false; phase = IDLE; }
    } else if (autoSparse) {
      if (!planned) { phase = FAULT; return false; }
      if (--planned) { scan = best = 0; bestSequence = 0; phase = SELECTING; }
      else { autoSparse = false; phase = IDLE; }
    } else phase = IDLE;
    return true;
  }
};
#endif
