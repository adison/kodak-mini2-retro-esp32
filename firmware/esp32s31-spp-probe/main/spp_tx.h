/*
 * Serialized SPP writer. A whole PPVP frame (header + body) is written under
 * one mutex, in chunks of at most SPP_TX_CHUNK bytes, waiting for each
 * ESP_SPP_WRITE_EVT and for congestion to clear. RFCOMM may accept only part
 * of a write when it congests (Exp 013); the rest is re-sent, never dropped. Call only from a task, never
 * from the Bluedroid callback (it waits on events that callback delivers).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SPP_TX_CHUNK 990        /* ESP_SPP_MAX_MTU */

void spp_tx_init(void);
void spp_tx_open(uint32_t handle);
void spp_tx_on_write(int status, int len, bool cong);   /* from ESP_SPP_WRITE_EVT */
void spp_tx_on_cong(bool cong);                 /* from ESP_SPP_CONG_EVT */
void spp_tx_on_close(void);
bool spp_tx_frame(const uint8_t hdr[8], const uint8_t *body, uint32_t body_len);
