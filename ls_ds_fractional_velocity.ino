/* Dreamsequence-derived experiment, GPL-3.0. See licenses/README.md. */
#include <float.h>

// Rounded binary64 multiplication for positive normal operands in the bounded
// dynamics calculation. Inputs and result significands include the hidden bit.
static void dsVelocityMultiply(uint64_t& significand, int& exponent, uint64_t factor, int factorExponent) {
  const uint64_t lowMask = UINT64_C(0xffffffff);
  uint64_t a0 = significand & lowMask, a1 = significand >> 32;
  uint64_t b0 = factor & lowMask, b1 = factor >> 32;
  uint64_t lowProduct = a0 * b0;
  uint64_t middle = a1 * b0 + (lowProduct >> 32);
  uint64_t upper = middle >> 32;
  middle = (middle & lowMask) + a0 * b1;
  uint64_t high = a1 * b1 + upper + (middle >> 32);
  uint64_t low = (middle << 32) | (lowProduct & lowMask);
  unsigned shift = (high & (UINT64_C(1) << 41)) ? 53 : 52;
  uint64_t rounded = (high << (64 - shift)) | (low >> shift);
  uint64_t remainder = low & ((UINT64_C(1) << shift) - 1);
  uint64_t halfway = UINT64_C(1) << (shift - 1);
  if (remainder > halfway || (remainder == halfway && (rounded & 1))) ++rounded;
  exponent += factorExponent + (shift == 53 ? 1 : 0);
  if (rounded == (UINT64_C(1) << 53)) { rounded >>= 1; ++exponent; }
  significand = rounded;
}

// Exact source-number to MIDI conversion for the no-ramp, no-modulation case.
// Other chord modes are intentionally outside this isolated experiment.
boolean dsVelocityUnramped(const double& dynamics, byte& velocity) {
  static_assert(sizeof(double) == sizeof(uint64_t) && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
                "requires binary64 doubles");
  uint64_t bits;
  memcpy(&bits, &dynamics, sizeof(bits));
  const uint64_t magnitude = bits & UINT64_C(0x7fffffffffffffff);
  if (((bits >> 63) && magnitude) || magnitude > UINT64_C(0x4059000000000000)) return false;
  if (magnitude <= UINT64_C(0x3fe0000000000000)) { velocity = 0; return true; }
  uint64_t significand = (magnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
  int exponent = (int)(magnitude >> 52) - 1023;
  dsVelocityMultiply(significand, exponent, UINT64_C(0x00147ae147ae147b), -7);
  dsVelocityMultiply(significand, exponent, UINT64_C(0x001fc00000000000), 6);
  velocity = exponent < 0 ? 0 : (byte)(significand >> (52 - exponent));
  return true;
}

boolean dsChordDynamicsParts(const double& value, byte& integral, boolean& fractional);

// Adds a bounded integer modulation amount to a binary64 value using integer
// arithmetic, then clamps to the dynamics range. Output is not touched on error.
boolean dsVelocityAddModulation(const double& input, int16_t delta, double& output) {
  byte integral;
  boolean fractional;
  if (!dsChordDynamicsParts(input, integral, fractional)) return false;
  int whole = (int)integral + delta;
  uint64_t result = 0;
  if (whole >= 100) result = UINT64_C(0x4059000000000000);
  else if (whole >= 0) {
    uint64_t bits;
    memcpy(&bits, &input, sizeof(bits));
    bits &= UINT64_C(0x7fffffffffffffff);
    uint64_t fractionSignificand = 0;
    int fractionExponent = 0;
    if (fractional && integral == 0) {
      if (whole == 0) { memcpy(&output, &bits, sizeof(bits)); return true; }
      unsigned field = (unsigned)(bits >> 52);
      if (field) {
        fractionSignificand = (bits & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
        fractionExponent = (int)field - 1023;
      }
      // A subnormal contribution is too small to change an integer >= 1.
    } else if (fractional) {
      unsigned exponent = (unsigned)(bits >> 52) - 1023;
      unsigned shift = 52 - exponent;
      uint64_t remainder = (bits & UINT64_C(0x000fffffffffffff)) & ((UINT64_C(1) << shift) - 1);
      unsigned highest = 63u - (unsigned)__builtin_clzll(remainder);
      fractionSignificand = remainder << (52 - highest);
      fractionExponent = (int)highest - (int)shift;
    }
    if (!whole) {
      if (fractionSignificand)
        result = ((uint64_t)(fractionExponent + 1023) << 52) | (fractionSignificand & UINT64_C(0x000fffffffffffff));
    } else {
      unsigned exponent = 31u - (unsigned)__builtin_clz((unsigned)whole);
      uint64_t significand = (uint64_t)whole << (52 - exponent);
      if (fractionSignificand) {
        unsigned shift = exponent - fractionExponent;
        if (shift <= 53) {
          significand += fractionSignificand >> shift;
          uint64_t remainder = fractionSignificand & ((UINT64_C(1) << shift) - 1);
          uint64_t halfway = UINT64_C(1) << (shift - 1);
          if (remainder > halfway || (remainder == halfway && (significand & 1))) ++significand;
          if (significand == (UINT64_C(1) << 53)) { significand >>= 1; ++exponent; }
        }
      }
      result = ((uint64_t)(exponent + 1023) << 52) | (significand & UINT64_C(0x000fffffffffffff));
    }
  }
  memcpy(&output, &result, sizeof(result));
  return true;
}


boolean dsChordDynamicsParts(const double& value, byte& integral, boolean& fractional) {
  static_assert(sizeof(double) == sizeof(uint64_t) && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
                "requires binary64 doubles");
  uint64_t bits;
  memcpy(&bits, &value, sizeof(bits));
  const uint64_t magnitude = bits & UINT64_C(0x7fffffffffffffff);
  if (((bits >> 63) && magnitude) || magnitude > UINT64_C(0x4059000000000000)) return false;
  const unsigned exponent = (unsigned)(magnitude >> 52);
  if (exponent < 1023) {
    integral = 0;
    fractional = magnitude != 0;
    return true;
  }
  const unsigned shift = 1075u - exponent;
  const uint64_t mantissa = (magnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
  integral = (byte)(mantissa >> shift);
  fractional = (mantissa & ((UINT64_C(1) << shift) - 1u)) != 0;
  return true;
}


static void dsVelocityShiftJam(uint64_t& value, unsigned shift) {
  if (!shift) return;
  if (shift >= 64) { value = value ? 1 : 0; return; }
  uint64_t dropped = value & ((UINT64_C(1) << shift) - 1);
  value = (value >> shift) | (dropped != 0);
}

static boolean dsVelocityAddRamp(uint64_t& left, int& leftExponent, uint64_t right, int rightExponent, boolean subtract) {
  if (subtract && (rightExponent > leftExponent || (rightExponent == leftExponent && right >= left))) return false;
  if (!subtract && rightExponent > leftExponent) {
    uint64_t old = left; left = right; right = old;
    int oldExponent = leftExponent; leftExponent = rightExponent; rightExponent = oldExponent;
  }
  uint64_t wideLeft = left << 3, wideRight = right << 3;
  dsVelocityShiftJam(wideRight, (unsigned)(leftExponent - rightExponent));
  uint64_t sum = subtract ? wideLeft - wideRight : wideLeft + wideRight;
  if (!sum) return false;
  if (sum & (UINT64_C(1) << 56)) { dsVelocityShiftJam(sum, 1); ++leftExponent; }
  while (!(sum & (UINT64_C(1) << 55))) { sum <<= 1; --leftExponent; }
  uint64_t rounded = sum >> 3;
  byte remainder = sum & 7;
  if (remainder > 4 || (remainder == 4 && (rounded & 1))) ++rounded;
  if (rounded == (UINT64_C(1) << 53)) { rounded >>= 1; ++leftExponent; }
  left = rounded;
  return true;
}

boolean dsVelocitySequenceFractional(const double& dynamics, const double& accent, boolean downbeat, byte& velocity) {
  uint64_t bits, accentBits;
  memcpy(&bits, &dynamics, sizeof(bits));
  memcpy(&accentBits, &accent, sizeof(accentBits));
  uint64_t magnitude = bits & UINT64_C(0x7fffffffffffffff);
  uint64_t accentMagnitude = accentBits & UINT64_C(0x7fffffffffffffff);
  if (((bits >> 63) && magnitude) || magnitude > UINT64_C(0x4059000000000000) ||
      accentMagnitude > UINT64_C(0x4059000000000000)) return false;
  if (magnitude <= UINT64_C(0x3fd0000000000000)) { velocity = 0; return true; }
  uint64_t base = (magnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
  int baseExponent = (int)(magnitude >> 52) - 1023;
  dsVelocityMultiply(base, baseExponent, UINT64_C(0x00147ae147ae147b), -7);
  if (downbeat && accentMagnitude > UINT64_C(0x3c80000000000000)) {
    uint64_t factor = (accentMagnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
    int factorExponent = (int)(accentMagnitude >> 52) - 1023;
    dsVelocityMultiply(factor, factorExponent, UINT64_C(0x00147ae147ae147b), -7);
    uint64_t term = base;
    int termExponent = baseExponent;
    dsVelocityMultiply(term, termExponent, factor, factorExponent);
    if (!dsVelocityAddRamp(base, baseExponent, term, termExponent, (accentBits >> 63) != 0)) { velocity = 0; return true; }
  }
  if (baseExponent >= 0) { velocity = 127; return true; }
  dsVelocityMultiply(base, baseExponent, UINT64_C(0x001fc00000000000), 6);
  velocity = baseExponent < 0 ? 0 : (byte)(base >> (52 - baseExponent));
  return true;
}

boolean dsVelocitySequenceIntegerAccent(const double& dynamics, int accent, boolean downbeat, byte& velocity) {
  if (accent < -100 || accent > 100) return false;
  unsigned magnitude = accent < 0 ? (unsigned)-accent : (unsigned)accent;
  uint64_t bits = 0;
  if (magnitude) {
    unsigned exponent = 31u - (unsigned)__builtin_clz(magnitude);
    bits = ((uint64_t)(exponent + 1023) << 52) |
      ((uint64_t)(magnitude - (1u << exponent)) << (52 - exponent));
    if (accent < 0) bits |= UINT64_C(0x8000000000000000);
  }
  double encoded;
  memcpy(&encoded, &bits, sizeof(encoded));
  return dsVelocitySequenceFractional(dynamics, encoded, downbeat, velocity);
}

// Decode a bounded signed percentage without floating-point arithmetic in playback.
boolean dsSignedPercentParts(const double& value, int8_t& integral, boolean& fractional) {
  uint64_t bits;
  memcpy(&bits, &value, sizeof(bits));
  uint64_t magnitude = bits & UINT64_C(0x7fffffffffffffff);
  double positive;
  memcpy(&positive, &magnitude, sizeof(positive));
  byte whole;
  if (!dsChordDynamicsParts(positive, whole, fractional)) return false;
  integral = (bits >> 63) ? -(int)whole : whole;
  return true;
}

static void dsVelocityRatio(byte numerator, byte denominator, uint64_t& significand, int& exponent) {
  unsigned scaledNumerator = numerator;
  exponent = 0;
  while (scaledNumerator < denominator) { scaledNumerator <<= 1; --exponent; }
  unsigned shift = 52 - exponent;
  uint64_t dividend = (uint64_t)numerator << shift;
  significand = dividend / denominator;
  uint64_t remainder = dividend % denominator;
  if (2 * remainder > denominator || (2 * remainder == denominator && (significand & 1))) ++significand;
  if (significand == (UINT64_C(1) << 53)) { significand >>= 1; ++exponent; }
}

boolean dsVelocityRampedFractional(const double& dynamics, const double& ramp, byte ordinal, byte span, byte& velocity) {
  uint64_t bits, rampBits;
  memcpy(&bits, &dynamics, sizeof(bits));
  memcpy(&rampBits, &ramp, sizeof(rampBits));
  uint64_t magnitude = bits & UINT64_C(0x7fffffffffffffff);
  uint64_t rampMagnitude = rampBits & UINT64_C(0x7fffffffffffffff);
  if (((bits >> 63) && magnitude) || magnitude > UINT64_C(0x4059000000000000) ||
      rampMagnitude > UINT64_C(0x4059000000000000) || !span || span > 63 || ordinal > span) return false;
  if (magnitude <= UINT64_C(0x3fd0000000000000)) { velocity = 0; return true; }
  uint64_t base = (magnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
  int baseExponent = (int)(magnitude >> 52) - 1023;
  dsVelocityMultiply(base, baseExponent, UINT64_C(0x00147ae147ae147b), -7);
  // At this bound the largest possible contribution is far below half an ULP
  // of the base, including after the two intermediate multiplications.
  if (rampMagnitude > UINT64_C(0x3c80000000000000) && ordinal) {
    uint64_t rampSignificand = (rampMagnitude & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000);
    int rampExponent = (int)(rampMagnitude >> 52) - 1023;
    uint64_t term = base;
    int termExponent = baseExponent;
    dsVelocityMultiply(term, termExponent, rampSignificand, rampExponent);
    dsVelocityMultiply(term, termExponent, UINT64_C(0x00147ae147ae147b), -7);
    uint64_t ratio; int ratioExponent;
    dsVelocityRatio(ordinal, span, ratio, ratioExponent);
    dsVelocityMultiply(term, termExponent, ratio, ratioExponent);
    if (!dsVelocityAddRamp(base, baseExponent, term, termExponent, (rampBits >> 63) != 0)) { velocity = 0; return true; }
  }
  if (baseExponent >= 0) { velocity = 127; return true; }
  dsVelocityMultiply(base, baseExponent, UINT64_C(0x001fc00000000000), 6);
  velocity = baseExponent < 0 ? 0 : (byte)(base >> (52 - baseExponent));
  return true;
}

