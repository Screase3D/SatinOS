#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "driver/jpeg_decode.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "sys_speicher.h"
#include "sys_werte.h"
#include "ui_intern.h"

#define W BOARD_LCD_WIDTH
#define H BOARD_LCD_HEIGHT
#define H_JPEG 608 /* der Decoder arbeitet in Blöcken von 16 Zeilen */

static const char *TAG = "hintergrund";

#define JPEG(n) extern const uint8_t n##_s_a[] asm("_binary_" #n "_scharf_jpg_start"), n##_s_e[] asm("_binary_" #n "_scharf_jpg_end"), \
                                     n##_w_a[] asm("_binary_" #n "_weich_jpg_start"), n##_w_e[] asm("_binary_" #n "_weich_jpg_end");
JPEG(start) JPEG(bild) JPEG(gaming) JPEG(tools)
static const struct { const uint8_t *scharf, *scharf_ende, *weich, *weich_ende; } BILDER[] = {
    { start_s_a, start_s_e, start_w_a, start_w_e }, { bild_s_a, bild_s_e, bild_w_a, bild_w_e },
    { gaming_s_a, gaming_s_e, gaming_w_a, gaming_w_e }, { tools_s_a, tools_s_e, tools_w_a, tools_w_e },
};
const char *const UI_HINTERGRUENDE[UI_HINTERGRUND_ANZAHL] = { "Abendglut", "Tiefsee", "Magma", "Aurora", "Schlicht" };
const uint32_t UI_AKZENTE[UI_AKZENT_ANZAHL] = { UI_ORANGE, UI_AKZENT_BILDSCHIRM, UI_AKZENT_GAMING, UI_AKZENT_TOOLS, UI_TUERKIS,
                                                UI_PINK, UI_GELB };
static int s_hintergrund = -1, s_dunkel = -1, s_glas_art = -1;
static uint32_t s_fassung; /* zählt mit jedem neuen Hintergrund, damit alte Seitenbilder nicht mehr passen */
static uint32_t s_akzent = UI_ORANGE;

uint32_t ui_akzent(void) { return s_akzent; }

/* Kräftige Farbe zu einem Farbton von 0 bis 359. So weit aufgehellt, dass dunkle Schrift darauf lesbar bleibt. */
uint32_t ui_farbton(int grad)
{
    const float h = (grad % 360) / 60.0f, x = 1 - fabsf(fmodf(h, 2) - 1);
    static const uint8_t rang[6][3] = { { 2, 1, 0 }, { 1, 2, 0 }, { 0, 2, 1 }, { 0, 1, 2 }, { 1, 0, 2 }, { 2, 0, 1 } }; /* 2 voll, 1 dazwischen */
    float f[3], hell = 0;
    static const float anteil[3] = { 0.299f, 0.587f, 0.114f };
    for (int i = 0; i < 3; i++) {
        const int r = rang[(int)h % 6][i];
        f[i] = 255 * (0.28f + 0.72f * (r == 2 ? 1 : r ? x : 0));
        hell += f[i] * anteil[i];
    }
    const float weiss = hell < 160 ? (160 - hell) / (255 - hell) : 0;
    uint32_t z = 0;
    for (int i = 0; i < 3; i++) z = z << 8 | (uint32_t)lroundf(f[i] + (255 - f[i]) * weiss);
    return z;
}

/* Jede Seite bekommt ein fertiges Hintergrundbild, in dem Glasflächen, Schatten und Leuchten schon enthalten sind.
 * Gerechnet wird in voller Farbtiefe, erst am Ende geht es auf 16 Bit. So entstehen keine Stufen, und beim Zeichnen
 * muss LVGL nur noch kopieren. */
static uint8_t *s_scharf, *s_glas; /* Vorlagen, RGB888 */
static uint8_t *s_seite;           /* Seite im Aufbau, RGB888 */

/* RGB888 nach RGB565 mit geordnetem Dithering, sonst zeigen die weichen Verläufe Stufen */
static void umrechnen(const uint8_t *rgb, uint16_t *ziel)
{
    static const uint8_t bayer[8][8] = {
        { 0, 32, 8, 40, 2, 34, 10, 42 },   { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 },
        { 60, 28, 52, 20, 62, 30, 54, 22 }, { 3, 35, 11, 43, 1, 33, 9, 41 },    { 51, 19, 59, 27, 49, 17, 57, 25 },
        { 15, 47, 7, 39, 13, 45, 5, 37 },  { 63, 31, 55, 23, 61, 29, 53, 21 },
    };
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++, rgb += 3) {
            const int d = bayer[y & 7][x & 7];
            const int r = LV_MIN(255, rgb[0] + (d >> 3));
            const int g = LV_MIN(255, rgb[1] + (d >> 4));
            const int b = LV_MIN(255, rgb[2] + (d >> 3));
            *ziel++ = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
        }
    }
}

static void glas_fuellen(uint8_t *rgb, int dicht)
{
    uint8_t tab[3][256];
    for (int k = 0; k < 3; k++) {
        const int f = (UI_GLAS_FUELLUNG >> (16 - 8 * k)) & 255;
        for (int v = 0; v < 256; v++) tab[k][v] = (v * (255 - dicht) + f * dicht + 127) / 255;
    }
    for (int i = 0; i < W * H * 3; i += 3) {
        rgb[i] = tab[0][rgb[i]];
        rgb[i + 1] = tab[1][rgb[i + 1]];
        rgb[i + 2] = tab[2][rgb[i + 2]];
    }
}

/* Fertige Seitenbilder bleiben im PSRAM (je 1,2 MB), damit ein Seitenwechsel nicht rechnen muss. Jede Seite schreibt beim
 * Aufbau nur mit, was ins Bild gehört. Gibt es schon ein Bild mit genau diesem Inhalt, wird es wiederverwendet. Sonst
 * ersetzt das neue das am längsten unbenutzte. */
#define BILD_PLAETZE 10
#define SCHRITTE 48
typedef struct { int16_t x, y, w, h, radius, versatz_y, weite; uint8_t deckkraft; bool glas; uint32_t farbe; } schritt_t;
static struct { lv_image_dsc_t bild; uint32_t inhalt, zuletzt; int benutzt; } s_bilder[BILD_PLAETZE];
static schritt_t s_schritte[SCHRITTE];
static int s_schritt_anzahl;
static uint32_t s_zaehler;

static void merken(schritt_t s)
{
    if (s_schritt_anzahl < SCHRITTE) s_schritte[s_schritt_anzahl++] = s;
    else ESP_LOGE(TAG, "zu viele Flächen auf einer Seite");
}

void ui_seite_schatten(int x, int y, int w, int h, int radius, int versatz_y, int weite, uint32_t farbe, int deckkraft)
{
    merken((schritt_t){ x, y, w, h, radius, versatz_y, weite, deckkraft, false, farbe });
}

void ui_seite_glas(int x, int y, int w, int h, int radius)
{
    merken((schritt_t){ .x = x, .y = y, .w = w, .h = h, .radius = radius, .glas = true });
}

static inline void mischen(uint8_t *p, int r, int g, int b, int a)
{
    p[0] += (r - p[0]) * a / 255;
    p[1] += (g - p[1]) * a / 255;
    p[2] += (b - p[2]) * a / 255;
}

/* Abstand der Pixelmitte zum Rand eines runden Rechtecks, innen negativ */
static inline float abstand(float px, float py, float x, float y, float w, float h, float r)
{
    const float dx = fabsf(px + 0.5f - x - w / 2) - w / 2 + r, dy = fabsf(py + 0.5f - y - h / 2) - h / 2 + r;
    if (dx > 0 && dy > 0) return sqrtf(dx * dx + dy * dy) - r;
    return fmaxf(dx, dy) - r;
}

static inline float deckung(float d) { return d <= -0.5f ? 1 : d >= 0.5f ? 0 : 0.5f - d; }

static void schatten(int x, int y, int w, int h, int radius, int versatz_y, int weite, uint32_t farbe, int deckkraft)
{
    /* Wie box-shadow in CSS: Gauß mit Sigma = Weite / 2, hier über den Abstand zum runden Rechteck genähert */
    const int grenze = weite * 3 / 2;
    /* Kleine Flächen verlieren beim Weichzeichnen an Kraft, auch in der Mitte */
    deckkraft = lroundf(deckkraft * erff(w / (1.41421f * weite)) * erff(h / (1.41421f * weite)));
    uint8_t alpha[2 * grenze + 2];
    for (int i = 0; i < 2 * grenze + 2; i++) {
        alpha[i] = lroundf(deckkraft * 0.5f * erfcf((i - grenze) / (weite * 0.5f * 1.41421f)));
    }
    const int oben = y + versatz_y, fr = (farbe >> 16) & 255, fg = (farbe >> 8) & 255, fb = farbe & 255;
    for (int py = LV_MAX(0, oben - grenze); py < LV_MIN(H, oben + h + grenze); py++) {
        for (int px = LV_MAX(0, x - grenze); px < LV_MIN(W, x + w + grenze); px++) {
            /* Unter der Fläche selbst ist der Schatten nicht zu sehen */
            if (px > x + radius && px < x + w - radius && py > y && py < y + h - 1) {
                px = x + w - radius - 1;
                continue;
            }
            const int d = lroundf(abstand(px, py, x, oben, w, h, radius));
            if (d < grenze) mischen(s_seite + (py * W + px) * 3, fr, fg, fb, d <= -grenze ? deckkraft : alpha[d + grenze]);
        }
    }
}

static void glas(int x, int y, int w, int h, int radius)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            uint8_t *p = s_seite + (py * W + px) * 3;
            const uint8_t *g = s_glas + (py * W + px) * 3;
            if (px >= x + radius && px < x + w - radius && py > y + 1 && py < y + h - 1) { /* Mitte ohne Rand */
                const int n = x + w - radius - px;
                memcpy(p, g, n * 3);
                px += n - 1;
                continue;
            }
            const float aussen = deckung(abstand(px, py, x, y, w, h, radius));
            if (aussen <= 0) continue;
            mischen(p, g[0], g[1], g[2], aussen * 255);
            const float innen = deckung(abstand(px, py, x + 1, y + 1, w - 2, h - 2, radius - 1));
            const float tiefer = deckung(abstand(px, py, x + 1, y + 2, w - 2, h - 2, radius - 1));
            mischen(p, 255, 255, 255, LV_MAX(0, innen - tiefer) * UI_GLAS_LICHTKANTE);
            mischen(p, 255, 255, 255, LV_MAX(0, aussen - innen) * UI_GLAS_RAND);
        }
    }
}

lv_obj_t *ui_seite_beginnen(void)
{
    s_schritt_anzahl = 0;
    memset(s_schritte, 0, sizeof s_schritte); /* auch die Füllbytes, sie gehen in die Prüfsumme ein */
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_remove_style_all(s);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(s, W, H);
    return s;
}

static uint32_t inhalt(void)
{
    uint32_t h = 2166136261u ^ s_fassung;
    for (int i = 0; i < s_schritt_anzahl; i++) {
        const schritt_t *s = &s_schritte[i];
        const int32_t w[] = { s->x, s->y, s->w, s->h, s->radius, s->versatz_y, s->weite, s->deckkraft, s->glas, (int32_t)s->farbe };
        for (size_t k = 0; k < sizeof w / sizeof *w; k++) h = (h ^ (uint32_t)w[k]) * 16777619u;
    }
    return h ? h : 1;
}

static void seite_weg(lv_event_t *e) { s_bilder[(intptr_t)lv_event_get_user_data(e)].benutzt--; }

void ui_seite_fertig(lv_obj_t *seite)
{
    const uint32_t gesucht = inhalt();
    int platz = -1, frei = -1;
    for (int i = 0; i < BILD_PLAETZE; i++) {
        if (s_bilder[i].bild.data && s_bilder[i].inhalt == gesucht) platz = i;
        if (!s_bilder[i].benutzt && (frei < 0 || s_bilder[i].zuletzt < s_bilder[frei].zuletzt)) frei = i;
    }
    if (platz < 0) {
        const int64_t t0 = esp_timer_get_time();
        platz = frei;
        uint16_t *px = platz < 0 ? NULL : (uint16_t *)s_bilder[platz].bild.data;
        if (platz >= 0 && !px) px = heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM);
        if (!px) {
            ESP_LOGE(TAG, "kein Speicher für das Seitenbild");
            lv_obj_set_style_bg_color(seite, lv_color_hex(UI_FARBE_GRUND), 0);
            lv_obj_set_style_bg_opa(seite, LV_OPA_COVER, 0);
            return;
        }
        memcpy(s_seite, s_scharf, W * H * 3);
        for (int i = 0; i < s_schritt_anzahl; i++) {
            const schritt_t *s = &s_schritte[i];
            if (s->glas) glas(s->x, s->y, s->w, s->h, s->radius);
            else schatten(s->x, s->y, s->w, s->h, s->radius, s->versatz_y, s->weite, s->farbe, s->deckkraft);
        }
        umrechnen(s_seite, px);
        s_bilder[platz].bild = (lv_image_dsc_t){ .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                                                             .w = W, .h = H, .stride = W * 2 },
                                                 .data_size = W * H * 2, .data = (const uint8_t *)px };
        s_bilder[platz].inhalt = gesucht;
        ESP_LOGI(TAG, "Seitenbild gerechnet in %d ms", (int)((esp_timer_get_time() - t0) / 1000));
    }
    s_bilder[platz].zuletzt = ++s_zaehler;
    s_bilder[platz].benutzt++;
    lv_obj_add_event_cb(seite, seite_weg, LV_EVENT_DELETE, (void *)(intptr_t)platz);
    lv_obj_set_style_bg_image_src(seite, &s_bilder[platz].bild, 0);
}

void ui_seiten_vergessen(void)
{
    for (int i = 0; i < BILD_PLAETZE; i++) {
        if (s_bilder[i].benutzt) continue;
        free((void *)s_bilder[i].bild.data);
        memset(&s_bilder[i], 0, sizeof s_bilder[i]);
    }
}

/* ---- Eigenes Bild ---- */

static void eigenes_pfad(char *z, size_t n) { snprintf(z, n, "%s/hintergrund.jpg", sys_pfad_daten()); }

static void kasten(const float *q, float *z, int n, int schritt)
{
    /* Gleitendes Mittel über fünf Punkte, dreimal hintereinander kommt einer Glockenkurve nahe */
    for (int i = 0; i < n; i++) {
        float s = 0;
        for (int k = -2; k <= 2; k++) s += q[LV_CLAMP(0, i + k, n - 1) * schritt];
        z[i] = s / 5;
    }
}

/* s_glas aus s_scharf: weich wie in tools/assets/erzeugen.py (Gauß 20 px, Farben 1,25-mal kräftiger). Gerechnet wird in einem
 * Achtel der Größe, sonst dauert es Sekunden. Kommt nur beim Wechsel des Hintergrunds vor, nie beim Zeichnen. */
static esp_err_t weich(void)
{
    enum { KW = W / 8, KH = H / 8 };
    float *k = calloc(KW * KH * 3, sizeof *k), zeile[KW];
    ESP_RETURN_ON_FALSE(k, ESP_ERR_NO_MEM, TAG, "Weichzeichner");
    for (int y = 0; y < H; y++) {
        const uint8_t *p = s_scharf + y * W * 3;
        for (int x = 0; x < W; x++) for (int i = 0; i < 3; i++) k[((y / 8) * KW + x / 8) * 3 + i] += *p++ / 64.0f;
    }
    for (int i = 0; i < 3; i++) {
        for (int mal = 0; mal < 3; mal++) {
            for (int y = 0; y < KH; y++) {
                float *r = k + y * KW * 3 + i;
                kasten(r, zeile, KW, 3);
                for (int x = 0; x < KW; x++) r[x * 3] = zeile[x];
            }
            for (int x = 0; x < KW; x++) {
                float *r = k + x * 3 + i;
                kasten(r, zeile, KH, KW * 3);
                for (int y = 0; y < KH; y++) r[y * KW * 3] = zeile[y];
            }
        }
    }
    for (int i = 0; i < KW * KH * 3; i += 3) {
        const float grau = 0.299f * k[i] + 0.587f * k[i + 1] + 0.114f * k[i + 2];
        for (int j = 0; j < 3; j++) k[i + j] = LV_CLAMP(0, grau + (k[i + j] - grau) * 1.25f, 255);
    }
    for (int y = 0; y < H; y++) {
        const float fy = LV_CLAMP(0, (y + 0.5f) / 8 - 0.5f, KH - 1.001f);
        const int y0 = fy;
        uint8_t *z = s_glas + y * W * 3;
        for (int x = 0; x < W; x++) {
            const float fx = LV_CLAMP(0, (x + 0.5f) / 8 - 0.5f, KW - 1.001f);
            const int x0 = fx;
            const float *q = k + (y0 * KW + x0) * 3, a = fx - x0, b = fy - y0;
            for (int i = 0; i < 3; i++) {
                const float o = q[i] + (q[3 + i] - q[i]) * a, u = q[KW * 3 + i] + (q[KW * 3 + 3 + i] - q[KW * 3 + i]) * a;
                *z++ = o + (u - o) * b + 0.5f;
            }
        }
    }
    free(k);
    return ESP_OK;
}

static esp_err_t eigenes_laden(int dunkel)
{
    char p[64];
    sys_bild_t b;
    eigenes_pfad(p, sizeof p);
    const sys_bild_fehler_t f = sys_bild_laden(p, &(sys_bild_wunsch_t){ .w = W, .h = H, .fuellen = true, .rgb888 = true }, &b);
    ESP_RETURN_ON_FALSE(f == SYS_BILD_OK, ESP_FAIL, TAG, "eigenes Bild: %s", sys_bild_fehlertext(f));
    const bool passt = b.w == W && b.h == H;
    const uint8_t *q = b.punkte;
    for (int i = 0; passt && i < W * H * 3; i++) s_scharf[i] = q[i] * (100 - dunkel) / 100;
    free(b.punkte);
    return passt ? weich() : ESP_ERR_INVALID_SIZE;
}

bool ui_hintergrund_eigenes_da(char *pfad, size_t platz)
{
    char p[64];
    eigenes_pfad(p, sizeof p);
    if (pfad) strlcpy(pfad, p, platz);
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static void foto_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    char alt[64], neu[66];
    eigenes_pfad(alt, sizeof alt);
    snprintf(neu, sizeof neu, "%s~", alt);
    if (f == SYS_BILD_OK && !rename(neu, alt)) {
        sys_wert_setzen("hintergrund", UI_HINTERGRUND_EIGENES);
        s_hintergrund = -1;
        ui_hintergrund_stellen();
        ui_neu_zeichnen();
        ui_hinweis("Neuer Hintergrund eingerichtet");
    } else {
        ui_hinweis(f == SYS_BILD_OK ? "Lässt sich nicht speichern" : sys_bild_fehlertext(f));
    }
}

void ui_hintergrund_foto(const char *pfad)
{
    sys_auftrag_t a = { .art = SYS_BILD_HINTERGRUND };
    strlcpy(a.pfad, pfad, sizeof a.pfad);
    eigenes_pfad(a.ziel, sizeof a.ziel - 1);
    strcat(a.ziel, "~");
    ui_hinweis("Wird als Hintergrund eingerichtet");
    ui_bild_auftrag(foto_da, 0, &a);
}

/* Der Farbton, der im Bild am meisten auffällt. Graue und dunkle Punkte zählen kaum. */
int ui_hintergrund_farbton(void)
{
    float topf[36] = { 0 };
    for (int i = 0; i < W * H * 3; i += 3 * 7) {
        const int r = s_scharf[i], g = s_scharf[i + 1], b = s_scharf[i + 2];
        const int max = LV_MAX(r, LV_MAX(g, b)), d = max - LV_MIN(r, LV_MIN(g, b));
        if (d < 24) continue;
        const float h = max == r ? fmodf((g - b) / (float)d + 6, 6) : max == g ? (b - r) / (float)d + 2 : (r - g) / (float)d + 4;
        topf[(int)(h * 6) % 36] += (float)d * d / max;
    }
    int best = -1;
    float meist = 0;
    for (int i = 0; i < 36; i++) {
        const float v = topf[i] + 0.6f * (topf[(i + 35) % 36] + topf[(i + 1) % 36]);
        if (v > meist) meist = v, best = i;
    }
    return best < 0 ? -1 : best * 10 + 5;
}

static esp_err_t dekodieren(jpeg_decoder_handle_t dec, const uint8_t *jpeg, size_t laenge, uint8_t *rgb, size_t platz)
{
    /* Der Decoder liest per DMA und kommt nicht an den Flash, deshalb die Kopie */
    size_t ein_platz;
    const jpeg_decode_memory_alloc_cfg_t mem = { .buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER };
    uint8_t *ein = jpeg_alloc_decoder_mem(laenge, &mem, &ein_platz);
    ESP_RETURN_ON_FALSE(ein, ESP_ERR_NO_MEM, TAG, "Eingabepuffer");
    memcpy(ein, jpeg, laenge);
    const jpeg_decode_cfg_t cfg = { .output_format = JPEG_DECODE_OUT_FORMAT_RGB888,
                                    .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB,
                                    .conv_std = JPEG_YUV_RGB_CONV_STD_BT601 };
    uint32_t n = 0;
    esp_err_t err = jpeg_decoder_process(dec, &cfg, ein, laenge, rgb, platz, &n);
    free(ein);
    if (err == ESP_OK && n != W * H_JPEG * 3) err = ESP_ERR_INVALID_SIZE;
    return err;
}

static esp_err_t laden(int welcher, int glas_art, int dunkel);

esp_err_t ui_hintergrund_stellen(void)
{
    const int a = sys_wert("akzent", 0);
    s_akzent = a == UI_AKZENT_EIGENER ? ui_farbton(sys_wert("farbton", 200)) : UI_AKZENTE[a >= 0 && a < UI_AKZENT_ANZAHL ? a : 0];
    const int w = sys_wert("hintergrund", 0), g = LV_CLAMP(0, sys_wert("glas", 1), 2), d = LV_CLAMP(0, sys_wert("dunkel", 35), 80);
    const esp_err_t err = laden(w, g, d);
    /* Ist das eigene Bild weg oder kaputt, geht es mit dem ersten weiter */
    return err != ESP_OK && w == UI_HINTERGRUND_EIGENES ? laden(0, g, d) : err;
}

static esp_err_t laden(int welcher, int glas_art, int dunkel)
{
    if (welcher < 0 || welcher > UI_HINTERGRUND_EIGENES) welcher = 0;
    if (welcher == s_hintergrund && glas_art == s_glas_art && (welcher != UI_HINTERGRUND_EIGENES || dunkel == s_dunkel)) return ESP_OK;
    s_hintergrund = -1;
    s_fassung++;
    const int64_t t0 = esp_timer_get_time();
    const size_t platz = W * H_JPEG * 3;
    const jpeg_decode_memory_alloc_cfg_t mem = { .buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER };
    size_t echt;
    if (!s_scharf) s_scharf = jpeg_alloc_decoder_mem(platz, &mem, &echt);
    if (!s_glas) s_glas = jpeg_alloc_decoder_mem(platz, &mem, &echt);
    if (!s_seite) s_seite = heap_caps_malloc(W * H * 3, MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_scharf && s_glas && s_seite, ESP_ERR_NO_MEM, TAG, "Bildpuffer");

    if (welcher == UI_HINTERGRUND_EIGENES) {
        ESP_RETURN_ON_ERROR(eigenes_laden(dunkel), TAG, "eigenes Bild");
    } else if (welcher >= (int)(sizeof BILDER / sizeof *BILDER)) { /* ruhiger Verlauf ohne Bild */
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                uint8_t *p = s_scharf + (y * W + x) * 3;
                const int d = (x + 2 * y) * 22 / (W + 2 * H);
                p[0] = 30 - d, p[1] = 40 - d, p[2] = 52 - d;
            }
        }
        memcpy(s_glas, s_scharf, W * H * 3);
    } else {
        jpeg_decoder_handle_t dec;
        const jpeg_decode_engine_cfg_t engine = { .timeout_ms = 200 };
        ESP_RETURN_ON_ERROR(jpeg_new_decoder_engine(&engine, &dec), TAG, "JPEG-Decoder");
        esp_err_t err = dekodieren(dec, BILDER[welcher].scharf, BILDER[welcher].scharf_ende - BILDER[welcher].scharf, s_scharf, platz);
        if (err == ESP_OK) err = dekodieren(dec, BILDER[welcher].weich, BILDER[welcher].weich_ende - BILDER[welcher].weich, s_glas, platz);
        jpeg_del_decoder_engine(dec);
        ESP_RETURN_ON_ERROR(err, TAG, "Hintergrund");
    }
    static const uint8_t dicht[] = { 100, UI_GLAS_DECKKRAFT, 196 };
    glas_fuellen(s_glas, dicht[glas_art]);
    s_hintergrund = welcher;
    s_glas_art = glas_art;
    s_dunkel = dunkel;
    ESP_LOGI(TAG, "geladen in %d ms", (int)((esp_timer_get_time() - t0) / 1000));
    return ESP_OK;
}
