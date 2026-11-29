/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Since 2^32 = 1 mod UINT32_MAX, add the high and low words to
// find whether division needs one more unit than the high word.
static uint32_t dsStrumDivide(uint64_t value) {
  uint32_t high = value >> 32;
  return high + ((uint32_t)value >= UINT32_MAX - high);
}

static uint32_t dsStrumMultiply(uint32_t a, uint32_t b) {
  return dsStrumDivide((uint64_t)a * b);
}

static uint32_t dsStrumPower(uint32_t base, byte exponent) {
  uint32_t result = UINT32_MAX;
  while (exponent) {
    if (exponent & 1) result = dsStrumMultiply(result, base);
    exponent >>= 1;
    if (exponent) base = dsStrumMultiply(base, base);
  }
  return result;
}

// Normalized onset, scaled by UINT32_MAX. Each power needs at most six iterations.
boolean dsStrumOffset(byte count, byte ordinal, int curve, uint32_t& offset) {
  if (!count || count > 64 || ordinal >= count || curve < -100 || curve > 100) return false;
  if (count == 1 || !ordinal) { offset = 0; return true; }
  if (!curve) {
    offset = ((uint64_t)UINT32_MAX * ordinal) / count;
    return true;
  }
  byte magnitude = curve < 0 ? -curve : curve;
  // round(exp(-1/100) * UINT32_MAX)
  uint32_t q = dsStrumPower(4252231656u, magnitude);
  uint32_t denominator = UINT32_MAX - dsStrumPower(q, count - 1);
  uint32_t numerator = UINT32_MAX - dsStrumPower(q, ordinal);
  uint32_t ratio = ((uint64_t)numerator * UINT32_MAX) / denominator;
  if (curve > 0) ratio = dsStrumMultiply(ratio, dsStrumPower(q, count - 1 - ordinal));
  offset = ((uint64_t)ratio * (count - 1)) / count;
  return true;
}

// style: 0 simultaneous, 1 low to high, 2 high to low. Starting a new
// scheduler replaces any remaining onsets from the old one.
boolean dsStrumStart(DsStrumScheduler& strum, byte count, byte style, byte length,
                     int curve, uint16_t division, uint32_t now) {
  if (!count || count > 64 || style > 2 || !length || length > 15 ||
      curve < -100 || curve > 100 || !division || division > 1536) return false;
  memset(&strum, 0, sizeof(strum));
  strum.count = count;
  strum.style = style;
  strum.length = length;
  strum.curve = curve;
  strum.division = division;
  strum.deadline = now;
  strum.active = true;
  return true;
}

void dsStrumCancel(DsStrumScheduler& strum) { strum.active = false; }

boolean dsStrumNext(const DsStrumScheduler& strum, uint32_t now, byte& noteIndex) {
  if (!strum.active || (int32_t)(now - strum.deadline) < 0) return false;
  noteIndex = strum.style == 2 ? strum.count - 1 - strum.ordinal : strum.ordinal;
  return true;
}

// Acknowledge only after the onset is accepted. The current beat duration is
// captured for the next wait, not retroactively applied to an existing wait.
// Anchor deadlines to the prior deadline so late scans do not accumulate drift.
boolean dsStrumAcknowledge(DsStrumScheduler& strum, uint32_t now, uint32_t beatMicros) {
  static const byte numerators[15] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 3, 1};
  static const byte denominators[15] = {96, 64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 3, 4, 1};
  byte ignored;
  if (!dsStrumNext(strum, now, ignored) || beatMicros < 200000u || beatMicros > 60000000u) return false;
  if (++strum.ordinal == strum.count) { strum.active = false; return true; }
  if (!strum.style) { strum.deadline = now; return true; }
  uint32_t nextOffset;
  if (!dsStrumOffset(strum.count, strum.ordinal, strum.curve, nextOffset) || nextOffset < strum.previousOffset) return false;
  uint32_t divisor = 48u * denominators[strum.length - 1];
  uint64_t total = (uint64_t)beatMicros * strum.division * numerators[strum.length - 1];
  uint32_t speed = (total + divisor / 2) / divisor;
  uint64_t scaled = (uint64_t)speed * (nextOffset - strum.previousOffset) + strum.remainder;
  uint32_t wait = dsStrumDivide(scaled);
  strum.deadline += wait;
  strum.remainder = scaled - (uint64_t)wait * UINT32_MAX;
  strum.previousOffset = nextOffset;
  return true;
}
