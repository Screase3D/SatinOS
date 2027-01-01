/* Ruhemodus nach design/prototype/Ruhemodus.html. Die Zeile mit dem Druckfortschritt fehlt, bis es eine Quelle gibt.
 * Die Uhr sitzt trotzdem schon da, wo sie mit der Zeile sitzt. */
#include "sys_werte.h"
#include "ui_intern.h"

static lv_obj_t *s_datum, *s_uhr;
static int s_zuletzt, s_nach;

static void stellen(lv_timer_t *t)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (z.stand == s_zuletzt) return;
    s_zuletzt = z.stand;
    lv_label_set_text(s_datum, z.datum);
    lv_label_set_text(s_uhr, z.uhr);
}

static void getippt(lv_event_t *e) { ui_oeffnen(UI_BEREICH_START); }
static void geloescht(lv_event_t *e) { lv_timer_delete(lv_event_get_user_data(e)); }

lv_obj_t *ui_ruhemodus(void)
{
    lv_obj_t *s = ui_seite_beginnen(UI_BILD_RUHEMODUS);
    s_datum = ui_text(s, 56, 59, &ui_figtree_600_26, UI_FARBE_TEXT, "");
    s_uhr = ui_text(s, 42, 384, &ui_sora_200_272, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_uhr, -22, 0);
    ui_bei_tipp(s, getippt, NULL);
    ui_seite_fertig(s);
    s_zuletzt = -1;
    stellen(NULL);
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, lv_timer_create(stellen, 1000, NULL));
    return s;
}

static void nachsehen(lv_timer_t *t)
{
    if (s_nach && lv_display_get_inactive_time(NULL) >= s_nach * 60000u) ui_oeffnen(UI_BEREICH_RUHEMODUS);
}

int ui_ruhe_nach(void) { return s_nach; }

void ui_ruhe_nach_setzen(int minuten)
{
    s_nach = minuten;
    sys_wert_setzen("ruhe_nach", minuten);
}

void ui_ruhe_start(void)
{
    s_nach = sys_wert("ruhe_nach", 5);
    lv_timer_create(nachsehen, 1000, NULL);
}
