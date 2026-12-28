/* The chosen printer, kept in NVS (namespace "p210r", key "printer") across power cycles. */
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "printer_pick.h"

esp_err_t printer_store_init(void);            /* nvs_flash_init(), erasing a full/old NVS partition */
bool printer_store_load(printer_t *out);       /* false when nothing is saved yet */
esp_err_t printer_store_save(const printer_t *p);
