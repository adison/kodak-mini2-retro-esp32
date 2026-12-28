/* Exp 013 glue: embedded iOS job (job/job.bin) + print status on the probe screen. */
#include <stdio.h>
#include "sdkconfig.h"
#include "display.h"
#include "phases.h"
#include "print_job.h"
#include "probe_print.h"

#ifdef CONFIG_P210R_PROBE_PRINT
extern const uint8_t job_start[] asm("_binary_job_bin_start");
extern const uint8_t job_end[] asm("_binary_job_bin_end");
#define IOS_TOKEN 0x0732e48eu     /* job token the iOS app used in Exp 002 */

static void on_status(const print_status_t *s)
{
    static const char *const PASS[] = {"PASS Y", "PASS M", "PASS C", "PASS OVERCOAT"};
    char l1[24];
    switch (s->stage) {
    case PRINT_HANDSHAKE: screen_status(RGB565(40, 40, 40), "PRINT REPLAY", "HANDSHAKE", ""); break;
    case PRINT_STARTING: screen_status(RGB565(170, 90, 0), "START PRINT", "SENT 05 COPIES 1", "WAIT ACK"); break;
    case PRINT_SENDING:
        snprintf(l1, sizeof(l1), "%d/%d", s->a, s->b);
        screen_status(RGB565(170, 90, 0), "SENDING IMAGE", l1, "BYTES");
        break;
    case PRINT_PRINTING:
        screen_status(RGB565(110, 0, 110), "PRINTING", (s->a >= 0 && s->a <= 3) ? PASS[s->a] : "PREPARING", "");
        break;
    case PRINT_PRINTER_ERROR:
        snprintf(l1, sizeof(l1), "ERROR %d", s->a);
        screen_status(RGB565(160, 0, 0), "PRINTER ERROR", l1, s->text);
        break;
    case PRINT_DONE: screen_status(RGB565(0, 110, 0), "PRINT DONE", "", "CLOSING"); break;
    case PRINT_ABORTED: screen_status(RGB565(160, 0, 0), "ABORTED", s->text, "SEE MAC LOG"); break;
    }
}

bool probe_print_run(void)
{
    print_set_status_cb(on_status);
    return print_set_job(job_start, (uint32_t)(job_end - job_start), IOS_TOKEN) && print_run();
}
#else
bool probe_print_run(void) { return false; }
#endif
