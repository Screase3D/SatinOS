idf_component_register(SRCS "board.c" "board_ton.c" "board_sd.c" INCLUDE_DIRS "include"
                       REQUIRES lvgl
                       PRIV_REQUIRES esp_lcd esp_driver_i2c esp_driver_gpio esp_driver_ledc esp_hw_support esp_driver_i2s
                                     esp_driver_tsens esp_driver_sdmmc sdmmc fatfs)
