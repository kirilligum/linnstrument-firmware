/* Dreamsequence integration, GPL-3.0. See licenses/README.md. */

#if defined(LINN_DESKTOP)
#include "tests/support/host_mock.h"
#endif

// Test the firmware queue and the shared UART before releasing mode ownership.
// The USB bridge can still have data to deliver to its host.
boolean dsMidiOutputDrained() {
  if (Device.serialMode || !midiOutQueue.empty() || !sysexOutQueue.empty()) return false;
#if defined(LINN_DESKTOP)
  const int capacity = 64;
#else
  const int capacity = SERIAL_BUFFER_SIZE - 1;
#endif
  if (Serial.availableForWrite() != capacity) return false;
#if defined(LINN_DESKTOP)
  boolean transmitterEmpty = host::serialTransmitterIdle();
#else
  boolean transmitterEmpty = UART->UART_SR & UART_SR_TXEMPTY;
#endif
  return transmitterEmpty;
}

boolean dsMidiDinOutputDrained() {
  return isMidiUsingDIN() && dsMidiOutputDrained();
}

