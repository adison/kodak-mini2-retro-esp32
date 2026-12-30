#include <string.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "driver/ppa.h"
#include "driver/jpeg_encode.h"
#include "linux/videodev2.h"
#include "mosaico_module_camera.h"
#include "jpeg_normalize.h"
#include "uyvy_check.h"
#include "pclk_tune.h"
#include "probe_log.h"
#include "cam.h"

#define CROP_W 1024            /* sensor x; becomes the print height after rotation */
#define CROP_H 640             /* sensor y; becomes the print width */
#define PRINT_W 640
#define PRINT_H 1024
#define PREV_SCALE 0.4375f     /* 7/16: exact in the PPA's 1/16 steps; 1024x640 -> 448x280 */
#define PREV_W 280
#define PREV_H 448
#define ALIGN 128
#define JPEG_CAP (512 * 1024)
#define CHECK_ROW_STEP 4       /* phase check on every 4th sensor row */
#define CAPTURE_TRIES 20

static mosaico_camera_handle_t s_cam;
static ppa_client_handle_t s_ppa;
static uint8_t *s_still;       /* UYVY copy of the captured frame */
static uint32_t s_still_w, s_still_h, s_still_stride;
static size_t s_still_size;
static uint8_t *s_rgb, *s_jpeg_raw, *s_jpeg;
static size_t s_rgb_size, s_jpeg_raw_size;
static jpeg_encoder_handle_t s_enc;
static uint32_t s_frames, s_bad_frames;

static void *dma_alloc(size_t size)
{
    return heap_caps_aligned_calloc(ALIGN, 1, (size + ALIGN - 1) & ~(size_t)(ALIGN - 1),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
}

esp_err_t cam_init(void)
{
    const ppa_client_config_t pc = {.oper_type = PPA_OPERATION_SRM, .max_pending_trans_num = 1};
    esp_err_t r = ppa_register_client(&pc, &s_ppa);
    jpeg_encode_engine_cfg_t ec = {.timeout_ms = 3000};
    if (r == ESP_OK) r = jpeg_new_encoder_engine(&ec, &s_enc);
    const jpeg_encode_memory_alloc_cfg_t in_cfg = {.buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER};
    const jpeg_encode_memory_alloc_cfg_t out_cfg = {.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER};
    s_rgb = jpeg_alloc_encoder_mem(PRINT_W * PRINT_H * 3, &in_cfg, &s_rgb_size);
    s_jpeg_raw = jpeg_alloc_encoder_mem(JPEG_CAP, &out_cfg, &s_jpeg_raw_size);
    s_jpeg = heap_caps_malloc(JPEG_CAP, MALLOC_CAP_SPIRAM);
    if (r == ESP_OK && !(s_rgb && s_jpeg_raw && s_jpeg)) r = ESP_ERR_NO_MEM;
    if (r != ESP_OK) {
        log_line("ERR", "cam_init resources: %s", esp_err_to_name(r));
        return r;
    }
    mosaico_camera_config_t cfg = MOSAICO_CAMERA_DEFAULT_CONFIG();
    for (int attempt = 1;; attempt++) {
        r = mosaico_camera_new(&cfg, &s_cam);
        if (r == ESP_OK) r = mosaico_camera_open(s_cam);
        if (r == ESP_OK) r = mosaico_camera_start_stream(s_cam);
        if (r == ESP_OK) break;
        log_line("CAM", "open attempt %d failed: %s (camera in the LEFT slot?)", attempt, esp_err_to_name(r));
        if (s_cam && mosaico_camera_del(s_cam) == ESP_OK) s_cam = NULL;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    mosaico_camera_info_t info = {0};
    mosaico_camera_get_info(s_cam, &info);
    log_line("CAM", "open %" PRIu32 "x%" PRIu32 " fmt=0x%08" PRIx32 " fps=%" PRIu32, info.width, info.height,
             info.pixel_format, info.frame_rate);
    pclk_tune_start();   /* failure is logged; the driver defaults stay */
    return ESP_OK;
}

/* One PPA pass: centre crop of a UYVY frame -> rotate 270 (+mirror) -> scale -> out block. */
static esp_err_t convert(const uint8_t *uyvy, uint32_t w, uint32_t h, uint32_t stride, void *out, size_t out_size,
                         uint32_t out_w, uint32_t out_h, uint32_t off_x, uint32_t off_y, float scale,
                         ppa_srm_color_mode_t cm)
{
    if (w < CROP_W || h < CROP_H) {
        return ESP_ERR_INVALID_SIZE;
    }
    esp_cache_msync(out, out_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    const ppa_srm_oper_config_t op = {
        .in = {.buffer = uyvy, .pic_w = stride / 2, .pic_h = h, .block_w = CROP_W, .block_h = CROP_H,
               .block_offset_x = ((w - CROP_W) / 2) & ~1u, .block_offset_y = ((h - CROP_H) / 2) & ~1u,
               .srm_cm = PPA_SRM_COLOR_MODE_YUV422_UYVY, .yuv_range = PPA_COLOR_RANGE_LIMIT,
               .yuv_std = PPA_COLOR_CONV_STD_RGB_YUV_BT601},
        .out = {.buffer = out, .buffer_size = out_size, .pic_w = out_w, .pic_h = out_h,
                .block_offset_x = off_x, .block_offset_y = off_y, .srm_cm = cm},
#ifdef CONFIG_P210R_CAM_ROT_270
        .rotation_angle = PPA_SRM_ROTATION_ANGLE_270,
#else
        .rotation_angle = PPA_SRM_ROTATION_ANGLE_90,   /* 270 showed the scene turned 180 (Exp 015-016) */
#endif
        .scale_x = scale, .scale_y = scale,
#ifdef CONFIG_P210R_CAM_MIRROR
        .mirror_x = true,   /* PPA doc: mirror the target block in x = left-right */
#endif
        .mode = PPA_TRANS_MODE_BLOCKING,
    };
    esp_err_t r = ppa_do_scale_rotate_mirror(s_ppa, &op);
    esp_cache_msync(out, out_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_INVALIDATE |
                    ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    return r;
}

static esp_err_t to_preview(const uint8_t *uyvy, uint32_t w, uint32_t h, uint32_t stride, uint16_t *rgb565)
{
    return convert(uyvy, w, h, stride, rgb565, CAM_LCD_W * CAM_LCD_H * 2, CAM_LCD_W, CAM_LCD_H,
                   (CAM_LCD_W - PREV_W) / 2, (CAM_LCD_H - PREV_H) / 2, PREV_SCALE, PPA_SRM_COLOR_MODE_RGB565);
}

/* Gets the next intact UYVY frame, dropping frames with a DVP byte-phase error.
 * ESP_ERR_INVALID_RESPONSE: only broken frames within `tries`. */
static esp_err_t next_frame(mosaico_camera_frame_t *f, int tries)
{
    esp_err_t res = ESP_FAIL;
    for (int i = 0; i < tries; i++) {
        esp_err_t r = mosaico_camera_get_frame(s_cam, f);
        if (r != ESP_OK) {
            continue;
        }
        if (f->size < (size_t)f->width * f->height * 2 || f->pixel_format != V4L2_PIX_FMT_UYVY) {
            mosaico_camera_return_frame(s_cam, f);
            continue;
        }
        esp_cache_msync((void *)f->data, f->size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_INVALIDATE |
                        ESP_CACHE_MSYNC_FLAG_UNALIGNED);
        const uint32_t stride = f->bytes_per_line ? f->bytes_per_line : f->width * 2;
        /* Whole frame on purpose: a slip almost always runs to the frame end (Exp 015b), so one that
         * starts in the last visible rows still shows up in the 40 cropped rows below them. */
        const uyvy_check_t c = uyvy_check(f->data, f->width, f->height, stride, CHECK_ROW_STEP);
        s_frames++;
        if (uyvy_frame_ok(&c)) {
            pclk_tune_count(PCLK_FRAME_OK);
            return ESP_OK;
        }
        pclk_tune_count(c.good == 0 ? PCLK_FRAME_SWAPPED : PCLK_FRAME_SLIP);
        s_bad_frames++;
        log_line("BAD_FRAME", "idx=%" PRIu32 " good=%" PRIu32 " bad=%" PRIu32 " first_bad_row=%" PRIu32
                 " total=%" PRIu32 "/%" PRIu32, f->index, c.good, c.bad, c.first_bad, s_bad_frames, s_frames);
        mosaico_camera_return_frame(s_cam, f);
        res = ESP_ERR_INVALID_RESPONSE;
    }
    return res;
}

esp_err_t cam_preview(uint16_t *rgb565)
{
    mosaico_camera_frame_t f = {0};
    esp_err_t r = next_frame(&f, 1);     /* a broken frame is skipped; the screen keeps the last one */
    if (r != ESP_OK) {
        return r;
    }
    if (s_frames % 300 == 0) {
        log_line("FRAMES", "total=%" PRIu32 " bad=%" PRIu32, s_frames, s_bad_frames);
    }
    r = to_preview(f.data, f.width, f.height, f.bytes_per_line ? f.bytes_per_line : f.width * 2, rgb565);
    esp_err_t rr = mosaico_camera_return_frame(s_cam, &f);
    return r != ESP_OK ? r : rr;
}

esp_err_t cam_capture(void)
{
    mosaico_camera_frame_t f = {0};
    esp_err_t r = next_frame(&f, CAPTURE_TRIES);
    if (r != ESP_OK) {
        log_line("ERR", "no intact frame in %d tries: %s", CAPTURE_TRIES, esp_err_to_name(r));
        return r;
    }
    if (!s_still || s_still_size < f.size) {
        heap_caps_free(s_still);
        s_still = dma_alloc(f.size);
        s_still_size = s_still ? f.size : 0;
    }
    if (s_still) {
        memcpy(s_still, f.data, f.size);
        esp_cache_msync(s_still, f.size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
        s_still_w = f.width, s_still_h = f.height;
        s_still_stride = f.bytes_per_line ? f.bytes_per_line : f.width * 2;
    }
    mosaico_camera_return_frame(s_cam, &f);
    if (!s_still) {
        return ESP_ERR_NO_MEM;
    }
    log_line("CAPTURE", "%" PRIu32 "x%" PRIu32 " stride=%" PRIu32, s_still_w, s_still_h, s_still_stride);
    return mosaico_camera_stop_stream(s_cam);   /* no DVP traffic while reviewing / printing */
}

esp_err_t cam_still_preview(uint16_t *rgb565)
{
    return s_still ? to_preview(s_still, s_still_w, s_still_h, s_still_stride, rgb565) : ESP_ERR_INVALID_STATE;
}

esp_err_t cam_resume(void)
{
    esp_err_t r = mosaico_camera_start_stream(s_cam);
    if (r == ESP_OK) {
        pclk_tune_reapply();   /* in case the restart reset the edge or the sensor register */
    }
    return r;
}

static void __attribute__((unused)) rotate180_rgb888(uint8_t *p, size_t pixels)
{
    for (size_t i = 0, j = pixels - 1; i < j; i++, j--) {
        uint8_t t[3];
        memcpy(t, p + 3 * i, 3);
        memcpy(p + 3 * i, p + 3 * j, 3);
        memcpy(p + 3 * j, t, 3);
    }
}

esp_err_t cam_make_job(const uint8_t **jpeg, uint32_t *len)
{
    if (!s_still) {
        return ESP_ERR_INVALID_STATE;
    }
    int64_t t0 = now_ms();
    esp_err_t r = convert(s_still, s_still_w, s_still_h, s_still_stride, s_rgb, s_rgb_size, PRINT_W, PRINT_H, 0, 0,
                          1.0f, PPA_SRM_COLOR_MODE_RGB888);
    if (r != ESP_OK) {
        log_line("ERR", "PPA print convert: %s", esp_err_to_name(r));
        return r;
    }
#ifdef CONFIG_P210R_CAM_PRINT_ROTATE_180
    rotate180_rgb888(s_rgb, PRINT_W * PRINT_H);
#endif
    esp_cache_msync(s_rgb, s_rgb_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    const jpeg_encode_cfg_t cfg = {.height = PRINT_H, .width = PRINT_W, .src_type = JPEG_ENCODE_IN_FORMAT_RGB888,
                                   .sub_sample = JPEG_DOWN_SAMPLING_YUV444,
                                   .image_quality = CONFIG_P210R_CAM_JPEG_QUALITY};
    uint32_t raw = 0;
    r = jpeg_encoder_process(s_enc, &cfg, s_rgb, PRINT_W * PRINT_H * 3, s_jpeg_raw, s_jpeg_raw_size, &raw);
    size_t n = r == ESP_OK ? jpeg_normalize(s_jpeg_raw, raw, s_jpeg, JPEG_CAP) : 0;
    size_t padded = n ? jpeg_pad_1k(s_jpeg, n, JPEG_CAP) : 0;
    log_line("JOB_JPEG", "enc=%s raw=%" PRIu32 " norm=%zu padded=%zu ms=%" PRId64, esp_err_to_name(r), raw, n,
             padded, now_ms() - t0);
    if (!padded) {
        return r != ESP_OK ? r : ESP_FAIL;
    }
    *jpeg = s_jpeg;
    *len = (uint32_t)padded;
    return ESP_OK;
}
