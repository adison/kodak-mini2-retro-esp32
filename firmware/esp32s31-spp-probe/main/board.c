/* Board helpers: USB CDC console start-up and printer address parsing. */
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_mac.h"
#include "sdkconfig.h"
#include "probe_log.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_console.h"
#include "display.h"
#include "phases.h"
#include "board.h"

#define GRAY RGB565(40, 40, 40)

bool board_parse_bdaddr(const char *s, uint8_t out[6])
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

void board_console_start(void)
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

bool board_apply_host_bdaddr(void)
{
    if (CONFIG_P210R_HOST_BDADDR[0] == 0) {
        return true;   /* factory address */
    }
    uint8_t mac[6];
    if (!board_parse_bdaddr(CONFIG_P210R_HOST_BDADDR, mac) || (mac[0] & 1)) {
        log_line("ERR", "P210R_HOST_BDADDR invalid (needs aa:bb:cc:dd:ee:ff, unicast)");
        return false;
    }
    esp_err_t r = esp_iface_mac_addr_set(mac, ESP_MAC_BT);
    uint8_t now[6] = {0};
    esp_read_mac(now, ESP_MAC_BT);
    log_line("HOST_ADDR", "set %02x:%02x:%02x:xx:xx:xx -> %s, now %02x:%02x:%02x:xx:xx:xx",
             mac[0], mac[1], mac[2], esp_err_to_name(r), now[0], now[1], now[2]);
    return r == ESP_OK && now[0] == mac[0] && now[1] == mac[1] && now[2] == mac[2];
}
