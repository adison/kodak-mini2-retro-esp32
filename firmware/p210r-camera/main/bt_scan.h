/*
 * Classic Bluetooth inquiry for P210R printers ("Kodak Instant - XXXX").
 * Runs on the stack started by bt_link; bt_link's GAP callback forwards to bt_scan_on_gap().
 */
#pragma once
#include "esp_gap_bt_api.h"
#include "printer_pick.h"

void bt_scan_on_gap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *p);
/* Blocks for the inquiry (~7.7 s), plus name requests for devices that sent no name. */
void bt_scan_run(printer_list_t *out);
