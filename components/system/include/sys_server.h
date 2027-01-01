/* Gespeicherte SSH-Server und der eigene Schlüssel. Liegt im NVS, nicht im Dateibereich: Der Browserzugriff kommt nicht heran. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYS_SERVER_MAX 12

typedef enum { SYS_ANMELDUNG_FRAGEN, SYS_ANMELDUNG_PASSWORT, SYS_ANMELDUNG_SCHLUESSEL } sys_anmeldung_t;

typedef struct {
    char name[33], adresse[65], benutzer[33];
    char passwort[65];      /* nur bei SYS_ANMELDUNG_PASSWORT */
    uint16_t port;
    uint8_t anmeldung;
    uint8_t bekannt;        /* abdruck gilt */
    uint8_t abdruck[32];    /* SHA-256 des Serverschlüssels vom ersten Verbinden */
} sys_server_t;

int sys_server_anzahl(void);
bool sys_server(int nr, sys_server_t *ziel);
/* nr gleich der Anzahl hängt an. Liefert false, wenn es nicht gespeichert wurde. */
bool sys_server_setzen(int nr, const sys_server_t *server);
void sys_server_loeschen(int nr);

/* Öffentlicher Teil als Zeile für ~/.ssh/authorized_keys. Leer, wenn es keinen Schlüssel gibt. */
#define SYS_SCHLUESSEL_ZEILE 200
void sys_schluessel_zeile(char *ziel, size_t platz);
bool sys_schluessel_neu(void);
/* Privater Teil als PEM. Liefert die Länge ohne die abschließende Null. */
#define SYS_SCHLUESSEL_PEM 400
size_t sys_schluessel_pem(char *ziel, size_t platz);
/* SHA-256 so geschrieben wie bei ssh-keygen: "SHA256:..." */
void sys_abdruck_text(const uint8_t abdruck[32], char ziel[52]);
