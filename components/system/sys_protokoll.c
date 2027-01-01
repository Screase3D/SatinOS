#include "sys_protokoll.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "esp_attr.h"
#include "esp_core_dump.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "sys_info.h"
#include "sys_speicher.h"
#include "sys_test.h"
#include "sys_update.h"
#include "sys_wlan.h"

#define PLATZ (48 * 1024)
#define NACHHALL 3000 /* so viel bleibt im Speicher der Uhr stehen, wenn das Programm abstürzt */
#define KENNUNG 0x5A71B0C5u

static char *s_ring;
static size_t s_stelle, s_voll;
static SemaphoreHandle_t s_sperre;
static vprintf_like_t s_vorher;
static char s_kurz[120];
static char *s_letzte; /* Mitschrift vor dem Absturz, bis sie gespeichert ist */
static RTC_NOINIT_ATTR struct { uint32_t kennung, stelle, voll; char text[NACHHALL]; } s_rtc;

static void anhaengen(const char *t, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (t[i] == '\r') continue;
        if (t[i] == '\033') { /* Farben weglassen */
            while (i < n && t[i] != 'm') i++;
            continue;
        }
        if (s_ring) {
            s_ring[s_stelle] = t[i];
            s_stelle = (s_stelle + 1) % PLATZ;
            if (s_voll < PLATZ) s_voll++;
        }
        s_rtc.text[s_rtc.stelle] = t[i];
        s_rtc.stelle = (s_rtc.stelle + 1) % NACHHALL;
        if (s_rtc.voll < NACHHALL) s_rtc.voll++;
    }
}

static int schreiben(const char *format, va_list werte)
{
    static char zeile[256]; /* nicht auf dem Stack, manche Tasks haben wenig */
    if (!xPortInIsrContext() && xSemaphoreTake(s_sperre, pdMS_TO_TICKS(20))) {
        va_list kopie;
        va_copy(kopie, werte);
        const int n = vsnprintf(zeile, sizeof zeile, format, kopie);
        va_end(kopie);
        if (n > 0) anhaengen(zeile, n < (int)sizeof zeile ? n : (int)sizeof zeile - 1);
        if (n >= (int)sizeof zeile) anhaengen("\n", 1);
        xSemaphoreGive(s_sperre);
    }
    return s_vorher(format, werte);
}

void sys_protokoll_start(void)
{
    const esp_reset_reason_t g = esp_reset_reason();
    const bool absturz = g == ESP_RST_PANIC || g == ESP_RST_INT_WDT || g == ESP_RST_TASK_WDT || g == ESP_RST_WDT;
    if (absturz && s_rtc.kennung == KENNUNG && s_rtc.stelle < NACHHALL && s_rtc.voll <= NACHHALL && (s_letzte = malloc(NACHHALL + 1))) {
        const size_t n = s_rtc.voll;
        for (size_t i = 0; i < n; i++) s_letzte[i] = s_rtc.text[(s_rtc.stelle + NACHHALL - n + i) % NACHHALL];
        s_letzte[n] = 0;
    }
    s_rtc.kennung = KENNUNG;
    s_rtc.stelle = s_rtc.voll = 0;
    s_sperre = xSemaphoreCreateMutex();
    s_ring = heap_caps_malloc(PLATZ, MALLOC_CAP_SPIRAM);
    if (s_sperre) s_vorher = esp_log_set_vprintf(schreiben);
}

size_t sys_protokoll_lesen(char *ziel, size_t platz)
{
    *ziel = 0;
    if (!s_sperre || !s_ring || platz < 2) return 0;
    xSemaphoreTake(s_sperre, portMAX_DELAY);
    size_t n = s_voll < platz - 1 ? s_voll : platz - 1;
    for (size_t i = 0; i < n; i++) ziel[i] = s_ring[(s_stelle + PLATZ - n + i) % PLATZ];
    const bool mitten = n < s_voll || s_voll == PLATZ;
    xSemaphoreGive(s_sperre);
    ziel[n] = 0;
    /* Nicht mitten in einer Zeile anfangen */
    const char *z = mitten ? strchr(ziel, '\n') : NULL;
    if (z) {
        n -= z + 1 - ziel;
        memmove(ziel, z + 1, n + 1);
    }
    return n;
}

/* ---- Absturz ---- */

static void pfad(char *z, size_t n) { snprintf(z, n, "%s/absturz.txt", sys_pfad_daten()); }

const char *sys_absturz_kurz(void) { return s_kurz; }

#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
static int abbild(char *z, size_t n)
{
    esp_core_dump_summary_t *s = malloc(sizeof *s);
    char grund[160] = "";
    int k = 0;
    if (!s) return 0;
    if (esp_core_dump_image_check() == ESP_OK) {
        if (esp_core_dump_get_panic_reason(grund, sizeof grund) == ESP_OK) k += snprintf(z + k, n - k, "Grund: %s\n", grund);
        if (esp_core_dump_get_summary(s) == ESP_OK) {
            k += snprintf(z + k, n - k, "Task: %s\nPC 0x%08lx, RA 0x%08lx, SP 0x%08lx, mcause 0x%lx, mtval 0x%08lx\nFirmware: %.16s\n", s->exc_task,
                          (unsigned long)s->exc_pc, (unsigned long)s->ex_info.ra, (unsigned long)s->ex_info.sp, (unsigned long)s->ex_info.mcause,
                          (unsigned long)s->ex_info.mtval, (const char *)s->app_elf_sha256);
            snprintf(s_kurz, sizeof s_kurz, "%.60s im Task %.20s", grund[0] ? grund : "Fehler", s->exc_task);
            /* Rücksprungadressen aus dem Stack, damit findet addr2line den Weg */
            const uint32_t *w = (const uint32_t *)s->exc_bt_info.stackdump;
            k += snprintf(z + k, n - k, "Stack:");
            for (size_t i = 0; i < s->exc_bt_info.dump_size / 4 && k < (int)n - 12; i++) {
                if ((w[i] >> 24) == 0x48 || (w[i] >> 20) == 0x4FF) k += snprintf(z + k, n - k, " %08lx", (unsigned long)w[i]);
            }
            if (k < (int)n - 2) k += snprintf(z + k, n - k, "\n");
        }
        esp_core_dump_image_erase();
    }
    free(s);
    return k < (int)n ? k : (int)n - 1;
}
#else
static int abbild(char *z, size_t n) { return 0; }
#endif

void sys_absturz_sichern(void)
{
    const size_t platz = NACHHALL + 4096;
    char *t = s_letzte ? heap_caps_malloc(platz, MALLOC_CAP_SPIRAM) : NULL;
    if (t) {
        int n = snprintf(t, platz, "Version %s\n", sys_update_version());
        n += abbild(t + n, platz - n);
        n += snprintf(t + n, platz - n, "\nLetzte Zeilen davor:\n%s\n", s_letzte);
        char p[48];
        pfad(p, sizeof p);
        sys_datei_schreiben(p, t, n < (int)platz ? n : (int)platz - 1);
        if (!s_kurz[0]) strcpy(s_kurz, "Ursache unbekannt");
    }
    free(t);
    free(s_letzte);
    s_letzte = NULL;
}

char *sys_absturz_bericht(void)
{
    char p[48];
    pfad(p, sizeof p);
    return sys_datei_lesen(p, 8192, NULL);
}

void sys_absturz_loeschen(void)
{
    char p[48];
    pfad(p, sizeof p);
    remove(p);
    s_kurz[0] = 0;
}

/* ---- Bericht ---- */

char *sys_bericht(size_t *laenge)
{
    const size_t platz = PLATZ + 16 * 1024;
    char *t = heap_caps_malloc(platz, MALLOC_CAP_SPIRAM);
    if (!t) return NULL;
    int n = 0;
#define DAZU(...) n += snprintf(t + n, platz - n, __VA_ARGS__)
    sys_info_t i;
    sys_info(&i);
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    const time_t jetzt = time(NULL);
    struct tm z;
    localtime_r(&jetzt, &z);
    DAZU("SatinOS %s, %04d-%02d-%02d %02d:%02d\n", sys_update_version(), z.tm_year + 1900, z.tm_mon + 1, z.tm_mday, z.tm_hour, z.tm_min);
    DAZU("Letzter Start: %s, läuft seit %lu s\n", i.neustart, (unsigned long)i.laufzeit_s);
    DAZU("Intern frei %lu von %lu, kleinster Stand %u, größter Block %u\n", (unsigned long)i.intern_frei, (unsigned long)i.intern_gesamt,
         (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    DAZU("PSRAM frei %lu von %lu, kleinster Stand %u\n", (unsigned long)i.psram_frei, (unsigned long)i.psram_gesamt,
         (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
    DAZU("Chip %.1f Grad, %d MHz, Last %d %% und %d %%\n", (double)i.grad, i.takt_mhz, i.last[0], i.last[1]);
    DAZU("WLAN Zustand %d, Fehler %d, %d dBm\n", w.zustand, w.fehler, w.rssi); /* Name und Adresse bleiben draußen */
    for (int sd = 0; sd < 2; sd++) {
        uint64_t belegt, gesamt;
        if (sys_speicher_platz(sd, &belegt, &gesamt)) DAZU("%s: %llu von %llu Byte belegt\n", sd ? "SD-Karte" : "Intern", (unsigned long long)belegt, (unsigned long long)gesamt);
        else DAZU("%s: nicht da\n", sd ? "SD-Karte" : "Intern");
    }
    DAZU("\n== Gerätetest ==\n");
    n += sys_test_text(t + n, platz - n);
    char *a = sys_absturz_bericht();
    DAZU("\n== Letzter Absturz ==\n%s\n", a ? a : "keiner\n");
    free(a);
    DAZU("== Mitschrift ==\n");
#undef DAZU
    if (n >= (int)platz) n = platz - 1;
    n += sys_protokoll_lesen(t + n, platz - n);
    if (laenge) *laenge = n;
    return t;
}

bool sys_bericht_schreiben(char *p, size_t platz)
{
    size_t n;
    char *t = sys_bericht(&n);
    if (!t) return false;
    const time_t jetzt = time(NULL);
    struct tm z;
    localtime_r(&jetzt, &z);
    const char *wurzel = sys_sd_suchen() ? sys_pfad_sd() : sys_pfad_daten();
    snprintf(p, platz, "%s/SatinOS", wurzel);
    mkdir(p, 0775);
    snprintf(p, platz, "%s/SatinOS/Bericht %04d-%02d-%02d %02d-%02d-%02d.txt", wurzel, z.tm_year + 1900, z.tm_mon + 1, z.tm_mday, z.tm_hour, z.tm_min, z.tm_sec);
    const bool ok = sys_datei_schreiben(p, t, n);
    free(t);
    return ok;
}
