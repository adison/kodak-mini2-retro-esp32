/*
 * Phased LED check run (CONFIG_P210R_PROBE_PHASED). Each phase holds one
 * protocol state for 10 s and shows on the Mosaico screen what the blue LED
 * is expected to do, so the user can note the real LED per phase.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef bool (*phase_wait_fn)(int64_t until_ms);   /* returns false if the link closed */

void screen_status(uint16_t bg, const char *title, const char *l1, const char *l2);
void phases_run(uint32_t handle, int64_t open_ms, phase_wait_fn wait_until);
