/* Copyright 2026 Roger Linn Design. Licensed under Apache License 2.0. */
#include <stdarg.h>

static void lsFormatChar(LsFormatOutput& output, char value) {
  if (output.capacity && output.length < output.capacity - 1) output.data[output.length] = value;
  ++output.length;
}

int lsFormat(char* buffer, size_t capacity, const char* format, ...) {
  if ((!buffer && capacity) || !format) return -1;
  LsFormatOutput output = {buffer, capacity, 0};
  va_list arguments;
  va_start(arguments, format);
  boolean valid = true;
  while (*format && valid) {
    if (*format != '%') { lsFormatChar(output, *format++); continue; }
    ++format;
    if (*format == '%') { lsFormatChar(output, *format++); continue; }
    boolean left = false, zero = false, wide = false;
    if (*format == '-') { left = true; ++format; }
    if (*format == '0') { zero = true; ++format; }
    byte width = 0;
    while (*format >= '0' && *format <= '9') {
      unsigned next = (unsigned)width * 10 + (*format++ - '0');
      if (next > 32) { valid = false; break; }
      width = next;
    }
    if (!valid) break;
    if (*format == 'l') { wide = true; ++format; }
    char kind = *format;
    if (kind) ++format;
    if (kind == 's' && !wide) {
      const char* text = va_arg(arguments, const char*);
      if (!text) text = "(null)";
      size_t length = strlen(text);
      byte padding = width > length ? width - length : 0;
      if (!left) while (padding) { lsFormatChar(output, ' '); --padding; }
      while (*text) lsFormatChar(output, *text++);
      if (left) while (padding) { lsFormatChar(output, ' '); --padding; }
    }
    else if (kind == 'd' || kind == 'u') {
      boolean negative = false;
      unsigned long value;
      if (kind == 'd') {
        long signedValue = wide ? va_arg(arguments, long) : va_arg(arguments, int);
        negative = signedValue < 0;
        value = negative ? 0ul - (unsigned long)signedValue : (unsigned long)signedValue;
      }
      else value = wide ? va_arg(arguments, unsigned long) : va_arg(arguments, unsigned int);
      char digits[3 * sizeof(unsigned long)];
      byte count = 0;
      do { digits[count++] = '0' + value % 10; value /= 10; } while (value);
      byte padding = width > count + negative ? width - count - negative : 0;
      if (!left && !zero) while (padding) { lsFormatChar(output, ' '); --padding; }
      if (negative) lsFormatChar(output, '-');
      if (!left && zero) while (padding) { lsFormatChar(output, '0'); --padding; }
      while (count) lsFormatChar(output, digits[--count]);
      if (left) while (padding) { lsFormatChar(output, ' '); --padding; }
    }
    else valid = false;
  }
  va_end(arguments);
  if (capacity) buffer[output.length < capacity ? output.length : capacity - 1] = 0;
  if (!valid || output.length > INT_MAX) return -1;
  return output.length;
}
