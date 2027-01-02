/* WLAN über den ESP32-C6. Alle Aufrufe kehren sofort zurück, die Arbeit macht ein eigener Task. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SYS_WLAN_STARTET,    /* Funkchip wird gestartet */
    SYS_WLAN_KEIN_FUNK,  /* Funkchip antwortet nicht */
    SYS_WLAN_AUS,
    SYS_WLAN_GETRENNT,
    SYS_WLAN_VERBINDET,
    SYS_WLAN_VERBUNDEN,  /* mit IP-Adresse */
} sys_wlan_zustand_t;

typedef enum {
    SYS_WLAN_OK,
    SYS_WLAN_PASSWORT_FALSCH,
    SYS_WLAN_NICHT_GEFUNDEN,
    SYS_WLAN_FEHLGESCHLAGEN,
} sys_wlan_fehler_t;

typedef struct {
    sys_wlan_zustand_t zustand;
    sys_wlan_fehler_t fehler; /* Ergebnis des letzten Versuchs */
    char name[33];            /* verbundenes Netz oder das des letzten Versuchs */
    char ip[16];
    int rssi;
    bool sucht;
    uint32_t suche_nr;        /* zählt mit jeder fertigen Suche hoch */
} sys_wlan_stand_t;

typedef struct {
    char name[33];
    int8_t rssi;
    bool offen;
    bool bekannt;
} sys_wlan_netz_t;

void sys_wlan_start(void);
void sys_wlan_stand(sys_wlan_stand_t *ziel);
/* Letztes Suchergebnis, stärkstes Netz zuerst. Liefert die Anzahl. */
int sys_wlan_netze(sys_wlan_netz_t *ziel, int platz);
void sys_wlan_suchen(void);
/* passwort NULL: das gespeicherte benutzen. Gespeichert wird erst, wenn die Verbindung steht. */
void sys_wlan_verbinden(const char *name, const char *passwort);
void sys_wlan_vergessen(const char *name);
void sys_wlan_schalten(bool an);
bool sys_wlan_hat_bekannte(void);
/* Gespeichertes Passwort, leer bei einem offenen Netz. false, wenn das Netz nicht bekannt ist. */
bool sys_wlan_passwort(const char *name, char ziel[65]);
#define SYS_WLAN_BEKANNTE 8
int sys_wlan_bekannte(char ziel[SYS_WLAN_BEKANNTE][33]); /* Namen der gespeicherten Netze */

/* Jeder einzelne Zugangspunkt der letzten Suche, für die Funkanalyse. Stärkster zuerst. */
typedef struct {
    char name[33];          /* leer, wenn versteckt */
    int8_t rssi;
    uint8_t kanal;
    bool breit;             /* belegt 40 MHz */
    const char *schutz;
} sys_wlan_punkt_t;
int sys_wlan_punkte(sys_wlan_punkt_t *ziel, int platz);
