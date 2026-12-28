#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "esp_spp_api.h"
#include "probe_log.h"
#include "spp_tx.h"

#define EV_WRITE   BIT0
#define EV_UNCONG  BIT1
#define EV_CLOSED  BIT2
#define WAIT_MS    10000

static SemaphoreHandle_t s_mutex;
static EventGroupHandle_t s_ev;
static uint32_t s_handle;
static volatile int s_status;
static volatile int s_len;        /* bytes RFCOMM accepted, -1 on failure */
static volatile bool s_cong_at_write;
static uint8_t s_chunk[SPP_TX_CHUNK];

void spp_tx_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    s_ev = xEventGroupCreate();
    configASSERT(s_mutex && s_ev);
}

void spp_tx_open(uint32_t handle)
{
    s_handle = handle;
    xEventGroupClearBits(s_ev, EV_WRITE | EV_CLOSED);
    xEventGroupSetBits(s_ev, EV_UNCONG);
}

void spp_tx_on_write(int status, int len, bool cong)
{
    s_status = status;
    s_len = len;
    s_cong_at_write = cong;
    if (cong) {
        xEventGroupClearBits(s_ev, EV_UNCONG);
    }
    xEventGroupSetBits(s_ev, EV_WRITE);
}

void spp_tx_on_cong(bool cong)
{
    if (cong) {
        xEventGroupClearBits(s_ev, EV_UNCONG);
    } else {
        xEventGroupSetBits(s_ev, EV_UNCONG);
    }
}

void spp_tx_on_close(void) { xEventGroupSetBits(s_ev, EV_CLOSED); }

#define MAX_RETRIES 50

/* Writes s_chunk[0..n), re-sending whatever RFCOMM did not accept. */
static bool write_chunk(int n)
{
    int off = 0, retries = 0;
    while (off < n) {
        /* Wait for congestion to clear; after 1 s try anyway (a write while congested
         * comes back as failed + cong and is retried, bounded by MAX_RETRIES). */
        EventBits_t b = xEventGroupWaitBits(s_ev, EV_UNCONG | EV_CLOSED, pdFALSE, pdFALSE, pdMS_TO_TICKS(1000));
        if (b & EV_CLOSED) {
            log_line("ERR", "spp_tx: link closed");
            return false;
        }
        xEventGroupClearBits(s_ev, EV_WRITE);
        esp_err_t e = esp_spp_write(s_handle, n - off, s_chunk + off);   /* Bluedroid copies the data */
        if (e != ESP_OK) {
            log_line("ERR", "esp_spp_write(%d) failed: %s", n - off, esp_err_to_name(e));
            return false;
        }
        b = xEventGroupWaitBits(s_ev, EV_WRITE | EV_CLOSED, pdFALSE, pdFALSE, pdMS_TO_TICKS(WAIT_MS));
        if (!(b & EV_WRITE)) {
            log_line("ERR", "spp_tx: write event missing");
            return false;
        }
        int took = (s_status == ESP_SPP_SUCCESS && s_len > 0) ? s_len : 0;
        if (took == 0 && !s_cong_at_write) {
            log_line("ERR", "spp_tx: write failed status=%d len=%d", s_status, s_len);
            return false;
        }
        if (took < n - off) {
            log_line("TX_PARTIAL", "asked=%d took=%d cong=%d", n - off, took, s_cong_at_write);
            if (++retries > MAX_RETRIES) {
                log_line("ERR", "spp_tx: too many partial writes");
                return false;
            }
        }
        off += took;
    }
    return true;
}

bool spp_tx_frame(const uint8_t hdr[8], const uint8_t *body, uint32_t body_len)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(s_chunk, hdr, 8);
    int fill = 8;
    uint32_t done = 0;
    bool ok = true;
    while (ok) {
        uint32_t take = body_len - done;
        if (take > (uint32_t)(SPP_TX_CHUNK - fill)) {
            take = SPP_TX_CHUNK - fill;
        }
        if (take) {
            memcpy(s_chunk + fill, body + done, take);
        }
        ok = write_chunk(fill + (int)take);
        done += take;
        fill = 0;
        if (done >= body_len) {
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return ok;
}
