/*
 * P210R print job over SPP (protocol: P210R_BLUETOOTH_GUIDE.md section 5).
 * Wire it to the Bluedroid callback: print_reset() at ESP_SPP_OPEN_EVT,
 * print_on_rx() at ESP_SPP_DATA_IND_EVT, print_on_close() at ESP_SPP_CLOSE_EVT.
 * Run print_run() from a task once the channel is open.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PRINT_HANDSHAKE,        /* waiting for hello / info / ready */
    PRINT_STARTING,         /* 05 sent, waiting for the ACK */
    PRINT_SENDING,          /* a = bytes sent, b = total */
    PRINT_PRINTING,         /* a = pass: 0 Y, 1 M, 2 C, 3 overcoat, other = preparing */
    PRINT_PRINTER_ERROR,    /* a = error code, text = name; the job continues once fixed */
    PRINT_DONE,
    PRINT_ABORTED,          /* text = reason */
} print_stage_t;

typedef struct {
    print_stage_t stage;
    int a, b;
    const char *text;
} print_status_t;

typedef void (*print_status_cb_t)(const print_status_t *status);

void print_init(void);
void print_set_status_cb(print_status_cb_t cb);
/* jpeg must stay valid until print_run() returns; len must be a multiple of 1024 (zero-padded). */
bool print_set_job(const uint8_t *jpeg, uint32_t len, uint32_t token);
void print_reset(void);
void print_on_rx(const uint8_t *data, uint16_t len);
void print_on_close(void);
bool print_run(void);                   /* true when the printer reported done (04 06) */
const char *print_error_name(int code);
