/*
 * Bluetooth Classic SPP link to the printer, opened only for one print:
 * bt_link_print() runs SDP, connects, runs print_run() and disconnects.
 * The Bluedroid stack is started on the first call and then kept.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool bt_link_print(const uint8_t peer[6]);   /* true when the printer reported done */
