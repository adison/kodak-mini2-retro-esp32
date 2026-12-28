# Shared P210R Bluetooth printing code: SPP writer, print state machine, log
# helpers, JPEG header normalizer, 5x7 font. Used by esp32s31-spp-probe and
# p210r-camera.
idf_component_register(SRCS "probe_log.c" "spp_tx.c" "print_job.c" "jpeg_normalize.c" "font5x7.c"
                       INCLUDE_DIRS "include"
                       REQUIRES bt
                       PRIV_REQUIRES esp_timer)
