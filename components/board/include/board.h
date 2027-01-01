#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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

/* Bild und Touch um 180 Grad drehen */
esp_err_t board_drehen(bool kopfueber);
/* Chiptemperatur in Grad, NAN wenn der Fühler nicht antwortet */
float board_temperatur(void);
/* Fragt alle Adressen am I2C-Bus ab. Liefert die Anzahl der Treffer. */
int board_i2c_suchen(uint8_t *adressen, int platz);

/* Lautsprecher: 16 Bit, Stereo. Die Abtastrate darf zwischen zwei Aufrufen wechseln. Nur aus einem Task benutzen. */
esp_err_t board_ton_start(int hz);
esp_err_t board_ton_schreiben(const int16_t *stereo, int anzahl);
void board_ton_stopp(void); /* schaltet auch den Verstärker ab */

/* Mikrofon: 16 kHz, 16 Bit, mono */
#define BOARD_MIKRO_HZ 16000
esp_err_t board_mikro_start(void);
int board_mikro_lesen(int16_t *ziel, int anzahl);
void board_mikro_stopp(void);

/* microSD unter pfad einbinden. Ohne Karte kommt ein Fehler zurück. */
esp_err_t board_sd_einbinden(const char *pfad);
void board_sd_aushaengen(void);
bool board_sd_antwortet(void); /* false, wenn die Karte gezogen wurde */
