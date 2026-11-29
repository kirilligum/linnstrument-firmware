/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */
#ifndef LS_FORMAT_H
#define LS_FORMAT_H
#include <stddef.h>
struct LsFormatOutput {
  char* data;
  size_t capacity, length;
};
// Bounded formatter for the firmware's integer, string and percent formats.
int lsFormat(char* output, size_t capacity, const char* format, ...);
#endif
