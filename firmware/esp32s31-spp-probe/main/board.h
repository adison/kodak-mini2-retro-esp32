#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Starts the TinyUSB CDC console and the screen, then waits (max 120 s) for the host to open the port. */
void board_console_start(void);
/* Parses aa:bb:cc:dd:ee:ff (or '-' separators). */
bool board_parse_bdaddr(const char *s, uint8_t out[6]);
/* Exp 020: replace the BT address before the controller starts. false = invalid setting. */
bool board_apply_host_bdaddr(void);
