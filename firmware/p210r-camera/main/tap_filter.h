/*
 * Turns raw touch reads into taps, without double taps from one press.
 * Exp 017: one tap on PRINT also fired CONFIRM. The touch controller can miss
 * a read while the finger is still down, and the next read looked like a new
 * press. Three guards:
 *   1. release debounce: the finger counts as lifted only after TAP_RELEASE_MS with no touch;
 *   2. tap_filter_reset() (screen change) requires a release before the next tap;
 *   3. reset can add a dwell: presses that start before it ends are ignored.
 * Pure C, no ESP-IDF dependency (unit-tested on the host).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TAP_RELEASE_MS 90

typedef struct {
    bool pressed;          /* debounced finger state */
    bool armed;            /* a release has been seen since the last reset */
    int64_t last_touch_ms;
    int64_t ready_ms;      /* presses starting before this are ignored */
} tap_filter_t;

void tap_filter_reset(tap_filter_t *f, int64_t now_ms, uint32_t dwell_ms);
/* Feed one read. Returns true when a new tap starts; the tap position is the read position. */
bool tap_filter_feed(tap_filter_t *f, bool touching, int64_t now_ms);
