/*
 * PCLK sampling sweep (test run for the DVP byte-phase slips of Exp 015).
 * Cycles the 8 receive settings (PCLK edge x SC101IOT PCLK delay step 0-3) and counts,
 * per setting, how many checked frames were clean, had a slip, or were swapped whole.
 * Rules:
 *  - It only counts what the caller reports; it never judges a frame itself.
 *  - The first `settle` frames after every switch are not counted (they may straddle it).
 *  - Even rounds run settings 0..7, odd rounds 7..0, so slow scene drift hits all alike.
 *  - After the last round it reports done and ignores further frames.
 * Pure C, no ESP-IDF dependency (unit-tested on the host).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PCLK_SWEEP_SETTINGS 8

typedef struct {
    uint8_t invert;   /* 1: sample on the opposite PCLK edge */
    uint8_t delay;    /* SC101IOT PCLK delay step, 0-3 */
} pclk_setting_t;

typedef enum { PCLK_FRAME_OK, PCLK_FRAME_SLIP, PCLK_FRAME_SWAPPED } pclk_frame_t;

typedef struct {
    uint32_t frames, slip, swapped;
} pclk_count_t;

typedef struct {
    uint32_t per_setting, settle, rounds;
    uint32_t step, skip;                     /* step: index into the whole run (round * 8 + i) */
    pclk_count_t cur;                        /* current setting in the current round */
    pclk_count_t total[PCLK_SWEEP_SETTINGS];
    bool done;
} pclk_sweep_t;

typedef struct {
    bool ended;          /* a setting finished its share of this round */
    uint32_t setting;    /* the one that finished */
    uint32_t round;
    pclk_count_t count;  /* its counts in this round */
} pclk_sweep_end_t;

pclk_setting_t pclk_sweep_decode(uint32_t setting);            /* setting = invert * 4 + delay */
void pclk_sweep_init(pclk_sweep_t *s, uint32_t per_setting, uint32_t settle, uint32_t rounds);
uint32_t pclk_sweep_current(const pclk_sweep_t *s);            /* setting to apply now */
/* Counts one frame. When .ended is set the caller logs it and applies pclk_sweep_current()
 * (or its normal setting once s->done). */
pclk_sweep_end_t pclk_sweep_frame(pclk_sweep_t *s, pclk_frame_t f);
