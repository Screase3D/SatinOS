/* Updates aus den GitHub-Releases, mit Signaturprüfung und Rückkehr zur vorherigen Version */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SYS_UPDATE_RUHE,       /* noch nicht gesucht */
    SYS_UPDATE_SUCHT,
    SYS_UPDATE_AKTUELL,
    SYS_UPDATE_VERFUEGBAR,
    SYS_UPDATE_LAEDT,
    SYS_UPDATE_PRUEFT,
    SYS_UPDATE_BEREIT,     /* installiert, wartet auf den Neustart */
    SYS_UPDATE_FEHLER,
} sys_update_zustand_t;

typedef struct {
    sys_update_zustand_t zustand;
    char version[32];       /* gefundene Version ohne v */
    bool vorab;
    uint32_t groesse;       /* Byte */
    int prozent;
    char fehler[64];
    char notizen[4][120];
} sys_update_stand_t;

/* Startet den Dienst. Läuft eine frisch geladene Version zum ersten Mal, prüft er sie: Anzeige und Touch (touch_ok)
 * und ob das WLAN wieder erreichbar ist. Besteht sie nicht, startet das Gerät die vorherige. */
void sys_update_start(bool touch_ok);
/* Aus main, wenn schon die Anzeige nicht startet. Kehrt zurück, falls keine Probezeit läuft. */
void sys_update_start_gescheitert(void);

void sys_update_stand(sys_update_stand_t *ziel);
void sys_update_suchen(void);
void sys_update_installieren(void);

const char *sys_update_version(void);       /* laufende Version ohne v */
bool sys_update_vorherige(char *ziel, int platz);
/* Startet die vorherige Version. Kommt nur zurück, wenn das nicht geht. */
void sys_update_zurueck(void);
/* Version, die zuletzt nicht gestartet ist. false, wenn es keine gibt. */
bool sys_update_gescheitert(char *ziel, int platz);
/* > 0, wenn a neuer ist als b */
int sys_update_vergleichen(const char *a, const char *b);
