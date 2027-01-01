/* Zugriff aus dem Browser im Heimnetz: Dateien, Notizen, Bildschirm ansehen und bedienen. Läuft nur, wenn es eingeschaltet
 * ist, und verlangt einen Code, der nur am Display steht. Die Verbindung ist unverschlüsselt (HTTP). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool an, laeuft;        /* an ist der Wunsch, laeuft erst mit WLAN */
    char adresse[32];       /* http://192.0.2.1 */
    char code[7];
    int angemeldet;         /* Browser mit gültiger Anmeldung */
    int rest_min;           /* bis es sich von selbst abschaltet, 0 wenn es anbleibt */
} sys_web_stand_t;

void sys_web_start(void);          /* einmal beim Start, schaltet sich nur mit dem Wert web_immer gleich ein */
void sys_web_schalten(bool an);
void sys_web_stand(sys_web_stand_t *ziel);
void sys_web_abmelden(void);       /* alle Browser, neuer Code */

/* Bedienung aus dem Browser. Wird ohne LVGL-Sperre gerufen. */
typedef struct {
    void (*finger)(int x, int y, bool liegt);
    void (*text)(const char *text);      /* "\b" löscht, "\n" schließt ab */
    void (*geaendert)(const char *pfad); /* Datei wurde angelegt, geändert oder gelöscht */
} sys_web_bedienung_t;
void sys_web_bedienung(const sys_web_bedienung_t *b);
