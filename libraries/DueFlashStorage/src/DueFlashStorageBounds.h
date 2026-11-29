/* DueFlashStorage range validation, Apache-2.0. */
#ifndef DUE_FLASH_STORAGE_BOUNDS_H
#define DUE_FLASH_STORAGE_BOUNDS_H
#include <stdint.h>

// Subtraction avoids wrapping on a malformed address or length.
static inline bool dueFlashWritableRange(uint32_t limit, uint32_t address, uint32_t length) {
  return length && address < limit && length <= limit - address;
}

const uint16_t DUE_FLASH_PAGE_BYTES = 256;

static inline bool dueFlashReservedPage(uint32_t protectedBytes, uint32_t bankBytes, uint32_t address) {
  return address >= protectedBytes && address % DUE_FLASH_PAGE_BYTES == 0 &&
    dueFlashWritableRange(bankBytes, address, DUE_FLASH_PAGE_BYTES);
}
#endif
