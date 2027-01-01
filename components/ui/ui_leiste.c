/* Leiste, Kopf und der Wechsel zwischen den Seiten */
#include <string.h>

#include "sys_meldung.h"
#include "sys_wlan.h"
#include "ui_intern.h"

static lv_obj_t *(*const SEITEN[UI_BEREICHE])(void) = {
    [UI_START] = ui_startseite, [UI_APPS] = ui_apps, [UI_MITTEILUNGEN] = ui_mitteilungen, [UI_UHR] = ui_uhr, [UI_TOOLS] = ui_tools,
    [UI_EINSTELLUNGEN] = ui_einstellungen, [UI_SCHNELLZUGRIFF] = ui_schnellzugriff, [UI_KALENDER] = ui_kalender,
    [UI_AUFGABEN] = ui_aufgaben, [UI_NOTIZEN] = ui_notizen, [UI_RECHNER] = ui_rechner, [UI_MUSIK] = ui_musik,
    [UI_REKORDER] = ui_rekorder, [UI_DATEIEN] = ui_dateien, [UI_UPDATES] = ui_updates, [UI_RUHEMODUS] = ui_ruhemodus,
    [UI_SPERRE] = ui_sperre, [UI_TERMINAL] = ui_terminal, [UI_SUCHE] = ui_suche,
};
static ui_bereich_t s_offen = UI_BEREICHE;
static lv_obj_t *s_punkt, *s_uhr, *s_wlan; /* der sichtbaren Seite */

ui_bereich_t ui_offen(void) { return s_offen; }

void ui_oeffnen(ui_bereich_t bereich)
{
    if (ui_gesperrt() && bereich != UI_RUHEMODUS) bereich = UI_SPERRE;
    s_offen = bereich;
    ui_zeigen(SEITEN[bereich]());
}

static bool s_gleiche;

void ui_neu_zeichnen(void)
{
    s_gleiche = true;
    ui_oeffnen(s_offen);
    s_gleiche = false;
}

void ui_zeigen(lv_obj_t *seite)
{
    lv_obj_t *alt = lv_screen_active();
    lv_screen_load(seite);
    if (!s_gleiche) ui_finger_neue_seite();
    if (alt) lv_obj_delete_async(alt); /* der Aufruf kommt oft aus einem Knopf der alten Seite */
}

static void weg(lv_event_t *e)
{
    lv_obj_t **wo = lv_event_get_user_data(e);
    if (*wo == lv_event_get_target(e)) *wo = NULL;
}

static void merken(lv_obj_t **wo, lv_obj_t *o)
{
    *wo = o;
    lv_obj_add_event_cb(o, weg, LV_EVENT_DELETE, wo);
}

static void getippt(lv_event_t *e)
{
    const ui_bereich_t b = (intptr_t)lv_event_get_user_data(e);
    ui_einrichten(false);
    if (b == UI_TOOLS) ui_werkzeug(NULL); /* immer zur Übersicht */
    else ui_oeffnen(b);
}

void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv)
{
    static const struct { const lv_image_dsc_t *icon; int y; } knoepfe[UI_LEISTE] = {
        { &ui_icon_home, 28 }, { &ui_icon_apps, 90 }, { &ui_icon_bell, 152 }, { &ui_icon_timer, 214 },
        { &ui_icon_tools, 276 }, { &ui_icon_gear, 458 }, { &ui_icon_quick, 520 },
    };
    lv_obj_t *leiste = ui_glas(seite, 16, 16, 76, 568, 28);
    for (int i = 0; i < UI_LEISTE; i++) {
        const bool an = i == (aktiv < UI_LEISTE ? aktiv : UI_APPS); /* alles andere kommt aus der App-Übersicht */
        const int m = knoepfe[i].y + 26;
        if (an) ui_icon(leiste, 54, m, &ui_icon_leuchten, UI_AKZENT_SYSTEM);
        lv_obj_t *k = ui_flaeche(leiste, 28, knoepfe[i].y, 52, 52, an ? UI_AKZENT_SYSTEM : 0xFFFFFF, an ? LV_OPA_COVER : LV_OPA_TRANSP, 18);
        if (!an) lv_obj_set_style_bg_opa(k, 31, LV_STATE_PRESSED);
        ui_icon(k, 54, m, knoepfe[i].icon, an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT);
        lv_obj_set_ext_click_area(k, 5);
        ui_bei_tipp(k, getippt, (void *)(intptr_t)i);
        if (i == UI_MITTEILUNGEN) {
            merken(&s_punkt, ui_flaeche(k, 62, m - 15, 10, 10, UI_AKZENT_GAMING, LV_OPA_COVER, 5));
            lv_obj_add_flag(s_punkt, LV_OBJ_FLAG_HIDDEN);
        }
    }
    ui_kopf_takt();
}

int ui_kopf(lv_obj_t *seite, const char *titel)
{
    ui_text(seite, 112, 42, &ui_sora_600_30, UI_FARBE_TEXT, titel);
    merken(&s_wlan, ui_icon(seite, 922, 42, &ui_icon_wlan, UI_FARBE_TEXT));
    merken(&s_uhr, ui_text_rechts(seite, 938, 70, 42, &ui_figtree_600_22, UI_FARBE_TEXT, ""));
    ui_kopf_takt();
    return 890;
}

int ui_kopf_zurueck(lv_obj_t *seite, const char *titel, lv_event_cb_t zurueck)
{
    ui_kopf(seite, "");
    lv_obj_t *k = ui_flaeche(seite, 104, 14, 72 + ui_textbreite(titel, &ui_sora_600_30), 56, 0xFFFFFF, LV_OPA_TRANSP, 28);
    lv_obj_set_style_bg_opa(k, 31, LV_STATE_PRESSED);
    ui_flaeche(k, 112, 20, 44, 44, 0xFFFFFF, 31, 22);
    ui_icon(k, 134, 42, &ui_icon_links, UI_FARBE_TEXT);
    ui_text(k, 168, 42, &ui_sora_600_30, UI_FARBE_TEXT, titel);
    ui_bei_tipp(k, zurueck, NULL);
    return 890;
}

void ui_kopf_takt(void)
{
    if (s_punkt) lv_obj_set_flag(s_punkt, LV_OBJ_FLAG_HIDDEN, !sys_meldungen_ungelesen());
    if (!s_uhr) return;
    ui_zeit_t z;
    ui_zeit(&z);
    ui_text_setzen(s_uhr, z.uhr);
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    const lv_opa_t o = w.zustand == SYS_WLAN_VERBUNDEN ? LV_OPA_COVER : 80;
    if (s_wlan && lv_obj_get_style_image_opa(s_wlan, 0) != o) lv_obj_set_style_image_opa(s_wlan, o, 0);
}
