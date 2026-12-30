idf_component_register(SRCS "app_main.c" "bt_link.c" "cam.c" "ui.c" "uyvy_check.c" "tap_filter.c" "printer_pick.c" "printer_store.c" "bt_scan.c"
                            "pclk_sweep.c" "pclk_tune.c"
                       PRIV_REQUIRES p210r_spp bt nvs_flash esp_timer esp_lcd esp_driver_ppa esp_driver_jpeg
                                     esp_mm espressif__esp_lcd_touch espressif__button
                       INCLUDE_DIRS ".")
