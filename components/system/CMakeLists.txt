idf_component_register(SRCS "sys_bild.c" "sys_datei.c" "sys_entwicklung.c" "sys_info.c" "sys_lader.c" "sys_meldung.c" "sys_netz.c" "sys_pc.c" "sys_pc_jpeg.c" "sys_pc_netz.c" "sys_pc_usb.c" "sys_pin.c" "sys_protokoll.c" "sys_server.c" "sys_speicher.c" "sys_terminal.c" "sys_vt.c"
                            "sys_test.c"
                            "sys_ton.c" "sys_update.c" "sys_web.c" "sys_werte.c" "sys_wlan.c" "sys_zeit.c" INCLUDE_DIRS "include"
                       PRIV_REQUIRES board lvgl esp_driver_uart esp_driver_jpeg heap nvs_flash esp_netif esp_event
                                     esp_wifi esp_timer app_update esp_app_format esp_http_client esp_https_ota
                                     json mbedtls soc esp_rom lwip fatfs minimp3 esp_hw_support espcoredump esp_http_server libssh2
                       EMBED_TXTFILES "web/index.html")
