/* Host harness: reads lines "r <ms> <dwell>" (reset) or "t <ms> <0|1>" (read) from stdin,
 * prints the time of every tap, one per line. */
#include <stdio.h>
#include "tap_filter.h"

int main(void)
{
    tap_filter_t f = {0};
    char op;
    long long t, v;
    while (scanf(" %c %lld %lld", &op, &t, &v) == 3) {
        if (op == 'r') {
            tap_filter_reset(&f, t, (uint32_t)v);
        } else if (tap_filter_feed(&f, v != 0, t)) {
            printf("%lld\n", t);
        }
    }
    return 0;
}
