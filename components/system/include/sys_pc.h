/* Verbindung zum Programm "SatinOS für Windows": per USB (Buchse J16) oder WLAN. Aufbau der Daten: docs/PC-PROTOKOLL.md */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYS_PC_MONITORE 6

typedef struct {
    bool usb_an, wlan_an;       /* Einstellungen */
    bool usb_da;                /* ein PC hat das Kabel erkannt, das Programm muss dafür nicht laufen */
    bool verbunden, ueber_usb;
    int seit_s;                 /* so lange schon verbunden */
    char name[33], programm[16]; /* Name des PCs, Version des Programms */
    int monitore;
    char monitor[SYS_PC_MONITORE][40];
    /* Ein neuer PC möchte über WLAN verbinden. Beide zeigen dieselbe Zahl, hier wird erlaubt oder abgelehnt. */
    char zahl[8];               /* leer: niemand fragt */
    char zahl_name[33];
    /* Bildübertragung, gemessen über die letzte Sekunde */
    bool kein_speicher;
    int bilder, kbyte, dekodieren_ms; /* je Sekunde, je Sekunde, je Bild */
    int steuern;                /* darf das Display den PC bedienen? 1 ja, 0 dort nicht erlaubt, -1 das Programm ist zu alt */
    int laut, stumm, mikro_stumm; /* Lautstärke in %, 0 oder 1, -1 unbekannt */
} sys_pc_stand_t;

typedef enum { SYS_PC_EINPASSEN, SYS_PC_FUELLEN, SYS_PC_STRECKEN, SYS_PC_ORIGINAL /* 1:1, folgt dem Mauszeiger */ } sys_pc_lage_t;
typedef struct {
    bool bild;                  /* Bildschirm des PCs schicken */
    int monitor;                /* ab 0 */
    sys_pc_lage_t lage;
    int bilder;                 /* höchstens so viele je Sekunde */
    int guete;                  /* 0: das Programm richtet sich nach der Verbindung, sonst 1 bis 100 */
} sys_pc_wunsch_t;

void sys_pc_start(void);        /* einmal beim Start */
void sys_pc_schalten(bool usb, bool an);
void sys_pc_stand(sys_pc_stand_t *ziel);
void sys_pc_wuenschen(const sys_pc_wunsch_t *w); /* gilt auch für spätere Verbindungen, bis etwas anderes gewünscht wird */
/* Neues Bild, 1024 x 600 in RGB565, oder NULL. Nur aus dem LVGL-Task. Das vorige Bild darf danach niemand mehr lesen. */
const void *sys_pc_bild(void);
/* Nach wuenschen() ohne bild: gibt das gezeigte Bild frei */
void sys_pc_bild_weg(void);

/* ---- Den PC bedienen. Wirkt nur, wenn es dort erlaubt ist (steuern). ---- */
typedef enum { SYS_PC_HOCH, SYS_PC_RUNTER, SYS_PC_BEWEGT } sys_pc_finger_t;
/* x und y im gezeigten Bild. Kehrt sofort zurück, gesendet wird im Hintergrund. maus: Zeiger bewegen statt berühren */
void sys_pc_finger(sys_pc_finger_t was, int x, int y, bool maus);
/* Zum Beispiel ("laut", "40"), ("stumm", "1"), ("taste", "pause"). Die Liste steht in docs/PC-PROTOKOLL.md. */
void sys_pc_befehl(const char *name, const char *wert);

void sys_pc_erlauben(bool ja);
#define SYS_PC_GEKOPPELTE 4
int sys_pc_gekoppelte(char namen[SYS_PC_GEKOPPELTE][33]);
void sys_pc_vergessen(void);    /* alle gekoppelten PCs */

/* ---- Messwerte des PCs. NAN heißt: Diese Quelle gibt es dort nicht. ---- */

typedef enum {
    SYS_PC_CPU,                 /* % */
    SYS_PC_CPU_MHZ,
    SYS_PC_RAM, SYS_PC_RAM_GESAMT, /* MB */
    SYS_PC_GPU,                 /* % */
    SYS_PC_GPU_TEMP,            /* °C */
    SYS_PC_GPU_MHZ,
    SYS_PC_GPU_WATT,
    SYS_PC_GPU_LUEFTER,         /* U/min */
    SYS_PC_VRAM, SYS_PC_VRAM_GESAMT, /* MB */
    SYS_PC_EMPFANG, SYS_PC_SENDEN, /* KB/s */
    SYS_PC_LESEN, SYS_PC_SCHREIBEN, /* KB/s */
    SYS_PC_LAUFZEIT,            /* Minuten seit dem Start */
    SYS_PC_WERTE
} sys_pc_wert_t;
#define SYS_PC_VERLAUF 120      /* Sekunden */
typedef struct {
    uint32_t nr;                /* zählt mit jeder Messung */
    float wert[SYS_PC_WERTE];
    char cpu[48], gpu[48];      /* Namen, leer wenn unbekannt */
    uint8_t cpu_verlauf[SYS_PC_VERLAUF], gpu_verlauf[SYS_PC_VERLAUF]; /* %, der neueste zuletzt, 255 ohne Wert */
} sys_pc_werte_t;
bool sys_pc_werte(sys_pc_werte_t *ziel); /* false, solange keine aktuellen da sind */
