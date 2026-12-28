/*
 * Minimal text display for the ESP-Mosaico 2.16" 480x480 QSPI AMOLED (CO5300).
 * Pins per Espressif's ESP-Mosaico user guide; V1.0 and V1.2 swap LCD_SCL/LCD_RST.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DISP_LINES 12           /* 480 px / 40 px per text line */
#define DISP_COLS  16           /* 480 px / 30 px per character */

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

bool display_init(void);                                       /* false if the panel did not come up */
void display_screen(uint16_t bg, const char *const lines[], int n);  /* full redraw */
void display_line(int line, uint16_t bg, const char *text);    /* redraw one 40 px band */
