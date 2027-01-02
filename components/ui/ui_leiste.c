/* Leiste, Kopf und der Wechsel zwischen den Seiten */
#include <string.h>

#include "sys_meldung.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "ui_intern.h"

static lv_obj_t *(*const SEITEN[UI_BEREICHE])(void) = {
    [UI_START] = ui_startseite, [UI_APPS] = ui_apps, [UI_MITTEILUNGEN] = ui_mitteilungen, [UI_UHR] = ui_uhr, [UI_TOOLS] = ui_tools,
    [UI_EINSTELLUNGEN] = ui_einstellungen, [UI_SCHNELLZUGRIFF] = ui_schnellzugriff, [UI_KALENDER] = ui_kalender,
    [UI_AUFGABEN] = ui_aufgaben, [UI_NOTIZEN] = ui_notizen, [UI_RECHNER] = ui_rechner, [UI_MUSIK] = ui_musik,
    [UI_REKORDER] = ui_rekorder, [UI_DATEIEN] = ui_dateien, [UI_FOTOS] = ui_fotos, [UI_RUHEMODUS] = ui_ruhemodus,
    [UI_SPERRE] = ui_sperre, [UI_TERMINAL] = ui_terminal, [UI_PC] = ui_pc, [UI_SUCHE] = ui_suche,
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

/* Vier Plätze in der Mitte belegt jeder selbst, 'x' bleibt frei */
ui_bereich_t ui_leiste_platz(int i)
{
    static char s_platz[UI_LEISTE_FREI + 1];
    if (i < 0 || !s_platz[0]) {
        sys_wert_text("leiste", s_platz, sizeof s_platz);
        if (strlen(s_platz) != UI_LEISTE_FREI) strcpy(s_platz, "uwfd");
    }
    return i < 0 ? UI_BEREICHE : ui_app_kennung(s_platz[i]);
}

void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv)
{
    static const ui_bereich_t fest[] = { UI_START, UI_APPS, UI_MITTEILUNGEN, UI_EINSTELLUNGEN, UI_SCHNELLZUGRIFF };
    lv_obj_t *leiste = ui_glas(seite, 16, 16, 76, 568, 28);
    ui_bereich_t k[9];
    bool da = false;
    for (int i = 0; i < 9; i++) {
        k[i] = i < 3 ? fest[i] : i < 3 + UI_LEISTE_FREI ? ui_leiste_platz(i - 3) : fest[i - UI_LEISTE_FREI];
        da |= k[i] == aktiv;
    }
    if (!da) aktiv = UI_APPS; /* alles andere kommt aus der App-Übersicht */
    for (int i = 0; i < 9; i++) {
        if (k[i] == UI_BEREICHE) continue;
        const bool an = k[i] == aktiv;
        const int y = 26 + i * 62, m = y + 26;
        const lv_image_dsc_t *icon = k[i] == UI_START ? &ui_icon_home : k[i] == UI_APPS ? &ui_icon_apps : k[i] == UI_SCHNELLZUGRIFF ? &ui_icon_quick : ui_app(k[i])->icon;
        if (an) ui_icon(leiste, 54, m, &ui_icon_leuchten, UI_AKZENT_SYSTEM);
        lv_obj_t *o = ui_flaeche(leiste, 28, y, 52, 52, an ? UI_AKZENT_SYSTEM : 0xFFFFFF, an ? LV_OPA_COVER : LV_OPA_TRANSP, 18);
        if (!an) lv_obj_set_style_bg_opa(o, 31, LV_STATE_PRESSED);
        ui_icon(o, 54, m, icon, an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT);
        lv_obj_set_ext_click_area(o, 5);
        ui_bei_tipp(o, getippt, (void *)(intptr_t)k[i]);
        if (k[i] == UI_MITTEILUNGEN) {
            merken(&s_punkt, ui_flaeche(o, 62, m - 15, 10, 10, UI_AKZENT_GAMING, LV_OPA_COVER, 5));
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
