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

/* Touch: wird unabhängig vom Zeichnen abgefragt, damit auch kurze Tipper während eines Seitenaufbaus ankommen. */
bool board_touch_ok(void);
/* Die nächste Meldung in Bildschirm-Pixeln, false wenn keine wartet. ms ist die Zeit der Messung. */
typedef struct { int16_t x, y; bool liegt; uint32_t ms; } board_finger_t;
bool board_touch_holen(board_finger_t *ziel);
/* Weckt den LVGL-Task für eine neue Meldung */
void board_touch_wecken(void);
/* Ein Finger von woanders, zum Beispiel aus dem Browser */
void board_touch_melden(int x, int y, bool liegt);
/* Lineare Korrektur je Achse in Tausendsteln: Bildpunkt = gemeldet * m / 1000 + v / 10. Gilt für das ungedrehte Bild. */
typedef struct { int mx, vx, my, vy; } board_eichung_t;
#define BOARD_EICHUNG_WERK { 1000, -50, 1000, -30 } /* am Gerät gemessen: 5 px zu weit rechts, 3 px zu tief */
void board_touch_eichen(const board_eichung_t *e);

/* 0 schaltet das Licht ganz aus, 1 bis 100 Prozent regeln die Helligkeit. */
esp_err_t board_backlight_set(int percent);

/* LVGL darf nur mit dieser Sperre aus anderen Tasks benutzt werden. */
bool board_lvgl_lock(int timeout_ms);
void board_lvgl_unlock(void);

/* Zuletzt fertig gezeichnetes Bild, RGB565. Nur unter der LVGL-Sperre lesen. */
const void *board_framebuffer(void);

/* Ein ganzes Bild (1024 x 600, RGB565, aus dem PSRAM) an LVGL vorbei zeigen: Die Grafikeinheit kopiert, der Prozessor bleibt
 * frei. Wartet auf den Bildwechsel. Nur aus dem LVGL-Task und nur, wenn gerade nichts darüber liegt. Danach muss LVGL alles
 * neu zeichnen, bevor es wieder selbst etwas zeigt. */
bool board_bild_direkt(const void *punkte);
/* Bild und Touch um 180 Grad drehen */
esp_err_t board_drehen(bool kopfueber);
/* Chiptemperatur in Grad, NAN wenn der Fühler nicht antwortet */
float board_temperatur(void);
/* Fragt alle Adressen am I2C-Bus ab. Liefert die Anzahl der Treffer. */
int board_i2c_suchen(uint8_t *adressen, int platz);

/* Lautsprecher: 16 Bit, Stereo. Die Abtastrate darf zwischen zwei Aufrufen wechseln. Nur aus einem Task benutzen. */
void board_funk_ruhe(void); /* Funkchip neu starten, ohne Auftrag bleibt sein WLAN aus. Nur direkt vor dem Tiefschlaf. */
esp_err_t board_ton_start(int hz, bool musik); /* musik: großer Puffer gegen Aussetzer, dafür später zu hören */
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

/* Stiftleiste J7. i zählt von 0 bis BOARD_PIN_ANZAHL - 1, die GPIO-Nummer steht in BOARD_PINS. */
#define BOARD_PIN_ANZAHL 11
extern const uint8_t BOARD_PINS[BOARD_PIN_ANZAHL];
typedef enum {
    BOARD_PIN_FREI, BOARD_PIN_EIN, BOARD_PIN_EIN_HOCH, BOARD_PIN_EIN_RUNTER, /* Eingang, auch mit Pull-up oder Pull-down */
    BOARD_PIN_AUSGANG,  /* wert 0 oder 1 */
    BOARD_PIN_PWM,      /* wert in Prozent, 1 kHz, höchstens vier Pins zugleich */
    BOARD_PIN_MESSEN,   /* Spannung, nur wo board_pin_misst() es sagt */
} board_pin_t;
esp_err_t board_pin_setzen(int i, board_pin_t art, int wert);
board_pin_t board_pin_art(int i);
int board_pin_lesen(int i); /* Pegel, Prozent oder Millivolt. -1, wenn der Pin frei ist. */
bool board_pin_misst(int i);
bool board_pin_geeicht(void);

/* UART-Buchsen: 0 ist J2, 1 ist J10. 8 Datenbits, keine Parität, 1 Stoppbit. Nur eine zur Zeit. */
extern const char *const BOARD_BUCHSEN[2]; /* Name und Pins */
esp_err_t board_seriell_start(int buchse, int baud);
int board_seriell_lesen(void *ziel, int platz, int ms);
int board_seriell_schreiben(const void *daten, int anzahl);
void board_seriell_stopp(void);
