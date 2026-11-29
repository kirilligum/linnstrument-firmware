/*
Copyright 2026 Roger Linn Design (https://www.rogerlinndesign.com)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/
// Host stand-in for DueFlashStorage: a RAM array that behaves like erased flash (0xFF) until written.
#ifndef LINN_TESTS_DUEFLASHSTORAGE_H
#define LINN_TESTS_DUEFLASHSTORAGE_H

#include "Arduino.h"
#include "../../libraries/DueFlashStorage/src/DueFlashStorageBounds.h"

// Add one lock region for the wider host settings layout. Keep the hardware
// size of the region following those settings available to Dreamsequence.
#define LINN_FAKE_FLASH_SIZE (262144u + 16384u)

class DueFlashStorage {
public:
  DueFlashStorage(uint32_t writableBytes = LINN_FAKE_FLASH_SIZE);
  byte read(uint32_t address);
  byte* readAddress(uint32_t address);
  boolean write(uint32_t address, byte value);
  boolean write(uint32_t address, byte* data, uint32_t length);
  boolean writeReservedPage(uint32_t address, const byte* data);
  // Fail one write after the requested number of successful writes, optionally
  // applying a prefix before returning failure.
  void failWriteAfter(int successfulWrites, uint32_t prefixBytes);
  void corruptWriteAfter(int successfulWrites);
  void erase();
  byte storage[LINN_FAKE_FLASH_SIZE];
private:
  boolean program(uint32_t address, const byte* data, uint32_t length);
  uint32_t writeLimit;
  int writesBeforeFailure;
  uint32_t failurePrefix;
  bool corruptSuccess;
};
// the sketch declares its own dueFlashStorage instance, as with the real library

#endif
