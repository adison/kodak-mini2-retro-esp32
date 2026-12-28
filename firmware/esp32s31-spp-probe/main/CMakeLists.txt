idf_component_register(SRCS "main.c" "probe_log.c" "replies.c"
                    PRIV_REQUIRES bt nvs_flash esp_timer
                    INCLUDE_DIRS ".")
