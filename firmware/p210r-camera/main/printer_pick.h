/*
 * Printer search results: name filter, de-duplication, button labels.
 * The P210R advertises the Bluetooth name "Kodak Instant - XXXX" (XXXX = last
 * 4 hex digits of its address; seen in the macOS SDP capture and in the app's
 * pairing help text). Pure C, no ESP-IDF dependency (unit-tested on the host).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PRINTER_MAX 3          /* what the selection screen can show */
#define PRINTER_NAME_LEN 32

typedef struct {
    uint8_t addr[6];
    char name[PRINTER_NAME_LEN];
} printer_t;

typedef struct {
    printer_t items[PRINTER_MAX];
    int n;
} printer_list_t;

bool printer_name_matches(const char *name);   /* case-insensitive prefix "Kodak Instant" */
/* Adds a matching device once per address. Returns true if the list changed. */
bool printer_list_add(printer_list_t *l, const uint8_t addr[6], const char *name);
/* Short label for a button: the text after the last '-' ("73D3"), else the last 2 address bytes. */
void printer_label(const printer_t *p, char *buf, size_t n);
