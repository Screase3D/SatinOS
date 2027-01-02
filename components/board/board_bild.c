/* Bild um 180 Grad drehen.
 *
 * Der EK79007 kennt dafür ein Register (MADCTL), auf dieser Platine bleibt es aber ohne Wirkung (am Gerät gesehen). Deshalb
 * zeichnet LVGL gedreht in einen eigenen Puffer, und die Grafikeinheit (PPA) kopiert ihn verdreht in das Bild, das gerade
 * nicht zu sehen ist. Gedreht wird nur das Band von Zeilen, das sich in den letzten zwei Bildern geändert hat. Ungedreht
 * bleibt alles beim direkten Weg, dann ist auch der Puffer frei. */
#include "board_bild.h"

#include "board.h"
#include "driver/ppa.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "lvgl_private.h"

#define W BOARD_LCD_WIDTH
#define H BOARD_LCD_HEIGHT
#define GROESSE (W * H * 2)

static const char *TAG = "bild";
static lv_display_t *s_d;
static void *s_fb[2];
static int s_hinten;                /* in dieses Bild wird als Nächstes gedreht */
static uint8_t *s_flaeche;          /* aufrechtes Bild, nur solange gedreht ist */
static ppa_client_handle_t s_ppa;
static lv_display_flush_cb_t s_weiter; /* Ausgabe von esp_lvgl_port: Bild wechseln und auf das Ende des alten warten */
typedef struct { int von, bis; } band_t;
static band_t s_neu, s_alt;         /* geänderte Zeilen dieses und des vorigen Bildes */

static band_t beide(band_t a, band_t b) { return (band_t){ LV_MIN(a.von, b.von), LV_MAX(a.bis, b.bis) }; }

static void ausgeben(lv_display_t *d, const lv_area_t *a, uint8_t *punkte)
{
    s_neu = beide(s_neu, (band_t){ LV_MAX(a->y1, 0), LV_MIN(a->y2, H - 1) });
    if (!lv_display_flush_is_last(d)) {
        lv_display_flush_ready(d);
        return;
    }
    const band_t b = beide(s_neu, s_alt);
    const ppa_srm_oper_config_t c = {
        .in = { .buffer = s_flaeche, .pic_w = W, .pic_h = H, .block_w = W, .block_h = b.bis - b.von + 1, .block_offset_y = b.von,
                .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .out = { .buffer = s_fb[s_hinten], .buffer_size = GROESSE, .pic_w = W, .pic_h = H, .block_offset_y = H - 1 - b.bis,
                 .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .rotation_angle = PPA_SRM_ROTATION_ANGLE_180,
        .scale_x = 1,
        .scale_y = 1,
        .mode = PPA_TRANS_MODE_BLOCKING,
    };
    const esp_err_t err = ppa_do_scale_rotate_mirror(s_ppa, &c);
    if (err != ESP_OK) ESP_LOGE(TAG, "PPA: %s", esp_err_to_name(err));
    s_alt = s_neu;
    s_neu = (band_t){ H, -1 };
    s_weiter(d, a, s_fb[s_hinten]);
    s_hinten ^= 1;
}

static esp_err_t ppa_da(void)
{
    const ppa_client_config_t c = { .oper_type = PPA_OPERATION_SRM };
    return s_ppa ? ESP_OK : ppa_register_client(&c, &s_ppa);
}

bool board_bild_direkt(const void *punkte)
{
    if (ppa_da() != ESP_OK) return false;
    lv_draw_buf_t *const aktiv = s_d->buf_act;
    void *const ziel = s_flaeche ? s_fb[s_hinten] : aktiv->data;
    const ppa_srm_oper_config_t c = {
        .in = { .buffer = punkte, .pic_w = W, .pic_h = H, .block_w = W, .block_h = H, .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .out = { .buffer = ziel, .buffer_size = GROESSE, .pic_w = W, .pic_h = H, .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .rotation_angle = s_flaeche ? PPA_SRM_ROTATION_ANGLE_180 : PPA_SRM_ROTATION_ANGLE_0,
        .scale_x = 1,
        .scale_y = 1,
        .mode = PPA_TRANS_MODE_BLOCKING,
    };
    const esp_err_t err = ppa_do_scale_rotate_mirror(s_ppa, &c);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PPA: %s", esp_err_to_name(err));
        return false;
    }
    const lv_area_t alles = { 0, 0, W - 1, H - 1 };
    s_d->flushing = 1;
    s_d->flushing_last = 1;
    s_weiter(s_d, &alles, ziel);
    if (s_flaeche) {
        s_hinten ^= 1;
        s_alt = (band_t){ 0, H - 1 };
    } else {
        s_d->buf_act = aktiv == s_d->buf_1 ? s_d->buf_2 : s_d->buf_1;
    }
    return true;
}

void board_bild_start(lv_display_t *d, void *fb_a, void *fb_b)
{
    s_d = d;
    s_fb[0] = fb_a;
    s_fb[1] = fb_b;
    s_weiter = d->flush_cb;
}

esp_err_t board_bild_drehen(bool an)
{
    if (an == (s_flaeche != NULL)) return ESP_OK;
    if (an) {
        ESP_RETURN_ON_ERROR(ppa_da(), TAG, "PPA anmelden");
        s_flaeche = heap_caps_aligned_calloc(128, 1, GROESSE, MALLOC_CAP_SPIRAM);
        ESP_RETURN_ON_FALSE(s_flaeche, ESP_ERR_NO_MEM, TAG, "Puffer");
        /* LVGL zeichnet als Nächstes in den aktiven Puffer, der andere ist zu sehen */
        s_hinten = lv_display_get_buf_active(s_d)->data == s_fb[1];
        s_neu = s_alt = (band_t){ 0, H - 1 }; /* beide Bilder einmal ganz */
        lv_display_set_buffers(s_d, s_flaeche, NULL, GROESSE, LV_DISPLAY_RENDER_MODE_DIRECT);
        lv_display_set_flush_cb(s_d, ausgeben);
    } else {
        lv_display_set_buffers(s_d, s_fb[s_hinten], s_fb[s_hinten ^ 1], GROESSE, LV_DISPLAY_RENDER_MODE_DIRECT);
        lv_display_set_flush_cb(s_d, s_weiter);
        heap_caps_free(s_flaeche);
        s_flaeche = NULL;
    }
    lv_obj_invalidate(lv_display_get_screen_active(s_d));
    return ESP_OK;
}

const void *board_framebuffer(void)
{
    if (s_flaeche) return s_flaeche; /* aufrecht, so wie man es sieht */
    return lv_display_get_buf_active(s_d)->data == s_fb[0] ? s_fb[1] : s_fb[0];
}
