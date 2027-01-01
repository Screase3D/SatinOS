/* Alles, was unabhängig von der offenen Seite läuft: Sekundentakt, Mitteilungen, Rückfragen, Start */
#include <string.h>

#include "board.h"
#include "esp_check.h"
#include "sys_meldung.h"
#include "sys_pin.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "ui.h"
#include "sys_wlan.h"
#include "ui_intern.h"

static uint32_t s_gezeigt;
static lv_obj_t *s_banner, *s_hinweis;
static bool s_tastenton;

/* ---- Nicht stören ---- */

bool ui_zwischen(int von, int bis)
{
    ui_zeit_t z;
    ui_zeit(&z);
    const int h = z.tm.tm_hour;
    if (!z.stand) return false;
    return von <= bis ? h >= von && h < bis : h >= von || h < bis;
}

bool ui_nachtruhe(void) { return sys_wert("nachtruhe", 0) && ui_zwischen(sys_wert("nacht_von", 22), sys_wert("nacht_bis", 7)); }

bool ui_nicht_stoeren(void) { return sys_wert("stoeren", 0) || ui_nachtruhe(); }

/* ---- Einblendungen ---- */

static void nullen(lv_event_t *e)
{
    lv_obj_t **wo = lv_event_get_user_data(e);
    if (*wo == lv_event_get_target(e)) *wo = NULL;
}

static lv_obj_t *tafel(lv_obj_t *eltern, int x, int y, int w, int h, int radius)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, w, h, 0x18232D, LV_OPA_COVER, radius);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, 46, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void banner_getippt(lv_event_t *e)
{
    lv_obj_delete_async(s_banner);
    ui_oeffnen(UI_MITTEILUNGEN);
}

static void banner_zeigen(void)
{
    sys_meldung_t m;
    if (!sys_meldungen(&m, 1)) return;
    if (s_banner) lv_obj_delete(s_banner);
    s_banner = tafel(lv_layer_top(), 262, 16, 596, 84, 26);
    lv_obj_add_event_cb(s_banner, nullen, LV_EVENT_DELETE, &s_banner);
    ui_icon(s_banner, 300, 58, &ui_icon_bell, UI_AKZENT_SYSTEM);
    const bool kurz = ui_gesperrt();
    ui_text_breite(s_banner, 332, 500, kurz ? 58 : 44, &ui_figtree_600_19, UI_FARBE_TEXT, m.titel, LV_TEXT_ALIGN_LEFT);
    if (!kurz) ui_text_breite(s_banner, 332, 500, 71, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, m.text, LV_TEXT_ALIGN_LEFT);
    ui_bei_tipp(s_banner, banner_getippt, NULL);
    lv_obj_delete_delayed(s_banner, 6000);
}

void ui_hinweis(const char *text)
{
    if (s_hinweis) lv_obj_delete(s_hinweis);
    const int w = LV_MIN(800, ui_textbreite(text, &ui_figtree_600_18) + 56);
    s_hinweis = tafel(lv_layer_top(), 560 - w / 2, 420, w, 54, 27);
    lv_obj_remove_flag(s_hinweis, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_hinweis, nullen, LV_EVENT_DELETE, &s_hinweis);
    ui_text_breite(s_hinweis, 560 - w / 2 + 20, w - 40, 447, &ui_figtree_600_18, UI_FARBE_TEXT, text, LV_TEXT_ALIGN_CENTER);
    lv_obj_delete_delayed(s_hinweis, 2600);
}

static lv_obj_t *s_frage;
static void (*s_ja)(void);

static void frage_zu(lv_event_t *e)
{
    lv_obj_delete_async(s_frage);
    if (lv_event_get_user_data(e)) s_ja();
}

void ui_frage(const char *titel, const char *text, const char *knopf, void (*ja)(void))
{
    s_ja = ja;
    s_frage = ui_flaeche(lv_layer_top(), 0, 0, 1024, 600, 0x04080C, 150, 0);
    lv_obj_add_flag(s_frage, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *t = tafel(s_frage, 262, 170, 500, 260, 32);
    ui_text_breite(t, 292, 440, 212, &ui_sora_600_24, UI_FARBE_TEXT, titel, LV_TEXT_ALIGN_LEFT);
    lv_obj_t *l = ui_text(t, 292, 256, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, text);
    lv_obj_set_width(l, 440);
    ui_knopf(t, 292, 346, 214, 58, 0, &ui_figtree_600_19, "Abbrechen", frage_zu, NULL);
    ui_knopf(t, 518, 346, 214, 58, UI_AKZENT_SYSTEM, &ui_figtree_700_20, knopf, frage_zu, (void *)1);
}

/* ---- Takt ---- */

void ui_dienst_werte(void) { s_tastenton = sys_wert("tastenton", 0); }

static void finger(lv_event_t *e)
{
    lv_obj_t *o = lv_indev_get_active_obj();
    if (s_tastenton && o && lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && !lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) sys_ton(SYS_TON_KLICK);
}

static void takt(lv_timer_t *t)
{
    ui_uhr_takt();
    ui_kalender_takt();
    ui_licht_takt();
    ui_kopf_takt();
    const uint32_t nr = sys_meldung_letzte();
    if (nr == s_gezeigt) return;
    s_gezeigt = nr;
    if (ui_offen() == UI_MITTEILUNGEN) ui_neu_zeichnen();
    if (ui_nicht_stoeren()) return;
    if (sys_wert("ton_hinweis", 1)) sys_ton(SYS_TON_HINWEIS);
    if (ui_offen() == UI_RUHEMODUS && !sys_wert("meldung_weckt", 1)) return;
    if (ui_offen() == UI_RUHEMODUS) ui_wecken();
    banner_zeigen();
}

esp_err_t ui_starten(void)
{
    ESP_RETURN_ON_ERROR(ui_hintergrund_laden(sys_wert("hintergrund", 0), sys_wert("akzent", 0)), "ui", "Hintergrund");
    ESP_RETURN_ON_FALSE(board_lvgl_lock(1000), ESP_ERR_TIMEOUT, "ui", "LVGL belegt");
    if (sys_wert("gedreht", 0)) board_drehen(true);
    ui_uhr_laden();
    ui_kalender_laden();
    ui_aufgaben_laden();
    ui_licht_werte();
    ui_dienst_werte();
    ui_sperren();
    /* Die häufigsten Aufteilungen gleich mitrechnen, solange das Licht noch aus ist. Dann öffnen sie ohne Wartezeit. */
    lv_obj_delete(ui_ruhemodus());
    lv_obj_delete(ui_apps());
    lv_obj_delete(ui_einstellungen());
    lv_obj_delete(ui_startseite());
    /* Beim ersten Start hilft die Einrichtung. Wer schon ein WLAN gespeichert hat, braucht sie nicht. */
    if (!sys_wert("eingerichtet", 0) && !sys_wlan_hat_bekannte()) ui_einrichten(true);
    else ui_oeffnen(UI_START);
    lv_refr_now(NULL);
    lv_timer_create(takt, 1000, NULL);
    ui_web_start();
    lv_indev_add_event_cb(ui_finger_start(), finger, LV_EVENT_PRESSED, NULL);
    board_lvgl_unlock();
    return ESP_OK;
}
