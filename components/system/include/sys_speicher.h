/* Dateien. Intern liegt ein LittleFS in der Partition assets, dazu kommt die SD-Karte, wenn eine steckt. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void sys_speicher_start(void);
const char *sys_pfad_daten(void); /* interner Speicher, ohne / am Ende */
const char *sys_pfad_sd(void);
bool sys_daten_da(void);
bool sys_sd_da(void);
/* Karte neu suchen. Dauert ohne Karte bis zu einer Sekunde. */
bool sys_sd_suchen(void);
void sys_sd_auswerfen(void);
bool sys_speicher_platz(bool sd, uint64_t *belegt, uint64_t *gesamt);

/* Ganze kleine Datei lesen, mit 0 am Ende. Der Aufrufer gibt den Text mit free() frei. NULL, wenn es sie nicht gibt. */
char *sys_datei_lesen(const char *pfad, size_t hoechstens, size_t *laenge);
/* Erst daneben schreiben, dann umbenennen. Bei Stromausfall bleibt die alte Fassung. */
bool sys_datei_schreiben(const char *pfad, const char *text, size_t laenge);
bool sys_datei_kopieren(const char *von, const char *nach);
/* Datei oder Ordner mit Inhalt löschen */
bool sys_datei_loeschen(const char *pfad);
/* Alle Dateien aus dem internen Speicher in einen Ordner der SD-Karte kopieren und zurück */
bool sys_sichern(void);
bool sys_wiederherstellen(void);
bool sys_sicherung_da(void);
/* ---- Kopieren, verschieben, löschen ---- */

#define SYS_PFAD 360 /* längster Pfad samt 0 am Ende */
typedef enum { SYS_KOPIEREN, SYS_VERSCHIEBEN, SYS_LOESCHEN, SYS_SICHERN, SYS_WIEDERHERSTELLEN } sys_arbeit_t;
typedef struct {
    bool laeuft, halt;
    sys_arbeit_t was;
    int nr, stueck;          /* welches von wie vielen */
    uint64_t fertig, alle;   /* Byte */
    char name[96];
} sys_arbeit_stand_t;

/* liste: Pfade hintereinander, jeder mit 0 am Ende, am Schluss eine 0 mehr. Was es am Ziel schon gibt, bekommt eine Nummer.
 * platz: freie Byte am Ziel, UINT64_MAX wenn nur innerhalb eines Speichers verschoben wird. Liefert NULL oder den Grund, warum es nicht geklappt hat. */
const char *sys_dateien_arbeit(sys_arbeit_t was, const char *liste, const char *ziel, uint64_t platz, sys_arbeit_stand_t *stand);

/* Im Hintergrund. Das Ergebnis kommt als Mitteilung. false, wenn schon etwas läuft. Die Liste kommt aus malloc und wird
 * in jedem Fall freigegeben. Beim Sichern und Wiederherstellen bleiben liste und ziel NULL. */
bool sys_speicher_arbeit(sys_arbeit_t was, char *liste, const char *ziel);
void sys_speicher_stand(sys_arbeit_stand_t *ziel);
void sys_speicher_abbrechen(void);

/* Alles auf Anfang, danach neu starten */
void sys_werkszustand(void);
