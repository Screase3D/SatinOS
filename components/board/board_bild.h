/* Nur für board.c: Ausgabe des Bildes, auf Wunsch um 180 Grad gedreht */
#pragma once

#include "esp_err.h"
#include "lvgl.h"

void board_bild_start(lv_display_t *d, void *fb_a, void *fb_b);
esp_err_t board_bild_drehen(bool an);
