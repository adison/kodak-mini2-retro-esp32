/* Experiment 013: print replay of the iOS job (CONFIG_P210R_PROBE_PRINT). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

void print_init(void);
void print_reset(void);                                 /* at ESP_SPP_OPEN_EVT */
void print_on_rx(const uint8_t *data, uint16_t len);    /* from ESP_SPP_DATA_IND_EVT */
void print_on_close(void);                              /* at ESP_SPP_CLOSE_EVT */
bool print_run(void);                                   /* in a task; true when the printer reported done */
