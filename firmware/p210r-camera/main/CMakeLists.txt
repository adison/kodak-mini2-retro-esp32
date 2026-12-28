idf_component_register(SRCS "app_main.c" "bt_link.c" "cam.c" "ui.c" "uyvy_check.c"
                       PRIV_REQUIRES p210r_spp bt nvs_flash esp_timer esp_lcd esp_driver_ppa esp_driver_jpeg
                                     esp_mm espressif__esp_lcd_touch
                       INCLUDE_DIRS ".")
