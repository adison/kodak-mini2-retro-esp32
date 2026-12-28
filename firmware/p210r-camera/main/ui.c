#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "bsp/display.h"
#include "bsp/button.h"
#include "font5x7.h"
#include "probe_log.h"
#include "cam.h"
#include "tap_filter.h"
#include "ui.h"

#define W CAM_LCD_W
#define H CAM_LCD_H
#define BAR 100
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

typedef struct { int x0, y0, x1, y1; } rect_t;
static const rect_t LEFT_BTN = {8, 300, 92, 420}, RIGHT_BTN = {388, 170, 472, 310};
/* Confirm screen: bottom-left / bottom-right, away from PRINT (RIGHT_BTN) on purpose */
static const rect_t CANCEL_BTN = {20, 380, 220, 460}, CONFIRM_BTN = {260, 380, 460, 460};
#define HIT_MARGIN 10

#define LIST_MAX 3
static const rect_t LIST_BTN[LIST_MAX] = {{60, 80, 420, 150}, {60, 170, 420, 240}, {60, 260, 420, 330}};

typedef enum { LAYOUT_BARS, LAYOUT_CONFIRM, LAYOUT_LIST } layout_t;
static int s_list_n;

static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_touch;
static SemaphoreHandle_t s_done;
static uint16_t *s_cam_buf, *s_lcd_buf;
static tap_filter_t s_tap;
static layout_t s_layout = LAYOUT_BARS;
static volatile bool s_key_clicked;

static void on_ai_click(void *button, void *ctx)
{
    s_key_clicked = true;   /* read and cleared by ui_poll() in the app task */
}

static bool on_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &woken);
    return woken == pdTRUE;
}

esp_err_t ui_init(void)
{
    bsp_display_config_t dc = BSP_DISPLAY_DEFAULT_CONFIG();
    esp_err_t r = bsp_display_new(&dc, &s_panel);
    s_done = xSemaphoreCreateBinary();
    const size_t sz = W * H * 2;
    const uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
    s_cam_buf = heap_caps_aligned_calloc(128, 1, sz, caps);
    s_lcd_buf = heap_caps_aligned_calloc(128, 1, sz, caps);
    if (r == ESP_OK && !(s_done && s_cam_buf && s_lcd_buf)) r = ESP_ERR_NO_MEM;
    const esp_lcd_panel_io_callbacks_t cbs = {.on_color_trans_done = on_done};
    if (r == ESP_OK) r = esp_lcd_panel_io_register_event_callbacks(bsp_display_get_panel_io(), &cbs, s_done);
    if (r == ESP_OK) r = bsp_touch_new(bsp_display_get_rotation(), &s_touch);
    button_handle_t btns[BSP_BUTTON_NUM] = {0};
    int n = 0;
    if (r == ESP_OK) r = bsp_iot_button_create(btns, &n, BSP_BUTTON_NUM);
    if (r == ESP_OK && n > BSP_BUTTON_AI) {
        r = iot_button_register_cb(btns[BSP_BUTTON_AI], BUTTON_SINGLE_CLICK, NULL, on_ai_click, NULL);
    }
    tap_filter_reset(&s_tap, now_ms(), 0);
    log_line("UI", "init=%s", esp_err_to_name(r));
    return r;
}

uint16_t *ui_camera_buffer(void) { return s_cam_buf; }

static inline uint16_t wire(uint16_t c) { return (uint16_t)((c << 8) | (c >> 8)); }

static void fill(rect_t r, uint16_t c)
{
    uint16_t w = wire(c);
    for (int y = r.y0; y < r.y1; y++) {
        for (int x = r.x0; x < r.x1; x++) {
            s_lcd_buf[y * W + x] = w;
        }
    }
}

static void text(int x, int y, int scale, uint16_t c, const char *s)
{
    uint16_t w = wire(c);
    for (; *s; s++, x += 6 * scale) {
        const uint8_t *g = font5x7_glyph(*s);
        for (int col = 0; col < 5; col++) {
            for (int row = 0; row < 7; row++) {
                if (!(g[col] & (1 << row))) continue;
                for (int dy = 0; dy < scale; dy++) {
                    for (int dx = 0; dx < scale; dx++) {
                        int px = x + col * scale + dx, py = y + row * scale + dy;
                        if (px >= 0 && px < W && py >= 0 && py < H) s_lcd_buf[py * W + px] = w;
                    }
                }
            }
        }
    }
}

static void centered(rect_t r, int scale, uint16_t c, const char *s)
{
    int tw = (int)strlen(s) * 6 * scale - scale, th = 7 * scale;
    text(r.x0 + (r.x1 - r.x0 - tw) / 2, r.y0 + (r.y1 - r.y0 - th) / 2, scale, c, s);
}

static void button(rect_t r, uint16_t bg, const char *label)
{
    fill(r, bg);
    int scale = (int)strlen(label) * 18 <= r.x1 - r.x0 - 6 ? 3 : 2;
    centered(r, scale, RGB(255, 255, 255), label);
}

/* camera image, dark side bars, status text and optional centre banner */
static void compose(const char *status, const char *banner)
{
    for (int i = 0; i < W * H; i++) {
        s_lcd_buf[i] = wire(s_cam_buf[i]);
    }
    fill((rect_t){0, 0, BAR, H}, RGB(20, 20, 20));
    fill((rect_t){W - BAR, 0, W, H}, RGB(20, 20, 20));
    if (status) centered((rect_t){0, 20, BAR, 60}, 2, RGB(220, 220, 220), status);
    if (banner) {
        fill((rect_t){BAR, 210, W - BAR, 270}, RGB(0, 0, 0));
        centered((rect_t){BAR, 210, W - BAR, 270}, 2, RGB(255, 255, 255), banner);
    }
}

static void draw(void);

void ui_show(const char *left_btn, const char *right_btn, const char *status, const char *banner)
{
    compose(status, banner);
    if (left_btn) button(LEFT_BTN, RGB(90, 90, 90), left_btn);
    if (right_btn) button(RIGHT_BTN, RGB(200, 40, 40), right_btn);
    s_layout = LAYOUT_BARS;
    draw();
}

void ui_show_confirm(const char *status, const char *question)
{
    compose(status, question);
    button(CANCEL_BTN, RGB(90, 90, 90), "CANCEL");
    button(CONFIRM_BTN, RGB(200, 40, 40), "CONFIRM");
    s_layout = LAYOUT_CONFIRM;
    draw();
}

void ui_show_list(const char *title, const char *const labels[], int n)
{
    fill((rect_t){0, 0, W, H}, RGB(0, 0, 0));
    centered((rect_t){0, 20, W, 60}, 3, RGB(255, 255, 255), title);
    s_list_n = n < LIST_MAX ? n : LIST_MAX;
    for (int i = 0; i < s_list_n; i++) {
        button(LIST_BTN[i], RGB(30, 90, 160), labels[i]);
    }
    button(CANCEL_BTN, RGB(90, 90, 90), "CANCEL");
    s_layout = LAYOUT_LIST;
    draw();
}

static void draw(void)
{
    esp_cache_msync(s_lcd_buf, W * H * 2, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    xSemaphoreTake(s_done, 0);
    if (esp_lcd_panel_draw_bitmap(s_panel, 0, 0, W, H, s_lcd_buf) == ESP_OK &&
        xSemaphoreTake(s_done, pdMS_TO_TICKS(500)) != pdTRUE) {
        log_line("ERR", "LCD transfer timeout");
    }
}

void ui_flush_input(uint32_t dwell_ms)
{
    s_key_clicked = false;
    tap_filter_reset(&s_tap, now_ms(), dwell_ms);
}

static bool hit(rect_t r, int x, int y)
{
    return x >= r.x0 - HIT_MARGIN && x < r.x1 + HIT_MARGIN && y >= r.y0 - HIT_MARGIN && y < r.y1 + HIT_MARGIN;
}

ui_hit_t ui_poll(void)
{
    if (s_key_clicked) {
        s_key_clicked = false;
        log_line("KEY", "AI click");
        return UI_HIT_KEY;
    }
    esp_lcd_touch_point_data_t pt[1] = {0};
    uint8_t n = 0;
    if (esp_lcd_touch_read_data(s_touch) != ESP_OK ||
        esp_lcd_touch_get_data(s_touch, pt, &n, 1) != ESP_OK) {
        return UI_HIT_NONE;
    }
    if (!tap_filter_feed(&s_tap, n > 0, now_ms())) {
        return UI_HIT_NONE;
    }
    const int x = pt[0].x, y = pt[0].y;
    log_line("TOUCH", "x=%d y=%d layout=%d", x, y, (int)s_layout);
    if (s_layout == LAYOUT_LIST) {
        for (int i = 0; i < s_list_n; i++) {
            if (hit(LIST_BTN[i], x, y)) return (ui_hit_t)(UI_HIT_ITEM0 + i);
        }
        return hit(CANCEL_BTN, x, y) ? UI_HIT_LEFT : UI_HIT_NONE;
    }
    if (s_layout == LAYOUT_CONFIRM) {   /* only the buttons themselves count */
        if (hit(CANCEL_BTN, x, y)) return UI_HIT_LEFT;
        if (hit(CONFIRM_BTN, x, y)) return UI_HIT_RIGHT;
        return UI_HIT_NONE;
    }
    if (x < BAR) return UI_HIT_LEFT;    /* bars: the whole bar counts */
    if (x >= W - BAR) return UI_HIT_RIGHT;
    return UI_HIT_NONE;
}
