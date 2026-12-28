/*
 * Rewrites a baseline JPEG header into the layout of the iOS app's print job
 * (Exp 014a): SOI, APP0, one DQT, SOF0, one DHT, SOS, scan, EOI. Tables and
 * scan bytes are copied unchanged; COM and other APPn segments are dropped.
 * Pure C, no ESP-IDF dependency (unit-tested on the host).
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Returns the output length, or 0 if the input is not a supported baseline
 * JPEG or out_cap is too small. in and out must not overlap. */
size_t jpeg_normalize(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap);

/* Zero-pads buf[len..] up to the next multiple of 1024. Returns the padded
 * length, or 0 if cap is too small. */
size_t jpeg_pad_1k(uint8_t *buf, size_t len, size_t cap);
