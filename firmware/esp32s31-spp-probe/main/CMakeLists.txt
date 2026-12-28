idf_component_register(SRCS "main.c" "probe_log.c" "replies.c" "phases.c" "display.c" "font5x7.c"
                    PRIV_REQUIRES bt nvs_flash esp_timer esp_lcd esp_driver_spi esp_driver_gpio
                    INCLUDE_DIRS ".")
