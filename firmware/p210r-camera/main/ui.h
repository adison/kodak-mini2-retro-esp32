/*
 * Screen + touch for the camera printer, drawn directly (no LVGL).
 * Layout on the 480x480 CO5300: image 280x448 in the middle (x 100..379),
 * left bar = status / secondary button, right bar = main button.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    UI_HIT_NONE, UI_HIT_LEFT, UI_HIT_RIGHT,
    UI_HIT_KEY,            /* AI button (GPIO7) click */
    UI_HIT_ITEM0 = 16,     /* list screen: item i is UI_HIT_ITEM0 + i */
} ui_hit_t;

esp_err_t ui_init(void);
uint16_t *ui_camera_buffer(void);          /* 480x480 RGB565 (native order) for cam_preview() */
/* Copies the camera buffer to the screen buffer, overlays bars and texts, then draws. */
void ui_show(const char *left_btn, const char *right_btn, const char *status, const char *banner);
ui_hit_t ui_poll(void);                    /* one event per new touch or AI-key click */
/* Print confirmation: CANCEL bottom-left (UI_HIT_LEFT), CONFIRM bottom-right (UI_HIT_RIGHT). */
void ui_show_confirm(const char *status, const char *question);
/* Printer list (up to 3 items, dark background); CANCEL bottom-left (UI_HIT_LEFT). */
void ui_show_list(const char *title, const char *const labels[], int n);
/* Call on every screen change: drops a pending AI-key click and ignores touches until the
 * finger is lifted, plus dwell_ms (see tap_filter.h). */
void ui_flush_input(uint32_t dwell_ms);
