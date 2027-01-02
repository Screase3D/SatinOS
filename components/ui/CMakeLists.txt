file(GLOB assets "assets/*.c")
file(GLOB bilder "assets/*.jpg")
idf_component_register(SRCS "ui_apps.c" "ui_aufgaben.c" "ui_bausteine.c" "ui_bild.c" "ui_dateien.c" "ui_diagnose.c" "ui_dienst.c" "ui_eichung.c" "ui_eingabe.c"
                            "ui_einstellungen.c" "ui_finger.c" "ui_fotos.c" "ui_flackertest.c" "ui_hintergrund.c" "ui_kalender.c" "ui_leiste.c"
                            "ui_liste.c" "ui_mitteilungen.c" "ui_musik.c" "ui_notizen.c" "ui_pc.c" "ui_pins.c" "ui_rechner.c" "ui_rekorder.c"
                            "ui_ruhemodus.c" "ui_schnellzugriff.c" "ui_server.c" "ui_terminal.c" "ui_sperre.c" "ui_startseite.c" "ui_suche.c" "ui_tools.c" "ui_uhr.c"
                            "ui_web.c"
                            "ui_updates.c" ${assets}
                       INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "assets"
                       REQUIRES lvgl PRIV_REQUIRES board system esp_driver_jpeg esp_timer heap
                       EMBED_FILES ${bilder})
