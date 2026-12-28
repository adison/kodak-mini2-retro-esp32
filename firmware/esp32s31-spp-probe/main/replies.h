/*
 * Fixed automatic replies to printer frames. Each rule fires at most once per
 * connection and only when its Kconfig switch is on. Every reply was observed
 * from an official app (Android static analysis or the iOS capture).
 */
#pragma once
#include <stdint.h>

#include <stdbool.h>

void replies_reset(void);
void replies_on_rx(uint32_t handle, const uint8_t *data, uint16_t len);

/* Deferred mode (phased run): a matching frame only marks the rule pending;
 * replies_send() sends it later. Returns true if the reply was written. */
void replies_set_deferred(bool deferred);
bool replies_send(uint32_t handle, const char *name);
