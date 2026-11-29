/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

boolean dsPulseTimeBegin(DsPulseTimeInterval& interval, uint32_t start, uint32_t end,
  uint32_t phase, double fraction, double tempo, uint32_t maxPulses) {
  if (interval.active || phase >= 60000000u || !(fraction >= 0 && fraction < 1) ||
      !(tempo >= 1 && tempo <= 300) || !maxPulses) return false;
  uint32_t elapsed = end - start;
  if (elapsed > 0x7fffffffu) return false;
  double addition = (double)elapsed * tempo * 48.0 + fraction;
  uint64_t total = (uint64_t)addition + phase;
  uint64_t count = total / 60000000u;
  if (count > maxPulses || count > 0xffffffffu) return false;
  interval.initialPhase = phase;
  interval.initialFraction = fraction;
  interval.tempo = tempo;
  interval.start = start;
  interval.elapsed = elapsed;
  interval.next = 0;
  interval.count = (uint32_t)count;
  interval.active = true;
  return true;
}

boolean dsPulseTimeNext(DsPulseTimeInterval& interval, boolean& available, uint32_t& timestamp) {
  if (!interval.active || dsStoreOverlaps(&interval, sizeof(interval), &available, sizeof(available)) ||
      dsStoreOverlaps(&interval, sizeof(interval), &timestamp, sizeof(timestamp)) ||
      dsStoreOverlaps(&available, sizeof(available), &timestamp, sizeof(timestamp))) return false;
  if (interval.next >= interval.count) {
    interval.active = false;
    available = false;
    return true;
  }
  uint64_t threshold = (uint64_t)(interval.next + 1u) * 60000000u;
  double remaining = (double)(threshold - interval.initialPhase) - interval.initialFraction;
  double offset = remaining / (interval.tempo * 48.0);
  if (!(offset >= 0 && offset <= (double)interval.elapsed + 1.0)) return false;
  uint32_t microsOffset = offset >= interval.elapsed ? interval.elapsed : (uint32_t)offset;
  if (offset < interval.elapsed && (double)microsOffset < offset) ++microsOffset;
  // Floating-point division and the internal clock's multiply order can round
  // opposite ways at a boundary. Check the estimate against the clock itself.
  uint64_t at = interval.initialPhase +
    (uint64_t)((double)microsOffset * interval.tempo * 48.0 + interval.initialFraction);
  if (at < threshold && microsOffset < interval.elapsed) ++microsOffset;
  if (microsOffset) {
    uint64_t before = interval.initialPhase +
      (uint64_t)((double)(microsOffset - 1u) * interval.tempo * 48.0 + interval.initialFraction);
    if (before >= threshold) --microsOffset;
  }
  at = interval.initialPhase +
    (uint64_t)((double)microsOffset * interval.tempo * 48.0 + interval.initialFraction);
  if (at < threshold || (microsOffset && interval.initialPhase +
      (uint64_t)((double)(microsOffset - 1u) * interval.tempo * 48.0 + interval.initialFraction) >= threshold))
    return false;
  ++interval.next;
  timestamp = interval.start + microsOffset;
  available = true;
  return true;
}
