#include <stdlib.h>

#include "ui_intern.h"

#define ZEILEN_MAX 16

typedef struct {
    ui_liste_fuellen_t fuellen;
    ui_liste_tipp_t tipp;
    int anzahl, hoehe, breite, zeilen;
    lv_obj_t *platzhalter;
    struct { lv_obj_t *o, *icon, *titel, *unter, *rechts, *aktion, *strich; int nr; } z[ZEILEN_MAX];
} liste_t;

static void zeile_fuellen(liste_t *l, int i, int nr)
{
    lv_obj_t *o = l->z[i].o;
    l->z[i].nr = nr;
    lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, nr < 0 || nr >= l->anzahl);
    if (nr < 0 || nr >= l->anzahl) return;
    ui_eintrag_t e = { 0 };
    l->fuellen(nr, &e);
    lv_obj_set_y(o, nr * l->hoehe);
    const uint32_t text = e.aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT, leise = e.aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT_LEISE;
    lv_obj_set_style_bg_color(o, lv_color_hex(e.aktiv ? UI_AKZENT_SYSTEM : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(o, e.aktiv ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_flag(l->z[i].strich, LV_OBJ_FLAG_HIDDEN, e.aktiv || nr == l->anzahl - 1);
    lv_obj_set_flag(l->z[i].icon, LV_OBJ_FLAG_HIDDEN, !e.icon);
    const int x = e.icon ? 56 : 16;
    if (e.icon) {
        lv_image_set_src(l->z[i].icon, e.icon);
        lv_obj_set_style_image_recolor(l->z[i].icon, lv_color_hex(e.aktiv ? UI_SCHRIFT_AUF_AKZENT : e.farbe ? e.farbe : UI_FARBE_TEXT), 0);
        lv_obj_set_pos(l->z[i].icon, 30 - e.icon->header.w / 2, (l->hoehe - e.icon->header.h) / 2);
    }
    const int rb = e.rechts[0] ? ui_textbreite(e.rechts, &ui_figtree_400_16) + 2 : 0;
    const int ab = e.aktion ? 44 : 0;
    const int w = l->breite - x - 16 - ab - (rb ? rb + 12 : 0), th = ui_figtree_600_18.line_height, uh = ui_figtree_400_16.line_height;
    const int oben = e.unter[0] ? (l->hoehe - th - uh - 2) / 2 : (l->hoehe - th) / 2;
    lv_obj_set_pos(l->z[i].titel, x, oben);
    lv_obj_set_size(l->z[i].titel, w, th);
    lv_label_set_text(l->z[i].titel, e.titel);
    lv_obj_set_style_text_color(l->z[i].titel, lv_color_hex(e.blass ? 0x8496A2 : text), 0);
    lv_obj_set_pos(l->z[i].unter, x, oben + th + 2);
    lv_obj_set_size(l->z[i].unter, w, uh);
    lv_label_set_text(l->z[i].unter, e.unter);
    lv_obj_set_style_text_color(l->z[i].unter, lv_color_hex(e.blass ? 0x8496A2 : leise), 0);
    lv_obj_set_pos(l->z[i].rechts, l->breite - 16 - ab - rb, (l->hoehe - uh) / 2);
    lv_obj_set_flag(l->z[i].aktion, LV_OBJ_FLAG_HIDDEN, !e.aktion);
    if (e.aktion) {
        lv_image_set_src(l->z[i].aktion, e.aktion);
        lv_obj_set_style_image_recolor(l->z[i].aktion, lv_color_hex(leise), 0);
        lv_obj_set_pos(l->z[i].aktion, l->breite - 30 - e.aktion->header.w / 2, (l->hoehe - e.aktion->header.h) / 2);
    }
    lv_label_set_text(l->z[i].rechts, e.rechts);
    lv_obj_set_style_text_color(l->z[i].rechts, lv_color_hex(leise), 0);
}

static void stellen(lv_obj_t *o, liste_t *l, bool alles)
{
    const int erste = LV_MAX(0, lv_obj_get_scroll_y(o) / l->hoehe);
    for (int nr = erste; nr < erste + l->zeilen; nr++) {
        const int i = nr % l->zeilen;
        if (alles || l->z[i].nr != nr) zeile_fuellen(l, i, nr);
    }
}

static void gerollt(lv_event_t *e) { stellen(lv_event_get_current_target(e), lv_event_get_user_data(e), false); }
static void geloescht(lv_event_t *e) { free(lv_event_get_user_data(e)); }

static void getippt(lv_event_t *e)
{
    liste_t *l = lv_event_get_user_data(e);
    lv_obj_t *o = lv_event_get_current_target(e);
    int i = 0;
    while (i < l->zeilen && l->z[i].o != o) i++;
    if (i == l->zeilen || !l->tipp) return;
    lv_point_t p = { 0 };
    lv_indev_get_point(lv_indev_active(), &p);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    const bool links = !lv_obj_has_flag(l->z[i].icon, LV_OBJ_FLAG_HIDDEN) && p.x < a.x1 + 60;
    const bool rechts = !lv_obj_has_flag(l->z[i].aktion, LV_OBJ_FLAG_HIDDEN) && p.x > a.x2 - 60;
    l->tipp(l->z[i].nr, links ? UI_ICON : rechts ? UI_AKTION : UI_MITTE);
}

lv_obj_t *ui_liste(lv_obj_t *eltern, int x, int y, int w, int h, int zeilenhoehe, ui_liste_fuellen_t fuellen, ui_liste_tipp_t tipp)
{
    liste_t *l = calloc(1, sizeof *l);
    lv_obj_t *o = ui_rollfeld(eltern, x, y, w, h);
    *l = (liste_t){ .fuellen = fuellen, .tipp = tipp, .hoehe = zeilenhoehe, .breite = w,
                    .zeilen = LV_MIN(ZEILEN_MAX, h / zeilenhoehe + 2) };
    lv_obj_set_user_data(o, l);
    l->platzhalter = ui_flaeche(o, x, y, 1, 1, 0, LV_OPA_TRANSP, 0);
    for (int i = 0; i < l->zeilen; i++) {
        lv_obj_t *z = l->z[i].o = ui_flaeche(o, x, y, w, zeilenhoehe, 0xFFFFFF, LV_OPA_TRANSP, 16);
        lv_obj_set_style_bg_opa(z, 31, LV_STATE_PRESSED);
        l->z[i].strich = ui_flaeche(z, x + 16, y + zeilenhoehe - 1, w - 32, 1, 0xFFFFFF, 20, 0);
        l->z[i].icon = lv_image_create(z);
        l->z[i].aktion = lv_image_create(z);
        lv_obj_set_style_image_recolor_opa(l->z[i].icon, LV_OPA_COVER, 0);
        lv_obj_set_style_image_recolor_opa(l->z[i].aktion, LV_OPA_COVER, 0);
        l->z[i].titel = ui_text(z, x, y, &ui_figtree_600_18, UI_FARBE_TEXT, "");
        l->z[i].unter = ui_text(z, x, y, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
        l->z[i].rechts = ui_text(z, x, y, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
        lv_label_set_long_mode(l->z[i].titel, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_long_mode(l->z[i].unter, LV_LABEL_LONG_MODE_DOTS);
        ui_bei_tipp(z, getippt, l);
        l->z[i].nr = -1;
        lv_obj_add_flag(z, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_event_cb(o, gerollt, LV_EVENT_SCROLL, l);
    lv_obj_add_event_cb(o, geloescht, LV_EVENT_DELETE, l);
    return o;
}

void ui_liste_anzahl(lv_obj_t *o, int anzahl)
{
    liste_t *l = lv_obj_get_user_data(o);
    l->anzahl = anzahl;
    lv_obj_set_height(l->platzhalter, LV_MAX(1, anzahl * l->hoehe));
    lv_obj_update_layout(o);
    lv_obj_readjust_scroll(o, LV_ANIM_OFF);
    stellen(o, l, true);
}

void ui_liste_zeigen(lv_obj_t *o, int nr)
{
    liste_t *l = lv_obj_get_user_data(o);
    const int oben = lv_obj_get_scroll_y(o), h = lv_obj_get_height(o), y = nr * l->hoehe;
    if (y < oben || y + l->hoehe > oben + h) lv_obj_scroll_to_y(o, LV_MAX(0, y - (h - l->hoehe) / 2), LV_ANIM_OFF);
    stellen(o, l, false);
}
