/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */
#ifndef LS_FONT_H
#define LS_FONT_H
#include <stdint.h>
struct Character {
  uint8_t width;
  uint8_t rows[8];
};
#endif
