#include <string.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_co5300.h"
#include "font5x7.h"
#include "probe_log.h"
#include "display.h"

/* ESP-Mosaico CoreBoard pins (user guide V1.0 / V1.2) */
#define PIN_D0   36
#define PIN_D1   51
#define PIN_D2   35
#define PIN_D3   9
#define PIN_CS   50
#ifdef CONFIG_P210R_MOSAICO_V1_0
#define PIN_SCL  44
#define PIN_RST  42
#else
#define PIN_SCL  42
#define PIN_RST  44
#endif
#define PIN_VCC_PW 60           /* VCC_3V3 / display supply, active-low. GPIO57 (POWER_SWITCH) is never touched. */

#define W 480
#define H 480
#define BAND_H 40               /* one text line: 8 rows x scale 5 */
#define SCALE 5

/* Driver default init with the window widened to the full 480 x 480 panel. */
static const co5300_lcd_init_cmd_t INIT_CMDS[] = {
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x35, (uint8_t[]){0x00}, 0, 10},
    {0x53, (uint8_t[]){0x20}, 1, 10},
    {0x51, (uint8_t[]){0xFF}, 1, 10},
    {0x63, (uint8_t[]){0xFF}, 1, 10},
    {0x2A, (uint8_t[]){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x11, (uint8_t[]){0x00}, 0, 60},
    {0x29, (uint8_t[]){0x00}, 0, 0},
};

static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_done;
static uint16_t *s_band;        /* W x BAND_H RGB565, DMA-capable */
static bool s_ok;

static bool on_trans_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_done, &woken);
    return woken == pdTRUE;
}

static uint16_t swap16(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }

bool display_init(void)
{
    gpio_config_t pw = {.pin_bit_mask = 1ULL << PIN_VCC_PW, .mode = GPIO_MODE_OUTPUT};
    if (gpio_config(&pw) != ESP_OK || gpio_set_level(PIN_VCC_PW, 0) != ESP_OK) {
        log_line("DISP", "error=vcc_pw_gpio");
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
    s_done = xSemaphoreCreateBinary();
    s_band = heap_caps_malloc(W * BAND_H * sizeof(uint16_t), MALLOC_CAP_DMA);
    if (!s_done || !s_band) {
        log_line("DISP", "error=no_memory");
        return false;
    }
    const spi_bus_config_t bus = CO5300_PANEL_BUS_QSPI_CONFIG(PIN_SCL, PIN_D0, PIN_D1, PIN_D2, PIN_D3,
                                                              W * BAND_H * sizeof(uint16_t));
    esp_lcd_panel_io_handle_t io = NULL;
    const esp_lcd_panel_io_spi_config_t io_cfg = CO5300_PANEL_IO_QSPI_CONFIG(PIN_CS, on_trans_done, NULL);
    const co5300_vendor_config_t vendor = {
        .init_cmds = INIT_CMDS,
        .init_cmds_size = sizeof(INIT_CMDS) / sizeof(INIT_CMDS[0]),
        .flags = {.use_qspi_interface = 1},
    };
    const esp_lcd_panel_dev_config_t dev = {
        .reset_gpio_num = PIN_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = (void *)&vendor,
    };
    esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e == ESP_OK) e = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io);
    if (e == ESP_OK) e = esp_lcd_new_panel_co5300(io, &dev, &s_panel);
    if (e == ESP_OK) e = esp_lcd_panel_reset(s_panel);
    if (e == ESP_OK) e = esp_lcd_panel_init(s_panel);
    if (e == ESP_OK) e = esp_lcd_panel_disp_on_off(s_panel, true);
    log_line("DISP", "init=%s scl=%d rst=%d", esp_err_to_name(e), PIN_SCL, PIN_RST);
    s_ok = (e == ESP_OK);
    return s_ok;
}

static void render_band(uint16_t bg, const char *text)
{
    uint16_t bgs = swap16(bg), fgs = swap16(RGB565(255, 255, 255));
    for (int i = 0; i < W * BAND_H; i++) {
        s_band[i] = bgs;
    }
    size_t n = text ? strlen(text) : 0;
    for (size_t ci = 0; ci < n && ci < DISP_COLS; ci++) {
        const uint8_t *g = font5x7_glyph(text[ci]);
        for (int col = 0; col < 5; col++) {
            for (int row = 0; row < 7; row++) {
                if (!(g[col] & (1 << row))) {
                    continue;
                }
                int x0 = (int)ci * 6 * SCALE + col * SCALE, y0 = 2 + row * SCALE;
                for (int dy = 0; dy < SCALE; dy++) {
                    for (int dx = 0; dx < SCALE; dx++) {
                        s_band[(y0 + dy) * W + x0 + dx] = fgs;
                    }
                }
            }
        }
    }
}

void display_line(int line, uint16_t bg, const char *text)
{
    if (!s_ok || line < 0 || line >= DISP_LINES) {
        return;
    }
    render_band(bg, text);
    esp_err_t e = esp_lcd_panel_draw_bitmap(s_panel, 0, line * BAND_H, W, (line + 1) * BAND_H, s_band);
    if (e != ESP_OK || xSemaphoreTake(s_done, pdMS_TO_TICKS(500)) != pdTRUE) {
        log_line("DISP", "error=draw line=%d %s", line, esp_err_to_name(e));
    }
}

void display_screen(uint16_t bg, const char *const lines[], int n)
{
    for (int i = 0; i < DISP_LINES; i++) {
        display_line(i, bg, i < n ? lines[i] : NULL);
    }
}
