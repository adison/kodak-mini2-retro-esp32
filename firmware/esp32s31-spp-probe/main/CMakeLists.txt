# Exp 013 embeds the exact iOS job payload (job/job.bin, git-ignored; see RUNBOOK D-4).
set(job_bin "${CMAKE_CURRENT_LIST_DIR}/../job/job.bin")
set(embed "")
if(CONFIG_P210R_PROBE_PRINT)
    if(NOT EXISTS "${job_bin}")
        message(FATAL_ERROR "P210R_PROBE_PRINT needs ${job_bin} (extract it from the iOS capture)")
    endif()
    set(embed "${job_bin}")
endif()

idf_component_register(SRCS "main.c" "board.c" "replies.c" "phases.c" "probe_print.c" "jpeg_selftest.c"
                            "display.c"
                    PRIV_REQUIRES p210r_spp bt nvs_flash esp_timer esp_lcd esp_driver_spi esp_driver_gpio esp_driver_jpeg
                    INCLUDE_DIRS "."
                    EMBED_FILES ${embed})
