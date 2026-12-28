#include <string.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include "driver/jpeg_encode.h"
#include "display.h"
#include "phases.h"
#include "probe_log.h"
#include "jpeg_normalize.h"
#include "jpeg_selftest.h"

#define W 640
#define H 1024
#define OUT_CAP (256 * 1024)
#define DUMP_BYTES 256

#ifndef CONFIG_P210R_JPEG_QUALITY
#define CONFIG_P210R_JPEG_QUALITY 97
#endif

/* Source pattern (captures/app_transactions/test-rgbw-640x1024.png): bands red, green,
 * blue, white of 256 rows each; 64x64 black squares at x 0..63, rows 128k..128k+63. */
static void source_rgb(int x, int y, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (x < 64 && (y % 128) < 64) {
        *r = *g = *b = 0;
        return;
    }
    static const uint8_t BANDS[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
    const uint8_t *c = BANDS[y / 256];
    *r = c[0];
    *g = c[1];
    *b = c[2];
}

/* Fills the encoder input with the source rotated 180 deg (what the iOS app sent).
 * JPEG_ENCODE_IN_FORMAT_RGB888 is FOURCC BGR24: bytes B, G, R per pixel. */
static void fill_rotated(uint8_t *buf)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t r, g, b;
            source_rgb(W - 1 - x, H - 1 - y, &r, &g, &b);
            uint8_t *p = buf + ((size_t)y * W + x) * 3;
            p[0] = b;
            p[1] = g;
            p[2] = r;
        }
    }
}

static void dump(const uint8_t *data, uint32_t len)
{
    static const char HEX[] = "0123456789abcdef";
    char line[DUMP_BYTES * 2 + 1];
    for (uint32_t off = 0; off < len; off += DUMP_BYTES) {
        uint32_t n = len - off < DUMP_BYTES ? len - off : DUMP_BYTES;
        for (uint32_t i = 0; i < n; i++) {
            line[2 * i] = HEX[data[off + i] >> 4];
            line[2 * i + 1] = HEX[data[off + i] & 15];
        }
        line[2 * n] = 0;
        log_line("JPEG", "%" PRIu32 ",%s", off, line);
    }
}

void jpeg_selftest_run(void)
{
    static const uint16_t GRAY = RGB565(40, 40, 40), RED = RGB565(160, 0, 0);
    screen_status(GRAY, "JPEG SELFTEST", "ENCODING", "NO PRINT");
    jpeg_encoder_handle_t enc = NULL;
    jpeg_encode_engine_cfg_t eng = {.timeout_ms = 2000};
    const jpeg_encode_memory_alloc_cfg_t in_cfg = {.buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER};
    const jpeg_encode_memory_alloc_cfg_t out_cfg = {.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER};
    size_t in_sz = 0, out_sz = 0;
    uint8_t *in = jpeg_alloc_encoder_mem(W * H * 3, &in_cfg, &in_sz);
    uint8_t *out = jpeg_alloc_encoder_mem(OUT_CAP, &out_cfg, &out_sz);
    esp_err_t e = (in && out) ? jpeg_new_encoder_engine(&eng, &enc) : ESP_ERR_NO_MEM;
    uint32_t len = 0;
    if (e == ESP_OK) {
        fill_rotated(in);
        jpeg_encode_cfg_t cfg = {
            .height = H,
            .width = W,
            .src_type = JPEG_ENCODE_IN_FORMAT_RGB888,
            .sub_sample = JPEG_DOWN_SAMPLING_YUV444,
            .image_quality = CONFIG_P210R_JPEG_QUALITY,
        };
        int64_t t0 = now_ms();
        e = jpeg_encoder_process(enc, &cfg, in, W * H * 3, out, out_sz, &len);
        log_line("JPEG_ENC", "status=%s len=%" PRIu32 " ms=%" PRId64 " quality=%d sub=444",
                 esp_err_to_name(e), len, now_ms() - t0, CONFIG_P210R_JPEG_QUALITY);
    } else {
        log_line("ERR", "jpeg setup failed: %s in=%p out=%p", esp_err_to_name(e), in, out);
    }
    uint8_t *norm = e == ESP_OK ? heap_caps_malloc(OUT_CAP, MALLOC_CAP_SPIRAM) : NULL;
    size_t nlen = norm ? jpeg_normalize(out, len, norm, OUT_CAP) : 0;
    size_t padded = nlen ? jpeg_pad_1k(norm, nlen, OUT_CAP) : 0;
    if (e == ESP_OK && !padded) {
        log_line("ERR", "jpeg_normalize failed (norm=%p len=%zu)", norm, nlen);
        e = ESP_FAIL;
    }
    if (e == ESP_OK) {
        dump(norm, padded);   /* iOS header layout: one DQT, one DHT, no COM */
        log_line("JPEG_DONE", "len=%zu padded=%zu raw_len=%" PRIu32, nlen, padded, len);
        screen_status(GRAY, "JPEG SELFTEST", "DUMPED", "SEE MAC LOG");
    } else {
        screen_status(RED, "JPEG SELFTEST", "FAILED", esp_err_to_name(e));
    }
    if (enc) {
        jpeg_del_encoder_engine(enc);
    }
    free(in);
    free(out);
    free(norm);
    log_line("DONE", "result=%s", e == ESP_OK ? "jpeg_dumped" : "jpeg_failed");
}
