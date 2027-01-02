/* Ruhemodus mit großer Uhr und alles rund ums Licht */
#include <math.h>

#include "board.h"
#include "sys_werte.h"
#include "ui_intern.h"

enum { GROSS, KLEIN, ZEIGER, FOTOS };
const char *const UI_RUHE_STIL[UI_RUHE_STILE] = { "Große Uhr", "Kleine Uhr", "Zeiger", "Fotos" };
static lv_obj_t *s_datum, *s_uhr, *s_zeile, *s_zeiger;
static int s_zuletzt;
static ui_bereich_t s_vorher = UI_START;
static uint32_t s_seit;
static int s_hell, s_ruhe_nach, s_ruhe_hell, s_licht_aus, s_gestellt = -1;
static bool s_abend_an, s_abend; /* eingeschaltet, gerade wirksam */
static int s_abend_von, s_abend_bis, s_sperr_nach;
static bool s_zeigen;

/* Hinweise, die man im Vorbeigehen sehen will. Steht nichts an, bleibt die Zeile leer. */
static void zeile_stellen(void)
{
    char z[200] = "", w[40];
    ui_eintrag_t t;
    const int rest = ui_timer_rest();
    if (!s_zeigen && !rest) {
        ui_text_setzen(s_zeile, "");
        return;
    }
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
    if (s_uhr) lv_label_set_text(s_uhr, z.uhr);
    if (s_zeiger) lv_obj_invalidate(s_zeiger);
}

static void getippt(lv_event_t *e) { ui_wecken(); }

static void strich(lv_layer_t *l, float cx, float cy, float grad, float von, float bis, int breit, uint32_t farbe)
{
    const float a = grad * 0.01745329f, dx = sinf(a), dy = -cosf(a);
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = cx + dx * von, d.p1.y = cy + dy * von, d.p2.x = cx + dx * bis, d.p2.y = cy + dy * bis;
    d.width = breit;
    d.round_start = d.round_end = 1;
    d.color = lv_color_hex(farbe);
    lv_draw_line(l, &d);
}

/* Zifferblatt ohne Sekunden, so wird es nur einmal in der Minute gezeichnet */
static void zifferblatt(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t a;
    ui_zeit_t z;
    lv_obj_get_coords(lv_event_get_target_obj(e), &a);
    const float cx = (a.x1 + a.x2) / 2.0f, cy = (a.y1 + a.y2) / 2.0f;
    for (int i = 0; i < 60; i++) {
        const bool stunde = i % 5 == 0;
        strich(l, cx, cy, i * 6, stunde ? 206 : 222, 230, stunde ? 7 : 3, stunde ? UI_FARBE_TEXT : 0x8496A2);
    }
    ui_zeit(&z);
    if (!z.stand) return;
    strich(l, cx, cy, z.tm.tm_hour % 12 * 30 + z.tm.tm_min * 0.5f, 0, 128, 15, UI_FARBE_TEXT);
    strich(l, cx, cy, z.tm.tm_min * 6, 0, 186, 10, UI_FARBE_TEXT);
    strich(l, cx, cy, 0, 0, 0.5f, 26, UI_AKZENT_SYSTEM);
}

lv_obj_t *ui_ruhemodus(void)
{
    lv_obj_t *s = ui_seite_beginnen(), *k = s;
    int stil = sys_wert("ruhe_stil", GROSS);
    bool schwarz = sys_wert("ruhe_schwarz", 0);
    s_uhr = s_zeiger = NULL;
    if (stil == FOTOS) {
        if (ui_foto_rahmen(s, s, 0, 0, 1024, 600, 0)) {
            /* Helle Bilder schlucken die Schrift, deshalb liegt sie auf einer dunklen Fläche */
            schwarz = true;
            k = ui_flaeche(s, 32, 428, 560, 140, 0x04080C, 150, 30);
            s_uhr = ui_text(k, 58, 484, &ui_sora_200_92, UI_FARBE_TEXT, "");
            lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
            s_datum = ui_text_breite(k, 306, 270, 478, &ui_figtree_600_21, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
            s_zeile = ui_text_breite(k, 62, 510, 544, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
        } else {
            stil = GROSS; /* kein Ordner gewählt oder die Karte fehlt */
        }
    }
    if (stil == KLEIN) {
        s_uhr = ui_text_breite(s, 112, 800, 280, &ui_sora_200_92, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_CENTER);
        lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
        s_datum = ui_text_breite(s, 112, 800, 352, &ui_figtree_600_21, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_CENTER);
        s_zeile = ui_text_breite(s, 56, 912, 392, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_CENTER);
    } else if (stil == ZEIGER) {
        s_zeiger = ui_flaeche(s, 56, 60, 480, 480, 0, LV_OPA_TRANSP, 0);
        lv_obj_add_event_cb(s_zeiger, zifferblatt, LV_EVENT_DRAW_MAIN, NULL);
        s_datum = ui_text_breite(s, 592, 400, 284, &ui_figtree_600_26, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
        s_zeile = ui_text_breite(s, 592, 400, 324, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    } else if (stil != FOTOS) {
        s_datum = ui_text(s, 56, 59, &ui_figtree_600_26, UI_FARBE_TEXT, "");
        s_zeile = ui_text_breite(s, 56, 912, 98, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
        s_uhr = ui_text(s, 42, 384, &ui_sora_200_272, UI_FARBE_TEXT, "");
        lv_obj_set_style_text_letter_space(s_uhr, -22, 0);
    }
    ui_bei_tipp(s, getippt, NULL);
    if (schwarz) {
        lv_obj_set_style_bg_color(s, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    } else {
        ui_seite_fertig(s);
    }
    s_zuletzt = -1;
    stellen(NULL);
    ui_seite_takt(s, stellen, 1000);
    return s;
}

void ui_licht_werte(void)
{
    s_abend_an = sys_wert("abend", 0);
    s_abend_von = sys_wert("abend_von", 20);
    s_abend_bis = sys_wert("abend_bis", 7);
    s_abend = s_abend_an && ui_zwischen(s_abend_von, s_abend_bis);
    s_hell = s_abend ? sys_wert("abend_hell", 25) : sys_wert("helligkeit", 60);
    s_sperr_nach = sys_wert("sperr_nach", 0);
    s_zeigen = sys_wert("ruhe_zeile", 1);
    s_ruhe_nach = sys_wert("ruhe_nach", 5);
    s_ruhe_hell = sys_wert("ruhe_hell", 30);
    s_licht_aus = sys_wert("licht_aus", 0);
}

int ui_helligkeit(void) { return s_hell; }

void ui_helligkeit_setzen(int prozent, bool speichern)
{
    s_hell = prozent;
    if (s_gestellt != prozent) board_backlight_set(s_gestellt = prozent);
    if (speichern) sys_wert_setzen(s_abend ? "abend_hell" : "helligkeit", prozent);
}

void ui_schlafen(void)
{
    if (ui_offen() == UI_RUHEMODUS) return;
    if (ui_offen() != UI_SPERRE) s_vorher = ui_offen();
    s_seit = lv_tick_get();
    if (!s_sperr_nach) ui_sperren();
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
    if (s_abend_an && ui_zwischen(s_abend_von, s_abend_bis) != s_abend) ui_licht_werte();
    if (ui_offen() != UI_RUHEMODUS && s_ruhe_nach && lv_display_get_inactive_time(NULL) >= s_ruhe_nach * 60000u) {
        ui_schlafen();
        return;
    }
    int soll = s_hell;
    if (ui_offen() == UI_RUHEMODUS) {
        if (s_sperr_nach && !ui_gesperrt() && lv_tick_elaps(s_seit) >= s_sperr_nach * 60000u) ui_sperren();
        soll = LV_MIN(s_hell, ui_nachtruhe() ? 3 : s_ruhe_hell);
        if (s_licht_aus && lv_tick_elaps(s_seit) >= s_licht_aus * 60000u) soll = 0;
    }
    if (soll != s_gestellt) board_backlight_set(s_gestellt = soll);
}
