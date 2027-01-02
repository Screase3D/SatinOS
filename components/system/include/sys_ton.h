/* Töne, Musik und Aufnahmen. Alle Aufrufe kehren sofort zurück, die Arbeit macht ein eigener Task. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { SYS_TON_KLICK, SYS_TON_HINWEIS, SYS_TON_LINKS, SYS_TON_RECHTS, SYS_TON_WECKER_1, SYS_TON_WECKER_2, SYS_TON_WECKER_3, SYS_TON_STUMM } sys_ton_t;

void sys_ton_start(void);
/* Spielt einmal über die laufende Musik. Wecktöne wiederholen sich bis sys_ton_stopp(). */
void sys_ton(sys_ton_t ton);
/* ton 0 bis 2, laut 10 bis 100 unabhängig von der übrigen Lautstärke. schwillt: fängt leise an. */
void sys_ton_wecker(int ton, int laut, bool schwillt);
void sys_ton_stopp(void);
int sys_ton_laut(void); /* 0 bis 100 */
void sys_ton_laut_setzen(int prozent);
/* Anteile an der Lautstärke, 0 bis 100. Der Wecker hat seine eigene. */
typedef enum { SYS_LAUT_MUSIK, SYS_LAUT_HINWEIS, SYS_LAUT_TIPPEN, SYS_LAUT_ARTEN } sys_laut_art_t;
int sys_ton_anteil(sys_laut_art_t art);
void sys_ton_anteil_setzen(sys_laut_art_t art, int prozent, bool merken);

typedef enum { SYS_MUSIK_AUS, SYS_MUSIK_LAEUFT, SYS_MUSIK_PAUSE } sys_musik_zustand_t;

typedef struct {
    sys_musik_zustand_t zustand;
    bool liest_ein;         /* Karte wird nach Musik durchsucht */
    int anzahl, stelle;     /* Titel in der Liste, laufender Titel oder -1 */
    uint32_t liste_nr;      /* ändert sich mit jeder neuen Liste */
    int sekunde, dauer;     /* Dauer 0, solange sie nicht bekannt ist */
    bool zufall, wiederholen;
    char titel[96], interpret[96];
    char fehler[64];
} sys_musik_stand_t;

void sys_musik_stand(sys_musik_stand_t *ziel);
void sys_musik_einlesen(void);
/* Dateiname ohne Ordner und Endung. false, wenn es die Stelle nicht gibt. */
bool sys_musik_name(int stelle, char *ziel, int platz);
void sys_musik_spielen(int stelle);
void sys_musik_datei(const char *pfad); /* einzelne Datei, ohne die Liste zu ändern */
void sys_musik_pause(bool an);
void sys_musik_weiter(int richtung);    /* 1 nächster, -1 vorheriger */
void sys_musik_springen(int prozent);
void sys_musik_aus(void);
void sys_musik_modus(bool zufall, bool wiederholen);

/* Aufnahme als WAV. Liefert false, wenn kein Platz oder kein Mikrofon da ist. */
bool sys_aufnahme_start(const char *pfad); /* NULL misst nur den Pegel */
void sys_aufnahme_stopp(void);
bool sys_aufnahme_laeuft(int *sekunden, int *pegel); /* Pegel 0 bis 100 */
