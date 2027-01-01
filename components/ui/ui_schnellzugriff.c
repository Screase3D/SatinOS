/* Schnellzugriff: das, was man oft und schnell umstellt */
#include <stdio.h>

#include "board.h"
#include "sys_pin.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "ui_intern.h"

enum { K_WLAN, K_STILL, K_STUMM, K_NACHT, K_DREHEN, K_RUHE, K_SPERREN, K_TIMER, KACHELN };
static lv_obj_t *s_k[KACHELN], *s_zustand[KACHELN], *s_hell, *s_laut;

static void kachel(int i, bool an, const char *text)
{
    const lv_color_t f = lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT);
    ui_text_setzen(s_zustand[i], text);
    if (an == lv_obj_has_state(s_k[i], LV_STATE_CHECKED)) return;
    lv_obj_set_state(s_k[i], LV_STATE_CHECKED, an);
    lv_obj_set_style_image_recolor(lv_obj_get_child(s_k[i], 0), f, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_k[i], 1), f, 0);
    lv_obj_set_style_text_color(s_zustand[i], an ? f : lv_color_hex(UI_FARBE_TEXT_LEISE), 0);
}

static void stellen(lv_timer_t *t)
{
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    const bool funk = w.zustand != SYS_WLAN_AUS && w.zustand != SYS_WLAN_KEIN_FUNK && w.zustand != SYS_WLAN_STARTET;
    kachel(K_WLAN, funk, w.zustand == SYS_WLAN_VERBUNDEN ? w.name : w.zustand == SYS_WLAN_VERBINDET ? "verbindet" : funk ? "nicht verbunden" :
                         w.zustand == SYS_WLAN_AUS ? "aus" : "nicht bereit");
    kachel(K_STILL, sys_wert("stoeren", 0), sys_wert("stoeren", 0) ? "an" : "aus");
    kachel(K_STUMM, !sys_ton_laut(), sys_ton_laut() ? "Ton an" : "stumm");
    kachel(K_NACHT, sys_wert("nachtruhe", 0), !sys_wert("nachtruhe", 0) ? "aus" : ui_nachtruhe() ? "gerade aktiv" : "an");
    kachel(K_DREHEN, sys_wert("gedreht", 0), sys_wert("gedreht", 0) ? "gedreht" : "normal");
    kachel(K_RUHE, false, "Uhr anzeigen");
    kachel(K_SPERREN, false, sys_pin_da() ? "jetzt sperren" : "keine PIN");
    char z[24];
    const int rest = ui_timer_rest();
    snprintf(z, sizeof z, "%d:%02d", rest / 60, rest % 60);
    kachel(K_TIMER, rest, rest ? z : "keiner läuft");
    if (!lv_slider_is_dragged(s_laut)) lv_slider_set_value(s_laut, sys_ton_laut(), LV_ANIM_OFF);
}

static void getippt(lv_event_t *e)
{
    static int vorher = 45;
    sys_wlan_stand_t w;
    switch ((intptr_t)lv_event_get_user_data(e)) {
    case K_WLAN:
        sys_wlan_stand(&w);
        sys_wlan_schalten(w.zustand == SYS_WLAN_AUS);
        break;
    case K_STILL: sys_wert_setzen("stoeren", !sys_wert("stoeren", 0)); break;
    case K_STUMM: {
        const int l = sys_ton_laut();
        if (l) vorher = l;
        sys_ton_laut_setzen(l ? 0 : vorher);
        sys_wert_setzen("laut", l ? 0 : vorher);
        break;
    }
    case K_NACHT: sys_wert_setzen("nachtruhe", !sys_wert("nachtruhe", 0)); break;
    case K_DREHEN:
        sys_wert_setzen("gedreht", !sys_wert("gedreht", 0));
        board_drehen(sys_wert("gedreht", 0));
        lv_obj_invalidate(lv_screen_active()); /* dreht erst mit dem nächsten Bild */
        break;
    case K_RUHE: ui_schlafen(); return;
    case K_SPERREN:
        if (sys_pin_da()) {
            ui_schlafen();
            ui_sperren();
        } else {
            ui_einstellungen_bereich("Sicherheit");
            ui_oeffnen(UI_EINSTELLUNGEN);
        }
        return;
    case K_TIMER: ui_oeffnen(UI_UHR); return;
    }
    stellen(NULL);
}

static void hell(lv_event_t *e) { ui_helligkeit_setzen(lv_slider_get_value(s_hell), lv_event_get_code(e) == LV_EVENT_RELEASED); }

static void laut(lv_event_t *e)
{
    const int w = lv_slider_get_value(s_laut);
    sys_ton_laut_setzen(w);
    if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    sys_wert_setzen("laut", w);
    sys_ton(SYS_TON_HINWEIS);
}

lv_obj_t *ui_schnellzugriff(void)
{
    static const struct { const char *name; const lv_image_dsc_t *icon; } k[KACHELN] = {
        { "WLAN", &ui_icon_wlan }, { "Nicht stören", &ui_icon_bell }, { "Stumm", &ui_icon_stumm }, { "Nachtruhe", &ui_icon_mond },
        { "Drehen", &ui_icon_neu }, { "Ruhemodus", &ui_icon_power }, { "Sperren", &ui_icon_schloss }, { "Timer", &ui_icon_sanduhr },
    };
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_SCHNELLZUGRIFF);
    ui_kopf(s, "Schnellzugriff");
    lv_obj_t *g = ui_glas(s, UI_KARTE_GANZ);
    for (int i = 0; i < KACHELN; i++) {
        const int x = 134 + i % 4 * 216, y = 106 + i / 4 * 146;
        lv_obj_t *o = s_k[i] = ui_flaeche(g, x, y, 204, 134, 0xFFFFFF, 22, 26);
        lv_obj_set_style_bg_opa(o, 64, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(o, lv_color_hex(UI_AKZENT_SYSTEM), LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_STATE_CHECKED);
        ui_icon(o, x + 36, y + 36, k[i].icon, UI_FARBE_TEXT);
        ui_text(o, x + 22, y + 82, &ui_figtree_600_19, UI_FARBE_TEXT, k[i].name);
        s_zustand[i] = ui_text_breite(o, x + 22, 166, y + 108, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
        ui_bei_tipp(o, getippt, (void *)(intptr_t)i);
    }
    ui_flaeche(g, 134, 406, 852, 76, 0xFFFFFF, 22, 26);
    ui_icon(g, 170, 444, &ui_icon_sonne, UI_FARBE_TEXT);
    s_hell = ui_regler(g, 214, 444, 740, 5, 100, ui_helligkeit(), hell);
    ui_flaeche(g, 134, 494, 852, 76, 0xFFFFFF, 22, 26);
    ui_icon(g, 170, 532, &ui_icon_ton, UI_FARBE_TEXT);
    s_laut = ui_regler(g, 214, 532, 740, 0, 100, sys_ton_laut(), laut);
    ui_seite_fertig(s);
    stellen(NULL);
    ui_seite_takt(s, stellen, 1000);
    return s;
}
