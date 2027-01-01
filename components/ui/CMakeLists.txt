file(GLOB assets "assets/*.c")
idf_component_register(SRCS "ui_hintergrund.c" "ui_bausteine.c" "ui_leiste.c" "ui_startseite.c" "ui_einstellungen.c"
                            "ui_eingabe.c" "ui_updates.c" "ui_ruhemodus.c" "ui_flackertest.c" ${assets}
                       INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "assets"
                       REQUIRES lvgl PRIV_REQUIRES board system esp_driver_jpeg esp_timer heap
                       EMBED_FILES "assets/start_scharf.jpg" "assets/start_weich.jpg")
