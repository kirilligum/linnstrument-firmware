#include "DueFlashStorage.h"

DueFlashStorage::DueFlashStorage(uint32_t writableBytes) {
  writeLimit = writableBytes <= IFLASH1_SIZE ? writableBytes : IFLASH1_SIZE;
  uint32_t retCode;

  /* Initialize flash: 6 wait states for flash writing. */
  retCode = flash_init(FLASH_ACCESS_MODE_128, 6);
  if (retCode != FLASH_RC_OK) {
    _FLASH_DEBUG("Flash init failed\n");
  }
}

byte DueFlashStorage::read(uint32_t address) {
  return FLASH_START[address];
}
byte* DueFlashStorage::readAddress(uint32_t address) {
  return FLASH_START+address;
}

boolean DueFlashStorage::write(uint32_t address, byte value) {
  if (!dueFlashWritableRange(writeLimit, address, 1)) return false;
  return program(address, &value, 1);
}

boolean DueFlashStorage::write(uint32_t address, byte* data, uint32_t length) {
  if (!data || (address & 3u) || !dueFlashWritableRange(writeLimit, address, length)) return false;
  return program(address, data, length);
}

boolean DueFlashStorage::writeReservedPage(uint32_t address, const byte* data) {
  static_assert(DUE_FLASH_PAGE_BYTES == IFLASH1_PAGE_SIZE, "directory page width");
  if (!data || !dueFlashReservedPage(writeLimit, IFLASH1_SIZE, address)) return false;
  return program(address, data, DUE_FLASH_PAGE_BYTES);
}

boolean DueFlashStorage::program(uint32_t address, const byte* data, uint32_t length) {
  const uint32_t start = IFLASH1_ADDR + address;
  const uint32_t last = start + length - 1;
  if (flash_unlock(start, last, 0, 0) != FLASH_RC_OK) {
    _FLASH_DEBUG("Failed to unlock flash for write\n");
    return false;
  }
  if (flash_write(start, data, length, 1) != FLASH_RC_OK) {
    _FLASH_DEBUG("Flash write failed\n");
    return false;
  }
  if (flash_lock(start, last, 0, 0) != FLASH_RC_OK) {
    _FLASH_DEBUG("Failed to lock flash page\n");
    return false;
  }
  return true;
}
