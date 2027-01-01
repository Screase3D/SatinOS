#include <stdio.h>
#include <string.h>
#include <time.h>

#include "ui_intern.h"

const char *const UI_TAGE[7] = { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" };
const char *const UI_TAGE_KURZ[7] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" };
const char *const UI_MONATE[12] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
                                    "September", "Oktober", "November", "Dezember" };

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

lv_obj_t *ui_text_breite(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text, lv_text_align_t lage)
{
    lv_obj_t *l = ui_text(eltern, x, mitte_y, schrift, farbe, text);
    lv_obj_set_size(l, w, schrift->line_height);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(l, lage, 0);
    return l;
}

lv_obj_t *ui_text_rechts(lv_obj_t *eltern, int x, int w, int mitte_y, const lv_font_t *schrift, uint32_t farbe,
                         const char *text)
{
    return ui_text_breite(eltern, x, w, mitte_y, schrift, farbe, text, LV_TEXT_ALIGN_RIGHT);
}

int ui_textbreite(const char *text, const lv_font_t *schrift)
{
    lv_point_t g;
    lv_text_get_size(&g, text, schrift, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return g.x;
}

void ui_text_setzen(lv_obj_t *label, const char *text)
{
    /* Gekürzte Labels geben den Text mit Punkten zurück, deshalb wird die Prüfsumme verglichen */
    uint32_t h = 2166136261u;
    for (const char *p = text; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    void *neu = (void *)(uintptr_t)(h | 1);
    if (lv_obj_get_user_data(label) == neu) return;
    lv_obj_set_user_data(label, neu);
    lv_label_set_text(label, text);
}

lv_obj_t *ui_rollfeld(lv_obj_t *eltern, int x, int y, int w, int h)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, w, h, 0, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(o, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(o, lv_color_white(), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, 90, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(o, 4, LV_PART_SCROLLBAR);
    return o;
}

void ui_bei_tipp(lv_obj_t *o, lv_event_cb_t tipp, void *daten)
{
    /* Kleine Elemente nehmen den Finger auch knapp daneben an. 56 px sind rund 11 mm. */
    const int klein = LV_MIN(lv_obj_get_style_width(o, 0), lv_obj_get_style_height(o, 0));
    if (klein > 0 && klein < 56) lv_obj_set_ext_click_area(o, (57 - klein) / 2);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE | UI_ABBRECHBAR);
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

lv_obj_t *ui_iconknopf(lv_obj_t *eltern, int mitte_x, int mitte_y, int groesse, uint32_t farbe, const lv_image_dsc_t *icon,
                       lv_event_cb_t tipp, void *daten)
{
    const int x = mitte_x - groesse / 2, y = mitte_y - groesse / 2;
    lv_obj_t *o = ui_flaeche(eltern, x, y, groesse, groesse, farbe ? farbe : 0xFFFFFF, farbe ? LV_OPA_COVER : 31, groesse / 2);
    if (farbe) lv_obj_set_style_bg_color(o, lv_color_mix(lv_color_white(), lv_color_hex(farbe), 60), LV_STATE_PRESSED);
    else lv_obj_set_style_bg_opa(o, 77, LV_STATE_PRESSED);
    lv_obj_set_style_opa(o, 110, LV_STATE_DISABLED);
    lv_obj_center(ui_icon(o, mitte_x, mitte_y, icon, farbe ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT)); /* auch nach einem Bildwechsel mittig */
    ui_bei_tipp(o, tipp, daten);
    return o;
}

void ui_iconknopf_bild(lv_obj_t *knopf, const lv_image_dsc_t *icon)
{
    lv_obj_t *i = lv_obj_get_child(knopf, 0);
    if (lv_image_get_src(i) != icon) lv_image_set_src(i, icon);
}

bool ui_schalter_an(lv_event_t *e) { return lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_CHECKED); }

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

static void weiterreichen(lv_event_t *e) { lv_obj_send_event(lv_event_get_user_data(e), LV_EVENT_CLICKED, NULL); }

void ui_zeile_reagiert(lv_obj_t *flaeche, lv_obj_t *element)
{
    lv_obj_set_style_bg_opa(flaeche, 20, LV_STATE_PRESSED);
    ui_bei_tipp(flaeche, weiterreichen, element);
}

lv_obj_t *ui_schalterzeile(lv_obj_t *eltern, int x, int w, int mitte_y, const char *name, bool an, lv_event_cb_t geaendert, void *daten)
{
    lv_obj_t *grund = ui_flaeche(eltern, x - 12, mitte_y - 30, w + 24, 60, 0xFFFFFF, LV_OPA_TRANSP, 18);
    ui_text(eltern, x, mitte_y, &ui_figtree_600_19, UI_FARBE_TEXT, name);
    lv_obj_t *o = ui_schalter(eltern, x + w - 70, mitte_y, an, geaendert, daten);
    ui_zeile_reagiert(grund, o);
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
        w += b[i] = ui_textbreite(namen[i], &ui_figtree_600_17) + 34;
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
    snprintf(ziel->datum, sizeof ziel->datum, "%s, %d. %s", UI_TAGE[z.tm_wday], z.tm_mday, UI_MONATE[z.tm_mon]);
    ziel->tm = z;
}

lv_obj_t *ui_regler(lv_obj_t *eltern, int x, int mitte_y, int w, int von, int bis, int wert, lv_event_cb_t geaendert)
{
    lv_obj_t *r = lv_slider_create(eltern);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, w, 12);
    ui_setzen(r, x, mitte_y - 6);
    lv_obj_set_ext_click_area(r, 22);
    lv_slider_set_range(r, von, bis);
    lv_slider_set_value(r, wert, LV_ANIM_OFF);
    lv_obj_set_style_radius(r, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_color(r, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(r, 70, LV_PART_MAIN);
    lv_obj_set_style_radius(r, 6, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(r, lv_color_hex(UI_AKZENT_SYSTEM), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(r, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_bg_color(r, lv_color_hex(UI_AKZENT_SYSTEM), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(r, 9, LV_PART_KNOB);
    lv_obj_add_event_cb(r, geaendert, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(r, geaendert, LV_EVENT_RELEASED, NULL);
    return r;
}

lv_obj_t *ui_balken(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, int prozent)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, w, h, 0xFFFFFF, 46, h / 2);
    ui_flaeche(o, x, y, 0, h, farbe, LV_OPA_COVER, h / 2);
    lv_obj_update_layout(o);
    ui_balken_stellen(o, prozent);
    return o;
}

void ui_balken_stellen(lv_obj_t *o, int prozent)
{
    const int w = lv_obj_get_width(o) * LV_CLAMP(0, prozent, 100) / 100;
    lv_obj_set_width(lv_obj_get_child(o, 0), w);
}

typedef struct { int wert, von, bis, schritt; bool rundum; ui_schritt_text_t text; } schritte_t;

static void schritte_zeigen(lv_obj_t *o)
{
    const schritte_t *s = lv_obj_get_user_data(o);
    char z[40];
    s->text(s->wert, z, sizeof z);
    lv_label_set_text(lv_obj_get_child(o, 2), z);
}

static void schritt_getippt(lv_event_t *e)
{
    /* Wer hält, zählt weiter, und bei großen Bereichen nach zwei Sekunden schneller */
    static int s_wie_oft;
    s_wie_oft = lv_event_get_code(e) == LV_EVENT_LONG_PRESSED_REPEAT ? s_wie_oft + 1 : 0;
    lv_obj_t *o = lv_obj_get_parent(lv_event_get_current_target(e));
    schritte_t *s = lv_obj_get_user_data(o);
    const int mal = s_wie_oft > 20 && (s->bis - s->von) / s->schritt > 40 ? 5 : 1;
    int w = s->wert + (intptr_t)lv_event_get_user_data(e) * s->schritt * mal;
    if (w > s->bis) w = s->rundum ? s->von : s->bis;
    if (w < s->von) w = s->rundum ? s->bis - (s->bis - s->von) % s->schritt : s->von;
    if (w == s->wert) return;
    s->wert = w;
    schritte_zeigen(o);
    lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)w);
}

static void schritte_weg(lv_event_t *e) { lv_free(lv_obj_get_user_data(lv_event_get_current_target(e))); }

lv_obj_t *ui_schritte(lv_obj_t *eltern, int rechts, int mitte_y, int w, int wert, int von, int bis, int schritt, bool rundum,
                      ui_schritt_text_t text, lv_event_cb_t geaendert, void *daten)
{
    const int x = rechts - w;
    schritte_t *s = lv_malloc(sizeof *s);
    *s = (schritte_t){ wert, von, bis, schritt, rundum, text };
    lv_obj_t *o = ui_flaeche(eltern, x, mitte_y - 25, w, 50, 0xFFFFFF, 31, 25);
    lv_obj_set_user_data(o, s);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *k = ui_flaeche(o, i ? rechts - 47 : x + 3, mitte_y - 22, 44, 44, 0xFFFFFF, 31, 22);
        lv_obj_set_style_bg_opa(k, 77, LV_STATE_PRESSED);
        ui_icon(k, i ? rechts - 25 : x + 25, mitte_y, i ? &ui_icon_plus : &ui_icon_minus, UI_FARBE_TEXT);
        lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE | UI_ABBRECHBAR);
        lv_obj_set_ext_click_area(k, 8);
        lv_obj_add_event_cb(k, schritt_getippt, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)(i ? 1 : -1));
        lv_obj_add_event_cb(k, schritt_getippt, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(i ? 1 : -1));
    }
    ui_text_breite(o, x + 48, w - 96, mitte_y, &ui_figtree_600_18, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_CENTER);
    schritte_zeigen(o);
    lv_obj_add_event_cb(o, schritte_weg, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(o, geaendert, LV_EVENT_VALUE_CHANGED, daten);
    return o;
}

void ui_reiter(lv_obj_t *seite, int rechts, const char *const *namen, int anzahl, int aktiv, lv_event_cb_t gewaehlt)
{
    lv_obj_t *o = ui_auswahl_rechts(seite, rechts, 42, namen, anzahl, aktiv, gewaehlt);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_GLAS_FUELLUNG), 0);
    lv_obj_set_style_bg_opa(o, UI_GLAS_DECKKRAFT, 0);
}

void ui_groesse_text(uint64_t b, char *ziel, size_t platz)
{
    static const char *const einheit[] = { "B", "KB", "MB", "GB", "TB" };
    int i = 0;
    uint64_t rest = 0;
    while (b >= 1000 && i < 4) {
        rest = b % 1000;
        b /= 1000;
        i++;
    }
    if (i && b < 100) snprintf(ziel, platz, "%d,%d %s", (int)b, (int)(rest / 100), einheit[i]);
    else snprintf(ziel, platz, "%d %s", (int)b, einheit[i]);
}

static void takt_weg(lv_event_t *e) { lv_timer_delete(lv_event_get_user_data(e)); }

void ui_seite_takt(lv_obj_t *seite, lv_timer_cb_t takt, int ms)
{
    lv_obj_add_event_cb(seite, takt_weg, LV_EVENT_DELETE, lv_timer_create(takt, ms, NULL));
}
