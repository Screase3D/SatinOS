/* Mitschrift des Logs im Gerät. Die letzten Zeilen überstehen auch einen Absturz. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* So früh wie möglich rufen, danach wird mitgeschrieben */
void sys_protokoll_start(void);
/* Die letzten Zeilen, mit 0 am Ende. Liefert die Länge. */
size_t sys_protokoll_lesen(char *ziel, size_t platz);

/* Schreibt nach einem Absturz den Bericht in den internen Speicher. Braucht sys_speicher_start(). */
void sys_absturz_sichern(void);
/* Ein Satz zur Ursache des letzten Absturzes, leer ohne Absturz */
const char *sys_absturz_kurz(void);
/* Ganzer Bericht des letzten Absturzes. NULL, wenn es keinen gibt. Der Aufrufer gibt ihn mit free() frei. */
char *sys_absturz_bericht(void);
void sys_absturz_loeschen(void);

/* Alles für die Fehlersuche in eine Datei: Version, Zustand, Gerätetest, Absturz, Mitschrift. Auf die SD-Karte, sonst intern. */
bool sys_bericht_schreiben(char *pfad, size_t platz);
/* Derselbe Text im Speicher, mit free() freigeben */
char *sys_bericht(size_t *laenge);
