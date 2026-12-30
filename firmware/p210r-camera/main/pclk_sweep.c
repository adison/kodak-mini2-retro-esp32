#include <string.h>
#include "pclk_sweep.h"

pclk_setting_t pclk_sweep_decode(uint32_t setting)
{
    const pclk_setting_t p = {.invert = (uint8_t)((setting >> 2) & 1u), .delay = (uint8_t)(setting & 3u)};
    return p;
}

void pclk_sweep_init(pclk_sweep_t *s, uint32_t per_setting, uint32_t settle, uint32_t rounds)
{
    memset(s, 0, sizeof(*s));
    s->per_setting = per_setting ? per_setting : 1;
    s->settle = settle;
    s->rounds = rounds;
    s->skip = settle;
    s->done = rounds == 0;
}

uint32_t pclk_sweep_current(const pclk_sweep_t *s)
{
    const uint32_t round = s->step / PCLK_SWEEP_SETTINGS, i = s->step % PCLK_SWEEP_SETTINGS;
    return (round & 1u) ? PCLK_SWEEP_SETTINGS - 1 - i : i;
}

pclk_sweep_end_t pclk_sweep_frame(pclk_sweep_t *s, pclk_frame_t f)
{
    pclk_sweep_end_t e = {0};
    if (s->done) {
        return e;
    }
    if (s->skip) {
        s->skip--;
        return e;
    }
    s->cur.frames++;
    s->cur.slip += f == PCLK_FRAME_SLIP;
    s->cur.swapped += f == PCLK_FRAME_SWAPPED;
    if (s->cur.frames < s->per_setting) {
        return e;
    }
    e.ended = true;
    e.setting = pclk_sweep_current(s);
    e.round = s->step / PCLK_SWEEP_SETTINGS;
    e.count = s->cur;
    pclk_count_t *t = &s->total[e.setting];
    t->frames += s->cur.frames, t->slip += s->cur.slip, t->swapped += s->cur.swapped;
    memset(&s->cur, 0, sizeof(s->cur));
    s->step++;
    s->skip = s->settle;
    s->done = s->step >= s->rounds * PCLK_SWEEP_SETTINGS;
    return e;
}
