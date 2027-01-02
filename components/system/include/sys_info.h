/* Messwerte des Geräts */
#pragma once

#include <stdint.h>

typedef struct {
    int last[2];            /* Auslastung je Kern in Prozent seit dem letzten Aufruf */
    uint32_t intern_frei, intern_gesamt, psram_frei, psram_gesamt; /* Byte */
    float grad;             /* NAN ohne Fühler */
    uint32_t laufzeit_s;
    int takt_mhz;
    const char *neustart;   /* Grund des letzten Starts */
} sys_info_t;

/* Startet neu und legt sich noch vor dem Display schlafen. sekunden 0: nur RESET oder der Schalter weckt. */
void sys_ausschalten(int sekunden);
void sys_ausschalten_pruefen(void); /* als Erstes beim Start */
void sys_info(sys_info_t *ziel); /* nur aus der Oberfläche aufrufen */
