#include <stdio.h>
#include <time.h>

#include "ui_intern.h"

lv_obj_t *ui_flaeche(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, lv_opa_t deckkraft, int radius)
{
    lv_obj_t *o = lv_obj_create(eltern);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(farbe), 0);
    lv_obj_set_style_bg_opa(o, deckkraft, 0);
    lv_obj_set_style_radius(o, radius, 0);
    ui_setzen(o, x, y);
    return o;
}

void ui_setzen(lv_obj_t *o, int x, int y)
{
    lv_obj_t *p = lv_obj_get_parent(o);
    lv_obj_update_layout(p);
    lv_area_t a;
    lv_obj_get_coords(p, &a);
    const int rand = lv_obj_get_style_border_width(p, 0);
    lv_obj_set_pos(o, x - a.x1 - rand, y - a.y1 - rand);
}

lv_obj_t *ui_glas(lv_obj_t *seite, int x, int y, int w, int h, int radius)
{
    ui_seite_schatten(x, y, w, h, radius, 12, 28, 0x000000, UI_GLAS_SCHATTEN);
    ui_seite_glas(x, y, w, h, radius);
    /* Das Objekt ist unsichtbar und hellt die Fläche nur beim Drücken auf */
    lv_obj_t *o = ui_flaeche(seite, x, y, w, h, 0xFFFFFF, LV_OPA_TRANSP, radius);
    lv_obj_set_style_bg_opa(o, 20, LV_STATE_PRESSED);
    return o;
}

lv_obj_t *ui_text(lv_obj_t *eltern, int x, int mitte_y, const lv_font_t *schrift, uint32_t farbe, const char *text)
{
    lv_obj_t *l = lv_label_create(eltern);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, schrift, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(farbe), 0);
    ui_setzen(l, x, mitte_y - schrift->line_height / 2);
    return l;
}

lv_obj_t *ui_icon(lv_obj_t *eltern, int mitte_x, int mitte_y, const lv_image_dsc_t *icon, uint32_t farbe)
{
    lv_obj_t *i = lv_image_create(eltern);
    lv_image_set_src(i, icon);
    lv_obj_set_style_image_recolor(i, lv_color_hex(farbe), 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    ui_setzen(i, mitte_x - icon->header.w / 2, mitte_y - icon->header.h / 2);
    return i;
}

lv_obj_t *ui_akzentknopf(lv_obj_t *eltern, int x, int y, int groesse, int radius, uint32_t farbe, int leuchten,
                         lv_opa_t leucht_deckkraft, const lv_image_dsc_t *icon)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, groesse, groesse, farbe, LV_OPA_COVER, radius);
    ui_seite_schatten(x, y, groesse, groesse, radius, 0, leuchten, farbe, leucht_deckkraft);
    ui_icon(o, x + groesse / 2, y + groesse / 2, icon, UI_SCHRIFT_AUF_AKZENT);
    return o;
}

lv_obj_t *ui_text_rechts(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text)
{
    lv_obj_t *l = ui_text(eltern, x, mitte_y, schrift, farbe, text);
    lv_obj_set_size(l, w, schrift->line_height);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    return l;
}

void ui_bei_tipp(lv_obj_t *o, lv_event_cb_t tipp, void *daten)
{
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, tipp, LV_EVENT_CLICKED, daten);
}

lv_obj_t *ui_knopf(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, const lv_font_t *schrift,
                   const char *text, lv_event_cb_t tipp, void *daten)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, w, h, farbe ? farbe : 0xFFFFFF, farbe ? LV_OPA_COVER : 26, h / 2);
    if (!farbe) {
        lv_obj_set_style_border_width(o, 1, 0);
        lv_obj_set_style_border_color(o, lv_color_white(), 0);
        lv_obj_set_style_border_opa(o, 51, 0);
        lv_obj_set_style_bg_opa(o, 56, LV_STATE_PRESSED);
    } else {
        lv_obj_set_style_bg_color(o, lv_color_mix(lv_color_white(), lv_color_hex(farbe), 60), LV_STATE_PRESSED);
    }
    lv_obj_set_style_opa(o, 110, LV_STATE_DISABLED);
    lv_obj_t *l = lv_label_create(o);
    lv_obj_set_style_text_font(l, schrift, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(farbe ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT), 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    if (tipp) ui_bei_tipp(o, tipp, daten);
    return o;
}

void ui_knopf_text(lv_obj_t *knopf, const char *text) { lv_label_set_text(lv_obj_get_child(knopf, 0), text); }

void ui_schalter_stellen(lv_obj_t *o, bool an)
{
    lv_obj_set_state(o, LV_STATE_CHECKED, an);
    lv_obj_set_x(lv_obj_get_child(o, 0), an ? 30 : 4);
}

static void schalter_getippt(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target(e);
    ui_schalter_stellen(o, !lv_obj_has_state(o, LV_STATE_CHECKED));
    lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, NULL);
}

lv_obj_t *ui_schalter(lv_obj_t *eltern, int x, int mitte_y, bool an, lv_event_cb_t geaendert, void *daten)
{
    lv_obj_t *o = ui_flaeche(eltern, x, mitte_y - 22, 70, 44, 0xFFFFFF, 46, 22);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_AKZENT_SYSTEM), LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_STATE_CHECKED);
    ui_flaeche(o, x + 4, mitte_y - 18, 36, 36, 0xFFFFFF, LV_OPA_COVER, 18);
    ui_schalter_stellen(o, an);
    ui_bei_tipp(o, schalter_getippt, NULL);
    lv_obj_add_event_cb(o, geaendert, LV_EVENT_VALUE_CHANGED, daten);
    return o;
}

static void auswahl_stellen(lv_obj_t *o, int aktiv)
{
    for (int i = 0; i < (int)lv_obj_get_child_count(o); i++) {
        lv_obj_t *k = lv_obj_get_child(o, i);
        lv_obj_set_style_bg_opa(k, i == aktiv ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(k, 0),
                                    lv_color_hex(i == aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT), 0);
    }
}

static void auswahl_getippt(lv_event_t *e)
{
    lv_obj_t *k = lv_event_get_current_target(e), *o = lv_obj_get_parent(k);
    const intptr_t i = lv_obj_get_index(k);
    auswahl_stellen(o, i);
    lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, (void *)i);
}

static void auswahl_feld(lv_obj_t *o, int x, int y, int w, int h, int radius, const char *name)
{
    lv_obj_t *k = ui_flaeche(o, x, y, w, h, UI_FARBE_TEXT, LV_OPA_TRANSP, radius);
    lv_obj_t *l = lv_label_create(k);
    lv_obj_set_style_text_font(l, &ui_figtree_600_17, 0);
    lv_label_set_text(l, name);
    lv_obj_center(l);
    ui_bei_tipp(k, auswahl_getippt, NULL);
}

lv_obj_t *ui_auswahl(lv_obj_t *eltern, int x, int y, int w, const char *const *namen, int anzahl, int aktiv,
                     lv_event_cb_t gewaehlt)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, w, 52, 0xFFFFFF, 31, 26);
    const int b = (w - 6 - 2 * (anzahl - 1)) / anzahl;
    for (int i = 0; i < anzahl; i++) auswahl_feld(o, x + 3 + i * (b + 2), y + 3, b, 46, 23, namen[i]);
    auswahl_stellen(o, aktiv);
    lv_obj_add_event_cb(o, gewaehlt, LV_EVENT_VALUE_CHANGED, NULL);
    return o;
}

lv_obj_t *ui_auswahl_rechts(lv_obj_t *eltern, int rechts, int mitte_y, const char *const *namen, int anzahl, int aktiv,
                            lv_event_cb_t gewaehlt)
{
    int b[anzahl], w = 6 + 2 * (anzahl - 1);
    for (int i = 0; i < anzahl; i++) {
        lv_point_t g;
        lv_text_get_size(&g, namen[i], &ui_figtree_600_17, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        w += b[i] = g.x + 34;
    }
    int x = rechts - w;
    lv_obj_t *o = ui_flaeche(eltern, x, mitte_y - 25, w, 50, 0xFFFFFF, 31, 24);
    x += 3;
    for (int i = 0; i < anzahl; x += b[i++] + 2) auswahl_feld(o, x, mitte_y - 22, b[i], 44, 21, namen[i]);
    auswahl_stellen(o, aktiv);
    lv_obj_add_event_cb(o, gewaehlt, LV_EVENT_VALUE_CHANGED, NULL);
    return o;
}

void ui_zeit(ui_zeit_t *ziel)
{
    static const char *const tage[] = { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" };
    static const char *const monate[] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
                                          "September", "Oktober", "November", "Dezember" };
    const time_t jetzt = time(NULL);
    struct tm z;
    localtime_r(&jetzt, &z);
    /* Ohne gestellte Uhr beginnt die Zeit 1970 */
    if (z.tm_year < 125) {
        *ziel = (ui_zeit_t){ .uhr = "–:–", .datum = "Uhrzeit nicht gestellt" };
        return;
    }
    ziel->stand = 1 + z.tm_yday * 1440 + z.tm_hour * 60 + z.tm_min;
    snprintf(ziel->uhr, sizeof ziel->uhr, "%02d:%02d", z.tm_hour, z.tm_min);
    snprintf(ziel->datum, sizeof ziel->datum, "%s, %d. %s", tage[z.tm_wday], z.tm_mday, monate[z.tm_mon]);
}
