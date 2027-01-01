idf_component_register(SRCS "sys_entwicklung.c" "sys_update.c" "sys_werte.c" "sys_wlan.c" "sys_zeit.c" INCLUDE_DIRS "include"
                       PRIV_REQUIRES board lvgl esp_driver_uart esp_driver_jpeg heap nvs_flash esp_netif esp_event
                                     esp_wifi esp_timer app_update esp_app_format esp_http_client esp_https_ota
                                     json mbedtls soc esp_rom)
