/* Host harness: jpeg_normalize_main IN OUT [pad] -> writes the normalized (and optionally padded) JPEG. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_normalize.h"

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s IN OUT [pad]\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("open in"); return 2; }
    static uint8_t in[1 << 20], out[1 << 20];
    size_t n = fread(in, 1, sizeof(in), f);
    fclose(f);
    size_t m = jpeg_normalize(in, n, out, sizeof(out));
    if (m == 0) { fprintf(stderr, "jpeg_normalize rejected the input\n"); return 1; }
    if (argc > 3 && strcmp(argv[3], "pad") == 0 && !(m = jpeg_pad_1k(out, m, sizeof(out)))) return 1;
    f = fopen(argv[2], "wb");
    if (!f) { perror("open out"); return 2; }
    fwrite(out, 1, m, f);
    fclose(f);
    return 0;
}
