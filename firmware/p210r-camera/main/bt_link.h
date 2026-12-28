/*
 * Bluetooth Classic link to the printer, used only while printing or searching.
 * No pairing: the P210R accepts an unauthenticated SPP link (Exp 013/016 logs show
 * no SSP or PIN request). The Bluedroid stack starts on first use and then stays on
 * (not discoverable, not connectable).
 */
#pragma once
#include <stdint.h>
#include "printer_pick.h"

typedef enum {
    BT_PRINT_DONE,          /* printer reported done (04 06) */
    BT_PRINT_UNREACHABLE,   /* no SPP link: nothing was sent, safe to retry */
    BT_PRINT_FAILED,        /* link was open; do not retry automatically (could print twice) */
} bt_print_result_t;

/* SDP, connect, print_run(), disconnect. The job must be set with print_set_job() first. */
bt_print_result_t bt_link_print(const uint8_t peer[6]);
/* Inquiry for "Kodak Instant" printers (~8 s). */
void bt_link_scan(printer_list_t *out);
