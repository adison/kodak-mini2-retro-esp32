/* Serial log helpers for the P210R SPP probe: lines "P210R,<ms>,<KIND>,..." */
#pragma once
#include <stdint.h>

int64_t now_ms(void);
void log_line(const char *kind, const char *fmt, ...);
void log_hex(const char *kind, const uint8_t *data, uint16_t len);
