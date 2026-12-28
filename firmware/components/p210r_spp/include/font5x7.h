/* 5x7 column-major ASCII font (0x20..0x5A), LSB = top row. */
#pragma once
#include <stdint.h>

const uint8_t *font5x7_glyph(char c);
