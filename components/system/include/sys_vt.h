/* Bildschirm eines Terminals (xterm-256color). Verarbeitet, was ein Server oder eine serielle Leitung schickt.
 * Kennt weder ESP-IDF noch LVGL und sperrt nichts, das macht sys_terminal.c. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VT_SPALTEN 100 /* höchstens */
#define VT_ZEILEN 32

enum {
    VT_FETT = 1, VT_BLASS = 2, VT_UNTER = 4, VT_UMGEKEHRT = 8,
    VT_VORN = 16,   /* vorn gilt, sonst die Textfarbe */
    VT_HINTEN = 32, /* hinten gilt, sonst der Hintergrund */
    VT_DURCH = 64,
    VT_BREIT = 128, /* belegt auch die nächste Zelle */
};
typedef struct {
    uint16_t z;          /* Unicode, 0 heißt leer */
    uint8_t vorn, hinten; /* Nummer in der Palette mit 256 Farben */
    uint8_t art;
    uint8_t frei;
} vt_zelle_t;

typedef struct vt vt_t;
typedef void (*vt_antwort_t)(void *daten, const char *text, size_t n); /* Antworten auf Anfragen der Gegenseite */

vt_t *vt_neu(int spalten, int zeilen, int verlauf, vt_antwort_t antwort, void *daten);
void vt_weg(vt_t *v);
void vt_schreiben(vt_t *v, const void *daten, size_t n);
void vt_groesse(vt_t *v, int spalten, int zeilen);

typedef struct {
    int spalten, zeilen, x, y, verlauf; /* verlauf: Zeilen oberhalb des Schirms */
    bool marke;      /* Schreibmarke sichtbar */
    bool neben;      /* Vollbildprogramm wie vim oder htop */
    bool maus;       /* die Gegenseite will Mausklicks */
    uint32_t klingel; /* zählt jedes BEL */
    char titel[64];
} vt_stand_t;
void vt_stand(const vt_t *v, vt_stand_t *ziel);
/* nr 0 ist die oberste Zeile des Schirms, negative liegen im Verlauf */
const vt_zelle_t *vt_zeile(const vt_t *v, int nr);

typedef enum { VT_HOCH, VT_RUNTER, VT_RECHTS, VT_LINKS, VT_POS1, VT_ENDE, VT_BILD_HOCH, VT_BILD_RUNTER, VT_ENTF, VT_EINFG, VT_F1, VT_F12 = VT_F1 + 11 } vt_taste_t;
/* Zeichenfolge für eine Sondertaste. Liefert die Länge. ziel braucht 16 Byte. */
int vt_taste(const vt_t *v, vt_taste_t taste, bool alt, bool strg, char *ziel);
/* Mausereignis: knopf 0 links, 64 Rad hoch, 65 Rad runter. ziel braucht 32 Byte. Liefert 0, wenn es keiner hören will. */
int vt_maus(const vt_t *v, int knopf, int spalte, int zeile, bool gedrueckt, char *ziel);
/* Schreibt Verlauf und Schirm als Text. Liefert einen Block für free() oder NULL. */
char *vt_text(const vt_t *v);
