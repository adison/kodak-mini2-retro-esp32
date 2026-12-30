/*
 * DVP receive timing knobs for the SC101IOT camera (Exp 015 byte-phase slips):
 *  - PCLK edge: GPIO-matrix inversion of the CAM_PCLK input (ESP32-S31 side).
 *  - PCLK delay: SC101IOT register 0x3640 bits [1:0], 2 ns per step (sensor side; the
 *    meaning comes from the Mosaico BSP patch, not from a datasheet).
 * Call pclk_tune_start() once the camera stream runs (applies the Kconfig setting, or starts a
 * P210R_CAM_PCLK_SWEEP run), pclk_tune_count() for every checked frame, and pclk_tune_reapply()
 * after every stream restart, in case the driver resets the edge or the register.
 */
#pragma once
#include "esp_err.h"
#include "pclk_sweep.h"

esp_err_t pclk_tune_start(void);
esp_err_t pclk_tune_reapply(void);
void pclk_tune_count(pclk_frame_t f);   /* no-op unless a sweep runs */
