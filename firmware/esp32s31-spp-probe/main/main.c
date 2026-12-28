/*
 * Experiment 009: SPP probe for the Kodak Mini 2 Retro (P210R) on ESP32-S31.
 *
 * Connects to the printer's SDP "Serial Port" channel, logs every event and
 * every received byte, keeps the channel open for P210R_LISTEN_SECONDS, then
 * disconnects. By default nothing is written. The only write paths are fixed
 * frames behind Kconfig switches: the keepalive (CONFIG_P210R_PROBE_KEEPALIVE3)
 * and the one-shot replies in replies.c (hello, info).
 *
 * Log lines for tools/esp32_serial_log.py (one per event, CSV-like):
 *   P210R,<ms since boot>,<KIND>,<details...>
 * RX lines carry the payload as hex: P210R,<ms>,RX,<len>,<hex>
 * Addresses are printed as xx:xx:xx:xx:<last two octets> only.
 * Output goes to a TinyUSB CDC port; Bluetooth starts only after the host opens it.
 */
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_spp_api.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_console.h"
#include "probe_log.h"
#include "replies.h"
#include "display.h"
#include "phases.h"

#ifdef CONFIG_P210R_SEC_AUTHENTICATE
#define SEC_AUTH 1
#else
#define SEC_AUTH 0
#endif
#ifdef CONFIG_P210R_PROBE_HELLO_REPLY
#define PROBE_HELLO_REPLY 1
#else
#define PROBE_HELLO_REPLY 0
#endif
#ifdef CONFIG_P210R_PROBE_INFO_REPLY
#define PROBE_INFO_REPLY 1
#else
#define PROBE_INFO_REPLY 0
#endif
#ifdef CONFIG_P210R_PROBE_KEEPALIVE3
#define PROBE_KEEPALIVE3 1
#else
#define PROBE_KEEPALIVE3 0
#endif
#ifdef CONFIG_P210R_PROBE_PHASED
#define PROBE_PHASED 1
#else
#define PROBE_PHASED 0
#endif
#define RED   RGB565(160, 0, 0)
#define GRAY  RGB565(40, 40, 40)

#define BIT_OPEN   BIT0
#define BIT_CLOSED BIT1
#define BIT_FAILED BIT2

static const uint8_t KEEPALIVE[8] = {0x03, 0, 0, 0, 0, 0, 0, 0};

static EventGroupHandle_t s_events;
static esp_bd_addr_t s_peer;
static uint32_t s_handle;
static int64_t s_open_ms;

static bool parse_bdaddr(const char *s, esp_bd_addr_t out)
{
    unsigned int b[6];
    if (sscanf(s, "%x%*[:-]%x%*[:-]%x%*[:-]%x%*[:-]%x%*[:-]%x",
               &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (b[i] > 0xFF) {
            return false;
        }
        out[i] = (uint8_t)b[i];
    }
    return true;
}

static void spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *p)
{
    switch (event) {
    case ESP_SPP_INIT_EVT:
        log_line("SPP_INIT", "status=%d", p->init.status);
        if (p->init.status == ESP_SPP_SUCCESS) {
            esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
            log_line("SDP_START", "peer=xx:xx:xx:xx:%02x:%02x", s_peer[4], s_peer[5]);
            esp_spp_start_discovery(s_peer);
        } else {
            xEventGroupSetBits(s_events, BIT_FAILED);
        }
        break;
    case ESP_SPP_DISCOVERY_COMP_EVT:
        log_line("SDP_DONE", "status=%d scn_num=%d", p->disc_comp.status, p->disc_comp.scn_num);
        for (int i = 0; i < p->disc_comp.scn_num; i++) {
            log_line("SDP_REC", "scn=%d name=%s", p->disc_comp.scn[i],
                     p->disc_comp.service_name[i] ? p->disc_comp.service_name[i] : "");
        }
        if (p->disc_comp.status != ESP_SPP_SUCCESS || p->disc_comp.scn_num == 0) {
            xEventGroupSetBits(s_events, BIT_FAILED);
            break;
        }
        esp_spp_sec_t sec = SEC_AUTH ? ESP_SPP_SEC_AUTHENTICATE : ESP_SPP_SEC_NONE;
        log_line("CONNECT", "scn=%d sec=0x%04x", p->disc_comp.scn[0], (unsigned)sec);
        esp_spp_connect(sec, ESP_SPP_ROLE_MASTER, p->disc_comp.scn[0], s_peer);
        break;
    case ESP_SPP_CL_INIT_EVT:
        log_line("CL_INIT", "status=%d handle=%" PRIu32, p->cl_init.status, p->cl_init.handle);
        break;
    case ESP_SPP_OPEN_EVT:
        log_line("OPEN", "status=%d handle=%" PRIu32, p->open.status, p->open.handle);
        if (p->open.status == ESP_SPP_SUCCESS) {
            s_handle = p->open.handle;
            replies_reset();
            s_open_ms = now_ms();
            xEventGroupSetBits(s_events, BIT_OPEN);
        } else {
            xEventGroupSetBits(s_events, BIT_FAILED);
        }
        break;
    case ESP_SPP_DATA_IND_EVT:
        log_hex("RX", p->data_ind.data, p->data_ind.len);
        replies_on_rx(p->data_ind.handle, p->data_ind.data, p->data_ind.len);
        break;
    case ESP_SPP_WRITE_EVT:
        log_line("TX_DONE", "status=%d len=%d cong=%d", p->write.status, p->write.len, p->write.cong);
        break;
    case ESP_SPP_CONG_EVT:
        log_line("CONG", "cong=%d", p->cong.cong);
        break;
    case ESP_SPP_CLOSE_EVT:
        log_line("CLOSE", "status=%d by_remote=%d after_ms=%" PRId64, p->close.status, p->close.async,
                 s_open_ms ? now_ms() - s_open_ms : -1);
        xEventGroupSetBits(s_events, BIT_CLOSED);
        break;
    default:
        log_line("SPP_EVT", "event=%d", event);
        break;
    }
}

static void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *p)
{
    switch (event) {
    case ESP_BT_GAP_ACL_CONN_CMPL_STAT_EVT:
        log_line("ACL_UP", "stat=%d handle=0x%04x", p->acl_conn_cmpl_stat.stat, p->acl_conn_cmpl_stat.handle);
        break;
    case ESP_BT_GAP_ACL_DISCONN_CMPL_STAT_EVT:
        log_line("ACL_DOWN", "reason=0x%02x handle=0x%04x", p->acl_disconn_cmpl_stat.reason,
                 p->acl_disconn_cmpl_stat.handle);
        break;
    case ESP_BT_GAP_AUTH_CMPL_EVT:
        log_line("AUTH", "stat=%d name=%s", p->auth_cmpl.stat, (char *)p->auth_cmpl.device_name);
        break;
    case ESP_BT_GAP_CFM_REQ_EVT:
        log_line("SSP_CFM", "num=%06" PRIu32 " (auto-accept, just works)", p->cfm_req.num_val);
        esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
        break;
    case ESP_BT_GAP_PIN_REQ_EVT: {
        log_line("PIN_REQ", "min16=%d (replying 0000)", p->pin_req.min_16_digit);
        esp_bt_pin_code_t pin = {'0', '0', '0', '0'};
        esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, pin);
        break;
    }
    case ESP_BT_GAP_MODE_CHG_EVT:
        log_line("MODE", "mode=%d", p->mode_chg.mode);
        break;
    default:
        log_line("GAP_EVT", "event=%d", event);
        break;
    }
}

/* Waits until t (ms since boot); returns false early if the link closed. */
static bool wait_until_ms(int64_t t)
{
    while (now_ms() < t) {
        if (xEventGroupWaitBits(s_events, BIT_CLOSED, pdFALSE, pdFALSE, pdMS_TO_TICKS(50)) & BIT_CLOSED) {
            return false;
        }
    }
    return true;
}

static void probe_task(void *arg)
{
    EventBits_t bits = xEventGroupWaitBits(s_events, BIT_OPEN | BIT_FAILED | BIT_CLOSED, pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(60000));
    if (!(bits & BIT_OPEN)) {
        log_line("DONE", "result=%s", (bits & (BIT_FAILED | BIT_CLOSED)) ? "open_failed" : "open_timeout");
        screen_status(RED, "NO CONNECTION", "PRINTER OFF ?", "POWER CYCLE ME");
        vTaskDelete(NULL);
    }
#if PROBE_PHASED
    (void)KEEPALIVE;
    phases_run(s_handle, s_open_ms, wait_until_ms);
#elif PROBE_KEEPALIVE3
    static const int send_at_ms[] = {5000, 10000, 15000};
    for (int i = 0; i < 3; i++) {
        wait_until_ms(s_open_ms + send_at_ms[i]);
        if (xEventGroupGetBits(s_events) & BIT_CLOSED) {
            break;
        }
        log_hex("TX", KEEPALIVE, sizeof(KEEPALIVE));
        esp_spp_write(s_handle, sizeof(KEEPALIVE), (uint8_t *)KEEPALIVE);
    }
#else
    (void)KEEPALIVE;
#endif
#if !PROBE_PHASED
    wait_until_ms(s_open_ms + CONFIG_P210R_LISTEN_SECONDS * 1000);
#endif
    bool by_printer = xEventGroupGetBits(s_events) & BIT_CLOSED;
    if (!by_printer) {
        log_line("HOST_CLOSE", "after_ms=%" PRId64, now_ms() - s_open_ms);
        esp_spp_disconnect(s_handle);
        xEventGroupWaitBits(s_events, BIT_CLOSED, pdFALSE, pdFALSE, pdMS_TO_TICKS(5000));
    }
    log_line("DONE", "result=finished");
    screen_status(GRAY, "SESSION CLOSED", by_printer ? "BY PRINTER" : "BY ESP32", "EXPECT BLUE OFF");
    vTaskDelete(NULL);
}

static esp_err_t start_bt(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        r = nvs_flash_init();
    }
    ESP_ERROR_CHECK(r);
    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_BLE));
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT));
    esp_bluedroid_config_t bd_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bluedroid_init_with_cfg(&bd_cfg));
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    ESP_ERROR_CHECK(esp_bt_gap_register_callback(gap_cb));
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    ESP_ERROR_CHECK(esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap)));
    esp_bt_pin_code_t unused = {0};
    ESP_ERROR_CHECK(esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, unused));
    ESP_ERROR_CHECK(esp_spp_register_callback(spp_cb));
    esp_spp_cfg_t spp_cfg = {.mode = ESP_SPP_MODE_CB, .enable_l2cap_ertm = true, .tx_buffer_size = 0};
    return esp_spp_enhanced_init(&spp_cfg);
}

static void start_usb_console(void)
{
    const tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));
    tinyusb_config_cdcacm_t acm_cfg = {0};
    ESP_ERROR_CHECK(tinyusb_cdcacm_init(&acm_cfg));
    ESP_ERROR_CHECK(tinyusb_console_init(TINYUSB_CDC_ACM_0));
    if (display_init()) {
        screen_status(GRAY, "P210R PROBE", "WAITING FOR", "MAC LOGGER");
    }
    /* Wait (up to 120 s) until the host opens the port so no early line is lost. */
    for (int i = 0; i < 1200 && !tud_cdc_n_connected(0); i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    vTaskDelay(pdMS_TO_TICKS(300));
}

void app_main(void)
{
    start_usb_console();
    s_events = xEventGroupCreate();
    log_line("BOOT", "listen_s=%d sec_auth=%d keepalive3=%d hello_reply=%d info_reply=%d phased=%d",
             CONFIG_P210R_LISTEN_SECONDS, SEC_AUTH, PROBE_KEEPALIVE3, PROBE_HELLO_REPLY, PROBE_INFO_REPLY,
             PROBE_PHASED);
    replies_set_deferred(PROBE_PHASED);
    if (!parse_bdaddr(CONFIG_P210R_PRINTER_BDADDR, s_peer)) {
        log_line("ERR", "P210R_PRINTER_BDADDR not set or invalid; put it in sdkconfig.printer");
        log_line("DONE", "result=config_error");
        return;
    }
    screen_status(GRAY, "CONNECTING", "TO PRINTER", "VIA SPP");
    xTaskCreate(probe_task, "probe", 4096, NULL, 5, NULL);
    esp_err_t r = start_bt();
    if (r != ESP_OK) {
        log_line("ERR", "spp init failed: %s", esp_err_to_name(r));
        xEventGroupSetBits(s_events, BIT_FAILED);
    }
}
