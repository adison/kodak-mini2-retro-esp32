/* Host harness: uyvy_check_main FILE WIDTH HEIGHT ROW_STEP -> prints "good bad flat ok" */
#include <stdio.h>
#include <stdlib.h>
#include "uyvy_check.h"

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "usage: %s FILE WIDTH HEIGHT ROW_STEP\n", argv[0]);
        return 2;
    }
    unsigned w = (unsigned)atoi(argv[2]), h = (unsigned)atoi(argv[3]), step = (unsigned)atoi(argv[4]);
    size_t n = (size_t)w * h * 2;
    uint8_t *buf = malloc(n);
    FILE *f = fopen(argv[1], "rb");
    if (!buf || !f || fread(buf, 1, n, f) != n) {
        fprintf(stderr, "cannot read %zu bytes from %s\n", n, argv[1]);
        return 2;
    }
    fclose(f);
    uyvy_check_t c = uyvy_check(buf, w, h, w * 2, step);
    printf("%u %u %u %d\n", c.good, c.bad, c.flat, uyvy_frame_ok(&c));
    free(buf);
    return 0;
}
