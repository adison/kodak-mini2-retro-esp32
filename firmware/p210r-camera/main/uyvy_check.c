#include "uyvy_check.h"

#define MIN_ACTIVITY_PER_PX 2u   /* average |diff| below this per pixel: row too flat to decide */
#define DARK_LEVEL 64u           /* flat-row level test: luma mean below this ... */
#define NEUTRAL_LO 96u           /* ... while chroma mean stays near 128 */
#define NEUTRAL_HI 160u

/* Flat rows (dark scenes, Exp 015d): decide by level instead of detail. A dark row has low Y
 * and near-neutral U/V; after a slip the two swap slots. Mid-grey flat rows stay undecided,
 * which is harmless: a slipped mid-grey row still looks grey. Returns 1 good, -1 bad, 0 unknown. */
static int level_vote(uint32_t chroma_mean, uint32_t luma_mean)
{
    if (luma_mean < DARK_LEVEL && chroma_mean >= NEUTRAL_LO && chroma_mean <= NEUTRAL_HI) {
        return 1;
    }
    if (chroma_mean < DARK_LEVEL && luma_mean >= NEUTRAL_LO && luma_mean <= NEUTRAL_HI) {
        return -1;
    }
    return 0;
}

static inline uint32_t ad(uint8_t a, uint8_t b) { return a > b ? (uint32_t)(a - b) : (uint32_t)(b - a); }

uyvy_check_t uyvy_check(const uint8_t *buf, uint32_t width, uint32_t height, uint32_t stride, uint32_t row_step)
{
    uyvy_check_t c = {.first_bad = UINT32_MAX};
    if (!buf || width < 8 || row_step == 0 || stride < width * 2) {
        return c;
    }
    const uint32_t macro = width / 2;   /* 4 bytes U Y0 V Y1 per 2 pixels */
    for (uint32_t y = 0; y < height; y += row_step) {
        const uint8_t *r = buf + (uint64_t)y * stride;
        uint32_t gy = 0, gc = 0, sc = 0, sy = 0;
        for (uint32_t m = 0; m + 1 < macro; m++) {
            const uint8_t *p = r + 4 * m;
            gc += ad(p[0], p[4]) + ad(p[2], p[6]);
            gy += ad(p[1], p[5]) + ad(p[3], p[7]);
            sc += p[0] + p[2];
            sy += p[1] + p[3];
        }
        const uint32_t n = 2 * (macro - 1);
        const int vote = gy + gc < MIN_ACTIVITY_PER_PX * width ? level_vote(sc / n, sy / n) : (gc > gy ? -1 : 1);
        if (vote == 0) {
            c.flat++;
        } else if (vote < 0) {
            if (c.bad++ == 0) {
                c.first_bad = y;
            }
        } else {
            c.good++;
        }
    }
    return c;
}

bool uyvy_frame_ok(const uyvy_check_t *c)
{
    return c->bad < 2;
}
