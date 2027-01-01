/* Einstellungen nach design/prototype/Einstellungen.html. Es stehen nur Bereiche und Zeilen da, die schon etwas tun. */
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_system.h"
#include "sdkconfig.h"
#include "sys_update.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "ui_intern.h"

enum { B_WLAN, B_ANZEIGE, B_SYSTEM, BEREICHE };

static int s_bereich = B_WLAN;
static bool s_liste;         /* rechts steht die Netzliste statt der Zeilen */
static lv_obj_t *s_karte, *s_nav[BEREICHE], *s_nav_text[BEREICHE], *s_hinweis, *s_regler_text;
static lv_timer_t *s_takt;
static sys_wlan_stand_t s_wlan;
static char s_netz[33];      /* Netz, für das gerade ein Passwort eingegeben wird */
static uint32_t s_suche_nr;

static void karte_fuellen(void);

/* ---- Kopf ---- */

static void alle_getippt(lv_event_t *e) { ui_zeigen(ui_einstellungen()); }
static void updates_getippt(lv_event_t *e) { ui_zeigen(ui_updates()); }

void ui_einstellungen_kopf(lv_obj_t *s, const char *titel, int aktiv)
{
    static const char *const namen[] = { "Alle", "Updates" };
    ui_text(s, 112, 42, &ui_sora_600_30, UI_FARBE_TEXT, titel);
    int w[2], summe = 2 + 6 + 4;
    for (int i = 0; i < 2; i++) {
        lv_point_t g;
        lv_text_get_size(&g, namen[i], &ui_figtree_600_17, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        summe += w[i] = g.x + 40;
    }
    int x = 1008 - summe;
    lv_obj_t *p = ui_glas(s, x, 15, summe, 54, 27);
    x += 4;
    for (int i = 0; i < 2; i++) {
        lv_obj_t *k = ui_knopf(p, x, 19, w[i], 46, i == aktiv ? UI_AKZENT_SYSTEM : 0, &ui_figtree_600_17, namen[i],
                               i ? updates_getippt : alle_getippt, NULL);
        if (i != aktiv) {
            lv_obj_set_style_border_width(k, 0, 0);
            lv_obj_set_style_bg_opa(k, LV_OPA_TRANSP, 0);
        }
        x += w[i] + 4;
    }
}

/* ---- Zeilen rechts: x 441 bis 981, je 97 hoch ---- */

static int zeile(int nr, const char *name, const char *hinweis, lv_obj_t **hinweis_label)
{
    const int y = 91 + nr * 97, mitte = y + 48;
    if (nr) ui_flaeche(s_karte, 441, y, 540, 1, 0xFFFFFF, 26, 0);
    ui_text(s_karte, 441, hinweis ? mitte - 13 : mitte, &ui_figtree_600_19, UI_FARBE_TEXT, name);
    if (hinweis) {
        lv_obj_t *l = ui_text(s_karte, 441, mitte + 13, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, hinweis);
        lv_obj_set_size(l, 380, ui_figtree_400_16.line_height);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        if (hinweis_label) *hinweis_label = l;
    }
    return mitte;
}

static void wert(int mitte, const char *text)
{
    ui_text_rechts(s_karte, 681, 300, mitte, &ui_sora_400_20, UI_FARBE_TEXT, text);
}

static void aktion(int mitte, const char *text, lv_event_cb_t tipp)
{
    lv_point_t g;
    lv_text_get_size(&g, text, &ui_figtree_600_17, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    ui_knopf(s_karte, 981 - g.x - 42, mitte - 23, g.x + 42, 46, 0, &ui_figtree_600_17, text, tipp, NULL);
}

/* ---- WLAN ---- */

static const char *staerke(int rssi) { return rssi >= -60 ? "stark" : rssi >= -72 ? "mittel" : "schwach"; }

static void wlan_hinweis(char *z, size_t n)
{
    switch (s_wlan.zustand) {
    case SYS_WLAN_STARTET: snprintf(z, n, "Funkchip startet"); break;
    case SYS_WLAN_KEIN_FUNK: snprintf(z, n, "Funkchip antwortet nicht"); break;
    case SYS_WLAN_AUS: snprintf(z, n, "aus"); break;
    case SYS_WLAN_VERBINDET: snprintf(z, n, "verbindet mit %s", s_wlan.name); break;
    case SYS_WLAN_VERBUNDEN: snprintf(z, n, "verbunden mit %s", s_wlan.name); break;
    case SYS_WLAN_GETRENNT:
        if (s_wlan.fehler == SYS_WLAN_PASSWORT_FALSCH) snprintf(z, n, "Passwort für %s stimmt nicht", s_wlan.name);
        else if (s_wlan.fehler == SYS_WLAN_NICHT_GEFUNDEN) snprintf(z, n, "%s nicht gefunden", s_wlan.name);
        else if (s_wlan.fehler) snprintf(z, n, "%s nimmt die Verbindung nicht an", s_wlan.name);
        else snprintf(z, n, "nicht verbunden");
        break;
    }
}

static void wlan_geschaltet(lv_event_t *e)
{
    sys_wlan_schalten(lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_CHECKED));
}

static void liste_oeffnen(lv_event_t *e)
{
    s_liste = true;
    sys_wlan_suchen();
    karte_fuellen();
}

static void liste_zu(lv_event_t *e)
{
    s_liste = false;
    karte_fuellen();
}

static void neu_suchen(lv_event_t *e)
{
    sys_wlan_suchen();
}

static void vergessen(lv_event_t *e) { sys_wlan_vergessen(s_wlan.name); }

static void passwort_da(const char *text)
{
    if (text) {
        sys_wlan_verbinden(s_netz, text);
        s_liste = false;
    }
    ui_zeigen(ui_einstellungen());
}

static void netz_getippt(lv_event_t *e)
{
    const int i = (intptr_t)lv_event_get_user_data(e);
    sys_wlan_netz_t n[24];
    if (i >= sys_wlan_netze(n, 24)) return;
    /* Die Liste kann sich seit dem Zeichnen geändert haben, deshalb zählt der Name auf dem Knopf */
    const char *name = lv_label_get_text(lv_obj_get_child(lv_event_get_current_target(e), 0));
    int k = 0;
    while (k < 24 && strcmp(n[k].name, name)) k++;
    if (k >= sys_wlan_netze(n, 24)) return;
    const bool falsch = s_wlan.fehler == SYS_WLAN_PASSWORT_FALSCH && !strcmp(s_wlan.name, name);
    if (n[k].offen || (n[k].bekannt && !falsch)) {
        sys_wlan_verbinden(name, n[k].offen ? "" : NULL);
        liste_zu(NULL);
        return;
    }
    strlcpy(s_netz, name, sizeof s_netz);
    ui_zeigen(ui_eingabe(s_netz, "WLAN-Passwort, mindestens 8 Zeichen", 8, 63, "Verbinden", passwort_da));
}

/* Nach design/prototype/Einrichtung.html */
static void netzliste(void)
{
    sys_wlan_netz_t n[24];
    const int anzahl = sys_wlan_netze(n, 24);
    lv_obj_t *f = ui_flaeche(s_karte, 433, 103, 556, 385, 0, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(f, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(f, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(f, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < anzahl; i++) {
        const int y = 103 + i * 79, mitte = y + 34;
        const bool aktiv = s_wlan.zustand == SYS_WLAN_VERBUNDEN && !strcmp(s_wlan.name, n[i].name);
        lv_obj_t *k = ui_flaeche(f, 433, y, 556, 69, aktiv ? UI_FARBE_TEXT : 0xFFFFFF, aktiv ? LV_OPA_COVER : 18, 24);
        lv_obj_set_style_border_width(k, 1, 0);
        lv_obj_set_style_border_color(k, lv_color_white(), 0);
        lv_obj_set_style_border_opa(k, 36, 0);
        if (!aktiv) lv_obj_set_style_bg_opa(k, 56, LV_STATE_PRESSED);
        lv_obj_t *l = ui_text(k, 456, mitte, &ui_figtree_600_20, aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT, n[i].name);
        lv_obj_set_size(l, 330, ui_figtree_600_20.line_height);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        char z[48];
        snprintf(z, sizeof z, "%s%s", aktiv ? "verbunden, " : n[i].bekannt ? "gespeichert, " : n[i].offen ? "offen, " : "",
                 staerke(n[i].rssi));
        ui_text_rechts(k, 790, 176, mitte, &ui_figtree_400_16, aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT_LEISE, z);
        ui_bei_tipp(k, netz_getippt, (void *)(intptr_t)i);
    }
    if (!anzahl) {
        ui_text(f, 456, 137, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, s_wlan.sucht ? "Netze werden gesucht" : "Keine Netze gefunden");
    }
    ui_knopf(s_karte, 433, 503, 181, 62, 0, &ui_figtree_600_19, "Zurück", liste_zu, NULL);
    lv_obj_t *k = ui_knopf(s_karte, 626, 503, 363, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20,
                           s_wlan.sucht ? "Sucht" : "Neu suchen", neu_suchen, NULL);
    lv_obj_set_state(k, LV_STATE_DISABLED, s_wlan.sucht);
}

static void wlan_zeilen(void)
{
    char z[80];
    wlan_hinweis(z, sizeof z);
    const bool da = s_wlan.zustand != SYS_WLAN_STARTET && s_wlan.zustand != SYS_WLAN_KEIN_FUNK;
    int m = zeile(0, "WLAN", z, NULL);
    if (!da) return;
    const bool an = s_wlan.zustand != SYS_WLAN_AUS;
    ui_schalter(s_karte, 911, m, an, wlan_geschaltet, NULL);
    if (!an) return;
    m = zeile(1, "Netz wählen", "Netze in der Nähe", NULL);
    aktion(m, "Öffnen", liste_oeffnen);
    if (s_wlan.zustand != SYS_WLAN_VERBUNDEN) return;
    m = zeile(2, "IP-Adresse", NULL, NULL);
    wert(m, s_wlan.ip);
    snprintf(z, sizeof z, "%d dBm", s_wlan.rssi);
    m = zeile(3, "Empfang", s_wlan.rssi ? z : "wird gemessen", &s_hinweis);
    if (s_wlan.rssi) wert(m, staerke(s_wlan.rssi));
    m = zeile(4, "Netz vergessen", "löscht das gespeicherte Passwort", NULL);
    aktion(m, "Vergessen", vergessen);
}

/* ---- Anzeige ---- */

static void heller(lv_event_t *e)
{
    lv_obj_t *r = lv_event_get_current_target(e);
    const int p = lv_slider_get_value(r);
    board_backlight_set(p);
    lv_label_set_text_fmt(s_regler_text, "%d %%", p);
    lv_label_set_text(s_nav_text[B_ANZEIGE], lv_label_get_text(s_regler_text));
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) sys_wert_setzen("helligkeit", p);
}

static const int RUHE_NACH[] = { 1, 5, 0 };

static void ruhe_gewaehlt(lv_event_t *e) { ui_ruhe_nach_setzen(RUHE_NACH[(intptr_t)lv_event_get_param(e)]); }

static void anzeige_zeilen(void)
{
    const int m = zeile(0, "Helligkeit", NULL, NULL), p = sys_wert("helligkeit", 60);
    lv_obj_t *r = lv_slider_create(s_karte);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 249, 8);
    ui_setzen(r, 660, m - 4);
    lv_obj_set_ext_click_area(r, 18);
    lv_slider_set_range(r, 5, 100); /* ganz dunkel fände man den Regler nicht wieder */
    lv_slider_set_value(r, p, LV_ANIM_OFF);
    lv_obj_set_style_radius(r, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(r, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(r, 70, LV_PART_MAIN);
    lv_obj_set_style_radius(r, 4, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(r, lv_color_hex(UI_AKZENT_SYSTEM), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(r, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_bg_color(r, lv_color_hex(UI_AKZENT_SYSTEM), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(r, 4, LV_PART_KNOB);
    char z[8];
    snprintf(z, sizeof z, "%d %%", p);
    s_regler_text = ui_text_rechts(s_karte, 923, 58, m, &ui_figtree_600_18, UI_FARBE_TEXT, z);
    lv_obj_add_event_cb(r, heller, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(r, heller, LV_EVENT_RELEASED, NULL);

    static const char *const namen[] = { "1 Min", "5 Min", "Nie" };
    int aktiv = 0;
    while (aktiv < 2 && RUHE_NACH[aktiv] != ui_ruhe_nach()) aktiv++;
    ui_auswahl_rechts(s_karte, 981, zeile(1, "Ausschalten nach", "danach zeigt das Display nur die Uhr", NULL), namen, 3,
                      aktiv, ruhe_gewaehlt);
}

/* ---- System ---- */

#if CONFIG_SATINOS_ENTWICKLUNG
static void flackertest(lv_event_t *e) { ui_flackertest(); }
#endif
static void neu_starten(lv_event_t *e) { esp_restart(); }

static void system_zeilen(void)
{
    wert(zeile(0, "Version", sys_wert("beta", 0) ? "Beta-Kanal" : "stabiler Kanal", NULL), sys_update_version());
    wert(zeile(1, "Platine", "ESP32-P4 mit ESP32-C6", NULL), "V1.2");
    aktion(zeile(2, "Neu starten", NULL, NULL), "Neu starten", neu_starten);
#if CONFIG_SATINOS_ENTWICKLUNG
    aktion(zeile(3, "Flackertest", "sieben Schritte, je acht Sekunden", NULL), "Starten", flackertest);
#endif
}

/* ---- Aufbau ---- */

static void karte_fuellen(void)
{
    lv_obj_clean(s_karte);
    s_hinweis = s_regler_text = NULL;
    sys_wlan_stand(&s_wlan);
    s_suche_nr = s_wlan.suche_nr;
    if (s_bereich == B_WLAN && s_liste) netzliste();
    else if (s_bereich == B_WLAN) wlan_zeilen();
    else if (s_bereich == B_ANZEIGE) anzeige_zeilen();
    else system_zeilen();
    for (int i = 0; i < BEREICHE; i++) {
        const bool an = i == s_bereich;
        const lv_color_t f = lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT);
        lv_obj_set_style_bg_opa(s_nav[i], an ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_image_recolor(lv_obj_get_child(s_nav[i], 0), f, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_nav[i], 1), f, 0);
        lv_obj_set_style_text_color(s_nav_text[i], an ? f : lv_color_hex(UI_FARBE_TEXT_LEISE), 0);
    }
    lv_label_set_text(s_nav_text[B_WLAN], s_wlan.zustand == SYS_WLAN_VERBUNDEN ? s_wlan.name :
                                          s_wlan.zustand == SYS_WLAN_AUS ? "aus" : "–");
}

static void nachsehen(lv_timer_t *t)
{
    sys_wlan_stand_t n;
    sys_wlan_stand(&n);
    const bool anders = n.zustand != s_wlan.zustand || n.fehler != s_wlan.fehler || strcmp(n.name, s_wlan.name) ||
                        strcmp(n.ip, s_wlan.ip) || (!n.rssi != !s_wlan.rssi) ||
                        (s_liste && (n.suche_nr != s_suche_nr || n.sucht != s_wlan.sucht));
    if (anders) {
        karte_fuellen();
    } else if (s_hinweis && n.rssi != s_wlan.rssi) {
        s_wlan.rssi = n.rssi;
        lv_label_set_text_fmt(s_hinweis, "%d dBm", n.rssi);
    }
}

static void bereich_getippt(lv_event_t *e)
{
    s_bereich = (intptr_t)lv_event_get_user_data(e);
    s_liste = false;
    karte_fuellen();
}

static void geloescht(lv_event_t *e) { lv_timer_delete(lv_event_get_user_data(e)); }

lv_obj_t *ui_einstellungen(void)
{
    static const struct { const char *name; const lv_image_dsc_t *icon; } b[BEREICHE] = {
        { "WLAN", &ui_icon_wlan }, { "Anzeige", &ui_icon_anzeige }, { "System", &ui_icon_system },
    };
    lv_obj_t *s = ui_seite_beginnen(UI_BILD_EINSTELLUNGEN);
    ui_leiste(s, UI_BEREICH_EINSTELLUNGEN);
    ui_einstellungen_kopf(s, "Einstellungen", 0);
    lv_obj_t *nav = ui_glas(s, 112, 84, 286, 500, 28);
    for (int i = 0; i < BEREICHE; i++) {
        const int y = 94 + i * 48, m = y + 23;
        s_nav[i] = ui_flaeche(nav, 122, y, 266, 46, UI_AKZENT_SYSTEM, LV_OPA_TRANSP, 17);
        ui_icon(s_nav[i], 148, m, b[i].icon, UI_FARBE_TEXT);
        ui_text(s_nav[i], 172, m, &ui_figtree_600_17, UI_FARBE_TEXT, b[i].name);
        s_nav_text[i] = ui_text_rechts(s_nav[i], 254, 120, m, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
        ui_bei_tipp(s_nav[i], bereich_getippt, (void *)(intptr_t)i);
    }
    s_karte = ui_glas(s, 414, 84, 594, 500, 28);
    ui_seite_fertig(s);
    lv_label_set_text_fmt(s_nav_text[B_ANZEIGE], "%d %%", sys_wert("helligkeit", 60));
    lv_label_set_text(s_nav_text[B_SYSTEM], sys_update_version());
    karte_fuellen();
    s_takt = lv_timer_create(nachsehen, 300, NULL);
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, s_takt);
    return s;
}
