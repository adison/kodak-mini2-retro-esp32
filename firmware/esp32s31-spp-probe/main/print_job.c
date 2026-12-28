/*
 * Experiment 013: replay of the iOS print job (Exp 002) over SPP.
 * Every frame sent here was observed from the iOS app; the image is the exact
 * 36864-byte payload the iOS app sent (job/job.bin, git-ignored).
 */
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "display.h"
#include "phases.h"
#include "probe_log.h"
#include "spp_tx.h"
#include "print_job.h"

#define JOB_LEN        0x9000
#define KEEPALIVE_MS   3000
#define ACK_WAIT_MS    10000
#define JOB_TIMEOUT_MS 360000
#define MAX_RX_BODY    256

#ifdef CONFIG_P210R_PROBE_PRINT
extern const uint8_t job_start[] asm("_binary_job_bin_start");
extern const uint8_t job_end[] asm("_binary_job_bin_end");
#else
static const uint8_t job_start[1];   /* not embedded: print_run() aborts with JOB SIZE */
#define job_end job_start
#endif

static const uint8_t HELLO_REPLY[8] = {0x64, 0x01, 0, 0, 0, 0, 0, 0};
static const uint8_t INFO_REPLY[8] = {0x02, 0x01, 0x03, 0, 0, 0, 0, 0};
static const uint8_t KEEPALIVE[8] = {0x03, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t START_HDR[8] = {0x05, 0x01, 0, 0, 0, 0, 0, 0x08};        /* copies = 1 */
static const uint8_t START_BODY[8] = {0, 0, 0x90, 0, 0x07, 0x32, 0xe4, 0x8e}; /* len 0x9000 + iOS token */
static const uint8_t ACK_START[4] = {0x01, 0x05, 0x01, 0x00};
static const uint8_t BEGIN[8] = {0x07, 0, 0, 0, 0, 0, 0, 0};

#define ORANGE RGB565(170, 90, 0)
#define PURPLE RGB565(110, 0, 110)
#define GREEN  RGB565(0, 110, 0)
#define RED    RGB565(160, 0, 0)
#define GRAY   RGB565(40, 40, 40)

typedef enum { ST_HELLO, ST_INFO, ST_READY, ST_ACK, ST_XFER, ST_DONE, ST_ABORT } state_t;

static StreamBufferHandle_t s_rx;
static volatile bool s_closed;
static state_t s_st;
static uint32_t s_sent;
static int64_t s_ack_deadline, s_done_ms;
static const char *s_abort = "";

void print_init(void)
{
    s_rx = xStreamBufferCreate(2048, 1);
    configASSERT(s_rx);
}

void print_reset(void)
{
    xStreamBufferReset(s_rx);
    s_closed = false;
}

void print_on_rx(const uint8_t *data, uint16_t len)
{
    if (xStreamBufferSend(s_rx, data, len, 0) != len) {
        log_line("ERR", "rx stream overflow, dropped bytes");
    }
}

void print_on_close(void) { s_closed = true; }

static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void abort_job(const char *why)
{
    s_st = ST_ABORT;
    s_abort = why;
    log_line("ABORT", "reason=%s", why);
    screen_status(RED, "ABORTED", why, "SEE MAC LOG");
}

static bool send_small(const uint8_t hdr[8], const uint8_t *body, uint32_t n)
{
    log_hex("TX", hdr, 8);
    if (n) {
        log_hex("TX_BODY", body, n);
    }
    bool ok = spp_tx_frame(hdr, body, n);
    if (!ok) {
        abort_job("WRITE FAILED");
    }
    return ok;
}

static const char *error_name(int code)
{
    switch (code) {
    case 4: return "PAPER JAM";
    case 20: case 28: return "CHANGE CART";
    case 21: return "CHECK PAPER";
    case 22: return "INSERT CART";
    case 23: return "NO PAPER TRAY";
    case 40: return "REMOVE PHOTO";
    case 41: return "LOW BATTERY";
    case 45: return "WARMING UP";
    default: return "SEE LOG";
    }
}

static void on_status(const uint8_t *h, const uint8_t *body, uint32_t blen)
{
    char l1[24], l2[24];
    switch (h[1]) {
    case 1:
        if (s_st == ST_READY) {
            screen_status(ORANGE, "START PRINT", "SENT 05 COPIES 1", "WAIT ACK");
            if (send_small(START_HDR, START_BODY, sizeof(START_BODY))) {
                s_st = ST_ACK;
                s_ack_deadline = now_ms() + ACK_WAIT_MS;
            }
        }
        break;
    case 3: {
        int pass = blen >= 8 ? body[7] : -1;
        static const char *const NAMES[] = {"PASS Y", "PASS M", "PASS C", "PASS OVERCOAT"};
        snprintf(l1, sizeof(l1), "%s", (pass >= 0 && pass <= 3) ? NAMES[pass] : "PREPARING");
        snprintf(l2, sizeof(l2), "STAGE %d", pass);
        screen_status(PURPLE, "PRINTING", l1, l2);
        break;
    }
    case 4:
        snprintf(l1, sizeof(l1), "ERROR %d", h[2]);
        screen_status(RED, "PRINTER ERROR", l1, error_name(h[2]));
        break;
    case 5:
        abort_job("FATAL ERROR");
        break;
    case 6:
        s_st = ST_DONE;
        s_done_ms = now_ms();
        screen_status(GREEN, "PRINT DONE", "", "CLOSING");
        break;
    default:
        break;
    }
}

static void on_pull(const uint8_t *h, const uint8_t *body, uint32_t blen)
{
    if (s_st != ST_XFER || blen != 8) {
        abort_job("BAD PULL");
        return;
    }
    uint32_t off = be32(body), len = be32(body + 4);
    if (len == 0 || off > JOB_LEN || len > JOB_LEN - off) {
        abort_job("PULL RANGE");
        return;
    }
    uint8_t hdr[8] = {0x09, h[1], h[2], 0, len >> 24, len >> 16, len >> 8, len};
    log_line("TX_DATA", "off=%" PRIu32 " len=%" PRIu32 " hdr=%02x%02x%02x%02x", off, len, hdr[0], hdr[1], hdr[2], hdr[3]);
    if (!spp_tx_frame(hdr, job_start + off, len)) {
        abort_job("WRITE FAILED");
        return;
    }
    s_sent += len;
    char l1[24];
    snprintf(l1, sizeof(l1), "%" PRIu32 "/%d", s_sent, JOB_LEN);
    screen_status(ORANGE, "SENDING IMAGE", l1, "BYTES");
    log_line("TX_DATA_DONE", "sent=%" PRIu32, s_sent);
}

static void on_frame(const uint8_t *h, const uint8_t *body, uint32_t blen)
{
    uint8_t t = h[0];
    if (t == 0x64 && h[1] == 0 && s_st == ST_HELLO) {
        if (send_small(HELLO_REPLY, NULL, 0)) {
            s_st = ST_INFO;
        }
    } else if (t == 0x02) {          /* the iOS app answered every info frame */
        if (send_small(INFO_REPLY, NULL, 0) && s_st == ST_INFO) {
            s_st = ST_READY;
        }
    } else if (t == 0x04) {
        on_status(h, body, blen);
    } else if (t == 0x01) {
        if (s_st == ST_ACK) {
            if (memcmp(h, ACK_START, 4) != 0 || blen != 0) {
                abort_job("UNEXPECTED ACK");
            } else if (send_small(BEGIN, NULL, 0)) {
                s_st = ST_XFER;
                screen_status(ORANGE, "SENDING IMAGE", "0/36864", "BYTES");
            }
        }
    } else if (t == 0x08) {
        on_pull(h, body, blen);
    }
}

/* Splits the RX byte stream into PPVP frames. Returns false on a bad length. */
static bool parse_rx(uint8_t *buf, size_t *have)
{
    while (*have >= 8) {
        uint32_t blen = be32(buf + 4);
        if (blen > MAX_RX_BODY) {
            abort_job("RX DESYNC");
            return false;
        }
        if (*have < 8 + blen) {
            break;
        }
        on_frame(buf, buf + 8, blen);
        *have -= 8 + blen;
        memmove(buf, buf + 8 + blen, *have);
        if (s_st == ST_ABORT) {
            return false;
        }
    }
    return true;
}

bool print_run(void)
{
    if (job_end - job_start != JOB_LEN) {
        abort_job("JOB SIZE");
        return false;
    }
    static uint8_t buf[MAX_RX_BODY + 64];
    size_t have = 0;
    s_st = ST_HELLO;
    s_sent = 0;
    screen_status(GRAY, "PRINT REPLAY", "HANDSHAKE", "");
    int64_t t0 = now_ms(), next_ka = t0 + KEEPALIVE_MS;
    while (!s_closed && s_st != ST_ABORT) {
        have += xStreamBufferReceive(s_rx, buf + have, sizeof(buf) - have, pdMS_TO_TICKS(100));
        if (!parse_rx(buf, &have)) {
            break;
        }
        int64_t now = now_ms();
        if (s_st == ST_ACK && now > s_ack_deadline) {
            abort_job("NO ACK");
        } else if (s_st == ST_DONE && now > s_done_ms + 2000) {
            break;
        } else if (now > t0 + JOB_TIMEOUT_MS) {
            abort_job("TIMEOUT");
        } else if (s_st >= ST_READY && now >= next_ka) {
            send_small(KEEPALIVE, NULL, 0);
            next_ka = now + KEEPALIVE_MS;
        }
    }
    log_line("PRINT_END", "state=%d sent=%" PRIu32 " closed=%d abort=%s", s_st, s_sent, s_closed, s_abort);
    return s_st == ST_DONE;
}
