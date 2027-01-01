/* Farben aus design/tokens.json. Nur hier eintragen. */
#pragma once

#define UI_FARBE_GRUND       0x0A1118
#define UI_FARBE_TEXT        0xF2F6F8
#define UI_FARBE_TEXT_LEISE  0xC2D0D8
/* Die Akzentfarbe des Systems ist einstellbar, Standard ist Orange 0xFF9A4D */
#include <stdint.h>
uint32_t ui_akzent(void);
#define UI_AKZENT_SYSTEM     ui_akzent()
#define UI_AKZENT_BILDSCHIRM 0x6FB1FF
#define UI_AKZENT_GAMING     0xFF7A66
#define UI_AKZENT_TOOLS      0x54DDB0
#define UI_TUERKIS           0x56D6C8
#define UI_PINK              0xFF7A9C
#define UI_GELB              0xF5D060
#define UI_ORANGE            0xFF9A4D
#define UI_SCHRIFT_AUF_AKZENT 0x0A1118

/* Glas: Füllung mit 56 % Deckkraft, Rand 13 %, Lichtkante oben 10 % (je auf 255 gerechnet) */
#define UI_GLAS_FUELLUNG     0x090F16
#define UI_GLAS_DECKKRAFT    143
#define UI_GLAS_RAND         33
#define UI_GLAS_LICHTKANTE   26
#define UI_GLAS_SCHATTEN     71
