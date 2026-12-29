#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_spp_api.h"
#include "probe_log.h"
#include "spp_tx.h"
#include "print_job.h"
#include "bt_scan.h"
#include "bt_link.h"

#define BIT_INIT   BIT0
#define BIT_OPEN   BIT1
#define BIT_CLOSED BIT2
#define BIT_FAILED BIT3

static EventGroupHandle_t s_ev;
static uint8_t s_peer[6];
static uint32_t s_handle;
static bool s_started;
static volatile bool s_sdp_ok;   /* SDP answered: the printer is in range */

static void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *p)
{
    switch (event) {
    case ESP_BT_GAP_CFM_REQ_EVT:
        log_line("SSP_CFM", "auto-accept (just works)");
        esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
        break;
    case ESP_BT_GAP_PIN_REQ_EVT: {
        esp_bt_pin_code_t pin = {'0', '0', '0', '0'};
        esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, pin);
        break;
    }
    case ESP_BT_GAP_AUTH_CMPL_EVT:
        log_line("AUTH", "stat=%d", p->auth_cmpl.stat);   /* 0 = paired / authenticated */
        break;
    default:
        bt_scan_on_gap(event, p);   /* inquiry results, state changes, remote names */
        break;
    }
}

static void spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *p)
{
    switch (event) {
    case ESP_SPP_INIT_EVT:
        log_line("SPP_INIT", "status=%d", p->init.status);
        esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
        xEventGroupSetBits(s_ev, p->init.status == ESP_SPP_SUCCESS ? BIT_INIT : BIT_FAILED);
        break;
    case ESP_SPP_DISCOVERY_COMP_EVT:
        log_line("SDP_DONE", "status=%d scn_num=%d", p->disc_comp.status, p->disc_comp.scn_num);
        if (p->disc_comp.status != ESP_SPP_SUCCESS || p->disc_comp.scn_num == 0) {
            xEventGroupSetBits(s_ev, BIT_FAILED);
            break;
        }
        s_sdp_ok = true;
        log_line("CONNECT", "scn=%d", p->disc_comp.scn[0]);   /* channel changes between sessions */
        esp_spp_connect(ESP_SPP_SEC_NONE, ESP_SPP_ROLE_MASTER, p->disc_comp.scn[0], s_peer);
        break;
    case ESP_SPP_OPEN_EVT:
        log_line("OPEN", "status=%d handle=%" PRIu32, p->open.status, p->open.handle);
        if (p->open.status == ESP_SPP_SUCCESS) {
            s_handle = p->open.handle;
            print_reset();
            spp_tx_open(s_handle);
            xEventGroupSetBits(s_ev, BIT_OPEN);
        } else {
            xEventGroupSetBits(s_ev, BIT_FAILED);
        }
        break;
    case ESP_SPP_DATA_IND_EVT:
        log_hex("RX", p->data_ind.data, p->data_ind.len);
        print_on_rx(p->data_ind.data, p->data_ind.len);
        break;
    case ESP_SPP_WRITE_EVT:
        spp_tx_on_write(p->write.status, p->write.len, p->write.cong);
        break;
    case ESP_SPP_CONG_EVT:
        spp_tx_on_cong(p->cong.cong);
        break;
    case ESP_SPP_CLOSE_EVT:
        log_line("CLOSE", "status=%d by_remote=%d", p->close.status, p->close.async);
        print_on_close();
        spp_tx_on_close();
        xEventGroupSetBits(s_ev, BIT_CLOSED);
        break;
    default:
        break;
    }
}

/* NVS must already be initialised (printer_store_init) */
static bool start_stack(void)
{
    esp_err_t r = ESP_OK;
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    esp_bluedroid_config_t bd_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    esp_spp_cfg_t spp_cfg = {.mode = ESP_SPP_MODE_CB, .enable_l2cap_ertm = true, .tx_buffer_size = 0};
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_pin_code_t unused = {0};
    if (r == ESP_OK) r = esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
    if (r == ESP_OK) r = esp_bt_controller_init(&bt_cfg);
    if (r == ESP_OK) r = esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT);
    if (r == ESP_OK) r = esp_bluedroid_init_with_cfg(&bd_cfg);
    if (r == ESP_OK) r = esp_bluedroid_enable();
    if (r == ESP_OK) r = esp_bt_gap_register_callback(gap_cb);
    if (r == ESP_OK) r = esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap));
    if (r == ESP_OK) r = esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, unused);
    if (r == ESP_OK) r = esp_spp_register_callback(spp_cb);
    if (r == ESP_OK) r = esp_spp_enhanced_init(&spp_cfg);
    if (r != ESP_OK) {
        log_line("ERR", "bluetooth start failed: %s", esp_err_to_name(r));
        return false;
    }
    EventBits_t b = xEventGroupWaitBits(s_ev, BIT_INIT | BIT_FAILED, pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));
    return b & BIT_INIT;
}

static bool ensure_stack(void)
{
    if (!s_ev) {
        s_ev = xEventGroupCreate();
        spp_tx_init();
    }
    if (!s_started) {
        s_started = start_stack();
    }
    return s_started;
}

void bt_link_scan(printer_list_t *out)
{
    if (!ensure_stack()) {
        out->n = 0;
        return;
    }
    bt_scan_run(out);
}

/* SDP + RFCOMM connect to s_peer. 1: open; 0: no answer (off / out of range);
 * -1: SDP answered but the link was refused (security failure, Exp 2026-12-29). */
static int open_link(void)
{
    s_sdp_ok = false;
    xEventGroupClearBits(s_ev, BIT_OPEN | BIT_CLOSED | BIT_FAILED);
    log_line("SDP_START", "peer=xx:xx:xx:xx:%02x:%02x", s_peer[4], s_peer[5]);
    if (esp_spp_start_discovery(s_peer) != ESP_OK) {
        log_line("ERR", "esp_spp_start_discovery failed");
        return 0;
    }
    EventBits_t b = xEventGroupWaitBits(s_ev, BIT_OPEN | BIT_FAILED | BIT_CLOSED, pdFALSE, pdFALSE,
                                        pdMS_TO_TICKS(20000));
    if (b & BIT_OPEN) {
        return 1;
    }
    return s_sdp_ok ? -1 : 0;
}

bt_print_result_t bt_link_print(const uint8_t peer[6])
{
    if (!ensure_stack()) {
        return BT_PRINT_UNREACHABLE;
    }
    for (int i = 0; i < 6; i++) {
        s_peer[i] = peer[i];
    }
    int o = open_link();
    if (o < 0) {
        log_line("BOND", "printer answered SDP but refused the link (possible stale link key): "
                 "removing the bond and retrying once");
        log_line("BOND", "remove: %s", esp_err_to_name(esp_bt_gap_remove_bond_device(s_peer)));
        vTaskDelay(pdMS_TO_TICKS(1500));   /* let the refused ACL go down first */
        o = open_link();
    }
    if (o <= 0) {
        log_line("ERR", o < 0 ? "printer refused the link after re-pairing"
                              : "printer not reachable (off or out of range?)");
        return o < 0 ? BT_PRINT_REFUSED : BT_PRINT_UNREACHABLE;
    }
    bool done = print_run();
    if (!(xEventGroupGetBits(s_ev) & BIT_CLOSED)) {
        esp_spp_disconnect(s_handle);
        xEventGroupWaitBits(s_ev, BIT_CLOSED, pdFALSE, pdFALSE, pdMS_TO_TICKS(5000));
    }
    log_line("PRINT_RESULT", "done=%d", done);
    return done ? BT_PRINT_DONE : BT_PRINT_FAILED;
}
