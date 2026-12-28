#include <stdio.h>
#include <inttypes.h>
#include "esp_spp_api.h"
#include "display.h"
#include "probe_log.h"
#include "replies.h"
#include "phases.h"

#define PHASE_MS 10000

static const uint8_t KEEPALIVE[8] = {0x03, 0, 0, 0, 0, 0, 0, 0};

typedef struct {
    const char *id;         /* phase letter, also logged */
    const char *what;       /* protocol state */
    const char *expect;     /* expected blue LED, [GUESS] from Exp 010/011 */
    uint16_t bg;
} phase_t;

/* Colors avoid blue so the screen is not mistaken for the printer LED. */
static const phase_t PHASES[] = {
    {"A", "LINK UP NO REPLY", "BLUE OFF", RGB565(90, 90, 90)},
    {"B", "HELLO SENT INFO", "BLUE ON ?", RGB565(0, 120, 0)},
    {"C", "READY KEEPALIVE", "BLUE ON ?", RGB565(130, 0, 130)},
};

void screen_status(uint16_t bg, const char *title, const char *l1, const char *l2)
{
    const char *lines[] = {"", title, "", l1, "", l2};
    display_screen(bg, lines, 6);
}

static void show_phase(int i)
{
    const phase_t *p = &PHASES[i];
    char title[DISP_COLS + 1];
    snprintf(title, sizeof(title), "PHASE %s OF 3", p->id);
    const char *lines[] = {"", title, "", p->what, "", "EXPECT:", p->expect, "", "NOTE REAL LED"};
    display_screen(p->bg, lines, 9);
    log_line("PHASE", "id=%s state=%s expect=%s", p->id, p->what, p->expect);
}

static void show_clock(int i, int64_t start_ms, int64_t now)
{
    char buf[24];
    int left = (int)((start_ms + PHASE_MS - now + 999) / 1000);
    left = left < 0 ? 0 : (left > 99 ? 99 : left);
    snprintf(buf, sizeof(buf), "NEXT IN %2dS", left);
    display_line(10, PHASES[i].bg, buf);
}

/* Holds phase i for PHASE_MS, ticking the on-screen countdown; keepalives at the listed offsets. */
static bool hold_phase(int i, uint32_t handle, int64_t start_ms, phase_wait_fn wait_until,
                       const int *ka_ms, int n_ka)
{
    int next_ka = 0;
    for (int64_t t = start_ms; t < start_ms + PHASE_MS; t += 1000) {
        show_clock(i, start_ms, t);
        if (next_ka < n_ka && t - start_ms >= ka_ms[next_ka]) {
            log_hex("TX", KEEPALIVE, sizeof(KEEPALIVE));
            esp_err_t e = esp_spp_write(handle, sizeof(KEEPALIVE), (uint8_t *)KEEPALIVE);
            if (e != ESP_OK) {
                log_line("ERR", "keepalive write failed: %s", esp_err_to_name(e));
            }
            next_ka++;
        }
        if (!wait_until(t + 1000)) {
            return false;
        }
    }
    return true;
}

void phases_run(uint32_t handle, int64_t open_ms, phase_wait_fn wait_until)
{
    static const int KA_C[] = {1000, 6000};   /* keepalives 1 s and 6 s into phase C */
    show_phase(0);
    if (!hold_phase(0, handle, open_ms, wait_until, NULL, 0)) {
        return;
    }
    show_phase(1);
    replies_send(handle, "hello");
    if (!hold_phase(1, handle, open_ms + PHASE_MS, wait_until, NULL, 0)) {
        return;
    }
    show_phase(2);
    replies_send(handle, "info");
    hold_phase(2, handle, open_ms + 2 * PHASE_MS, wait_until, KA_C, 2);
}
