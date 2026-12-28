/*
 * Fixed automatic replies to printer frames. Each rule fires at most once per
 * connection and only when its Kconfig switch is on. Every reply was observed
 * from an official app (Android static analysis or the iOS capture).
 */
#pragma once
#include <stdint.h>

void replies_reset(void);
void replies_on_rx(uint32_t handle, const uint8_t *data, uint16_t len);
