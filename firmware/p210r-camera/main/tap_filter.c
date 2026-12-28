#include "tap_filter.h"

void tap_filter_reset(tap_filter_t *f, int64_t now_ms, uint32_t dwell_ms)
{
    f->pressed = true;          /* the finger that changed the screen may still be down */
    f->armed = false;
    f->last_touch_ms = now_ms;
    f->ready_ms = now_ms + dwell_ms;
}

bool tap_filter_feed(tap_filter_t *f, bool touching, int64_t now_ms)
{
    if (!touching) {
        if (f->pressed && now_ms - f->last_touch_ms >= TAP_RELEASE_MS) {
            f->pressed = false;
            f->armed = true;
        }
        return false;
    }
    f->last_touch_ms = now_ms;
    if (f->pressed) {
        return false;           /* same press, or a missed read inside it */
    }
    f->pressed = true;
    return f->armed && now_ms >= f->ready_ms;
}
