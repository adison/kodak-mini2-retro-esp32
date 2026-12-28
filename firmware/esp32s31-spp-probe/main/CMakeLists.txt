# Exp 013 embeds the exact iOS job payload (job/job.bin, git-ignored; see RUNBOOK D-4).
set(job_bin "${CMAKE_CURRENT_LIST_DIR}/../job/job.bin")
set(embed "")
if(CONFIG_P210R_PROBE_PRINT)
    if(NOT EXISTS "${job_bin}")
        message(FATAL_ERROR "P210R_PROBE_PRINT needs ${job_bin} (extract it from the iOS capture)")
    endif()
    set(embed "${job_bin}")
endif()

idf_component_register(SRCS "main.c" "board.c" "probe_log.c" "replies.c" "phases.c" "spp_tx.c" "print_job.c"
                            "display.c" "font5x7.c"
                    PRIV_REQUIRES bt nvs_flash esp_timer esp_lcd esp_driver_spi esp_driver_gpio
                    INCLUDE_DIRS "."
                    EMBED_FILES ${embed})
