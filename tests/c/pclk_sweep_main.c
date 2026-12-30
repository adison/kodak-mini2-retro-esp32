/* Host harness: line "i <per_setting> <settle> <rounds>" starts a sweep, "f <0|1|2>" feeds a frame
 * (ok / slip / swapped), "t" prints the totals. Prints on every setting end:
 * "end <setting> <round> <frames> <slip> <swapped> <next> <done>"; totals: "tot <s> <frames> <slip> <swapped>". */
#include <stdio.h>
#include "pclk_sweep.h"

int main(void)
{
    pclk_sweep_t s;
    pclk_sweep_init(&s, 1, 0, 0);
    char op;
    while (scanf(" %c", &op) == 1) {
        unsigned a, b, c;
        if (op == 'i' && scanf("%u %u %u", &a, &b, &c) == 3) {
            pclk_sweep_init(&s, a, b, c);
        } else if (op == 'f' && scanf("%u", &a) == 1) {
            const pclk_sweep_end_t e = pclk_sweep_frame(&s, (pclk_frame_t)a);
            if (e.ended) {
                printf("end %u %u %u %u %u %u %d\n", (unsigned)e.setting, (unsigned)e.round, (unsigned)e.count.frames,
                       (unsigned)e.count.slip, (unsigned)e.count.swapped, (unsigned)pclk_sweep_current(&s), s.done);
            }
        } else if (op == 't') {
            for (unsigned i = 0; i < PCLK_SWEEP_SETTINGS; i++) {
                printf("tot %u %u %u %u\n", i, (unsigned)s.total[i].frames, (unsigned)s.total[i].slip,
                       (unsigned)s.total[i].swapped);
            }
        } else if (op == 'd' && scanf("%u", &a) == 1) {
            const pclk_setting_t p = pclk_sweep_decode(a);
            printf("dec %u %u\n", p.invert, p.delay);
        }
    }
    return 0;
}
