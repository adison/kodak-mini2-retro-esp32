/*
 * Experiment 014a (no printing): encode the RGBW test pattern with the S31
 * hardware JPEG encoder the same way the iOS app prepared it (640x1024,
 * rotated 180 deg, 4:4:4, zero-padded to 1 KiB) and dump it over the console
 * for tools/jpeg_compare.py. Bluetooth is not started.
 */
#pragma once

void jpeg_selftest_run(void);
