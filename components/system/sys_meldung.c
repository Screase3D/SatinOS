#include "sys_meldung.h"

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_sperre;
static sys_meldung_t s_liste[SYS_MELDUNGEN]; /* neueste zuerst */
static int s_anzahl;
static uint32_t s_nr;

static void sperren(void) { xSemaphoreTake(s_sperre, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_sperre); }

void sys_meldung_start(void)
{
    s_sperre = xSemaphoreCreateMutex();
    if (!s_sperre) abort();
}

/* Kürzt, ohne einen Umlaut zu zerschneiden */
static void kopieren(char *ziel, const char *quelle, size_t platz)
{
    if (strlcpy(ziel, quelle, platz) < platz) return;
    size_t n = platz - 1;
    while (n && ((uint8_t)quelle[n] & 0xC0) == 0x80) n--;
    ziel[n] = 0;
}

void sys_melden(sys_meldung_art_t art, const char *titel, const char *text)
{
    const time_t t = time(NULL);
    sperren();
    if (s_anzahl < SYS_MELDUNGEN) s_anzahl++;
    memmove(&s_liste[1], &s_liste[0], (s_anzahl - 1) * sizeof *s_liste);
    s_liste[0] = (sys_meldung_t){ .nr = ++s_nr, .art = art, .zeit = t > 1700000000 ? t : 0 };
    kopieren(s_liste[0].titel, titel, sizeof s_liste[0].titel);
    kopieren(s_liste[0].text, text, sizeof s_liste[0].text);
    freigeben();
}

int sys_meldungen(sys_meldung_t *ziel, int platz)
{
    sperren();
    const int n = s_anzahl < platz ? s_anzahl : platz;
    memcpy(ziel, s_liste, n * sizeof *ziel);
    freigeben();
    return n;
}

int sys_meldungen_ungelesen(void)
{
    int n = 0;
    sperren();
    for (int i = 0; i < s_anzahl; i++) n += !s_liste[i].gelesen;
    freigeben();
    return n;
}

uint32_t sys_meldung_letzte(void) { return s_nr; }

void sys_meldungen_gelesen(void)
{
    sperren();
    for (int i = 0; i < s_anzahl; i++) s_liste[i].gelesen = true;
    freigeben();
}

void sys_meldung_loeschen(uint32_t nr)
{
    sperren();
    int k = 0;
    for (int i = 0; i < s_anzahl; i++) if (nr && s_liste[i].nr != nr) s_liste[k++] = s_liste[i];
    s_anzahl = k;
    freigeben();
}
