/* Die Display-Seite der PC-Verbindung am Rechner: sys_pc.c und sys_pc_netz.c wie im Gerät, nur der JPEG-Decoder fehlt, die
 * Bilder landen stattdessen unter aus/pc.jpg. Befehle über die Standardeingabe, siehe test.py. "zufall" füttert den Empfang
 * mit beschädigten Daten. */
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "esp_app_desc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"
#include "../../../components/system/sys_pc_intern.h"
#include "sys_werte.h"

int64_t esp_timer_get_time(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}
const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t d = { "v0.0.0-sim" };
    return &d;
}
int sys_wert(const char *k, int s) { return strcmp(k, "pc_wlan") ? 0 : 1; }
void sys_wert_setzen(const char *k, int w) { }

/* NVS: ein Blob, liegt in aus/pc_partner.bin */
#define BLOB "aus/pc_partner.bin"
esp_err_t nvs_open(const char *b, int art, nvs_handle_t *h) { return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *z, size_t *n)
{
    FILE *f = fopen(BLOB, "rb");
    if (!f) return ESP_FAIL;
    *n = fread(z, 1, *n, f);
    fclose(f);
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *d, size_t n)
{
    FILE *f = fopen(BLOB, "wb");
    fwrite(d, 1, n, f);
    fclose(f);
    return ESP_OK;
}
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k) { remove(BLOB); return ESP_OK; }

static int s_decoder, s_dauer = 15;
static long s_offen;
bool pc_jpeg_start(void) { s_decoder = 1; return true; }
void pc_jpeg_stopp(void) { s_decoder = 0; }
void *pc_jpeg_puffer(bool aus, size_t n) { s_offen++; return malloc(n); }
bool pc_jpeg(const uint8_t *d, size_t n, void *ziel, size_t platz)
{
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8 || d[n - 2] != 0xFF || d[n - 1] != 0xD9) return false;
    FILE *f = fopen("aus/pc.neu", "wb");
    fwrite(d, 1, n, f);
    fclose(f);
    rename("aus/pc.neu", "aus/pc.jpg");
    memset(ziel, 0, platz);
    usleep(s_dauer * 1000);
    return true;
}
void pc_usb_schalten(bool an) { }
bool pc_usb_da(void) { return false; }

static _Atomic int s_bilder;
static bool s_an;
static pthread_mutex_t s_ui = PTHREAD_MUTEX_INITIALIZER; /* am Gerät macht beides der LVGL-Task */
static void anzeige(void *arg)
{
    while (true) {
        pthread_mutex_lock(&s_ui);
        if (s_an && sys_pc_bild()) s_bilder++;
        pthread_mutex_unlock(&s_ui);
        usleep(16000);
    }
}

static long s_gesendet;
static bool zaehlen(const uint8_t *d, size_t n) { s_gesendet += n; return true; }

static int zufall(void)
{
    static uint8_t b[700000];
    srand(7);
    long gut = 0;
    for (int runde = 0; runde < 3000; runde++) {
        if (!pc_beginnt(PC_USB, zaehlen)) abort();
        /* Gültige Blöcke hintereinander, dann ein paar Bytes verdrehen und in zufälligen Stücken einspielen */
        size_t n = 0;
        for (int i = 0; i < 6; i++) {
            const int art = rand() % 6 + 1;
            size_t l = art == 2 ? rand() % 60000 + 5 : rand() % 3000;
            const uint8_t k[8] = { 'S', 'P', 1, art, l, l >> 8, l >> 16, 0 };
            memcpy(b + n, k, 8);
            for (size_t x = 0; x < l; x++) b[n + 8 + x] = "\nabc=1.9monitorcpu_name\nlaut=\nsteuern="[rand() % 38];
            n += 8 + l;
        }
        for (int i = rand() % 4; i > 0; i--) b[rand() % (rand() % 3 ? 60 : n)] = rand();
        for (size_t x = 0; x < n;) {
            size_t k = rand() % 9000 + 1;
            if (k > n - x) k = n - x;
            if (!pc_daten(PC_USB, b + x, k)) break;
            x += k;
            if (x == n) gut++;
        }
        sys_pc_bild();
        pc_endet(PC_USB);
    }
    printf("3000 Runden ohne Absturz, %ld davon bis zum Ende gelesen\n", gut);
    return 0;
}

int main(int n, char **a)
{
    signal(SIGPIPE, SIG_IGN); /* gibt es am Gerät nicht */
    setvbuf(stdout, NULL, _IOLBF, 0);
    sys_pc_start();
    if (n > 1 && !strcmp(a[1], "zufall")) {
        s_dauer = 0;
        sys_pc_wuenschen(&(sys_pc_wunsch_t){ .bild = true, .bilder = 30 });
        return zufall();
    }
    faden(anzeige, NULL);
    char z[200];
    while (fgets(z, sizeof z, stdin)) {
        int p[4] = { 0 };
        char wort[20] = "";
        sscanf(z, "%19s %d %d %d %d", wort, p, p + 1, p + 2, p + 3);
        if (!strcmp(wort, "stand")) {
            sys_pc_stand_t s;
            sys_pc_stand(&s);
            printf("verbunden=%d zahl=%s zahl_name=%s name=%s programm=%s monitore=%d monitor0=%s bilder=%d kbyte=%d gezeigt=%d decoder=%d steuern=%d laut=%d stumm=%d\n", s.verbunden, s.zahl, s.zahl_name,
                   s.name, s.programm, s.monitore, s.monitor[0], s.bilder, s.kbyte, s_bilder, s_decoder, s.steuern, s.laut, s.stumm);
        } else if (!strcmp(wort, "werte")) {
            sys_pc_werte_t w;
            if (!sys_pc_werte(&w)) puts("keine");
            else printf("nr=%u cpu=%.1f mhz=%.0f ram=%.0f von %.0f gpu=%.1f temp=%.1f empfang=%.1f laufzeit=%.0f \"%s\" \"%s\" verlauf %d %d\n", w.nr, w.wert[SYS_PC_CPU], w.wert[SYS_PC_CPU_MHZ], w.wert[SYS_PC_RAM],
                        w.wert[SYS_PC_RAM_GESAMT], w.wert[SYS_PC_GPU], w.wert[SYS_PC_GPU_TEMP], w.wert[SYS_PC_EMPFANG], w.wert[SYS_PC_LAUFZEIT], w.cpu, w.gpu, w.cpu_verlauf[SYS_PC_VERLAUF - 2], w.cpu_verlauf[SYS_PC_VERLAUF - 1]);
        } else if (!strcmp(wort, "erlauben")) {
            sys_pc_erlauben(p[0]);
            puts("ok");
        } else if (!strcmp(wort, "bild")) {
            pthread_mutex_lock(&s_ui);
            s_an = p[0];
            sys_pc_wuenschen(&(sys_pc_wunsch_t){ .bild = p[0], .monitor = p[1], .lage = p[2], .bilder = p[3] });
            if (p[1] == 99) usleep(20000); /* wer beim Abbauen der Seite trödelt, darf trotzdem nichts liegen lassen */
            if (!p[0]) sys_pc_bild_weg();
            pthread_mutex_unlock(&s_ui);
            puts("ok");
        } else if (!strcmp(wort, "finger")) {
            sys_pc_finger(p[0], p[1], p[2], p[3]);
            puts("ok");
        } else if (!strcmp(wort, "befehl")) {
            char name[20] = "", wert[20] = "";
            sscanf(z, "%*s %19s %19s", name, wert);
            sys_pc_befehl(name, wert);
            puts("ok");
        } else if (!strcmp(wort, "wlan")) {
            sys_pc_schalten(false, p[0]);
            puts("ok");
        } else if (!strcmp(wort, "vergessen")) {
            sys_pc_vergessen();
            puts("ok");
        } else if (!strcmp(wort, "dauer")) {
            s_dauer = p[0];
            puts("ok");
        }
    }
    return 0;
}
