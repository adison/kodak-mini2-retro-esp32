#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "probe_log.h"
#include "printer_store.h"

#define NS "p210r"
#define KEY "printer"

esp_err_t printer_store_init(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        log_line("NVS", "erasing (%s)", esp_err_to_name(r));
        r = nvs_flash_erase();
        if (r == ESP_OK) r = nvs_flash_init();
    }
    if (r != ESP_OK) log_line("ERR", "nvs init: %s", esp_err_to_name(r));
    return r;
}

bool printer_store_load(printer_t *out)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        return false;   /* namespace does not exist yet: nothing saved */
    }
    size_t len = sizeof(*out);
    esp_err_t r = nvs_get_blob(h, KEY, out, &len);
    nvs_close(h);
    if (r == ESP_OK && len == sizeof(*out)) {
        out->name[PRINTER_NAME_LEN - 1] = 0;
        log_line("PRINTER", "saved %s xx:xx:xx:xx:%02x:%02x", out->name, out->addr[4], out->addr[5]);
        return true;
    }
    if (r != ESP_ERR_NVS_NOT_FOUND) log_line("ERR", "printer load: %s len=%u", esp_err_to_name(r), (unsigned)len);
    return false;
}

esp_err_t printer_store_save(const printer_t *p)
{
    nvs_handle_t h;
    esp_err_t r = nvs_open(NS, NVS_READWRITE, &h);
    if (r == ESP_OK) {
        r = nvs_set_blob(h, KEY, p, sizeof(*p));
        if (r == ESP_OK) r = nvs_commit(h);
        nvs_close(h);
    }
    log_line("PRINTER", "save %s xx:xx:xx:xx:%02x:%02x: %s", p->name, p->addr[4], p->addr[5], esp_err_to_name(r));
    return r;
}
