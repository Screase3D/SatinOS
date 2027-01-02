/* Bilder lesen und schreiben, ohne ESP-Abhängigkeit, läuft auch am PC (tools/simulator/bild).
 *
 * Gelesen werden JPEG (normal und progressiv), PNG und BMP. Das Bild wird schon beim Lesen auf die gewünschte Größe
 * gebracht, das volle Foto liegt nie im Speicher. Ein Handyfoto mit 12 Millionen Punkten passt sonst nicht ins PSRAM. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SYS_BILD_OK,
    SYS_BILD_LESEFEHLER,   /* Datei fehlt oder ist kaputt */
    SYS_BILD_UNBEKANNT,    /* Format oder Spielart wird nicht unterstützt */
    SYS_BILD_SPEICHER,
    SYS_BILD_ABGEBROCHEN,
    SYS_BILD_NICHT_GESCHRIEBEN,
} sys_bild_fehler_t;

typedef struct {
    int w, h;              /* höchstens so groß, größer als das Original wird es nie */
    bool fuellen;          /* Rahmen ganz füllen und mittig zuschneiden, sonst passt das ganze Bild hinein */
    bool rgb888;           /* drei Byte je Punkt (R, G, B), sonst RGB565 mit Dithering */
    bool vorschau;         /* das kleine Bild nehmen, das Kameras mit in die Datei legen, wenn es eins gibt */
    bool (*weiter)(void *); /* kommt alle paar Zeilen. false bricht ab. Darf fehlen. */
    void *daten;
} sys_bild_wunsch_t;

typedef struct {
    int w, h;
    int echt_w, echt_h;    /* des Originals, schon aufrecht */
    bool klein;            /* stammt aus dem Vorschaubild der Kamera, siehe Wunsch */
    void *punkte;          /* mit free() freigeben */
} sys_bild_t;

bool sys_bild_name(const char *name); /* endet auf .jpg, .jpeg, .png oder .bmp */
sys_bild_fehler_t sys_bild_laden(const char *pfad, const sys_bild_wunsch_t *wunsch, sys_bild_t *ziel);
const char *sys_bild_fehlertext(sys_bild_fehler_t f);

/* JPEG schreiben. guete 1 bis 100. zeile liefert eine Zeile RGB888. */
bool sys_bild_schreiben(const char *pfad, int w, int h, int guete, void (*zeile)(int y, uint8_t *rgb, void *daten), void *daten);
