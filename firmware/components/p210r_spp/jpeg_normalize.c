#include <string.h>
#include "jpeg_normalize.h"

#define MAX_TABLE_BYTES 1024   /* 4 DQT (8-bit) = 260 B; 4 DHT = 416 B */

typedef struct {
    const uint8_t *app0, *sof, *sos;
    size_t app0_len, sof_len, sos_len;
    uint8_t dqt[MAX_TABLE_BYTES], dht[MAX_TABLE_BYTES];
    size_t dqt_len, dht_len;
    size_t scan_off;
} parts_t;

static int append(uint8_t *dst, size_t *dst_len, const uint8_t *src, size_t n)
{
    if (*dst_len + n > MAX_TABLE_BYTES) {
        return 0;
    }
    memcpy(dst + *dst_len, src, n);
    *dst_len += n;
    return 1;
}

/* Walks the header up to and including SOS. Returns 1 on success. */
static int split(const uint8_t *in, size_t len, parts_t *p)
{
    if (len < 4 || in[0] != 0xFF || in[1] != 0xD8) {
        return 0;
    }
    size_t o = 2;
    while (o + 4 <= len) {
        if (in[o] != 0xFF) {
            return 0;
        }
        uint8_t m = in[o + 1];
        size_t seg = ((size_t)in[o + 2] << 8) | in[o + 3];
        if (seg < 2 || o + 2 + seg > len) {
            return 0;
        }
        const uint8_t *pay = in + o + 4;
        size_t n = seg - 2;
        if (m == 0xE0 && !p->app0) {
            p->app0 = pay, p->app0_len = n;
        } else if (m == 0xDB) {
            if (!append(p->dqt, &p->dqt_len, pay, n)) return 0;
        } else if (m == 0xC4) {
            if (!append(p->dht, &p->dht_len, pay, n)) return 0;
        } else if (m == 0xC0) {
            p->sof = pay, p->sof_len = n;
        } else if (m == 0xDA) {
            p->sos = pay, p->sos_len = n;
            p->scan_off = o + 2 + seg;
            return p->app0 && p->sof && p->dqt_len && p->dht_len;
        } else if (m == 0xFE || (m >= 0xE1 && m <= 0xEF) || m == 0xE0) {
            /* COM / other APPn / repeated APP0: dropped */
        } else {
            return 0;   /* DRI, progressive, arithmetic, ... are not supported */
        }
        o += 2 + seg;
    }
    return 0;
}

static size_t put_seg(uint8_t *out, size_t o, size_t cap, uint8_t m, const uint8_t *pay, size_t n)
{
    if (o + 4 + n > cap || n + 2 > 0xFFFF) {
        return 0;
    }
    out[o] = 0xFF, out[o + 1] = m;
    out[o + 2] = (uint8_t)((n + 2) >> 8), out[o + 3] = (uint8_t)(n + 2);
    memcpy(out + o + 4, pay, n);
    return o + 4 + n;
}

size_t jpeg_normalize(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap)
{
    static parts_t p;   /* 2 KiB of tables; not on the caller's stack */
    memset(&p, 0, sizeof(p));
    if (!split(in, in_len, &p)) {
        return 0;
    }
    size_t end = in_len;   /* last EOI, skipping any zero padding */
    while (end >= p.scan_off + 2 && !(in[end - 2] == 0xFF && in[end - 1] == 0xD9)) {
        end--;
    }
    if (end < p.scan_off + 2) {
        return 0;
    }
    size_t scan_len = end - 2 - p.scan_off;
    if (out_cap < 2) {
        return 0;
    }
    out[0] = 0xFF, out[1] = 0xD8;
    size_t o = 2;
    if (!(o = put_seg(out, o, out_cap, 0xE0, p.app0, p.app0_len))) return 0;
    if (!(o = put_seg(out, o, out_cap, 0xDB, p.dqt, p.dqt_len))) return 0;
    if (!(o = put_seg(out, o, out_cap, 0xC0, p.sof, p.sof_len))) return 0;
    if (!(o = put_seg(out, o, out_cap, 0xC4, p.dht, p.dht_len))) return 0;
    if (!(o = put_seg(out, o, out_cap, 0xDA, p.sos, p.sos_len))) return 0;
    if (o + scan_len + 2 > out_cap) {
        return 0;
    }
    memcpy(out + o, in + p.scan_off, scan_len);
    o += scan_len;
    out[o] = 0xFF, out[o + 1] = 0xD9;
    return o + 2;
}

size_t jpeg_pad_1k(uint8_t *buf, size_t len, size_t cap)
{
    size_t padded = (len + 1023) & ~(size_t)1023;
    if (padded > cap) {
        return 0;
    }
    memset(buf + len, 0, padded - len);
    return padded;
}
