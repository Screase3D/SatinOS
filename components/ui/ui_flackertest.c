/* Grenzt die Ursache von Flackern ein. Ein Schritt ändert immer nur eine Sache, gesehen wird es am Panel. */
#include "ui_intern.h"

#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sys_werte.h"
#include "sys_wlan.h"

enum { NORMAL, LICHT_VOLL, LICHT_WENIG, FUNK_AUS, FLAECHE, RASTER, WEISS, SCHRITTE };
static const char *const namen[SCHRITTE] = { "wie immer", "Licht 100 %", "Licht 30 %", "WLAN aus", "glatte Fläche",
                                             "Fläche mit Punktraster", "helle Fläche" };
static lv_obj_t *s_flaeche, *s_schild, *s_text;
static lv_timer_t *s_takt;
static int s_schritt;
static uint16_t *s_raster;
static lv_image_dsc_t s_bild;

static void schritt(lv_timer_t *t)
{
    const int hell = sys_wert("helligkeit", 60);
    if (s_schritt == FUNK_AUS + 1) sys_wlan_schalten(true);
    if (s_schritt == SCHRITTE) {
        lv_timer_delete(s_takt);
        lv_obj_delete(s_flaeche);
        lv_obj_delete(s_schild);
        heap_caps_free(s_raster);
        s_raster = NULL;
        s_schild = NULL;
        board_backlight_set(hell);
        ESP_LOGI("flackertest", "fertig");
        return;
    }
    board_backlight_set(s_schritt == LICHT_VOLL ? 100 : s_schritt == LICHT_WENIG ? 30 : hell);
    if (s_schritt == FUNK_AUS) sys_wlan_schalten(false);
    lv_obj_set_style_bg_opa(s_flaeche, s_schritt >= FLAECHE ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(s_flaeche, lv_color_hex(s_schritt == WEISS ? 0xC6C7C6 : 0x181C21), 0);
    lv_obj_set_style_bg_image_src(s_flaeche, s_schritt == RASTER && s_raster ? &s_bild : NULL, 0);
    lv_label_set_text_fmt(s_text, "%d  %s", s_schritt + 1, namen[s_schritt]);
    ESP_LOGI("flackertest", "Schritt %d", s_schritt + 1);
    s_schritt++;
}

void ui_flackertest(void)
{
    if (s_schild) return;
    /* Schachbrett aus zwei benachbarten Farbstufen, wie es das Dithering im Hintergrund erzeugt */
    s_raster = heap_caps_malloc(BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * 2, MALLOC_CAP_SPIRAM);
    for (int i = 0; s_raster && i < BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT; i++) {
        s_raster[i] = ((i ^ (i / BOARD_LCD_WIDTH)) & 1) ? 0x18E4 : 0x2125;
    }
    s_bild = (lv_image_dsc_t){ .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                                           .w = BOARD_LCD_WIDTH, .h = BOARD_LCD_HEIGHT, .stride = BOARD_LCD_WIDTH * 2 },
                               .data_size = BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * 2, .data = (const uint8_t *)s_raster };
    s_flaeche = ui_flaeche(lv_layer_top(), 0, 0, BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT, 0, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(s_flaeche, LV_OBJ_FLAG_CLICKABLE);
    s_schild = ui_flaeche(lv_layer_top(), 312, 500, 400, 64, UI_AKZENT_SYSTEM, LV_OPA_COVER, 32);
    s_text = lv_label_create(s_schild);
    lv_obj_set_style_text_font(s_text, &ui_figtree_700_20, 0);
    lv_obj_set_style_text_color(s_text, lv_color_hex(UI_SCHRIFT_AUF_AKZENT), 0);
    lv_obj_center(s_text);
    s_schritt = 0;
    s_takt = lv_timer_create(schritt, 8000, NULL);
    schritt(NULL);
}
