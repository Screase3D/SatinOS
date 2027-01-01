#include "sys_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "board.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "sys_speicher.h"
#include "sys_wlan.h"

const char *const SYS_TEST_NAMEN[SYS_TESTS] = { "Arbeitsspeicher", "Interner Speicher", "SD-Karte", "Touch-Controller", "Temperaturfühler", "WLAN",
                                                "Internet", "Bild", "Berührung", "Lautsprecher", "Mikrofon" };
static sys_test_stand_t s_stand[SYS_TESTS];
static volatile bool s_laeuft;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void sys_test_eintragen(sys_test_t i, sys_test_zustand_t zustand, const char *text)
{
    taskENTER_CRITICAL(&s_mux);
    s_stand[i].zustand = zustand;
    strlcpy(s_stand[i].text, text ? text : "", sizeof s_stand[i].text);
    taskEXIT_CRITICAL(&s_mux);
}

void sys_test_stand(sys_test_stand_t ziel[SYS_TESTS])
{
    taskENTER_CRITICAL(&s_mux);
    memcpy(ziel, s_stand, sizeof s_stand);
    taskEXIT_CRITICAL(&s_mux);
}

bool sys_test_laeuft(void) { return s_laeuft; }

int sys_test_text(char *z, size_t platz)
{
    static const char *const art[] = { "offen", "läuft", "in Ordnung", "PROBLEM", "nicht möglich" };
    sys_test_stand_t *s = malloc(sizeof s_stand);
    int n = 0;
    if (!s) return 0;
    sys_test_stand(s);
    for (int i = 0; i < SYS_TESTS && n < (int)platz; i++) {
        n += snprintf(z + n, platz - n, "%s: %s%s%s\n", SYS_TEST_NAMEN[i], art[s[i].zustand], s[i].text[0] ? ", " : "", s[i].text);
    }
    free(s);
    return n < (int)platz ? n : (int)platz - 1;
}

static float mb_je_s(size_t bytes, int64_t us) { return us > 0 ? (float)bytes / us : 0; }

static void psram(void)
{
    /* Größer als der L2-Cache, sonst misst man ihn statt des PSRAM */
    const size_t n = 1024 * 1024;
    uint32_t *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    char z[72];
    if (!p) {
        sys_test_eintragen(SYS_TEST_PSRAM, SYS_TEST_FEHLT, "kein freier Block mit 1 MB");
        return;
    }
    int falsch = 0;
    uint32_t summe = 0;
    int64_t schreiben = 0, lesen = 0;
    for (int runde = 0; runde < 4; runde++) {
        const uint32_t muster = (const uint32_t[]){ 0x55555555, 0xAAAAAAAA, 0x12345678, 0xFFFFFFFF }[runde];
        int64_t t = esp_timer_get_time();
        for (size_t i = 0; i < n / 4; i++) p[i] = muster ^ i;
        schreiben += esp_timer_get_time() - t;
        t = esp_timer_get_time();
        for (size_t i = 0; i < n / 4; i++) summe += p[i] != (muster ^ i);
        lesen += esp_timer_get_time() - t;
        falsch += summe;
        vTaskDelay(1);
    }
    free(p);
    if (falsch) snprintf(z, sizeof z, "%d falsche Werte", falsch);
    else snprintf(z, sizeof z, "schreibt %.0f MB/s, liest %.0f MB/s", (double)mb_je_s(4 * n, schreiben), (double)mb_je_s(4 * n, lesen));
    sys_test_eintragen(SYS_TEST_PSRAM, falsch ? SYS_TEST_SCHLECHT : SYS_TEST_GUT, z);
}

static void dateien(sys_test_t i, const char *wurzel, size_t gesamt)
{
    const size_t stueck = 32 * 1024;
    char pfad[64], z[72];
    uint8_t *p = heap_caps_malloc(stueck, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!p) p = malloc(stueck);
    snprintf(pfad, sizeof pfad, "%s/test.tmp", wurzel);
    FILE *f = p ? fopen(pfad, "wb") : NULL;
    const char *fehler = f ? NULL : "lässt sich nicht beschreiben";
    int64_t t = esp_timer_get_time(), schreiben = 0, lesen = 0;
    if (f) setvbuf(f, NULL, _IONBF, 0);
    for (size_t o = 0; f && !fehler && o < gesamt; o += stueck) {
        for (size_t k = 0; k < stueck; k++) p[k] = (uint8_t)(k * 31 + o / stueck);
        if (fwrite(p, 1, stueck, f) != stueck) fehler = "Schreiben fehlgeschlagen";
    }
    if (f && fclose(f) && !fehler) fehler = "Schreiben fehlgeschlagen";
    schreiben = esp_timer_get_time() - t;
    f = fehler ? NULL : fopen(pfad, "rb");
    if (!f && !fehler) fehler = "Lesen fehlgeschlagen";
    if (f) setvbuf(f, NULL, _IONBF, 0);
    t = esp_timer_get_time();
    for (size_t o = 0; f && !fehler && o < gesamt; o += stueck) {
        if (fread(p, 1, stueck, f) != stueck) fehler = "Lesen fehlgeschlagen";
        for (size_t k = 0; !fehler && k < stueck; k += 97) if (p[k] != (uint8_t)(k * 31 + o / stueck)) fehler = "Inhalt kommt verändert zurück";
    }
    lesen = esp_timer_get_time() - t;
    if (f) fclose(f);
    unlink(pfad);
    free(p);
    if (!fehler) snprintf(z, sizeof z, "schreibt %.2f MB/s, liest %.2f MB/s", (double)mb_je_s(gesamt, schreiben), (double)mb_je_s(gesamt, lesen));
    sys_test_eintragen(i, fehler ? SYS_TEST_SCHLECHT : SYS_TEST_GUT, fehler ? fehler : z);
}

static void internet(void)
{
    char z[72];
    const struct addrinfo wunsch = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo *r = NULL;
    int64_t t = esp_timer_get_time();
    if (getaddrinfo("github.com", "443", &wunsch, &r) || !r) {
        sys_test_eintragen(SYS_TEST_INTERNET, SYS_TEST_SCHLECHT, "Namen werden nicht aufgelöst (DNS)");
        return;
    }
    const int dns = (esp_timer_get_time() - t) / 1000;
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    const struct timeval frist = { .tv_sec = 6 };
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &frist, sizeof frist);
    t = esp_timer_get_time();
    const bool ok = s >= 0 && !connect(s, r->ai_addr, r->ai_addrlen);
    const int weg = (esp_timer_get_time() - t) / 1000;
    if (s >= 0) close(s);
    freeaddrinfo(r);
    if (ok) snprintf(z, sizeof z, "Name in %d ms, Verbindung in %d ms", dns, weg);
    sys_test_eintragen(SYS_TEST_INTERNET, ok ? SYS_TEST_GUT : SYS_TEST_SCHLECHT, ok ? z : "github.com nimmt keine Verbindung an");
}

static void aufgabe(void *arg)
{
    char z[72];
    psram();
    sys_test_eintragen(SYS_TEST_INTERN, SYS_TEST_LAEUFT, "");
    if (sys_daten_da()) dateien(SYS_TEST_INTERN, sys_pfad_daten(), 256 * 1024);
    else sys_test_eintragen(SYS_TEST_INTERN, SYS_TEST_SCHLECHT, "nicht eingebunden");
    sys_test_eintragen(SYS_TEST_SD, SYS_TEST_LAEUFT, "");
    if (sys_sd_suchen()) dateien(SYS_TEST_SD, sys_pfad_sd(), 2 * 1024 * 1024);
    else sys_test_eintragen(SYS_TEST_SD, SYS_TEST_FEHLT, "keine lesbare Karte, sie braucht FAT32");
    sys_test_eintragen(SYS_TEST_TOUCH, board_touch_ok() ? SYS_TEST_GUT : SYS_TEST_SCHLECHT, board_touch_ok() ? "antwortet" : "antwortet nicht");
    const float grad = board_temperatur();
    if (isnan(grad)) strcpy(z, "antwortet nicht");
    else snprintf(z, sizeof z, "Chip %.1f °C%s", (double)grad, grad > 85 ? ", zu heiß" : "");
    sys_test_eintragen(SYS_TEST_FUEHLER, isnan(grad) || grad > 85 ? SYS_TEST_SCHLECHT : SYS_TEST_GUT, z);
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    if (w.zustand == SYS_WLAN_VERBUNDEN) {
        snprintf(z, sizeof z, "verbunden, %d dBm", w.rssi);
        sys_test_eintragen(SYS_TEST_WLAN, SYS_TEST_GUT, z);
        sys_test_eintragen(SYS_TEST_INTERNET, SYS_TEST_LAEUFT, "");
        internet();
    } else {
        const bool kaputt = w.zustand == SYS_WLAN_KEIN_FUNK;
        sys_test_eintragen(SYS_TEST_WLAN, kaputt ? SYS_TEST_SCHLECHT : SYS_TEST_FEHLT, kaputt ? "Funkchip antwortet nicht" : "nicht verbunden");
        sys_test_eintragen(SYS_TEST_INTERNET, SYS_TEST_FEHLT, "braucht WLAN");
    }
    s_laeuft = false;
    vTaskDelete(NULL);
}

void sys_test_start(void)
{
    if (s_laeuft) return;
    s_laeuft = true;
    for (int i = 0; i < SYS_TESTS_VON_SELBST; i++) sys_test_eintragen(i, i ? SYS_TEST_OFFEN : SYS_TEST_LAEUFT, "");
    if (xTaskCreatePinnedToCore(aufgabe, "test", 6144, NULL, 2, NULL, 0) != pdPASS) s_laeuft = false;
}
