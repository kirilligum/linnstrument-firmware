/* LinnStrument Dreamsequence additions, GPL-3.0. See licenses/README.md. */

// Encode into an erased bank. Program byte zero only after the remaining
// header and payload are verified. The owner must erase the inactive bank
// before reuse and keep the previously committed bank intact.
boolean dsNorHeaderEncode(const DsNorHeader& header, uint32_t bankSize, byte* output, uint16_t size) {
  if (!output || size != DS_NOR_HEADER_BYTES || bankSize < DS_NOR_HEADER_BYTES ||
      header.length > bankSize - DS_NOR_HEADER_BYTES) return false;
  output[0] = 0xff;
  memcpy(output + 1, "DSN1", 4);
  output[5] = 1;
  output[6] = output[7] = 0;
  dsStorePut32(output + 8, header.generation);
  dsStorePut32(output + 12, header.length);
  dsStorePut32(output + 16, header.payloadCrc);
  dsStorePut32(output + 20, ~dsStoreCrc(0xffffffffu, output + 1, 19));
  return true;
}

// EMPTY describes only the header, not the payload's erase state. Header
// validation does not verify the payload or establish bank ownership.
DsNorHeaderStatus dsNorHeaderInspect(const byte* input, uint16_t size, uint32_t bankSize, DsNorHeader& header) {
  if (!input || size != DS_NOR_HEADER_BYTES || bankSize < DS_NOR_HEADER_BYTES) return DS_NOR_HEADER_CORRUPT;
  if (input[0] == 0xff) {
    for (byte i = 1; i < DS_NOR_HEADER_BYTES; ++i)
      if (input[i] != 0xff) return DS_NOR_HEADER_UNCOMMITTED;
    return DS_NOR_HEADER_EMPTY;
  }
  if (input[0] != 0xa5 || memcmp(input + 1, "DSN1", 4) || input[5] != 1 || input[6] || input[7] ||
      dsStoreGet32(input + 20) != ~dsStoreCrc(0xffffffffu, input + 1, 19)) return DS_NOR_HEADER_CORRUPT;
  DsNorHeader decoded = {dsStoreGet32(input + 8), dsStoreGet32(input + 12), dsStoreGet32(input + 16)};
  if (decoded.length > bankSize - DS_NOR_HEADER_BYTES) return DS_NOR_HEADER_CORRUPT;
  header = decoded;
  return DS_NOR_HEADER_COMMITTED;
}
