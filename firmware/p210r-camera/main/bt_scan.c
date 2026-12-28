#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "probe_log.h"
#include "bt_scan.h"

#define INQ_LEN 6              /* x 1.28 s */
#define MAX_NAMELESS 4
#define NAME_WAIT_MS 3000
#define BIT_DONE BIT0
#define BIT_NAME BIT1

static EventGroupHandle_t s_ev;
static printer_list_t *s_out;
static uint8_t s_nameless[MAX_NAMELESS][6];
static int s_nameless_n;

static void add(const uint8_t *bda, const char *name)
{
    if (printer_list_add(s_out, bda, name)) {
        log_line("FOUND", "%s xx:xx:xx:xx:%02x:%02x", name, bda[4], bda[5]);
    }
}

static void on_result(const esp_bt_gap_cb_param_t *p)
{
    char name[PRINTER_NAME_LEN] = "";
    for (int i = 0; i < p->disc_res.num_prop; i++) {
        const esp_bt_gap_dev_prop_t *pr = &p->disc_res.prop[i];
        uint8_t len = 0;
        const uint8_t *v = NULL;
        if (pr->type == ESP_BT_GAP_DEV_PROP_BDNAME) {
            v = pr->val, len = (uint8_t)(pr->len < 255 ? pr->len : 255);
        } else if (pr->type == ESP_BT_GAP_DEV_PROP_EIR && !name[0]) {
            v = esp_bt_gap_resolve_eir_data(pr->val, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &len);
            if (!v) v = esp_bt_gap_resolve_eir_data(pr->val, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
        }
        if (v && len) {
            size_t n = len < sizeof(name) - 1 ? len : sizeof(name) - 1;
            memcpy(name, v, n);
            name[n] = 0;
        }
    }
    if (name[0]) {
        add(p->disc_res.bda, name);
        return;
    }
    for (int i = 0; i < s_nameless_n; i++) {
        if (memcmp(s_nameless[i], p->disc_res.bda, 6) == 0) return;
    }
    if (s_nameless_n < MAX_NAMELESS) memcpy(s_nameless[s_nameless_n++], p->disc_res.bda, 6);
}

void bt_scan_on_gap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *p)
{
    if (!s_ev || !s_out) {
        return;
    }
    switch (event) {
    case ESP_BT_GAP_DISC_RES_EVT:
        on_result(p);
        break;
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) xEventGroupSetBits(s_ev, BIT_DONE);
        break;
    case ESP_BT_GAP_READ_REMOTE_NAME_EVT:
        if (p->read_rmt_name.stat == ESP_BT_STATUS_SUCCESS) add(p->read_rmt_name.bda, (const char *)p->read_rmt_name.rmt_name);
        xEventGroupSetBits(s_ev, BIT_NAME);
        break;
    default:
        break;
    }
}

void bt_scan_run(printer_list_t *out)
{
    if (!s_ev) s_ev = xEventGroupCreate();
    memset(out, 0, sizeof(*out));
    s_nameless_n = 0;
    s_out = out;
    xEventGroupClearBits(s_ev, BIT_DONE | BIT_NAME);
    log_line("SCAN", "start");
    if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, INQ_LEN, 0) != ESP_OK) {
        log_line("ERR", "esp_bt_gap_start_discovery failed");
    } else if (!(xEventGroupWaitBits(s_ev, BIT_DONE, pdTRUE, pdFALSE, pdMS_TO_TICKS(INQ_LEN * 1280 + 3000)) & BIT_DONE)) {
        log_line("ERR", "inquiry did not stop in time");
        esp_bt_gap_cancel_discovery();
    }
    for (int i = 0; out->n == 0 && i < s_nameless_n; i++) {   /* only if no name came with the inquiry */
        xEventGroupClearBits(s_ev, BIT_NAME);
        if (esp_bt_gap_read_remote_name(s_nameless[i]) == ESP_OK) {
            xEventGroupWaitBits(s_ev, BIT_NAME, pdTRUE, pdFALSE, pdMS_TO_TICKS(NAME_WAIT_MS));
        }
    }
    s_out = NULL;
    log_line("SCAN", "done printers=%d nameless=%d", out->n, s_nameless_n);
}
