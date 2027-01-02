#include "sys_ton.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sys_speicher.h"
#include "sys_werte.h"

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_MALLOC(n) heap_caps_malloc(n, MALLOC_CAP_SPIRAM)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "minimp3.h"
#pragma GCC diagnostic pop

#define TITEL_MAX 1000
#define PFAD 256
#define EIN_PLATZ (16 * 1024)
#define TON_HZ 44100

static const char *TAG = "ton";

typedef enum { A_TON, A_TON_STOPP, A_EINLESEN, A_SPIELEN, A_DATEI, A_PAUSE, A_WEITER, A_SPRINGEN, A_AUS, A_AUFNAHME } art_t;
typedef struct { art_t art; int wert; char *pfad; } auftrag_t;

static QueueHandle_t s_auftraege;
static SemaphoreHandle_t s_sperre;
static sys_musik_stand_t s_stand = { .stelle = -1 };
static char **s_liste;
static volatile int s_laut, s_anteil[SYS_LAUT_ARTEN];
static const char *const ANTEIL[] = { "laut_musik", "laut_hinweis", "laut_tippen" };

static void sperren(void) { xSemaphoreTake(s_sperre, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_sperre); }

/* ---- Töne ---- */

typedef struct { uint16_t hz, ms; } note_t;
static const note_t KLICK[] = { { 1800, 12 }, { 0, 0 } };
static const note_t HINWEIS[] = { { 880, 110 }, { 1319, 220 }, { 0, 0 } };
static const note_t PROBE[] = { { 440, 300 }, { 660, 300 }, { 880, 500 }, { 0, 0 } };
static const note_t WECKER_1[] = { { 659, 180 }, { 784, 180 }, { 988, 180 }, { 1319, 360 }, { 1, 700 }, { 0, 0 } };
static const note_t WECKER_2[] = { { 523, 400 }, { 659, 400 }, { 784, 400 }, { 659, 400 }, { 1, 600 }, { 0, 0 } };
static const note_t WECKER_3[] = { { 1760, 90 }, { 1, 60 }, { 1760, 90 }, { 1, 60 }, { 1760, 90 }, { 1, 600 }, { 0, 0 } };
static const note_t *const TOENE[] = { KLICK, HINWEIS, PROBE, PROBE, WECKER_1, WECKER_2, WECKER_3 };

static struct { const note_t *anfang, *note; bool endlos, schwillt, klick; int stelle, laut, still; float phase; int64_t gespielt; } s_ton;

/* Mischt den laufenden Ton dazu. Jede Note schwillt kurz an und klingt aus, sonst knackt es. */
static void ton_mischen(int16_t *lr, int anzahl, int hz, int faktor)
{
    for (int i = 0; i < anzahl && s_ton.note; i++) {
        const int laenge = s_ton.note->ms * hz / 1000, auf = hz / 250;
        if (s_ton.note->hz > 1) {
            const float h = s_ton.stelle < auf ? (float)s_ton.stelle / auf : 1 - (float)(s_ton.stelle - auf) / (laenge - auf + 1);
            s_ton.phase += 6.2831853f * s_ton.note->hz / hz;
            if (s_ton.phase > 6.2831853f) s_ton.phase -= 6.2831853f;
            const int v = (sinf(s_ton.phase) + 0.25f * sinf(2 * s_ton.phase)) * h * 15000 * faktor / 256;
            for (int k = 0; k < 2; k++) {
                if (k == s_ton.still) continue;
                const int s = lr[2 * i + k] + v;
                lr[2 * i + k] = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
            }
        }
        if (++s_ton.stelle >= laenge) {
            s_ton.stelle = 0;
            s_ton.phase = 0;
            if (!(++s_ton.note)->ms) s_ton.note = s_ton.endlos ? s_ton.anfang : NULL;
        }
    }
}

/* ---- Musik ---- */

static struct {
    FILE *f;
    bool wav;
    int hz, kanaele;
    long anfang, ende;      /* Tondaten in der Datei */
    uint8_t *ein;
    int voll;
    mp3dec_t dec;
    int64_t gespielt;       /* Abtastwerte seit Anfang oder Sprung */
    int basis_s;
    int kbit;
} s_m;

static void fehler(const char *text)
{
    sperren();
    strlcpy(s_stand.fehler, text, sizeof s_stand.fehler);
    freigeben();
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Text aus einem ID3-Feld nach UTF-8 */
static void id3_text(const uint8_t *p, int n, char *ziel, int platz)
{
    int k = 0, art = n ? *p++ : 0, i = 0;
    n--;
    bool gross = art == 2;
    if (art == 1 && n >= 2) { gross = p[0] == 0xFE; i = 2; }
    while (i < n && k < platz - 4) {
        uint32_t c;
        if (art == 1 || art == 2) {
            if (i + 1 >= n) break;
            c = gross ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
            i += 2;
        } else {
            c = p[i++];
        }
        if (!c) break;
        if (art == 3 || c < 0x80) { ziel[k++] = c; }
        else if (c < 0x800) { ziel[k++] = 0xC0 | c >> 6; ziel[k++] = 0x80 | (c & 63); }
        else { ziel[k++] = 0xE0 | c >> 12; ziel[k++] = 0x80 | (c >> 6 & 63); ziel[k++] = 0x80 | (c & 63); }
    }
    ziel[k] = 0;
}

static long id3_lesen(FILE *f, char *titel, char *interpret, int platz)
{
    uint8_t h[10];
    if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3)) return 0;
    const long ende = 10 + (h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9]);
    const int fassung = h[3];
    uint8_t feld[256];
    while (fassung >= 3 && ftell(f) + 10 < ende && fread(h, 1, 10, f) == 10 && h[0]) {
        const uint32_t n = fassung == 4 ? h[4] << 21 | h[5] << 14 | h[6] << 7 | h[7] : (uint32_t)h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7];
        if (!n || n > (uint32_t)ende) break;
        char *z = !memcmp(h, "TIT2", 4) ? titel : !memcmp(h, "TPE1", 4) ? interpret : NULL;
        const uint32_t da = z ? fread(feld, 1, n < sizeof feld ? n : sizeof feld, f) : 0;
        if (z) id3_text(feld, da, z, platz);
        fseek(f, n - da, SEEK_CUR);
    }
    return ende;
}

static void name_ohne(const char *pfad, char *ziel, int platz)
{
    const char *n = strrchr(pfad, '/');
    strlcpy(ziel, n ? n + 1 : pfad, platz);
    char *punkt = strrchr(ziel, '.');
    if (punkt && punkt != ziel) *punkt = 0;
}

static bool wav_kopf(void)
{
    uint8_t h[40];
    if (fread(h, 1, 12, s_m.f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
    bool format = false;
    while (fread(h, 1, 8, s_m.f) == 8) {
        const uint32_t n = le32(h + 4);
        if (!memcmp(h, "data", 4)) {
            s_m.anfang = ftell(s_m.f);
            if (n && s_m.anfang + (long)n < s_m.ende) s_m.ende = s_m.anfang + n;
            return format;
        }
        if (!memcmp(h, "fmt ", 4)) {
            if (n < 16 || fread(h, 1, 16, s_m.f) != 16) return false;
            s_m.kanaele = h[2];
            s_m.hz = le32(h + 4);
            format = h[0] == 1 && h[14] == 16 && (s_m.kanaele == 1 || s_m.kanaele == 2) && s_m.hz >= 8000 && s_m.hz <= 48000;
            fseek(s_m.f, n - 16, SEEK_CUR);
        } else {
            fseek(s_m.f, n + (n & 1), SEEK_CUR);
        }
    }
    return false;
}

static void schliessen(void)
{
    if (s_m.f) fclose(s_m.f);
    s_m.f = NULL;
    sperren();
    s_stand.zustand = SYS_MUSIK_AUS;
    s_stand.sekunde = s_stand.dauer = 0;
    freigeben();
}

static bool oeffnen(const char *pfad)
{
    schliessen();
    if (!s_m.ein) s_m.ein = heap_caps_malloc(EIN_PLATZ, MALLOC_CAP_SPIRAM);
    struct stat st;
    s_m.f = s_m.ein && !stat(pfad, &st) ? fopen(pfad, "rb") : NULL;
    /* Ohne eigenen Puffer liest die C-Bibliothek in winzigen Stücken, dann stockt die Musik. Ausgerichtet, damit die Karte ihn direkt füllt. */
    static char *puffer;
    if (!puffer) puffer = heap_caps_aligned_calloc(64, 1, EIN_PLATZ, MALLOC_CAP_SPIRAM);
    if (s_m.f && puffer) setvbuf(s_m.f, puffer, _IOFBF, EIN_PLATZ);
    if (!s_m.f) {
        fehler("Datei lässt sich nicht öffnen");
        return false;
    }
    char titel[96] = "", interpret[96] = "";
    s_m.ende = st.st_size;
    s_m.anfang = 0;
    s_m.voll = s_m.basis_s = s_m.kbit = s_m.hz = 0;
    s_m.gespielt = 0;
    const char *endung = strrchr(pfad, '.');
    s_m.wav = endung && !strcasecmp(endung, ".wav");
    if (s_m.wav) {
        if (!wav_kopf()) {
            schliessen();
            fehler("Nur WAV mit 16 Bit wird unterstützt");
            return false;
        }
    } else {
        s_m.anfang = id3_lesen(s_m.f, titel, interpret, sizeof titel);
        mp3dec_init(&s_m.dec);
    }
    fseek(s_m.f, s_m.anfang, SEEK_SET);
    if (!titel[0]) name_ohne(pfad, titel, sizeof titel);
    sperren();
    strlcpy(s_stand.titel, titel, sizeof s_stand.titel);
    strlcpy(s_stand.interpret, interpret, sizeof s_stand.interpret);
    s_stand.fehler[0] = 0;
    s_stand.zustand = SYS_MUSIK_LAEUFT;
    if (s_m.wav) s_stand.dauer = (s_m.ende - s_m.anfang) / (s_m.hz * s_m.kanaele * 2);
    freigeben();
    return true;
}

/* Nächstes Stück als Stereo. 0 heißt zu Ende. ziel fasst 1152 Werte je Kanal. */
static int dekodieren(int16_t *ziel)
{
    if (s_m.wav) {
        const long rest = (s_m.ende - ftell(s_m.f)) / (2 * s_m.kanaele);
        int n = rest > 0 ? fread(ziel, 2 * s_m.kanaele, rest < 1024 ? rest : 1024, s_m.f) : 0;
        if (s_m.kanaele == 1) for (int i = n - 1; i >= 0; i--) ziel[2 * i] = ziel[2 * i + 1] = ziel[i];
        return n;
    }
    for (;;) {
        if (s_m.voll < EIN_PLATZ / 2) s_m.voll += fread(s_m.ein + s_m.voll, 1, EIN_PLATZ - s_m.voll, s_m.f);
        if (s_m.voll < 4) return 0;
        mp3dec_frame_info_t info;
        const int n = mp3dec_decode_frame(&s_m.dec, s_m.ein, s_m.voll, ziel, &info);
        if (!info.frame_bytes) return 0;
        s_m.voll -= info.frame_bytes;
        memmove(s_m.ein, s_m.ein + info.frame_bytes, s_m.voll);
        if (!n) continue;
        s_m.hz = info.hz;
        /* Bei wechselnder Bitrate nähert sich der Mittelwert mit der Zeit an */
        s_m.kbit = s_m.kbit ? (s_m.kbit * 63 + info.bitrate_kbps * 1000 + 32) / 64 : info.bitrate_kbps * 1000;
        if (info.channels == 1) for (int i = n - 1; i >= 0; i--) ziel[2 * i] = ziel[2 * i + 1] = ziel[i];
        return n;
    }
}

static void stelle_melden(void)
{
    sperren();
    s_stand.sekunde = s_m.basis_s + (s_m.hz ? s_m.gespielt / s_m.hz : 0);
    if (!s_m.wav && s_m.kbit) s_stand.dauer = (int64_t)(s_m.ende - s_m.anfang) * 8 / s_m.kbit;
    if (s_stand.dauer && s_stand.sekunde > s_stand.dauer) s_stand.sekunde = s_stand.dauer;
    freigeben();
}

static void springen(int prozent)
{
    if (!s_m.f) return;
    long o = (long)((int64_t)(s_m.ende - s_m.anfang) * prozent / 100);
    if (s_m.wav) o -= o % (2 * s_m.kanaele);
    fseek(s_m.f, s_m.anfang + o, SEEK_SET);
    s_m.voll = 0;
    s_m.gespielt = 0;
    s_m.basis_s = s_stand.dauer * prozent / 100;
    if (!s_m.wav) mp3dec_init(&s_m.dec);
    stelle_melden();
}

static void titel_spielen(int i)
{
    /* Unlesbare Titel überspringen, aber nicht endlos */
    for (int versuch = 0; versuch < 5 && i >= 0 && i < s_stand.anzahl; versuch++, i++) {
        sperren();
        s_stand.stelle = i;
        freigeben();
        if (oeffnen(s_liste[i])) return;
    }
    sperren();
    s_stand.stelle = -1;
    freigeben();
}

static void weiter(int richtung, bool von_selbst)
{
    const int n = s_stand.anzahl;
    int i = s_stand.stelle;
    if (i < 0 || !n) {
        schliessen();
        return;
    }
    if (richtung < 0 && s_stand.sekunde > 3) { /* erst an den Anfang, beim zweiten Mal zum vorigen Titel */
        springen(0);
        return;
    }
    if (s_stand.zufall && n > 1) i = (i + 1 + esp_random() % (n - 1)) % n;
    else i += richtung;
    if (i >= n && (s_stand.wiederholen || !von_selbst)) i = 0;
    if (i < 0) i = n - 1;
    if (i >= n) {
        schliessen();
        sperren();
        s_stand.stelle = -1;
        freigeben();
        return;
    }
    titel_spielen(i);
}

static int nach_pfad(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

static void sammeln(const char *ordner, int tiefe, char **liste, int *n)
{
    DIR *d = opendir(ordner);
    if (!d) return;
    char *p = heap_caps_malloc(PFAD, MALLOC_CAP_SPIRAM);
    for (struct dirent *e; p && *n < TITEL_MAX && (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        if (snprintf(p, PFAD, "%s/%s", ordner, e->d_name) >= PFAD) continue;
        if (e->d_type == DT_DIR) {
            if (tiefe && strcmp(e->d_name, "System Volume Information")) sammeln(p, tiefe - 1, liste, n);
            continue;
        }
        const char *endung = strrchr(e->d_name, '.');
        if (!endung || (strcasecmp(endung, ".mp3") && strcasecmp(endung, ".wav"))) continue;
        const size_t l = strlen(p) + 1;
        if ((liste[*n] = heap_caps_malloc(l, MALLOC_CAP_SPIRAM))) memcpy(liste[(*n)++], p, l);
    }
    free(p);
    closedir(d);
}

static void einlesen(void)
{
    sperren();
    s_stand.liest_ein = true;
    freigeben();
    char **neu = heap_caps_calloc(TITEL_MAX, sizeof *neu, MALLOC_CAP_SPIRAM);
    int n = 0, stelle = -1;
    if (neu && sys_sd_suchen()) sammeln(sys_pfad_sd(), 4, neu, &n);
    if (neu) qsort(neu, n, sizeof *neu, nach_pfad);
    sperren();
    char **alt = s_liste;
    const int alt_n = s_stand.anzahl;
    for (int i = 0; i < n && s_stand.stelle >= 0; i++) if (!strcmp(neu[i], alt[s_stand.stelle])) stelle = i;
    s_liste = neu;
    s_stand.anzahl = n;
    s_stand.stelle = stelle;
    s_stand.liste_nr++;
    s_stand.liest_ein = false;
    freigeben();
    for (int i = 0; i < alt_n; i++) free(alt[i]);
    free(alt);
    ESP_LOGI(TAG, "%d Titel gefunden", n);
}

/* ---- Aufnahme, eigener Task ---- */

static struct { volatile bool laeuft, stopp; volatile int sekunden, pegel; char pfad[PFAD]; } s_auf; /* ohne Pfad wird nur gemessen */

static void wav_schreiben(FILE *f, uint32_t bytes)
{
    uint8_t h[44] = "RIFF....WAVEfmt ";
    const uint32_t hz = BOARD_MIKRO_HZ;
    const uint32_t werte[] = { 36 + bytes, 16, 1 | 1 << 16, hz, hz * 2, 2 | 16 << 16, bytes };
    const int stellen[] = { 4, 16, 20, 24, 28, 32, 40 };
    for (int i = 0; i < 7; i++) memcpy(h + stellen[i], &werte[i], 4);
    memcpy(h + 36, "data", 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, f);
}

/* Regelt die Verstärkung nach: laute Stellen sofort leiser, leise langsam lauter. Rauschen allein wird nicht hochgezogen. */
static void aussteuern(int16_t *p, int n, int spitze, float *jetzt)
{
    const float ziel = spitze < 60 ? *jetzt : fminf(32, 20000.0f / spitze);
    const float neu = ziel < *jetzt ? ziel : fminf(ziel, *jetzt * 1.12f); /* rund 1 dB je 64 ms */
    for (int i = 0; i < n; i++) {
        const float g = ziel < *jetzt && i >= 64 ? neu : *jetzt + (neu - *jetzt) * i / (ziel < *jetzt ? 64 : n);
        const float v = p[i] * g;
        p[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
    }
    *jetzt = neu;
}

static void aufnahme(void *arg)
{
    static int16_t p[1024];
    const bool nur_messen = !s_auf.pfad[0];
    FILE *f = nur_messen ? NULL : fopen(s_auf.pfad, "wb");
    uint32_t bytes = 0;
    float gewinn = 8;
    if ((f || nur_messen) && board_mikro_start() == ESP_OK) {
        if (f) wav_schreiben(f, 0);
        for (int i = 0; i < 5; i++) board_mikro_lesen(p, 1024); /* das Mikrofon schwingt sich erst ein */
        const bool sd = !strncmp(s_auf.pfad, sys_pfad_sd(), strlen(sys_pfad_sd()));
        while (!s_auf.stopp) {
            const int n = board_mikro_lesen(p, 1024);
            if (!n) break;
            int spitze = 0;
            for (int i = 0; i < n; i++) if (abs(p[i]) > spitze) spitze = abs(p[i]);
            aussteuern(p, n, spitze, &gewinn);
            spitze = spitze > 4095 ? 32767 : spitze * 8; /* die Anzeige zeigt, was wirklich ankommt */
            s_auf.pegel = spitze < 33 ? 0 : (int)(100 + 20 * log10f(spitze / 32768.0f) * 100 / 60);
            if (nur_messen) continue;
            if (fwrite(p, 2, n, f) != (size_t)n) break;
            bytes += n * 2;
            s_auf.sekunden = bytes / (BOARD_MIKRO_HZ * 2);
            uint64_t belegt, gesamt;
            /* Intern bleibt ein halbes Megabyte für alles andere frei */
            if (bytes % (64 * 1024) == 0 && !sd && (!sys_speicher_platz(false, &belegt, &gesamt) || gesamt - belegt < 512 * 1024)) break;
        }
        board_mikro_stopp();
        if (f) wav_schreiben(f, bytes);
    }
    if (f) fclose(f);
    if (f && !bytes) remove(s_auf.pfad);
    s_auf.laeuft = false;
    vTaskDelete(NULL);
}

bool sys_aufnahme_start(const char *pfad)
{
    if (s_auf.laeuft) return false;
    strlcpy(s_auf.pfad, pfad ? pfad : "", sizeof s_auf.pfad);
    s_auf.stopp = false;
    s_auf.sekunden = s_auf.pegel = 0;
    s_auf.laeuft = true;
    if (xTaskCreate(aufnahme, "aufnahme", 5120, NULL, 5, NULL) != pdPASS) s_auf.laeuft = false;
    return s_auf.laeuft;
}

void sys_aufnahme_stopp(void) { s_auf.stopp = true; }

bool sys_aufnahme_laeuft(int *sekunden, int *pegel)
{
    *sekunden = s_auf.sekunden;
    *pegel = s_auf.pegel;
    return s_auf.laeuft;
}

/* ---- Task ---- */

static void ausfuehren(const auftrag_t *a)
{
    switch (a->art) {
    case A_TON: {
        const int ton = a->wert & 255;
        if (s_ton.endlos && ton < SYS_TON_WECKER_1) break; /* ein Hinweis unterbricht keinen Wecker */
        memset(&s_ton, 0, sizeof s_ton);
        s_ton.anfang = s_ton.note = TOENE[ton];
        s_ton.endlos = ton >= SYS_TON_WECKER_1;
        s_ton.still = ton == SYS_TON_RECHTS ? 0 : ton == SYS_TON_LINKS ? 1 : -1;
        s_ton.klick = ton == SYS_TON_KLICK;
        s_ton.laut = a->wert >> 8 & 255;
        s_ton.schwillt = a->wert >> 16;
        break;
    }
    case A_TON_STOPP: memset(&s_ton, 0, sizeof s_ton); break;
    case A_EINLESEN: einlesen(); break;
    case A_SPIELEN: titel_spielen(a->wert); break;
    case A_DATEI:
        sperren();
        s_stand.stelle = -1;
        freigeben();
        oeffnen(a->pfad);
        break;
    case A_PAUSE:
        if (!s_m.f) break;
        sperren();
        s_stand.zustand = a->wert ? SYS_MUSIK_PAUSE : SYS_MUSIK_LAEUFT;
        freigeben();
        break;
    case A_WEITER: weiter(a->wert, false); break;
    case A_SPRINGEN: springen(a->wert); break;
    case A_AUS:
        schliessen();
        sperren();
        s_stand.stelle = -1;
        freigeben();
        break;
    default: break;
    }
    free(a->pfad);
}

/* Quadratisch, das Ohr hört Lautstärke nicht linear */
static int kennlinie(int laut) { return laut * laut * 256 / 10000; }

static void aufgabe(void *arg)
{
    int16_t *p = heap_caps_malloc(1152 * 4, MALLOC_CAP_INTERNAL);
    int still = 0, zuletzt = TON_HZ;
    bool an = false;
    for (;;) {
        auftrag_t a;
        bool musik = s_m.f && s_stand.zustand == SYS_MUSIK_LAEUFT;
        const bool zu_tun = musik || s_ton.note || still > 0;
        if (!zu_tun && an) {
            board_ton_stopp();
            an = false;
        }
        while (xQueueReceive(s_auftraege, &a, zu_tun ? 0 : portMAX_DELAY)) {
            ausfuehren(&a);
            break;
        }
        int n = 0, hz = an ? zuletzt : TON_HZ; /* ein Wechsel der Rate schnitte das Ende der Musik ab */
        musik = s_m.f && s_stand.zustand == SYS_MUSIK_LAEUFT; /* der Auftrag kann es geändert haben */
        if (musik) {
            n = dekodieren(p);
            if (n) {
                hz = s_m.hz;
                s_m.gespielt += n;
                stelle_melden();
            } else {
                if (!s_m.gespielt) vTaskDelay(pdMS_TO_TICKS(300)); /* nichts Spielbares darin, bei Wiederholen sonst eine Endlosschleife */
                weiter(1, true);
                continue;
            }
        } else if (s_ton.note || still > 0) {
            n = 441;
            memset(p, 0, n * 4);
        } else {
            continue;
        }
        const int fest = s_ton.note ? s_ton.laut : 0;
        const bool schwillt = fest && s_ton.schwillt;
        if (s_ton.note || musik) still = 30; /* danach noch 0,3 s Stille, damit das Ende nicht abreißt */
        else still--;
        int laut = fest ? fest : s_laut * s_anteil[s_ton.klick ? SYS_LAUT_TIPPEN : SYS_LAUT_HINWEIS] / 100;
        if (schwillt) { /* von einem Viertel in 40 Sekunden auf voll */
            s_ton.gespielt += n;
            const int s = s_ton.gespielt / hz;
            if (s < 40) laut = laut / 4 + laut * 3 * s / 160;
            if (laut < 8) laut = 8;
        }
        const int m = musik ? kennlinie(s_laut * s_anteil[SYS_LAUT_MUSIK] / 100) : 0;
        for (int i = 0; i < 2 * n; i++) p[i] = p[i] * m >> 8;
        ton_mischen(p, n, hz, kennlinie(laut));
        zuletzt = hz;
        an = board_ton_start(hz, musik) == ESP_OK && board_ton_schreiben(p, n) == ESP_OK;
        if (!an) {
            ESP_LOGE(TAG, "Lautsprecher antwortet nicht");
            s_ton.note = NULL;
            still = 0;
            schliessen();
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

static void senden(art_t art, int wert, const char *pfad)
{
    const auftrag_t a = { .art = art, .wert = wert, .pfad = pfad ? strdup(pfad) : NULL };
    if (!xQueueSend(s_auftraege, &a, 0)) free(a.pfad);
}

void sys_ton_start(void)
{
    s_laut = sys_wert("laut", 45);
    for (int i = 0; i < SYS_LAUT_ARTEN; i++) s_anteil[i] = sys_wert(ANTEIL[i], 100);
    s_sperre = xSemaphoreCreateMutex();
    s_auftraege = xQueueCreate(12, sizeof(auftrag_t));
    if (!s_sperre || !s_auftraege) abort();
    /* Über der Oberfläche, sonst stockt Musik beim Zeichnen. Kern 0, LVGL läuft auf Kern 1. */
    xTaskCreatePinnedToCore(aufgabe, "ton", 8192, NULL, 6, NULL, 0);
}

void sys_ton(sys_ton_t ton) { if (ton < SYS_TON_STUMM) senden(A_TON, ton, NULL); }
void sys_ton_wecker(int ton, int laut, bool schwillt) { senden(A_TON, (SYS_TON_WECKER_1 + ton) | laut << 8 | schwillt << 16, NULL); }
void sys_ton_stopp(void) { senden(A_TON_STOPP, 0, NULL); }
int sys_ton_laut(void) { return s_laut; }
void sys_ton_laut_setzen(int prozent) { s_laut = prozent; }
int sys_ton_anteil(sys_laut_art_t art) { return s_anteil[art]; }
void sys_ton_anteil_setzen(sys_laut_art_t art, int prozent, bool merken)
{
    s_anteil[art] = prozent;
    if (merken) sys_wert_setzen(ANTEIL[art], prozent);
}
void sys_musik_einlesen(void) { senden(A_EINLESEN, 0, NULL); }
void sys_musik_spielen(int stelle) { senden(A_SPIELEN, stelle, NULL); }
void sys_musik_datei(const char *pfad) { senden(A_DATEI, 0, pfad); }
void sys_musik_pause(bool an) { senden(A_PAUSE, an, NULL); }
void sys_musik_weiter(int richtung) { senden(A_WEITER, richtung, NULL); }
void sys_musik_springen(int prozent) { senden(A_SPRINGEN, prozent, NULL); }
void sys_musik_aus(void) { senden(A_AUS, 0, NULL); }

void sys_musik_modus(bool zufall, bool wiederholen)
{
    sperren();
    s_stand.zufall = zufall;
    s_stand.wiederholen = wiederholen;
    freigeben();
}

void sys_musik_stand(sys_musik_stand_t *ziel)
{
    sperren();
    *ziel = s_stand;
    freigeben();
}

bool sys_musik_name(int stelle, char *ziel, int platz)
{
    sperren();
    const bool da = stelle >= 0 && stelle < s_stand.anzahl;
    if (da) name_ohne(s_liste[stelle], ziel, platz);
    freigeben();
    return da;
}
