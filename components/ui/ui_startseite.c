/* Startbildschirm: Uhr, was ansteht und die häufigsten Apps. Was keine Quelle hat, steht nicht da. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sys_info.h"
#include "sys_ton.h"
#include "sys_wlan.h"
#include "ui_intern.h"

#define ZEILEN 4
static lv_obj_t *s_uhr, *s_datum, *s_zusatz, *s_wecker, *s_wecker_text, *s_musik, *s_musik_text, *s_play, *s_geraet, *s_geraet_text;
static lv_obj_t *s_termine, *s_aufgaben, *s_offen, *s_ohne_termine, *s_ohne_aufgaben;
static int s_zuletzt;

static void getippt(lv_event_t *e) { ui_oeffnen((ui_bereich_t)(intptr_t)lv_event_get_user_data(e)); }
static void termin_getippt(int nr, ui_teil_t teil) { ui_oeffnen(UI_KALENDER); }

static ui_eintrag_t *s_e; /* nur während des Füllens */
static void fuellen(int nr, ui_eintrag_t *z) { *z = s_e[nr]; }

static void listen(void)
{
    ui_eintrag_t e[ZEILEN];
    memset(e, 0, sizeof e);
    s_e = e;
    const int t = ui_termine_naechste(e, ZEILEN);
    ui_liste_anzahl(s_termine, t);
    lv_obj_set_flag(s_ohne_termine, LV_OBJ_FLAG_HIDDEN, t);
    memset(e, 0, sizeof e);
    const int a = ui_aufgaben_offen(e, ZEILEN);
    for (int i = 0; i < ZEILEN; i++) e[i].icon = &ui_icon_stopp, e[i].farbe = UI_AKZENT_BILDSCHIRM;
    ui_liste_anzahl(s_aufgaben, LV_MIN(a, ZEILEN));
    lv_obj_set_flag(s_ohne_aufgaben, LV_OBJ_FLAG_HIDDEN, a);
    s_e = NULL;
    char z[32];
    snprintf(z, sizeof z, "%d offen", a);
    ui_text_setzen(s_offen, a ? z : "");
}

static void aufgabe_getippt(int nr, ui_teil_t teil)
{
    if (teil != UI_ICON) {
        ui_oeffnen(UI_AUFGABEN);
        return;
    }
    ui_aufgabe_erledigen(nr);
    listen();
}

static void stellen(lv_timer_t *t)
{
    ui_zeit_t z;
    ui_zeit(&z);
    char text[160];
    if (z.stand != s_zuletzt) {
        s_zuletzt = z.stand;
        lv_label_set_text(s_uhr, z.uhr);
        lv_label_set_text(s_datum, z.datum);
        sys_wlan_stand_t w;
        sys_wlan_stand(&w);
        lv_label_set_text(s_zusatz, z.stand ? "" : w.zustand == SYS_WLAN_VERBUNDEN ? "Wird gerade geholt" : "WLAN verbinden oder in den Einstellungen stellen");
        lv_obj_update_layout(s_uhr);
        const int x = 112 + lv_obj_get_width(s_uhr) + 20;
        lv_obj_set_x(s_zusatz, x);
        ui_setzen(s_datum, x, (z.stand ? 64 : 53) - ui_figtree_600_21.line_height / 2);
        listen();
    }
    const int rest = ui_timer_rest();
    if (rest) {
        snprintf(text, sizeof text, rest >= 3600 ? "%d:%02d:%02d" : "%.0d%02d:%02d", rest / 3600, rest / 60 % 60, rest % 60);
        ui_text_setzen(s_wecker, text);
        ui_text_setzen(s_wecker_text, "Timer läuft");
    } else {
        const bool da = ui_wecker_naechster(text, sizeof text);
        ui_text_setzen(s_wecker, da ? text : "–");
        ui_text_setzen(s_wecker_text, da ? "Nächster Wecker" : "Kein Wecker gestellt");
    }
    sys_musik_stand_t m;
    sys_musik_stand(&m);
    const bool an = m.zustand != SYS_MUSIK_AUS;
    ui_text_setzen(s_musik, an ? m.titel : "Musik");
    ui_text_setzen(s_musik_text, an ? (m.interpret[0] ? m.interpret : m.zustand == SYS_MUSIK_PAUSE ? "angehalten" : "läuft") : "Nichts läuft");
    ui_iconknopf_bild(s_play, m.zustand == SYS_MUSIK_LAEUFT ? &ui_icon_pause : &ui_icon_play);
    static int nur_manchmal;
    if (t && ++nur_manchmal % 3) return;
    sys_info_t i;
    sys_info(&i);
    if (isnan(i.grad)) snprintf(text, sizeof text, "–");
    else snprintf(text, sizeof text, "%d °C", (int)lroundf(i.grad));
    ui_text_setzen(s_geraet, text);
    snprintf(text, sizeof text, "Chip, %d %% Last", LV_MAX(i.last[0], i.last[1]));
    ui_text_setzen(s_geraet_text, text);
}

static void play(lv_event_t *e)
{
    sys_musik_stand_t m;
    sys_musik_stand(&m);
    if (m.zustand == SYS_MUSIK_AUS) ui_oeffnen(UI_MUSIK);
    else sys_musik_pause(m.zustand == SYS_MUSIK_LAEUFT);
}

static lv_obj_t *karte(lv_obj_t *s, int x, int y, int w, int h, ui_bereich_t ziel)
{
    lv_obj_t *k = ui_glas(s, x, y, w, h, 28);
    ui_bei_tipp(k, getippt, (void *)(intptr_t)ziel);
    return k;
}

static lv_obj_t *klein(lv_obj_t *s, int x, ui_bereich_t ziel, const lv_image_dsc_t *icon, uint32_t farbe, int platz, lv_obj_t **gross, lv_obj_t **text)
{
    lv_obj_t *k = karte(s, x, 484, 288, 100, ziel);
    lv_obj_t *f = ui_flaeche(k, x + 18, 508, 52, 52, farbe, LV_OPA_COVER, 18);
    ui_icon(f, x + 44, 534, icon, UI_SCHRIFT_AUF_AKZENT);
    *gross = ui_text_breite(k, x + 84, platz, 522, &ui_figtree_600_21, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
    *text = ui_text_breite(k, x + 84, platz, 549, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    return k;
}

lv_obj_t *ui_startseite(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_START);
    s_uhr = ui_text(s, 112, 64, &ui_sora_200_92, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
    s_datum = ui_text(s, 336, 53, &ui_figtree_600_21, UI_FARBE_TEXT, "");
    s_zusatz = ui_text(s, 336, 78, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");

    lv_obj_t *k = karte(s, 112, 128, 440, 340, UI_KALENDER);
    ui_text(k, 136, 160, &ui_sora_600_24, UI_FARBE_TEXT, "Termine");
    s_ohne_termine = ui_text(k, 136, 208, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Nichts geplant");
    s_termine = ui_liste(k, 122, 184, 420, 272, 66, fuellen, termin_getippt);

    k = karte(s, 568, 128, 440, 340, UI_AUFGABEN);
    ui_text(k, 592, 160, &ui_sora_600_24, UI_FARBE_TEXT, "Aufgaben");
    s_offen = ui_text_rechts(k, 860, 124, 160, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");
    s_ohne_aufgaben = ui_text(k, 592, 208, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Nichts zu tun");
    s_aufgaben = ui_liste(k, 578, 184, 420, 272, 66, fuellen, aufgabe_getippt);

    klein(s, 112, UI_UHR, &ui_icon_wecker, UI_ORANGE, 192, &s_wecker, &s_wecker_text);
    k = klein(s, 416, UI_MUSIK, &ui_icon_music, UI_PINK, 130, &s_musik, &s_musik_text);
    s_play = ui_iconknopf(k, 666, 534, 52, 0, &ui_icon_play, play, NULL);
    klein(s, 720, UI_TOOLS, &ui_icon_chip, UI_AKZENT_TOOLS, 192, &s_geraet, &s_geraet_text);

    /* Ein Tipp ins Leere der Liste zählt für die Karte */
    lv_obj_add_flag(s_termine, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(s_aufgaben, LV_OBJ_FLAG_EVENT_BUBBLE);
    ui_seite_fertig(s);
    s_zuletzt = -1;
    stellen(NULL);
    ui_seite_takt(s, stellen, 1000);
    return s;
}
