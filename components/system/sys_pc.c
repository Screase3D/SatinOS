/* Protokoll zum PC, unabhängig vom Weg. Aufbau der Blöcke: docs/PC-PROTOKOLL.md
 *
 * Ein Bild läuft so: Der Task des Weges (USB oder WLAN) schreibt das JPEG in einen von zwei Eingangspuffern, der Task hier
 * öffnet es mit dem Hardware-Decoder in eins von zwei Bildern, und der LVGL-Task holt sich das fertige ab. Jede Stufe
 * arbeitet schon am nächsten Bild, während die nächste das vorige verarbeitet. Der PC schickt höchstens zwei Bilder ohne
 * Quittung, dadurch staut sich nichts und die Verzögerung bleibt klein. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sys_pc_intern.h"
#include "sys_werte.h"

#define EINGANG (512 * 1024)
#define AUSGANG (PC_BREIT * PC_ZEILEN * 2)
#define STILLE_US 5000000 /* so lange ohne Lebenszeichen gilt der PC als weg */

enum { A_HALLO = 1, A_BILD, A_WERTE, A_LEBT, A_TON };                      /* vom PC */
enum { A_ICH = 1, A_GEZEIGT, A_WUNSCH, A_LEBE, A_FINGER, A_BEFEHL }; /* zum PC */

static const char *TAG = "pc";
static SemaphoreHandle_t s_m, s_sendet, s_lesen, s_arbeit; /* s_lesen: der Empfang, wird immer zuerst genommen */
static int64_t s_seit; /* Beginn der Verbindung, unter s_m */
static sys_pc_stand_t s_stand = { .laut = -1, .stumm = -1, .mikro_stumm = -1 };
static sys_pc_wunsch_t s_wunsch = { .bilder = 30 };
static _Atomic pc_weg_t s_weg;
static bool (*s_senden)(const uint8_t *, size_t);
static _Atomic int64_t s_zuletzt;

static void sperren(void) { xSemaphoreTake(s_m, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_m); }

/* ---- Senden ---- */

static void senden(int art, const void *d, size_t n)
{
    uint8_t b[400] = { 'S', 'P', 1, art, n, n >> 8 };
    if (n > sizeof b - 8) return;
    if (n) memcpy(b + 8, d, n);
    xSemaphoreTake(s_sendet, portMAX_DELAY);
    sperren();
    bool (*const s)(const uint8_t *, size_t) = s_senden;
    freigeben();
    if (s) s(b, n + 8);
    xSemaphoreGive(s_sendet);
}

static void wunsch_senden(void)
{
    char z[120];
    sperren();
    const sys_pc_wunsch_t w = s_wunsch;
    freigeben();
    const int n = snprintf(z, sizeof z, "bild=%d\nmonitor=%d\nlage=%d\nbilder=%d\nguete=%d\n", w.bild, w.monitor, w.lage, w.bilder, w.guete);
    senden(A_WUNSCH, z, n);
}

/* ms: öffnen, gewartet: so lange war vorher kein Bild frei, weil die Anzeige nicht nachkam */
static void quittieren(uint32_t nr, int ms, int gewartet)
{
    const uint8_t b[] = { nr, nr >> 8, nr >> 16, nr >> 24, ms, ms >> 8, gewartet, gewartet >> 8 };
    senden(A_GEZEIGT, b, sizeof b);
}

/* ---- Puffer für die Bilder ---- */

enum { FREI, FUELLT, VOLL, OFFEN }; /* OFFEN: der Decoder liest */
static struct { uint8_t *d; size_t n; uint32_t nr; _Atomic uint8_t stand; } s_ein[2];
static uint8_t *s_aus[2];
static int s_fertig = -1, s_gezeigt = -1; /* unter s_m */
static _Atomic bool s_soll; /* s_wunsch.bild, ohne Sperre lesbar */
static _Atomic bool s_bereit;
static int s_zahl, s_bytes, s_ms;         /* dieser Sekunde, unter s_m */

static int leerer(void)
{
    int z = -1;
    sperren(); /* sonst könnte puffer_stellen() ihn im selben Moment freigeben */
    for (int i = 0; i < 2 && s_bereit && z < 0; i++) if (s_ein[i].stand == FREI) s_ein[z = i].stand = FUELLT;
    freigeben();
    return z;
}

/* ---- Empfang ---- */

typedef struct {
    uint8_t kopf[12]; /* beim Bild gehört die Nummer mit dazu */
    size_t da, rest;
    int puffer;       /* -1: Inhalt geht in text oder ins Leere */
    bool laeuft;
    char text[1024];
} empfang_t;
static empfang_t s_e[PC_NETZ + 1];

static void verwerfen(empfang_t *e)
{
    if (e->puffer >= 0) s_ein[e->puffer].stand = FREI;
    e->puffer = -1;
    e->da = e->rest = 0;
    e->laeuft = false;
}

static char *wert_von(char **rest, char **schluessel)
{
    for (char *z; (z = strsep(rest, "\n"));) {
        char *g = strchr(z, '=');
        if (!g) continue;
        *g = 0;
        *schluessel = z;
        return g + 1;
    }
    return NULL;
}

static sys_pc_werte_t s_werte;
static int64_t s_werte_zeit;

static void werte_lesen(char *t)
{
    static const char *const NAME[SYS_PC_WERTE] = {
        [SYS_PC_CPU] = "cpu", [SYS_PC_CPU_MHZ] = "cpu_mhz", [SYS_PC_RAM] = "ram", [SYS_PC_RAM_GESAMT] = "ram_gesamt", [SYS_PC_GPU] = "gpu",
        [SYS_PC_GPU_TEMP] = "gpu_temp", [SYS_PC_GPU_MHZ] = "gpu_mhz", [SYS_PC_GPU_WATT] = "gpu_watt", [SYS_PC_GPU_LUEFTER] = "gpu_luefter",
        [SYS_PC_VRAM] = "vram", [SYS_PC_VRAM_GESAMT] = "vram_gesamt", [SYS_PC_EMPFANG] = "empfang", [SYS_PC_SENDEN] = "senden",
        [SYS_PC_LESEN] = "lesen", [SYS_PC_SCHREIBEN] = "schreiben", [SYS_PC_LAUFZEIT] = "laufzeit",
    };
    sperren();
    for (int i = 0; i < SYS_PC_WERTE; i++) s_werte.wert[i] = NAN;
    for (char *k, *w; (w = wert_von(&t, &k));) {
        if (!strcmp(k, "cpu_name")) strlcpy(s_werte.cpu, w, sizeof s_werte.cpu);
        if (!strcmp(k, "gpu_name")) strlcpy(s_werte.gpu, w, sizeof s_werte.gpu);
        for (int i = 0; i < SYS_PC_WERTE; i++) {
            char *ende;
            const float f = strcmp(k, NAME[i]) ? NAN : strtof(w, &ende);
            if (isfinite(f) && ende != w) s_werte.wert[i] = f;
        }
    }
    const int art[2] = { SYS_PC_CPU, SYS_PC_GPU };
    for (int i = 0; i < 2; i++) {
        uint8_t *v = i ? s_werte.gpu_verlauf : s_werte.cpu_verlauf;
        const float f = s_werte.wert[art[i]];
        memmove(v, v + 1, SYS_PC_VERLAUF - 1);
        v[SYS_PC_VERLAUF - 1] = isnan(f) ? 255 : fminf(100, fmaxf(0, roundf(f)));
    }
    s_werte.nr++;
    s_werte_zeit = esp_timer_get_time();
    freigeben();
}

static void hallo(char *t)
{
    char z[120];
    sperren();
    s_stand.monitore = 0;
    s_stand.steuern = -1;
    s_stand.name[0] = s_stand.programm[0] = 0;
    for (char *k, *w; (w = wert_von(&t, &k));) {
        if (!strcmp(k, "name")) strlcpy(s_stand.name, w, sizeof s_stand.name);
        if (!strcmp(k, "programm")) strlcpy(s_stand.programm, w, sizeof s_stand.programm);
        if (!strcmp(k, "steuern")) s_stand.steuern = atoi(w) != 0;
        if (!strcmp(k, "monitor") && s_stand.monitore < SYS_PC_MONITORE) strlcpy(s_stand.monitor[s_stand.monitore++], w, sizeof s_stand.monitor[0]);
    }
    const bool neu = !s_stand.verbunden;
    s_stand.verbunden = true;
    s_stand.ueber_usb = s_weg == PC_USB;
    if (neu) {
        s_seit = esp_timer_get_time();
        s_stand.laut = s_stand.stumm = s_stand.mikro_stumm = -1;
        memset(s_werte.cpu_verlauf, 255, sizeof s_werte.cpu_verlauf);
        memset(s_werte.gpu_verlauf, 255, sizeof s_werte.gpu_verlauf);
        s_werte.cpu[0] = s_werte.gpu[0] = 0;
    }
    freigeben();
    if (neu) ESP_LOGI(TAG, "verbunden über %s", s_weg == PC_USB ? "USB" : "WLAN");
    const int n = snprintf(z, sizeof z, "name=SatinOS\nversion=%s\nbreit=%d\nhoch=%d\n", esp_app_get_description()->version, PC_BREIT, PC_HOCH);
    senden(A_ICH, z, n);
    wunsch_senden();
}

static void ton(char *t)
{
    sperren();
    s_stand.laut = s_stand.stumm = s_stand.mikro_stumm = -1; /* ohne Lautsprecher oder Mikrofon fehlt der Wert */
    for (char *k, *w; (w = wert_von(&t, &k));) {
        const int z = atoi(w);
        if (!strcmp(k, "laut")) s_stand.laut = z < 0 ? 0 : z > 100 ? 100 : z;
        if (!strcmp(k, "stumm")) s_stand.stumm = z != 0;
        if (!strcmp(k, "mikro_stumm")) s_stand.mikro_stumm = z != 0;
    }
    freigeben();
}

static void block_fertig(empfang_t *e)
{
    const int art = e->kopf[3];
    if (art == A_BILD) {
        if (e->puffer < 0) {
            /* Kein Platz oder nicht gewünscht. Ohne Quittung würde der PC ewig warten. */
            quittieren(e->kopf[8] | e->kopf[9] << 8 | e->kopf[10] << 16 | (uint32_t)e->kopf[11] << 24, 0, 0);
        } else {
            s_ein[e->puffer].stand = VOLL;
            e->puffer = -1;
            xSemaphoreGive(s_arbeit);
        }
    } else {
        e->text[e->da] = 0;
        if (art == A_HALLO) hallo(e->text);
        else if (art == A_WERTE && s_stand.verbunden) werte_lesen(e->text);
        else if (art == A_TON && s_stand.verbunden) ton(e->text);
    }
    verwerfen(e);
}

/* false: kein gültiger Kopf */
static bool block_beginnt(empfang_t *e)
{
    const uint8_t *k = e->kopf;
    const size_t n = k[4] | k[5] << 8 | k[6] << 16 | (size_t)k[7] << 24;
    const bool bild = k[3] == A_BILD;
    if (k[0] != 'S' || k[1] != 'P' || k[2] != 1 || n > EINGANG + 4 || (bild && n <= 4)) return false;
    e->rest = bild ? n - 4 : n;
    e->laeuft = true;
    if (bild) {
        for (int i = 0; s_bereit && s_soll && (e->puffer = leerer()) < 0 && i < 500; i++) vTaskDelay(pdMS_TO_TICKS(2));
        if (e->puffer >= 0) {
            s_ein[e->puffer].n = e->rest;
            s_ein[e->puffer].nr = k[8] | k[9] << 8 | k[10] << 16 | (uint32_t)k[11] << 24;
        }
        sperren();
        s_bytes += n;
        freigeben();
    }
    e->da = 0;
    return true;
}

static bool einlesen(pc_weg_t weg, const uint8_t *d, size_t n)
{
    empfang_t *e = &s_e[weg];
    if (s_weg != weg) {
        verwerfen(e);
        return false;
    }
    if (n) s_zuletzt = esp_timer_get_time();
    while (n) {
        if (!e->laeuft) {
            const size_t soll = e->da > 3 && e->kopf[3] == A_BILD ? 12 : 8;
            e->kopf[e->da++] = *d++;
            n--;
            if (e->da < soll) continue;
            if (!block_beginnt(e)) {
                ESP_LOGW(TAG, "Kopf %02x %02x %02x %02x passt nicht", e->kopf[0], e->kopf[1], e->kopf[2], e->kopf[3]);
                verwerfen(e);
                return false;
            }
        }
        const size_t k = n < e->rest ? n : e->rest;
        if (e->kopf[3] == A_BILD) {
            if (e->puffer >= 0) memcpy(s_ein[e->puffer].d + e->da, d, k);
            e->da += k;
        } else {
            const size_t frei = sizeof e->text - 1 - e->da, t = k < frei ? k : frei; /* was nicht passt, fällt weg */
            memcpy(e->text + e->da, d, t);
            e->da += t;
        }
        d += k;
        n -= k;
        e->rest -= k;
        if (!e->rest) block_fertig(e);
    }
    return true;
}

bool pc_daten(pc_weg_t weg, const uint8_t *d, size_t n)
{
    xSemaphoreTake(s_lesen, portMAX_DELAY);
    const bool ok = einlesen(weg, d, n);
    xSemaphoreGive(s_lesen);
    return ok;
}

bool pc_beginnt(pc_weg_t weg, bool (*s)(const uint8_t *, size_t))
{
    xSemaphoreTake(s_lesen, portMAX_DELAY);
    sperren();
    const bool ja = s_weg == PC_KEINER || s_weg == weg || weg == PC_USB;
    if (ja) {
        s_weg = weg;
        s_senden = s;
        s_stand.verbunden = false;
        s_zuletzt = esp_timer_get_time();
    }
    freigeben();
    if (ja) verwerfen(&s_e[weg]);
    xSemaphoreGive(s_lesen);
    return ja;
}

void pc_endet(pc_weg_t weg)
{
    xSemaphoreTake(s_lesen, portMAX_DELAY);
    sperren();
    const bool war = s_weg == weg;
    if (war) {
        s_weg = PC_KEINER;
        s_senden = NULL;
        if (s_stand.verbunden) ESP_LOGI(TAG, "getrennt");
        s_stand.verbunden = false;
        s_stand.monitore = 0;
    }
    freigeben();
    verwerfen(&s_e[weg]);
    xSemaphoreGive(s_lesen);
}

/* ---- Decoder und Aufsicht ---- */

static void puffer_stellen(void)
{
    const bool soll = s_soll;
    static int64_t naechster;
    if (soll && (s_bereit || esp_timer_get_time() < naechster)) return;
    if (soll) {
        bool ok = pc_jpeg_start();
        for (int i = 0; i < 2; i++) {
            if (!s_ein[i].d) s_ein[i].d = pc_jpeg_puffer(false, EINGANG);
            if (!s_aus[i]) s_aus[i] = pc_jpeg_puffer(true, AUSGANG);
            ok = ok && s_ein[i].d && s_aus[i];
        }
        s_stand.kein_speicher = !ok;
        s_bereit = ok;
        if (ok) return;
        naechster = esp_timer_get_time() + 2000000;
    }
    /* Ist noch etwas in Gebrauch, versucht es die nächste Runde wieder */
    uint8_t *alt[4];
    sperren();
    s_bereit = false;
    bool frei = s_gezeigt < 0 && (s_ein[0].d || s_ein[1].d || s_aus[0] || s_aus[1]);
    if (s_gezeigt < 0) s_fertig = -1;
    for (int i = 0; i < 2; i++) {
        if (s_ein[i].stand == VOLL) s_ein[i].stand = FREI;
        frei = frei && s_ein[i].stand == FREI;
    }
    for (int i = 0; i < 2 && frei; i++) {
        alt[i] = s_ein[i].d;
        alt[i + 2] = s_aus[i];
        s_ein[i].d = s_aus[i] = NULL;
    }
    freigeben();
    if (!frei) return;
    for (int i = 0; i < 4; i++) free(alt[i]);
    pc_jpeg_stopp();
}

static void oeffnen(int i)
{
    int z = -1;
    const int64_t an = esp_timer_get_time();
    s_ein[i].stand = OFFEN;
    while (s_bereit && s_soll && z < 0) { /* auf ein Bild warten, das weder zu sehen noch fertig ist */
        sperren();
        for (int k = 0; k < 2; k++) if (k != s_fertig && k != s_gezeigt) z = k;
        freigeben();
        if (z < 0) vTaskDelay(pdMS_TO_TICKS(1));
    }
    const int64_t los = esp_timer_get_time();
    const bool gut = z >= 0 && pc_jpeg(s_ein[i].d, s_ein[i].n, s_aus[z], AUSGANG);
    const int us = esp_timer_get_time() - los;
    const uint32_t nr = s_ein[i].nr;
    s_ein[i].stand = FREI;
    sperren();
    if (gut) {
        s_fertig = z;
        s_zahl++;
        s_ms += us;
    }
    freigeben();
    quittieren(nr, us / 1000, (los - an) / 1000);
}

/* ---- Zum PC: Finger und Befehle. Der LVGL-Task legt sie nur ab, ein stockendes WLAN soll ihn nicht aufhalten. ---- */

typedef struct { uint8_t was; int16_t x, y; } finger_t;
static finger_t s_finger[16];
static char s_befehl[6][40];
static int s_finger_n, s_befehl_n; /* alles unter s_m */

static void post_raus(void)
{
    finger_t f[16];
    char b[6][40];
    sperren();
    const int n = s_finger_n, m = s_befehl_n;
    memcpy(f, s_finger, sizeof f);
    memcpy(b, s_befehl, sizeof b);
    s_finger_n = s_befehl_n = 0;
    freigeben();
    for (int i = 0; i < n; i++) senden(A_FINGER, (const uint8_t[]){ f[i].was, f[i].x, f[i].x >> 8, f[i].y, f[i].y >> 8 }, 5);
    for (int i = 0; i < m; i++) senden(A_BEFEHL, b[i], strlen(b[i]));
}

void sys_pc_finger(sys_pc_finger_t was, int x, int y, bool maus)
{
    const finger_t f = { was | maus << 4, x < 0 ? 0 : x >= PC_BREIT ? PC_BREIT - 1 : x, y < 0 ? 0 : y >= PC_HOCH ? PC_HOCH - 1 : y };
    sperren();
    if (s_stand.verbunden && s_stand.steuern == 1) {
        /* Von mehreren Bewegungen zählt die letzte. Auflegen und Loslassen gehen nie verloren. */
        if (s_finger_n && was == SYS_PC_BEWEGT && s_finger[s_finger_n - 1].was == f.was) s_finger[s_finger_n - 1] = f;
        else if (s_finger_n < 15 || (s_finger_n < 16 && was == SYS_PC_HOCH)) s_finger[s_finger_n++] = f;
    }
    freigeben();
    xSemaphoreGive(s_arbeit);
}

void sys_pc_befehl(const char *name, const char *wert)
{
    char z[40];
    snprintf(z, sizeof z, "%s=%s\n", name, wert);
    const size_t vorn = strlen(name) + 1;
    sperren();
    if (s_stand.verbunden && s_stand.steuern == 1) {
        /* Beim Ziehen am Regler zählt der letzte Stand */
        if (s_befehl_n && strcmp(name, "taste") && !strncmp(s_befehl[s_befehl_n - 1], z, vorn)) s_befehl_n--;
        if (s_befehl_n < 6) strlcpy(s_befehl[s_befehl_n++], z, sizeof z);
    }
    freigeben();
    xSemaphoreGive(s_arbeit);
}

static void aufgabe(void *arg)
{
    int64_t sekunde = esp_timer_get_time();
    while (true) {
        puffer_stellen();
        post_raus();
        int i = -1;
        for (int k = 0; k < 2; k++) if (s_ein[k].stand == VOLL && (i < 0 || (int32_t)(s_ein[k].nr - s_ein[i].nr) < 0)) i = k;
        if (s_bereit && i >= 0) oeffnen(i);
        else xSemaphoreTake(s_arbeit, pdMS_TO_TICKS(100));
        const int64_t t = esp_timer_get_time();
        if (t - sekunde < 1000000) continue;
        sperren();
        s_stand.bilder = (s_zahl * 1000000LL + (t - sekunde) / 2) / (t - sekunde);
        s_stand.kbyte = s_bytes * 1000LL / (t - sekunde);
        s_stand.dekodieren_ms = s_zahl ? (s_ms / s_zahl + 500) / 1000 : 0;
        s_zahl = s_bytes = s_ms = 0;
        const bool da = s_stand.verbunden;
        freigeben();
        sekunde = t;
        if (da) senden(A_LEBE, NULL, 0);
        /* Ein gezogenes Kabel meldet der USB-Teil nicht immer, WLAN achtet selbst auf Stille */
        if (s_weg == PC_USB && t - s_zuletzt > STILLE_US) pc_endet(PC_USB);
    }
}

/* ---- Für die Oberfläche ---- */

void sys_pc_start(void)
{
    s_m = xSemaphoreCreateMutex();
    s_sendet = xSemaphoreCreateMutex();
    s_lesen = xSemaphoreCreateMutex();
    s_arbeit = xSemaphoreCreateBinary();
    if (!s_m || !s_sendet || !s_lesen || !s_arbeit) abort();
    for (int i = 0; i <= PC_NETZ; i++) s_e[i].puffer = -1;
    s_stand.usb_an = sys_wert("pc_usb", 1);
    s_stand.wlan_an = sys_wert("pc_wlan", 0);
    xTaskCreatePinnedToCore(aufgabe, "pc", 4096, NULL, 4, NULL, 0);
    if (s_stand.usb_an) pc_usb_schalten(true);
    if (s_stand.wlan_an) pc_netz_schalten(true);
}

void sys_pc_schalten(bool usb, bool an)
{
    sys_wert_setzen(usb ? "pc_usb" : "pc_wlan", an);
    sperren();
    if (usb) s_stand.usb_an = an;
    else s_stand.wlan_an = an;
    freigeben();
    if (usb) pc_usb_schalten(an);
    else pc_netz_schalten(an);
}

void sys_pc_stand(sys_pc_stand_t *z)
{
    sperren();
    *z = s_stand;
    z->seit_s = (esp_timer_get_time() - s_seit) / 1000000;
    freigeben();
    z->usb_da = pc_usb_da();
    pc_netz_frage(z->zahl, z->zahl_name);
}

void sys_pc_wuenschen(const sys_pc_wunsch_t *w)
{
    sperren();
    const bool gleich = !memcmp(w, &s_wunsch, sizeof *w), da = s_stand.verbunden;
    s_wunsch = *w;
    s_soll = w->bild;
    freigeben();
    xSemaphoreGive(s_arbeit);
    if (da && !gleich) wunsch_senden();
}

const void *sys_pc_bild(void)
{
    sperren();
    const int i = s_fertig;
    if (i >= 0) s_gezeigt = i;
    s_fertig = -1;
    freigeben();
    return i < 0 ? NULL : s_aus[i];
}

void sys_pc_bild_weg(void)
{
    sperren();
    s_gezeigt = s_fertig = -1;
    freigeben();
}

bool sys_pc_werte(sys_pc_werte_t *z)
{
    sperren();
    const bool da = s_stand.verbunden && s_werte.nr && esp_timer_get_time() - s_werte_zeit < STILLE_US;
    if (da) *z = s_werte;
    freigeben();
    return da;
}

void sys_pc_erlauben(bool ja) { pc_netz_antwort(ja); }
