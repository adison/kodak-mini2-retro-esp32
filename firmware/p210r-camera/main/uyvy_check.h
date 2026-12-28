/*
 * Detects DVP byte-phase errors in a UYVY frame. When the capture gains or
 * loses one byte mid-frame, every byte after that point is read one position
 * off, Y lands in the U/V slots, and the image turns green and magenta from
 * that row on (seen in Exp 015a).
 * Test per sampled row: luma changes more between neighbours than chroma, so
 * in a correct row the Y-to-Y difference is larger than the U-to-U plus
 * V-to-V difference. A shifted row reverses that.
 * Pure C, no ESP-IDF dependency (unit-tested on the host).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t good, bad, flat;   /* sampled rows: normal / phase-swapped / too flat to tell */
    uint32_t first_bad;         /* row index of the first swapped sampled row, UINT32_MAX if none */
} uyvy_check_t;

uyvy_check_t uyvy_check(const uint8_t *buf, uint32_t width, uint32_t height, uint32_t stride, uint32_t row_step);
/* true when at most one sampled row looks swapped. A slip normally runs to the end of the frame
 * (Exp 015b: 229 of 237), but short bands also occur, so two swapped rows already reject the frame.
 * Clean camera stills give 0 swapped rows (Exp 015a). */
bool uyvy_frame_ok(const uyvy_check_t *c);
