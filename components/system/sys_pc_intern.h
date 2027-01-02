/* Zwischen sys_pc.c (Protokoll) und den beiden Wegen sys_pc_usb.c und sys_pc_netz.c */
#pragma once

#include "sys_pc.h"

#define PC_BREIT 1024
#define PC_HOCH 600
#define PC_ZEILEN 608 /* der Decoder rundet die Höhe auf 16 auf */

typedef enum { PC_KEINER, PC_USB, PC_NETZ } pc_weg_t;

/* Der Weg steht, gleich kommt der erste Block. USB verdrängt WLAN, umgekehrt gibt es false. */
bool pc_beginnt(pc_weg_t weg, bool (*senden)(const uint8_t *d, size_t n));
/* Alles, was ankommt, in beliebigen Stücken. Wartet, bis Platz ist. false: kaputt oder verdrängt, bitte schließen. */
bool pc_daten(pc_weg_t weg, const uint8_t *d, size_t n);
void pc_endet(pc_weg_t weg);

void pc_usb_schalten(bool an);
bool pc_usb_da(void);

void pc_netz_schalten(bool an);
void pc_netz_frage(char zahl[8], char name[33]);
void pc_netz_antwort(bool ja);

/* JPEG nach RGB565. Ohne Hardware am PC ersetzt (tools/simulator/pc). */
bool pc_jpeg_start(void);
void pc_jpeg_stopp(void);
void *pc_jpeg_puffer(bool aus, size_t n);
bool pc_jpeg(const uint8_t *d, size_t n, void *ziel, size_t platz);
