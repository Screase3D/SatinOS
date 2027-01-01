#include "ui_testbild.h"

#include <stdlib.h>

#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lvgl.h"
#include "ui_farben.h"

#define W BOARD_LCD_WIDTH
#define H BOARD_LCD_HEIGHT
#define ZIELE 9
#define TREFFER_RADIUS 40

static const char *TAG = "testbild";

static lv_obj_t *s_ziel[ZIELE], *s_punkt, *s_info, *s_licht_text;
static lv_point_t s_ziel_pos[ZIELE];
static int s_licht = 60;
static uint32_t s_bilder;

static lv_obj_t *flaeche(lv_obj_t *p, int x, int y, int w, int h, uint32_t farbe)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(farbe), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

static void tippen(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    lv_obj_remove_flag(s_punkt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(s_punkt, p.x - 8, p.y - 8);
    lv_label_set_text_fmt(s_info, "x %d  y %d", (int)p.x, (int)p.y);
    if (lv_event_get_code(e) != LV_EVENT_PRESSED) return;

    for (int i = 0; i < ZIELE; i++) {
        const int dx = p.x - s_ziel_pos[i].x, dy = p.y - s_ziel_pos[i].y;
        if (dx * dx + dy * dy > TREFFER_RADIUS * TREFFER_RADIUS) continue;
        lv_obj_set_style_border_color(s_ziel[i], lv_color_hex(UI_AKZENT_TOOLS), 0);
        ESP_LOGI(TAG, "Ziel %d (%d,%d): getippt %d,%d, Abweichung %+d,%+d", i + 1, (int)s_ziel_pos[i].x,
                 (int)s_ziel_pos[i].y, (int)p.x, (int)p.y, dx, dy);
        return;
    }
    ESP_LOGI(TAG, "Tippen %d,%d", (int)p.x, (int)p.y);
}

static void licht(lv_event_t *e)
{
    s_licht = LV_CLAMP(0, s_licht + (int)(intptr_t)lv_event_get_user_data(e), 100);
    if (s_licht < 10) s_licht = 10; /* sonst findet man den Knopf nicht wieder */
    board_backlight_set(s_licht);
    lv_label_set_text_fmt(s_licht_text, "Licht %d %%", s_licht);
    ESP_LOGI(TAG, "Licht %d %%", s_licht);
}

static void knopf(lv_obj_t *p, const char *text, int x, int y, int schritt)
{
    lv_obj_t *b = lv_button_create(p);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, 64, 52);
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_AKZENT_SYSTEM), 0);
    lv_obj_add_event_cb(b, licht, LV_EVENT_CLICKED, (void *)(intptr_t)schritt);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_hex(UI_SCHRIFT_AUF_AKZENT), 0);
    lv_obj_center(l);
}

static void bild_fertig(lv_event_t *e) { s_bilder++; }
static void balken_x(void *o, int32_t x) { lv_obj_set_x(o, x); }

static void messen(lv_timer_t *t)
{
    static uint32_t zuletzt;
    const uint32_t jetzt = lv_tick_get();
    if (zuletzt) {
        ESP_LOGI(TAG, "%.1f Bilder/s, intern frei %u KB (kleinster Stand %u KB), PSRAM frei %u KB",
                 s_bilder * 1000.0 / (jetzt - zuletzt), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    }
    zuletzt = jetzt;
    s_bilder = 0;
}

void ui_testbild_start(void)
{
    if (!board_lvgl_lock(1000)) return;
    lv_obj_t *s = lv_screen_active();
    lv_obj_set_style_bg_color(s, lv_color_hex(UI_FARBE_GRUND), 0);
    lv_obj_set_style_text_color(s, lv_color_hex(UI_FARBE_TEXT), 0);
    lv_obj_set_style_text_font(s, &lv_font_montserrat_20, 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);

    /* Rand: muss ringsum genau 1 Pixel breit sichtbar sein */
    lv_obj_t *rand = flaeche(s, 0, 0, W, H, UI_FARBE_GRUND);
    lv_obj_set_style_border_width(rand, 1, 0);
    lv_obj_set_style_border_color(rand, lv_color_white(), 0);

    /* Reine Grundfarben zeigen vertauschte Kanäle, der Verlauf zeigt Stufen */
    static const uint32_t farben[] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF,
                                       UI_AKZENT_SYSTEM, UI_AKZENT_BILDSCHIRM, UI_AKZENT_GAMING, UI_AKZENT_TOOLS };
    static const char *const namen[] = { "Rot", "Gruen", "Blau", "Weiss", "System", "Bildschirm", "Gaming", "Tools" };
    for (int i = 0; i < 8; i++) {
        lv_obj_t *f = flaeche(s, 152 + i * 90, 110, 90, 70, farben[i]);
        lv_obj_t *l = lv_label_create(f);
        lv_label_set_text(l, namen[i]);
        lv_obj_set_style_text_color(l, lv_color_hex(i == 2 ? UI_FARBE_TEXT : UI_SCHRIFT_AUF_AKZENT), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_center(l);
    }
    lv_obj_t *verlauf = flaeche(s, 152, 180, 720, 40, 0x000000);
    lv_obj_set_style_bg_grad_color(verlauf, lv_color_white(), 0);
    lv_obj_set_style_bg_grad_dir(verlauf, LV_GRAD_DIR_HOR, 0);

    /* Laufender Balken: darf nicht zerreißen */
    lv_obj_t *balken = flaeche(s, 152, 420, 8, 90, UI_AKZENT_SYSTEM);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, balken);
    lv_anim_set_exec_cb(&a, balken_x);
    lv_anim_set_values(&a, 152, 864);
    lv_anim_set_duration(&a, 2500);
    lv_anim_set_playback_duration(&a, 2500);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);

    for (int i = 0; i < ZIELE; i++) {
        const int x = (int[]){ 50, W / 2, W - 50 }[i % 3], y = (int[]){ 50, H / 2, H - 50 }[i / 3];
        s_ziel_pos[i] = (lv_point_t){ x, y };
        s_ziel[i] = flaeche(s, x - 24, y - 24, 48, 48, UI_FARBE_GRUND);
        lv_obj_set_style_radius(s_ziel[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(s_ziel[i], 3, 0);
        lv_obj_set_style_border_color(s_ziel[i], lv_color_hex(UI_FARBE_TEXT_LEISE), 0);
        flaeche(s, x - 10, y, 21, 1, UI_FARBE_TEXT);
        flaeche(s, x, y - 10, 1, 21, UI_FARBE_TEXT);
    }

    lv_obj_t *titel = lv_label_create(s);
    lv_label_set_text(titel, board_touch_ok() ? "SatinOS Testbild: alle 9 Kreuze antippen" : "SatinOS Testbild: Touch fehlt");
    lv_obj_align(titel, LV_ALIGN_TOP_LEFT, 110, 38);
    s_info = lv_label_create(s);
    lv_label_set_text(s_info, "x -  y -");
    lv_obj_set_pos(s_info, 152, 290);

    knopf(s, "-", 620, 274, -10);
    s_licht_text = lv_label_create(s);
    lv_label_set_text_fmt(s_licht_text, "Licht %d %%", s_licht);
    lv_obj_set_pos(s_licht_text, 704, 290);
    knopf(s, "+", 836, 274, 10);

    s_punkt = flaeche(s, 0, 0, 16, 16, UI_AKZENT_BILDSCHIRM);
    lv_obj_set_style_radius(s_punkt, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_flag(s_punkt, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s, tippen, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s, tippen, LV_EVENT_PRESSING, NULL);
    lv_display_add_event_cb(lv_display_get_default(), bild_fertig, LV_EVENT_REFR_READY, NULL);
    lv_timer_create(messen, 5000, NULL);
    board_lvgl_unlock();
    ESP_LOGI(TAG, "Testbild steht, Touch %s", board_touch_ok() ? "bereit" : "fehlt");
}
