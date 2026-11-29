#ifndef DS_RESTRICTED_EVENT_CODEC_H
#define DS_RESTRICTED_EVENT_CODEC_H

#include <stdint.h>

// Capacity experiment only: fixed target, Increment operation and Clamp mode.
// This does not encode the complete Dreamsequence event domain.
struct DsRestrictedEvent {
  int32_t increment;
  int16_t minimum;
  int16_t maximum;
  uint8_t probability;
};

static bool dsRestrictedEncode(const DsRestrictedEvent& event, uint8_t out[9]) {
  if (event.minimum < -9999 || event.minimum > -1 ||
      event.maximum < 1 || event.maximum > 9999 || event.probability > 100) {
    return false;
  }
  uint32_t value = static_cast<uint32_t>(event.increment);
  uint16_t low = static_cast<uint16_t>(event.minimum + 9999);
  uint16_t high = static_cast<uint16_t>(event.maximum - 1);
  out[0] = static_cast<uint8_t>(value);
  out[1] = static_cast<uint8_t>(value >> 8);
  out[2] = static_cast<uint8_t>(value >> 16);
  out[3] = static_cast<uint8_t>(value >> 24);
  out[4] = static_cast<uint8_t>(low);
  out[5] = static_cast<uint8_t>((low >> 8) | ((high & 3u) << 6));
  out[6] = static_cast<uint8_t>(high >> 2);
  out[7] = static_cast<uint8_t>((high >> 10) | ((event.probability & 15u) << 4));
  out[8] = static_cast<uint8_t>(event.probability >> 4);
  return true;
}

static bool dsRestrictedDecode(const uint8_t in[9], DsRestrictedEvent& out) {
  uint32_t value = static_cast<uint32_t>(in[0]) |
    (static_cast<uint32_t>(in[1]) << 8) |
    (static_cast<uint32_t>(in[2]) << 16) |
    (static_cast<uint32_t>(in[3]) << 24);
  uint16_t low = static_cast<uint16_t>(in[4] | ((in[5] & 63u) << 8));
  uint16_t high = static_cast<uint16_t>((in[5] >> 6) | (in[6] << 2) | ((in[7] & 15u) << 10));
  uint8_t probability = static_cast<uint8_t>((in[7] >> 4) | ((in[8] & 7u) << 4));
  if ((in[8] & 0xf8u) || low > 9998 || high > 9998 || probability > 100) {
    return false;
  }
  int64_t signedValue = value;
  if (value & 0x80000000u) signedValue -= INT64_C(4294967296);
  out.increment = static_cast<int32_t>(signedValue);
  out.minimum = static_cast<int16_t>(static_cast<int>(low) - 9999);
  out.maximum = static_cast<int16_t>(high + 1);
  out.probability = probability;
  return true;
}
#endif
