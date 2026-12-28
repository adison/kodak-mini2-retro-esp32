/*
 * SC101IOT camera (Mosaico left slot) -> preview and print images.
 * Both use the same 1024x640 centre crop of the 1280x720 sensor frame, so the
 * preview shows exactly what will be printed:
 *   preview: crop -> rotate 90 CCW (P210R_CAM_ROTATION) -> scale 7/16 -> 280x448 RGB565, centred in 480x480
 *   print:   crop -> rotate 90 CCW (P210R_CAM_ROTATION) -> 640x1024 RGB888, no scaling -> rotate 180 (iOS
 *            convention, Exp 013) -> HW JPEG 4:4:4 -> iOS header layout -> 1 KiB pad
 */
#pragma once
#include <stdint.h>
#include "esp_err.h"

#define CAM_LCD_W 480
#define CAM_LCD_H 480

esp_err_t cam_init(void);                       /* waits for the camera in the left slot */
esp_err_t cam_preview(uint16_t *rgb565);        /* next live frame into a 480x480 RGB565 buffer */
esp_err_t cam_capture(void);                    /* freeze the next frame as the still */
esp_err_t cam_still_preview(uint16_t *rgb565);  /* render the still like cam_preview() */
esp_err_t cam_resume(void);                     /* restart the live stream after a still */
/* Builds the print job from the still. *jpeg stays valid until the next call. */
esp_err_t cam_make_job(const uint8_t **jpeg, uint32_t *len);
