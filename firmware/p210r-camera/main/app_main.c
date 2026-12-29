/*
 * P210R camera printer (ESP-Mosaico + SC101IOT camera + Kodak Mini 2 Retro).
 *   PREVIEW --SHOOT / AI key--> REVIEW --PRINT--> CONFIRM --CONFIRM--> PRINTING --> PREVIEW
 *                                 \--RETAKE / AI key--> PREVIEW   \--CANCEL--> REVIEW
 * Bluetooth is used only inside PRINTING (bt_link_print connects and disconnects).
 * Printer: the one saved in NVS. None saved, or it cannot be reached: search, pick
 * (automatic when only one is found), save. No pairing is needed.
 * With CONFIG_P210R_CAM_PRINT_ENABLED off, PRINT is a dry run: the job JPEG is
 * built and dumped over USB for tools/jpeg_compare.py, and nothing is sent.
 */
#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_random.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_console.h"
#include "probe_log.h"
#include "print_job.h"
#include "bt_link.h"
#include "printer_store.h"
#include "cam.h"
#include "ui.h"

static void console_start(void)
{
    const tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    tinyusb_config_cdcacm_t acm_cfg = {0};
    if (tinyusb_driver_install(&tusb_cfg) != ESP_OK || tinyusb_cdcacm_init(&acm_cfg) != ESP_OK ||
        tinyusb_console_init(TINYUSB_CDC_ACM_0) != ESP_OK) {
        return;   /* no console: the app still works, only logs are lost */
    }
    for (int i = 0; i < 30 && !tud_cdc_n_connected(0); i++) {   /* give a Mac logger 3 s to attach */
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static void dump_jpeg(const uint8_t *d, uint32_t len)
{
    static const char HEX[] = "0123456789abcdef";
    static char line[513];
    for (uint32_t off = 0; off < len; off += 256) {
        uint32_t n = len - off < 256 ? len - off : 256;
        for (uint32_t i = 0; i < n; i++) {
            line[2 * i] = HEX[d[off + i] >> 4], line[2 * i + 1] = HEX[d[off + i] & 15];
        }
        line[2 * n] = 0;
        log_line("JPEG", "%" PRIu32 ",%s", off, line);
    }
    log_line("JPEG_DONE", "len=%" PRIu32 " padded=%" PRIu32, len, len);
}

static void on_print_status(const print_status_t *s)
{
    static const char *const PASS[] = {"PRINTING Y", "PRINTING M", "PRINTING C", "OVERCOAT"};
    char banner[24];
    switch (s->stage) {
    case PRINT_HANDSHAKE: snprintf(banner, sizeof(banner), "HANDSHAKE"); break;
    case PRINT_STARTING: snprintf(banner, sizeof(banner), "START JOB"); break;
    case PRINT_SENDING: snprintf(banner, sizeof(banner), "SENDING %d%%", s->b ? s->a * 100 / s->b : 0); break;
    case PRINT_PRINTING:
        snprintf(banner, sizeof(banner), "%s", (s->a >= 0 && s->a <= 3) ? PASS[s->a] : "PREPARING"); break;
    case PRINT_PRINTER_ERROR: snprintf(banner, sizeof(banner), "ERR %d %s", s->a, s->text); break;
    case PRINT_DONE: snprintf(banner, sizeof(banner), "DONE"); break;
    default: snprintf(banner, sizeof(banner), "ABORT %s", s->text ? s->text : ""); break;
    }
    ui_show(NULL, NULL, "PRINT", banner);
}

static void wait_tap(const char *status, const char *banner)
{
    ui_show(NULL, "OK", status, banner);
    ui_flush_input(0);
    for (int i = 0; i < 600; i++) {   /* max 30 s */
        const ui_hit_t h = ui_poll();
        if (h == UI_HIT_RIGHT) break;   /* the AI key does nothing here */
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* Search and pick a printer; saves it. false: none found or the user cancelled. */
static bool choose_printer(printer_t *out)
{
    ui_show(NULL, NULL, "PRINT", "SEARCHING...");
    static printer_list_t found;
    bt_link_scan(&found);
    if (found.n == 0) {
        wait_tap("NO PRINTER", "TURN PRINTER ON");
        return false;
    }
    int pick = 0;
    if (found.n > 1) {
        char labels[PRINTER_MAX][16];
        const char *ptrs[PRINTER_MAX];
        for (int i = 0; i < found.n; i++) {
            printer_label(&found.items[i], labels[i], sizeof(labels[i]));
            ptrs[i] = labels[i];
        }
        ui_show_list("PICK PRINTER", ptrs, found.n);
        ui_flush_input(300);
        ui_hit_t h;
        while ((h = ui_poll()) < UI_HIT_ITEM0 && h != UI_HIT_LEFT) {
            vTaskDelay(pdMS_TO_TICKS(30));
        }
        if (h == UI_HIT_LEFT) return false;
        pick = h - UI_HIT_ITEM0;
    }
    *out = found.items[pick];
    printer_store_save(out);
    return true;
}

static void do_print(void)
{
    ui_show(NULL, NULL, "PRINT", "ENCODING");
    const uint8_t *jpeg = NULL;
    uint32_t len = 0;
    if (cam_make_job(&jpeg, &len) != ESP_OK) {
        wait_tap("ERROR", "ENCODE FAILED");
        return;
    }
#ifdef CONFIG_P210R_CAM_DUMP_JPEG
    dump_jpeg(jpeg, len);
#endif
#ifndef CONFIG_P210R_CAM_PRINT_ENABLED
    char size_text[24];
    snprintf(size_text, sizeof(size_text), "%" PRIu32 "KB", len / 1024);
    log_line("DRY_RUN", "job %" PRIu32 " bytes, not sent", len);
    wait_tap(size_text, "DRY RUN NO PRINT");
    return;
#endif
    printer_t printer;
    if (!printer_store_load(&printer) && !choose_printer(&printer)) {
        return;
    }
    print_set_status_cb(on_print_status);
    if (!print_set_job(jpeg, len, esp_random())) {
        wait_tap("ERROR", "BAD JOB");
        return;
    }
    bt_print_result_t r = bt_link_print(printer.addr);
    if (r == BT_PRINT_UNREACHABLE) {   /* nothing was sent: search again and retry once */
        log_line("PRINTER", "saved printer not reachable, searching");
        if (!choose_printer(&printer)) {
            return;
        }
        r = bt_link_print(printer.addr);
    }
    static const char *const STATUS[] = {"DONE", "NO LINK", "FAILED", "REFUSED"};
    static const char *const BANNER[] = {"PRINT DONE", "PRINTER NOT FOUND", "PRINT FAILED", "LINK REFUSED"};
    wait_tap(STATUS[r], BANNER[r]);
}

/* Waits for LEFT or RIGHT. key_as_left: the AI key counts as LEFT (RETAKE); otherwise it is ignored. */
static ui_hit_t wait_side(uint32_t dwell_ms, bool key_as_left)
{
    ui_flush_input(dwell_ms);
    for (;;) {
        const ui_hit_t h = ui_poll();
        if (h == UI_HIT_LEFT || h == UI_HIT_RIGHT) return h;
        if (h == UI_HIT_KEY && key_as_left) return UI_HIT_LEFT;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

/* REVIEW: RETAKE (touch or AI key) returns to the preview; PRINT opens the confirm screen,
 * where only a tap on CONFIRM prints. */
static void review(void)
{
    for (;;) {
        cam_still_preview(ui_camera_buffer());
        ui_show("RETAKE", "PRINT", "PHOTO", NULL);
        if (wait_side(0, true) == UI_HIT_LEFT) return;          /* RETAKE: touch or AI key */
        ui_show_confirm("PRINT?", "PRINT 1 SHEET?");
        if (wait_side(500, false) == UI_HIT_RIGHT) {            /* AI key does nothing here */
            log_line("CONFIRM", "print confirmed");
            do_print();
            return;
        }
        log_line("CONFIRM", "print cancelled");
    }
}

void app_main(void)
{
    console_start();
    printer_store_init();
#ifdef CONFIG_P210R_CAM_PRINT_ENABLED
    const int print_enabled = 1;
#else
    const int print_enabled = 0;
#endif
    log_line("BOOT", "camera printer, print_enabled=%d quality=%d", print_enabled, CONFIG_P210R_CAM_JPEG_QUALITY);
    print_init();
    if (ui_init() != ESP_OK || cam_init() != ESP_OK) {
        log_line("DONE", "result=init_failed");
        return;
    }
    log_line("READY", "preview running");
    while (true) {
        if (cam_preview(ui_camera_buffer()) == ESP_OK) {
            ui_show(NULL, "SHOOT", "READY", NULL);
        }
        const ui_hit_t hit = ui_poll();
        if (hit != UI_HIT_RIGHT && hit != UI_HIT_KEY) {
            continue;
        }
        if (cam_capture() != ESP_OK) {
            wait_tap("ERROR", "CAMERA FRAMES BAD");
            continue;
        }
        review();
        ui_flush_input(0);
        if (cam_resume() != ESP_OK) {
            log_line("ERR", "camera stream restart failed");
        }
    }
}
