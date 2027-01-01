/* Ruhemodus mit großer Uhr und alles rund ums Licht */
#include "board.h"
#include "sys_werte.h"
#include "ui_intern.h"

static lv_obj_t *s_datum, *s_uhr, *s_zeile;
static int s_zuletzt;
static ui_bereich_t s_vorher = UI_START;
static uint32_t s_seit;
static int s_hell, s_ruhe_nach, s_ruhe_hell, s_licht_aus, s_gestellt = -1;

/* Hinweise, die man im Vorbeigehen sehen will. Steht nichts an, bleibt die Zeile leer. */
static void zeile_stellen(void)
{
    char z[200] = "", w[40];
    ui_eintrag_t t;
    const int rest = ui_timer_rest();
    if (rest) lv_snprintf(z, sizeof z, "Timer %d:%02d", rest / 60, rest % 60);
    else if (ui_termine_naechste(&t, 1)) lv_snprintf(z, sizeof z, "%s  %s", t.unter, t.titel);
    if (ui_wecker_naechster(w, sizeof w)) {
        const int n = lv_strlen(z);
        lv_snprintf(z + n, sizeof z - n, "%sWecker %s", n ? "   •   " : "", w);
    }
    ui_text_setzen(s_zeile, z);
}

static void stellen(lv_timer_t *t)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (z.stand == s_zuletzt && !ui_timer_rest()) return;
    zeile_stellen();
    if (z.stand == s_zuletzt) return;
    s_zuletzt = z.stand;
    lv_label_set_text(s_datum, z.datum);
    lv_label_set_text(s_uhr, z.uhr);
}

static void getippt(lv_event_t *e) { ui_wecken(); }

lv_obj_t *ui_ruhemodus(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    s_datum = ui_text(s, 56, 59, &ui_figtree_600_26, UI_FARBE_TEXT, "");
    s_zeile = ui_text_breite(s, 56, 912, 98, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    s_uhr = ui_text(s, 42, 384, &ui_sora_200_272, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_uhr, -22, 0);
    ui_bei_tipp(s, getippt, NULL);
    ui_seite_fertig(s);
    s_zuletzt = -1;
    stellen(NULL);
    ui_seite_takt(s, stellen, 1000);
    return s;
}

void ui_licht_werte(void)
{
    s_hell = sys_wert("helligkeit", 60);
    s_ruhe_nach = sys_wert("ruhe_nach", 5);
    s_ruhe_hell = sys_wert("ruhe_hell", 30);
    s_licht_aus = sys_wert("licht_aus", 0);
}

int ui_helligkeit(void) { return s_hell; }

void ui_helligkeit_setzen(int prozent, bool speichern)
{
    s_hell = prozent;
    if (s_gestellt != prozent) board_backlight_set(s_gestellt = prozent);
    if (speichern) sys_wert_setzen("helligkeit", prozent);
}

void ui_schlafen(void)
{
    if (ui_offen() == UI_RUHEMODUS) return;
    if (ui_offen() != UI_SPERRE) s_vorher = ui_offen();
    s_seit = lv_tick_get();
    ui_sperren();
    ui_oeffnen(UI_RUHEMODUS);
    ui_licht_takt();
}

void ui_wecken(void)
{
    lv_display_trigger_activity(NULL);
    if (ui_offen() == UI_RUHEMODUS) ui_oeffnen(s_vorher);
    ui_licht_takt();
}

void ui_entsperrt(void) { ui_oeffnen(s_vorher); }

void ui_licht_takt(void)
{
    if (ui_offen() != UI_RUHEMODUS && s_ruhe_nach && lv_display_get_inactive_time(NULL) >= s_ruhe_nach * 60000u) {
        ui_schlafen();
        return;
    }
    int soll = s_hell;
    if (ui_offen() == UI_RUHEMODUS) {
        soll = LV_MIN(s_hell, ui_nachtruhe() ? 3 : s_ruhe_hell);
        if (s_licht_aus && lv_tick_elaps(s_seit) >= s_licht_aus * 60000u) soll = 0;
    }
    if (soll != s_gestellt) board_backlight_set(s_gestellt = soll);
}
