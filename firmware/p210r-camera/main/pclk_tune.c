#include <errno.h>
#include <inttypes.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "bsp/subboard.h"
#include "esp_cam_sensor_types.h"
#include "esp_video_device.h"
#include "esp_video_ioctl.h"
#include "linux/videodev2.h"
#include "sdkconfig.h"
#include "probe_log.h"
#include "pclk_tune.h"

#define REG_PCLK_DELAY 0x3640
#define PCLK_LEFT_GPIO GPIO_NUM_17   /* Mosaico camera connector, left-slot numbering (BSP) */

static int s_fd = -1;          /* second handle on the BSP's video device, kept open */
static uint8_t s_reg_keep;     /* 0x3640 bits other than [1:0], as the driver left them */
static pclk_setting_t s_cur;
static bool s_ok;              /* init worked: knobs usable */
#ifdef CONFIG_P210R_CAM_PCLK_SWEEP
static pclk_sweep_t s_sweep;
#endif

/* The receive setting used outside a sweep (Kconfig). */
static pclk_setting_t pclk_normal(void)
{
#ifdef CONFIG_P210R_CAM_PCLK_INVERT
    const pclk_setting_t s = {.invert = 1, .delay = CONFIG_P210R_CAM_PCLK_DELAY};
#else
    const pclk_setting_t s = {.invert = 0, .delay = CONFIG_P210R_CAM_PCLK_DELAY};
#endif
    return s;
}

static esp_err_t reg_access(bool write, uint8_t *value)
{
    esp_cam_sensor_reg_val_t rv = {.regaddr = REG_PCLK_DELAY, .value = *value};
    struct v4l2_ext_control c = {.id = write ? ESP_CAM_SENSOR_IOC_S_REG : ESP_CAM_SENSOR_IOC_G_REG,
                                 .size = sizeof(rv), .p_u8 = (uint8_t *)&rv};
    struct v4l2_ext_controls cs = {.ctrl_class = V4L2_CTRL_CLASS_ESP_CAM_IOCTL, .count = 1, .controls = &c};
    if (ioctl(s_fd, write ? VIDIOC_S_EXT_CTRLS : VIDIOC_G_EXT_CTRLS, &cs) != 0) {
        log_line("ERR", "sensor reg 0x%04x %s failed, errno=%d", REG_PCLK_DELAY, write ? "write" : "read", errno);
        return ESP_FAIL;
    }
    *value = (uint8_t)rv.value;
    return ESP_OK;
}

static esp_err_t tune_init(void)
{
    s_fd = open(ESP_VIDEO_DVP_DEVICE_NAME, O_RDWR);
    if (s_fd < 0) {
        log_line("ERR", "pclk_tune: open %s failed, errno=%d", ESP_VIDEO_DVP_DEVICE_NAME, errno);
        return ESP_FAIL;
    }
    uint8_t v = 0;
    esp_err_t r = reg_access(false, &v);
    if (r == ESP_OK) {
        s_reg_keep = v & ~3u;
        s_cur.delay = v & 3u;
        log_line("PCLK", "init reg0x3640=0x%02x delay=%u", v, s_cur.delay);
    }
    return r;
}

static esp_err_t tune_apply(pclk_setting_t s)
{
    if (s_fd < 0) {
        return ESP_ERR_INVALID_STATE;
    }
    const gpio_num_t pin = bsp_subboard_map_gpio(BSP_SUBBOARD_SLOT_LEFT, PCLK_LEFT_GPIO);
    esp_rom_gpio_connect_in_signal(pin, CAM_PCLK_PAD_IN_IDX, s.invert);
    uint8_t v = s_reg_keep | (s.delay & 3u), back = 0;
    esp_err_t r = reg_access(true, &v);
    if (r == ESP_OK) r = reg_access(false, &back);
    if (r == ESP_OK && (back & 3u) != (s.delay & 3u)) {
        log_line("ERR", "reg0x3640 reads 0x%02x after writing 0x%02x", back, v);
        r = ESP_ERR_INVALID_RESPONSE;
    }
    s_cur = s;
    log_line("PCLK", "apply invert=%u delay=%u gpio=%d reg=0x%02x %s", s.invert, s.delay, pin, back,
             esp_err_to_name(r));
    return r;
}

esp_err_t pclk_tune_start(void)
{
    s_ok = tune_init() == ESP_OK;
    if (!s_ok) {
        log_line("ERR", "PCLK tuning unavailable; driver defaults stay");
        return ESP_FAIL;
    }
#ifdef CONFIG_P210R_CAM_PCLK_SWEEP
    pclk_sweep_init(&s_sweep, CONFIG_P210R_CAM_PCLK_SWEEP_FRAMES, 3, CONFIG_P210R_CAM_PCLK_SWEEP_ROUNDS);
    log_line("SWEEP", "start frames_per_setting=%d rounds=%d", CONFIG_P210R_CAM_PCLK_SWEEP_FRAMES,
             CONFIG_P210R_CAM_PCLK_SWEEP_ROUNDS);
    return tune_apply(pclk_sweep_decode(pclk_sweep_current(&s_sweep)));
#else
    return tune_apply(pclk_normal());
#endif
}

esp_err_t pclk_tune_reapply(void) { return s_ok ? tune_apply(s_cur) : ESP_ERR_INVALID_STATE; }

void pclk_tune_count(pclk_frame_t f)
{
#ifdef CONFIG_P210R_CAM_PCLK_SWEEP
    if (!s_ok) {
        return;
    }
    const pclk_sweep_end_t e = pclk_sweep_frame(&s_sweep, f);
    if (!e.ended) {
        return;
    }
    pclk_setting_t p = pclk_sweep_decode(e.setting);
    log_line("SWEEP", "round=%" PRIu32 " invert=%u delay=%u frames=%" PRIu32 " slip=%" PRIu32 " swapped=%" PRIu32,
             e.round, p.invert, p.delay, e.count.frames, e.count.slip, e.count.swapped);
    if (!s_sweep.done) {
        tune_apply(pclk_sweep_decode(pclk_sweep_current(&s_sweep)));
        return;
    }
    for (uint32_t i = 0; i < PCLK_SWEEP_SETTINGS; i++) {
        p = pclk_sweep_decode(i);
        log_line("SWEEP_SUM", "invert=%u delay=%u frames=%" PRIu32 " slip=%" PRIu32 " swapped=%" PRIu32, p.invert,
                 p.delay, s_sweep.total[i].frames, s_sweep.total[i].slip, s_sweep.total[i].swapped);
    }
    tune_apply(pclk_normal());
#else
    (void)f;
#endif
}
