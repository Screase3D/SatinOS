/* Werkzeuge fürs eigene Netz. Ein Auftrag läuft zur Zeit, Ergebnisse holt sich die Oberfläche ab. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool laeuft;
    int anzahl;             /* fertige Versuche */
    int ms[32];             /* -1 ohne Antwort */
    char ziel[64], ip[16];
    char fehler[48];
} sys_ping_t;

void sys_ping_start(const char *ziel, int versuche);
void sys_ping_stopp(void);
void sys_ping_stand(sys_ping_t *ziel);

typedef struct { uint8_t ip[4]; uint8_t mac[6]; } sys_geraet_t;
typedef struct {
    bool laeuft;
    int prozent, anzahl;
    sys_geraet_t geraete[254];
} sys_scan_t;

void sys_scan_start(void);
void sys_scan_stand(sys_scan_t *ziel);

/* Übliche Ports eines Geräts prüfen */
typedef struct { uint16_t port; const char *name; } sys_port_t;
#define SYS_PORTE 16
extern const sys_port_t SYS_PORT_LISTE[SYS_PORTE];
void sys_porte_start(const uint8_t ip[4]);
bool sys_porte_stand(uint32_t *offen); /* Bit je Eintrag. true, solange die Prüfung läuft */

/* Weckt ein Gerät im Netz auf (Wake on LAN) */
bool sys_wecken(const uint8_t mac[6]);
