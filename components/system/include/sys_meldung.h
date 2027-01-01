/* Mitteilungen. Dürfen aus jedem Task kommen. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef enum { SYS_MELDUNG_SYSTEM, SYS_MELDUNG_UPDATE, SYS_MELDUNG_UHR, SYS_MELDUNG_KALENDER, SYS_MELDUNG_SPEICHER,
               SYS_MELDUNG_WLAN, SYS_MELDUNG_ARTEN } sys_meldung_art_t;

typedef struct {
    uint32_t nr;
    sys_meldung_art_t art;
    time_t zeit;            /* 0, wenn die Uhr noch nicht gestellt war */
    bool gelesen;
    char titel[48];
    char text[120];
} sys_meldung_t;

#define SYS_MELDUNGEN 40

void sys_meldung_start(void);
void sys_melden(sys_meldung_art_t art, const char *titel, const char *text);
/* Neueste zuerst. Liefert die Anzahl. */
int sys_meldungen(sys_meldung_t *ziel, int platz);
int sys_meldungen_ungelesen(void);
uint32_t sys_meldung_letzte(void); /* höchste vergebene Nummer */
void sys_meldungen_gelesen(void);
void sys_meldung_loeschen(uint32_t nr); /* 0 löscht alle */
