/* Zwei Vollbilder rund um den Touch: kalibrieren auf neun Kreuze und ein Raster, das tote Stellen zeigt */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "sys_test.h"
#include "sys_werte.h"
#include "ui_intern.h"

#define PUNKTE 9
#define ZU_WEIT 70 /* so weit daneben war das Kreuz nicht gemeint */

static lv_obj_t *s_seite, *s_kreuz, *s_text, *s_klein, *s_ja, *s_nein, *s_spur;
static int s_nr;
static lv_point_t s_ist[PUNKTE];
static board_eichung_t s_neu;
static ui_bereich_t s_zurueck;

static lv_point_t soll(int i) { return (lv_point_t){ 90 + i % 3 * 422, 80 + i / 3 * 220 }; }

static lv_obj_t *vollbild(void)
{
    s_zurueck = ui_offen();
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_remove_style_all(s);
    lv_obj_set_style_bg_color(s, lv_color_hex(UI_FARBE_GRUND), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}

static void schliessen(lv_event_t *e) { ui_oeffnen(s_zurueck); }

static void kreuz_zeigen(void)
{
    const lv_point_t p = soll(s_nr);
    lv_obj_set_pos(s_kreuz, p.x - 30, p.y - 30);
}

/* Ausgleichsgerade soll = m * ist + v durch die neun Messungen, je Achse. Ergebnis in Tausendsteln und Zehntelpixeln. */
static void gerade(const float *ist, const float *ziel, int *m, int *v)
{
    float mi = 0, mz = 0, oben = 0, unten = 0;
    for (int i = 0; i < PUNKTE; i++) mi += ist[i] / PUNKTE, mz += ziel[i] / PUNKTE;
    for (int i = 0; i < PUNKTE; i++) oben += (ist[i] - mi) * (ziel[i] - mz), unten += (ist[i] - mi) * (ist[i] - mi);
    *m = LV_CLAMP(950, lroundf(oben / unten * 1000), 1050);
    *v = lroundf((mz - mi * *m / 1000) * 10);
}

static float abstand(bool korrigiert)
{
    float summe = 0;
    const bool kopf = sys_wert("gedreht", 0);
    for (int i = 0; i < PUNKTE; i++) {
        lv_point_t z = soll(i);
        float x = s_ist[i].x, y = s_ist[i].y;
        if (kopf) z = (lv_point_t){ 1023 - z.x, 599 - z.y };
        if (korrigiert) x = (x * s_neu.mx + s_neu.vx * 100) / 1000, y = (y * s_neu.my + s_neu.vy * 100) / 1000;
        summe += hypotf(x - z.x, y - z.y) / PUNKTE;
    }
    return summe;
}

static void auswerten(void)
{
    float ix[PUNKTE], iy[PUNKTE], zx[PUNKTE], zy[PUNKTE];
    const bool kopf = sys_wert("gedreht", 0);
    for (int i = 0; i < PUNKTE; i++) {
        lv_point_t z = soll(i);
        if (kopf) z = (lv_point_t){ 1023 - z.x, 599 - z.y }; /* gerechnet wird im ungedrehten Bild */
        ix[i] = s_ist[i].x, iy[i] = s_ist[i].y, zx[i] = z.x, zy[i] = z.y;
    }
    gerade(ix, zx, &s_neu.mx, &s_neu.vx);
    gerade(iy, zy, &s_neu.my, &s_neu.vy);
    board_touch_eichen(&s_neu);
    lv_obj_add_flag(s_kreuz, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_ja, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_spur, LV_OBJ_FLAG_HIDDEN);
    ui_knopf_text(s_nein, "Verwerfen");
    lv_obj_set_x(s_nein, 262);
    char z[96];
    snprintf(z, sizeof z, "Ohne Korrektur im Mittel %d px daneben, jetzt %d px", (int)lroundf(abstand(false)), (int)lroundf(abstand(true)));
    lv_label_set_text(s_text, z);
    lv_label_set_text(s_klein, "Zum Ausprobieren irgendwo tippen oder ziehen. Der Punkt muss unter dem Finger liegen.");
}

static void getippt(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (s_nr >= PUNKTE) {
        lv_obj_set_pos(s_spur, p.x - 9, p.y - 9);
        return;
    }
    if (lv_event_get_code(e) != LV_EVENT_PRESSED) return;
    const lv_point_t z = soll(s_nr);
    if (LV_ABS(p.x - z.x) > ZU_WEIT || LV_ABS(p.y - z.y) > ZU_WEIT) {
        lv_label_set_text(s_klein, "Das war zu weit weg, bitte genau auf das Kreuz tippen.");
        return;
    }
    s_ist[s_nr++] = sys_wert("gedreht", 0) ? (lv_point_t){ 1023 - p.x, 599 - p.y } : p;
    if (s_nr == PUNKTE) {
        auswerten();
        return;
    }
    lv_label_set_text_fmt(s_klein, "Noch %d", PUNKTE - s_nr);
    kreuz_zeigen();
}

static void uebernehmen(lv_event_t *e)
{
    char z[40];
    snprintf(z, sizeof z, "%d %d %d %d", s_neu.mx, s_neu.vx, s_neu.my, s_neu.vy);
    sys_wert_text_setzen("eichung", z);
    ui_oeffnen(s_zurueck);
    ui_hinweis("Touch kalibriert");
}

static void weg(lv_event_t *e) { ui_eichung_laden(); } /* auch nach Abbruch wieder der gespeicherte Stand */

void ui_eichen(void)
{
    static const board_eichung_t roh = { 1000, 0, 1000, 0 };
    board_touch_eichen(&roh);
    s_nr = 0;
    s_seite = vollbild();
    lv_obj_add_flag(s_seite, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_seite, getippt, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_seite, getippt, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_seite, weg, LV_EVENT_DELETE, NULL);
    s_text = ui_text_breite(s_seite, 112, 800, 180, &ui_sora_600_24, UI_FARBE_TEXT, "Auf die Mitte der Kreuze tippen", LV_TEXT_ALIGN_CENTER);
    s_klein = ui_text_breite(s_seite, 112, 800, 220, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "So wie du sonst auch tippst, mit demselben Finger", LV_TEXT_ALIGN_CENTER);
    s_kreuz = ui_flaeche(s_seite, 0, 0, 60, 60, 0, LV_OPA_TRANSP, 0);
    ui_flaeche(s_kreuz, 29, 0, 2, 60, UI_AKZENT_SYSTEM, LV_OPA_COVER, 0);
    ui_flaeche(s_kreuz, 0, 29, 60, 2, UI_AKZENT_SYSTEM, LV_OPA_COVER, 0);
    s_spur = ui_flaeche(s_seite, 503, 291, 18, 18, UI_AKZENT_SYSTEM, LV_OPA_COVER, 9);
    lv_obj_add_flag(s_spur, LV_OBJ_FLAG_HIDDEN);
    s_nein = ui_knopf(s_seite, 392, 390, 240, 62, 0, &ui_figtree_600_19, "Abbrechen", schliessen, NULL);
    s_ja = ui_knopf(s_seite, 522, 390, 240, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Übernehmen", uebernehmen, NULL);
    lv_obj_add_flag(s_ja, LV_OBJ_FLAG_HIDDEN);
    kreuz_zeigen();
    ui_zeigen(s_seite);
}

/* ---- Raster ---- */

#define SPALTEN 16
#define REIHEN 10
static uint32_t s_reihe[REIHEN];
static int s_offen_felder;
static lv_point_t s_ruhe;
static uint32_t s_ruht_seit;

static void raster_malen(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.border_color = lv_color_white();
    d.border_opa = 40;
    d.border_width = 1;
    for (int i = 0; i < SPALTEN * REIHEN; i++) {
        const int x = i % SPALTEN * 64, y = i / SPALTEN * 60;
        const lv_area_t a = { x, y, x + 63, y + 59 };
        const bool an = s_reihe[i / SPALTEN] >> i % SPALTEN & 1;
        d.bg_color = lv_color_hex(UI_AKZENT_SYSTEM);
        d.bg_opa = an ? LV_OPA_COVER : LV_OPA_TRANSP;
        lv_draw_rect(l, &d, &a);
    }
}

static void raster_fertig(bool gut)
{
    char z[72];
    if (gut) snprintf(z, sizeof z, "alle %d Felder", SPALTEN * REIHEN);
    else snprintf(z, sizeof z, "%d von %d Feldern ohne Berührung", s_offen_felder, SPALTEN * REIHEN);
    sys_test_eintragen(SYS_TEST_FINGER, gut ? SYS_TEST_GUT : SYS_TEST_SCHLECHT, z);
    ui_oeffnen(s_zurueck);
    ui_hinweis(gut ? "Der Touch reagiert überall" : "Ergebnis gespeichert");
}

static void raster_finger(lv_event_t *e)
{
    lv_point_t p, v;
    lv_indev_get_point(lv_indev_active(), &p);
    lv_indev_get_vect(lv_indev_active(), &v);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) v = (lv_point_t){ 0 };
    /* Zwischen zwei Meldungen liegen bei schnellem Wischen mehrere Felder */
    for (int i = 0; i <= 8; i++) {
        const int s = (p.x - v.x * i / 8) / 64, r = (p.y - v.y * i / 8) / 60;
        if (s < 0 || s >= SPALTEN || r < 0 || r >= REIHEN || (s_reihe[r] >> s & 1)) continue;
        s_reihe[r] |= 1u << s;
        s_offen_felder--;
        const lv_area_t a = { s * 64, r * 60, s * 64 + 63, r * 60 + 59 };
        lv_obj_invalidate_area(s_seite, &a);
    }
    lv_label_set_text_fmt(s_text, "%d", s_offen_felder);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED || LV_ABS(p.x - s_ruhe.x) > 12 || LV_ABS(p.y - s_ruhe.y) > 12) {
        s_ruhe = p;
        s_ruht_seit = lv_tick_get();
    }
    if (!s_offen_felder) raster_fertig(true);
    else if (lv_tick_elaps(s_ruht_seit) > 2000) raster_fertig(false);
}

void ui_touchraster(void)
{
    memset(s_reihe, 0, sizeof s_reihe);
    s_offen_felder = SPALTEN * REIHEN;
    s_seite = vollbild();
    lv_obj_add_flag(s_seite, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_seite, raster_malen, LV_EVENT_DRAW_MAIN_END, NULL);
    lv_obj_add_event_cb(s_seite, raster_finger, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_seite, raster_finger, LV_EVENT_PRESSING, NULL);
    ui_text_breite(s_seite, 212, 600, 210, &ui_sora_600_24, UI_FARBE_TEXT, "Alle Felder mit dem Finger ausmalen", LV_TEXT_ALIGN_CENTER);
    s_text = ui_text_breite(s_seite, 412, 200, 270, &ui_sora_600_30, UI_FARBE_TEXT, "160", LV_TEXT_ALIGN_CENTER);
    ui_text_breite(s_seite, 212, 600, 330, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Zum Aufhören den Finger zwei Sekunden still halten", LV_TEXT_ALIGN_CENTER);
    ui_zeigen(s_seite);
}
