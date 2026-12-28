#include <stdarg.h>
#include <stdio.h>
#include <inttypes.h>
#include "esp_timer.h"
#include "probe_log.h"

int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

void log_line(const char *kind, const char *fmt, ...)
{
    va_list ap;
    printf("P210R,%" PRId64 ",%s,", now_ms(), kind);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

void log_hex(const char *kind, const uint8_t *data, uint16_t len)
{
    printf("P210R,%" PRId64 ",%s,%u,", now_ms(), kind, len);
    for (uint16_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
    }
    printf("\n");
    fflush(stdout);
}
