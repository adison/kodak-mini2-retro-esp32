#include <stdbool.h>
#include <string.h>
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_spp_api.h"
#include "probe_log.h"
#include "replies.h"

#ifdef CONFIG_P210R_PROBE_HELLO_REPLY
#define IS_ENABLED_HELLO true
#else
#define IS_ENABLED_HELLO false
#endif
#ifdef CONFIG_P210R_PROBE_INFO_REPLY
#define IS_ENABLED_INFO true
#else
#define IS_ENABLED_INFO false
#endif

typedef struct {
    const char *name;
    bool enabled;
    uint8_t match_type;   /* PPVP type byte of the received frame */
    int match_p1;         /* required p1, or -1 for any */
    uint8_t reply[8];     /* fixed 8-byte PPVP header, no payload */
    bool sent;
    bool pending;         /* matched in deferred mode, not yet sent */
} reply_rule_t;

static reply_rule_t s_rules[] = {
    /* Printer hello 64 00 -> host 64 01 (Android d((byte)100, 1, 0, 0, null); Exp 010) */
    {"hello", IS_ENABLED_HELLO, 0x64, 0x00, {0x64, 0x01, 0, 0, 0, 0, 0, 0}, false, false},
    /* Printer info 02 .. -> host 02 01 03 00 (iOS app, Exp 002) */
    {"info", IS_ENABLED_INFO, 0x02, -1, {0x02, 0x01, 0x03, 0, 0, 0, 0, 0}, false, false},
};

#define N_RULES (sizeof(s_rules) / sizeof(s_rules[0]))

static bool s_deferred;

void replies_set_deferred(bool deferred) { s_deferred = deferred; }

void replies_reset(void)
{
    for (size_t i = 0; i < N_RULES; i++) {
        s_rules[i].sent = false;
        s_rules[i].pending = false;
    }
}

static bool write_rule(uint32_t handle, reply_rule_t *r)
{
    r->sent = true;
    r->pending = false;
    log_line("REPLY", "rule=%s", r->name);
    log_hex("TX", r->reply, sizeof(r->reply));
    esp_err_t e = esp_spp_write(handle, sizeof(r->reply), r->reply);
    if (e != ESP_OK) {
        log_line("ERR", "esp_spp_write(%s) failed: %s", r->name, esp_err_to_name(e));
        return false;
    }
    return true;
}

bool replies_send(uint32_t handle, const char *name)
{
    for (size_t i = 0; i < N_RULES; i++) {
        reply_rule_t *r = &s_rules[i];
        if (strcmp(r->name, name) != 0) {
            continue;
        }
        if (!r->pending) {
            log_line("REPLY_SKIP", "rule=%s enabled=%d sent=%d (no matching frame received)", name, r->enabled, r->sent);
            return false;
        }
        return write_rule(handle, r);
    }
    log_line("ERR", "unknown reply rule %s", name);
    return false;
}

void replies_on_rx(uint32_t handle, const uint8_t *data, uint16_t len)
{
    if (len < 8) {
        return;
    }
    for (size_t i = 0; i < N_RULES; i++) {
        reply_rule_t *r = &s_rules[i];
        if (!r->enabled || r->sent || r->pending || data[0] != r->match_type ||
            (r->match_p1 >= 0 && data[1] != r->match_p1)) {
            continue;
        }
        if (s_deferred) {
            r->pending = true;
            log_line("REPLY_PENDING", "rule=%s", r->name);
        } else {
            write_rule(handle, r);
        }
    }
}
