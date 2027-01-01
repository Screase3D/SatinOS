#pragma once

#include <stdbool.h>
#include "esp_err.h"

#define BOARD_LCD_WIDTH  1024
#define BOARD_LCD_HEIGHT 600

/* Versorgung, Display, Touch und LVGL starten. Das Licht bleibt aus, bis board_backlight_set() kommt.
 * Fällt nur der Touch aus, läuft das Gerät ohne ihn weiter. */
esp_err_t board_init(void);

bool board_touch_ok(void);

/* 0 schaltet das Licht ganz aus, 1 bis 100 Prozent regeln die Helligkeit. */
esp_err_t board_backlight_set(int percent);

/* LVGL darf nur mit dieser Sperre aus anderen Tasks benutzt werden. */
bool board_lvgl_lock(int timeout_ms);
void board_lvgl_unlock(void);

/* Zuletzt fertig gezeichnetes Bild, RGB565. Nur unter der LVGL-Sperre lesen. */
const void *board_framebuffer(void);
