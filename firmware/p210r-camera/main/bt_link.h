/*
 * Bluetooth Classic link to the printer, used only while printing or searching.
 * Pairing: the first link pairs with SSP "just works" (no PIN, auto-accepted; Exp 010
 * AUTH stat=0) and both sides keep the link key. If the keys no longer match (seen on
 * 2026-12-29 after Exp 020B paired the printer with other host addresses), security
 * fails with HCI_ERR_AUTH_FAILURE right after SDP; the bond is then removed and the
 * link retried once, which pairs again. The Bluedroid stack starts on first use and
 * then stays on (not discoverable, not connectable).
 */
#pragma once
#include <stdint.h>
#include "printer_pick.h"

typedef enum {
    BT_PRINT_DONE,          /* printer reported done (04 06) */
    BT_PRINT_UNREACHABLE,   /* no SPP link: nothing was sent, safe to retry */
    BT_PRINT_FAILED,        /* link was open; do not retry automatically (could print twice) */
    BT_PRINT_REFUSED,       /* printer answered SDP but refused the link, also after re-pairing */
} bt_print_result_t;

/* SDP, connect, print_run(), disconnect. The job must be set with print_set_job() first. */
bt_print_result_t bt_link_print(const uint8_t peer[6]);
/* Inquiry for "Kodak Instant" printers (~8 s). */
void bt_link_scan(printer_list_t *out);
