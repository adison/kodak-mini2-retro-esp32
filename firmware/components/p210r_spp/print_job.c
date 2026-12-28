/*
 * P210R print job over SPP (confirmed in Exp 013). Every frame sent here was
 * observed from the iOS app; only the image bytes, their length and the job
 * token come from the caller (print_set_job()).
 */
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "probe_log.h"
#include "spp_tx.h"
#include "print_job.h"

#define KEEPALIVE_MS   3000
#define ACK_WAIT_MS    10000
#define JOB_TIMEOUT_MS 360000
#define MAX_RX_BODY    256


static const uint8_t HELLO_REPLY[8] = {0x64, 0x01, 0, 0, 0, 0, 0, 0};
static const uint8_t INFO_REPLY[8] = {0x02, 0x01, 0x03, 0, 0, 0, 0, 0};
static const uint8_t KEEPALIVE[8] = {0x03, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t START_HDR[8] = {0x05, 0x01, 0, 0, 0, 0, 0, 0x08};        /* copies = 1 */
static const uint8_t ACK_START[4] = {0x01, 0x05, 0x01, 0x00};
static const uint8_t BEGIN[8] = {0x07, 0, 0, 0, 0, 0, 0, 0};


typedef enum { ST_HELLO, ST_INFO, ST_READY, ST_ACK, ST_XFER, ST_DONE, ST_ABORT } state_t;

static StreamBufferHandle_t s_rx;
static volatile bool s_closed;
static state_t s_st;
static uint32_t s_sent;
static int64_t s_ack_deadline, s_done_ms;
static const char *s_abort = "";
static const uint8_t *s_job;
static uint32_t s_job_len;
static uint8_t s_start_body[8];            /* image length BE + job token BE */
static print_status_cb_t s_cb;

static void notify(print_stage_t stage, int a, int b, const char *text)
{
    if (s_cb) {
        const print_status_t st = {.stage = stage, .a = a, .b = b, .text = text};
        s_cb(&st);
    }
}

void print_set_status_cb(print_status_cb_t cb) { s_cb = cb; }

bool print_set_job(const uint8_t *jpeg, uint32_t len, uint32_t token)
{
    if (!jpeg || len == 0 || (len % 1024) != 0) {
        log_line("ERR", "print_set_job: length %" PRIu32 " must be a non-zero multiple of 1024", len);
        return false;
    }
    s_job = jpeg;
    s_job_len = len;
    const uint32_t f[2] = {len, token};
    for (int i = 0; i < 2; i++) {
        s_start_body[4 * i] = f[i] >> 24;
        s_start_body[4 * i + 1] = f[i] >> 16;
        s_start_body[4 * i + 2] = f[i] >> 8;
        s_start_body[4 * i + 3] = f[i];
    }
    log_line("JOB", "len=%" PRIu32 " token=%08" PRIx32, len, token);
    return true;
}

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
    notify(PRINT_ABORTED, 0, 0, why);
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

const char *print_error_name(int code)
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
    switch (h[1]) {
    case 1:
        if (s_st == ST_READY) {
            notify(PRINT_STARTING, 0, 0, NULL);
            if (send_small(START_HDR, s_start_body, sizeof(s_start_body))) {
                s_st = ST_ACK;
                s_ack_deadline = now_ms() + ACK_WAIT_MS;
            }
        }
        break;
    case 3: {
        notify(PRINT_PRINTING, blen >= 8 ? body[7] : -1, 0, NULL);
        break;
    }
    case 4:
        notify(PRINT_PRINTER_ERROR, h[2], 0, print_error_name(h[2]));
        break;
    case 5:
        abort_job("FATAL ERROR");
        break;
    case 6:
        s_st = ST_DONE;
        s_done_ms = now_ms();
        notify(PRINT_DONE, 0, 0, NULL);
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
    if (len == 0 || off > s_job_len || len > s_job_len - off) {
        abort_job("PULL RANGE");
        return;
    }
    uint8_t hdr[8] = {0x09, h[1], h[2], 0, len >> 24, len >> 16, len >> 8, len};
    log_line("TX_DATA", "off=%" PRIu32 " len=%" PRIu32 " hdr=%02x%02x%02x%02x", off, len, hdr[0], hdr[1], hdr[2], hdr[3]);
    if (!spp_tx_frame(hdr, s_job + off, len)) {
        abort_job("WRITE FAILED");
        return;
    }
    s_sent += len;
    notify(PRINT_SENDING, (int)s_sent, (int)s_job_len, NULL);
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
                notify(PRINT_SENDING, 0, (int)s_job_len, NULL);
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
    if (!s_job) {
        abort_job("NO JOB");
        return false;
    }
    static uint8_t buf[MAX_RX_BODY + 64];
    size_t have = 0;
    s_st = ST_HELLO;
    s_sent = 0;
    notify(PRINT_HANDSHAKE, 0, 0, NULL);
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
