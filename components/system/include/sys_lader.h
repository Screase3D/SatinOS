/* Bilder lesen und schreiben, ohne dass die Oberfläche wartet. Immer ein Auftrag nach dem anderen, bedient nur aus dem LVGL-Task. */
#pragma once

#include "sys_bild.h"

typedef enum {
    SYS_BILD_LADEN,
    SYS_BILD_HINTERGRUND,   /* pfad auf 1024 x 600 zuschneiden und als JPEG unter ziel ablegen */
    SYS_BILD_ABLEGEN,       /* punkte (RGB565, w x h aus dem Wunsch) als JPEG unter ziel ablegen. Gibt punkte mit free() frei. */
} sys_auftrag_art_t;
typedef struct {
    sys_auftrag_art_t art;
    char pfad[360], ziel[128];
    sys_bild_wunsch_t wunsch;   /* weiter bleibt leer */
    void *punkte;
} sys_auftrag_t;

/* false, solange noch ein Auftrag läuft oder sein Ergebnis nicht abgeholt ist */
bool sys_lader_start(const sys_auftrag_t *a);
/* true genau einmal je Auftrag. Das Bild gehört danach dem Aufrufer. */
bool sys_lader_holen(sys_bild_fehler_t *fehler, sys_bild_t *bild);
/* Der laufende Auftrag endet bald mit SYS_BILD_ABGEBROCHEN. warten: erst zurückkehren, wenn keine Datei mehr offen ist. */
void sys_lader_abbrechen(bool warten);
/* Die Arbeit selbst, ohne Task */
sys_bild_fehler_t sys_lader_arbeit(sys_auftrag_t *a, sys_bild_t *ergebnis);
/* Legt das zuletzt geladene Bild verkleinert ab, wenn das Laden lange gedauert hat. Beim nächsten Mal geht es schnell. */
void sys_lader_nacharbeit(const sys_auftrag_t *a);
/* Wurzel der SD-Karte. Bilder von dort merkt sich der Lader unter SatinOS/.vorschau. NULL: keine Karte. */
void sys_lader_vorrat(const char *wurzel);
