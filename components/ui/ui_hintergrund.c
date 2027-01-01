#include <math.h>
#include <string.h>

#include "board.h"
#include "driver/jpeg_decode.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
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
static int s_hintergrund = -1, s_akzent;

uint32_t ui_akzent(void) { return UI_AKZENTE[s_akzent]; }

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

static void glas_fuellen(uint8_t *rgb)
{
    uint8_t tab[3][256];
    for (int k = 0; k < 3; k++) {
        const int f = (UI_GLAS_FUELLUNG >> (16 - 8 * k)) & 255;
        for (int v = 0; v < 256; v++) tab[k][v] = (v * (255 - UI_GLAS_DECKKRAFT) + f * UI_GLAS_DECKKRAFT + 127) / 255;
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
    uint32_t h = 2166136261u ^ (uint32_t)(s_hintergrund + 1);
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

esp_err_t ui_hintergrund_laden(int welcher, int akzent)
{
    if (welcher < 0 || welcher >= UI_HINTERGRUND_ANZAHL) welcher = 0;
    s_akzent = akzent >= 0 && akzent < UI_AKZENT_ANZAHL ? akzent : 0;
    if (welcher == s_hintergrund) return ESP_OK;
    const int64_t t0 = esp_timer_get_time();
    const size_t platz = W * H_JPEG * 3;
    const jpeg_decode_memory_alloc_cfg_t mem = { .buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER };
    size_t echt;
    if (!s_scharf) s_scharf = jpeg_alloc_decoder_mem(platz, &mem, &echt);
    if (!s_glas) s_glas = jpeg_alloc_decoder_mem(platz, &mem, &echt);
    if (!s_seite) s_seite = heap_caps_malloc(W * H * 3, MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_scharf && s_glas && s_seite, ESP_ERR_NO_MEM, TAG, "Bildpuffer");

    if (welcher >= (int)(sizeof BILDER / sizeof *BILDER)) { /* ruhiger Verlauf ohne Bild */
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
    glas_fuellen(s_glas);
    s_hintergrund = welcher;
    ESP_LOGI(TAG, "geladen in %d ms", (int)((esp_timer_get_time() - t0) / 1000));
    return ESP_OK;
}
