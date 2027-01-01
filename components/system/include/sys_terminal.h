/* Eine Terminalsitzung, über SSH oder eine UART-Buchse. Läuft weiter, auch wenn die Seite zu ist. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sys_server.h"
#include "sys_vt.h"

typedef enum {
    SYS_TERM_AUS,
    SYS_TERM_VERBINDET,
    SYS_TERM_FRAGT,  /* Serverschlüssel unbekannt oder geändert, wartet auf sys_term_vertrauen() */
    SYS_TERM_LAEUFT,
    SYS_TERM_ENDE,   /* meldung sagt, warum. Der letzte Bildschirm bleibt lesbar. */
} sys_term_zustand_t;

typedef struct {
    sys_term_zustand_t zustand;
    bool seriell;
    int nr;                /* Server oder Buchse */
    char name[40];
    char meldung[120];
    bool geaendert;        /* bei FRAGT: Der Schlüssel war früher ein anderer */
    uint8_t abdruck[32];
} sys_term_stand_t;

/* passwort nur, wenn keins gespeichert ist. false, wenn noch eine Sitzung läuft oder der Speicher fehlt. */
bool sys_term_ssh(int nr, const char *passwort);
typedef enum { SYS_ENDE_CR, SYS_ENDE_LF, SYS_ENDE_CRLF } sys_zeilenende_t; /* was die Eingabetaste seriell schickt */
bool sys_term_seriell(int buchse, int baud, sys_zeilenende_t ende);
void sys_term_vertrauen(bool ja);
void sys_term_trennen(void);
void sys_term_schliessen(void); /* nach ENDE: Bildschirm freigeben */
void sys_term_stand(sys_term_stand_t *ziel);

void sys_term_senden(const char *text, size_t n);
void sys_term_taste(vt_taste_t taste, bool alt, bool strg);
bool sys_term_maus(int knopf, int spalte, int zeile, bool gedrueckt); /* false, wenn es keiner hören will */
void sys_term_groesse(int spalten, int zeilen);

/* Zum Zeichnen. Liefert NULL ohne Bildschirm, dann auch nicht freigeben. Kurz halten. */
const vt_t *sys_term_sperren(void);
void sys_term_freigeben(void);
