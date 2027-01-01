/* Gerätetest und Protokoll */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_protokoll.h"
#include "sys_test.h"
#include "sys_ton.h"
#include "ui_intern.h"

static void bericht(lv_event_t *e)
{
    char p[96], z[160];
    if (sys_bericht_schreiben(p, sizeof p)) snprintf(z, sizeof z, "Gespeichert: %s", strrchr(p, '/') + 1);
    else snprintf(z, sizeof z, "Der Bericht lässt sich nicht speichern");
    ui_hinweis(z);
}

/* ---- Gerätetest ---- */

static lv_obj_t *s_zeile[SYS_TESTS], *s_punkt[SYS_TESTS], *s_alles, *s_tafel, *s_pegel;
static sys_test_t s_frage;
static int s_farbe;

static void stellen(lv_timer_t *t)
{
    static const uint32_t farbe[] = { 0x5A6A76, UI_GELB, UI_AKZENT_TOOLS, 0xFF6464, 0x5A6A76 };
    static const char *const art[] = { "noch nicht geprüft", "läuft", "in Ordnung", "Problem", "nicht möglich" };
    static sys_test_stand_t s[SYS_TESTS];
    sys_test_stand(s);
    for (int i = 0; i < SYS_TESTS; i++) {
        ui_text_setzen(s_zeile[i], s[i].text[0] ? s[i].text : art[s[i].zustand]);
        lv_obj_set_style_bg_color(s_punkt[i], lv_color_hex(farbe[s[i].zustand]), 0);
    }
    lv_obj_set_state(s_alles, LV_STATE_DISABLED, sys_test_laeuft());
    int p = 0, sek;
    if (s_pegel && sys_aufnahme_laeuft(&sek, &p)) ui_balken_stellen(s_pegel, p);
}

static void tafel_weg(lv_event_t *e)
{
    if (s_frage == SYS_TEST_MIKRO) sys_aufnahme_stopp();
    s_tafel = s_pegel = NULL;
}

static void geurteilt(lv_event_t *e)
{
    const bool gut = lv_event_get_user_data(e);
    sys_test_eintragen(s_frage, gut ? SYS_TEST_GUT : SYS_TEST_SCHLECHT, gut ? "in Ordnung" : "als Problem gemeldet");
    lv_obj_delete_async(s_tafel);
    stellen(NULL);
}

static void beurteilen(sys_test_t was, const char *titel, const char *text)
{
    s_frage = was;
    lv_obj_t *o = s_tafel = ui_flaeche(lv_layer_top(), 0, 0, 1024, 600, 0x04080C, 150, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, tafel_weg, LV_EVENT_DELETE, NULL);
    lv_obj_t *t = ui_flaeche(o, 232, 160, 560, 280, 0x18232D, LV_OPA_COVER, 32);
    ui_text(t, 264, 204, &ui_sora_600_24, UI_FARBE_TEXT, titel);
    lv_obj_t *l = ui_text(t, 264, 250, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, text);
    lv_obj_set_width(l, 496);
    if (was == SYS_TEST_MIKRO) s_pegel = ui_balken(t, 264, 312, 496, 16, UI_AKZENT_SYSTEM, 0);
    ui_knopf(t, 264, 352, 242, 62, 0, &ui_figtree_600_19, "Problem", geurteilt, NULL);
    ui_knopf(t, 518, 352, 242, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "In Ordnung", geurteilt, (void *)1);
}

static void farbe_weiter(lv_event_t *e)
{
    static const uint32_t f[] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000 };
    lv_obj_t *o = lv_event_get_current_target(e);
    if (s_farbe == 6) {
        lv_obj_delete_async(o);
        beurteilen(SYS_TEST_BILD, "Waren alle Farben sauber?", "Gleichmäßig, ohne Streifen, Flecken oder Punkte, die anders leuchten.");
        return;
    }
    lv_obj_clean(o);
    if (s_farbe < 5) lv_obj_set_style_bg_color(o, lv_color_hex(f[s_farbe]), 0);
    for (int i = 0; s_farbe == 5 && i < 32; i++) ui_flaeche(o, i * 32, 0, 32, 600, 0x010101 * (i * 255 / 31), LV_OPA_COVER, 0);
    s_farbe++;
}

static void ton_rechts(lv_timer_t *t) { sys_ton(SYS_TON_RECHTS); }

static void pruefen(lv_event_t *e)
{
    switch ((intptr_t)lv_event_get_user_data(e)) {
    case SYS_TEST_BILD: {
        s_farbe = 0;
        lv_obj_t *o = ui_flaeche(lv_layer_top(), 0, 0, 1024, 600, 0xFF0000, LV_OPA_COVER, 0);
        ui_bei_tipp(o, farbe_weiter, NULL);
        ui_text_breite(o, 212, 600, 300, &ui_sora_600_24, 0xFFFFFF, "Tippen für die nächste Farbe", LV_TEXT_ALIGN_CENTER);
        s_farbe = 1;
        break;
    }
    case SYS_TEST_FINGER: ui_touchraster(); break;
    case SYS_TEST_TON: {
        sys_ton(SYS_TON_LINKS);
        lv_timer_t *t = lv_timer_create(ton_rechts, 1200, NULL);
        lv_timer_set_repeat_count(t, 1);
        beurteilen(SYS_TEST_TON, "Erst links, dann rechts?", "Zwei Töne nacheinander, jeder nur aus einem Lautsprecher.");
        break;
    }
    case SYS_TEST_MIKRO:
        if (!sys_aufnahme_start(NULL)) {
            sys_test_eintragen(SYS_TEST_MIKRO, SYS_TEST_SCHLECHT, "startet nicht");
            break;
        }
        beurteilen(SYS_TEST_MIKRO, "Schlägt der Balken aus?", "Etwas sagen oder in die Hände klatschen.");
        break;
    default: sys_test_start(); break;
    }
    if (ui_offen() == UI_TOOLS && !s_tafel) stellen(NULL);
}

void ui_test_seite(lv_obj_t *s)
{
    static const struct { const char *name; int test; } k[] = {
        { "Bild prüfen", SYS_TEST_BILD }, { "Berührung prüfen", SYS_TEST_FINGER }, { "Lautsprecher prüfen", SYS_TEST_TON }, { "Mikrofon prüfen", SYS_TEST_MIKRO },
    };
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    s_alles = ui_knopf(l, 126, 98, 258, 66, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Alles prüfen", pruefen, NULL);
    lv_obj_t *t = ui_text(l, 134, 200, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "Die übrigen vier brauchen dich:");
    lv_obj_set_width(t, 244);
    for (int i = 0; i < 4; i++) ui_knopf(l, 126, 236 + i * 66, 258, 58, 0, &ui_figtree_600_19, k[i].name, pruefen, (void *)(intptr_t)k[i].test);
    ui_knopf(l, 126, 514, 258, 58, 0, &ui_figtree_600_19, "Bericht speichern", bericht, NULL);
    for (int i = 0; i < SYS_TESTS; i++) {
        const int m = 112 + i * 44;
        if (i) ui_flaeche(r, 444, m - 22, 534, 1, 0xFFFFFF, 20, 0);
        s_punkt[i] = ui_flaeche(r, 444, m - 7, 14, 14, 0x5A6A76, LV_OPA_COVER, 7);
        ui_text(r, 474, m, &ui_figtree_600_18, UI_FARBE_TEXT, SYS_TEST_NAMEN[i]);
        s_zeile[i] = ui_text_rechts(r, 660, 318, m, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
    }
    ui_seite_fertig(s);
    stellen(NULL);
    ui_seite_takt(s, stellen, 100);
}

/* ---- Protokoll ---- */

#define TEXT_MAX 9000
static bool s_absturz;
static lv_obj_t *s_rolle, *s_inhalt;

static void ohne_farbcodes(char *t)
{
    char *z = t;
    for (; *t; t++) {
        if (*t == '\033') {
            while (*t && *t != 'm') t++;
            if (!*t) break;
        } else if (*t != '\r') {
            *z++ = *t;
        }
    }
    *z = 0;
}

static void protokoll_fuellen(void)
{
    char *t = s_absturz ? sys_absturz_bericht() : malloc(TEXT_MAX);
    if (!s_absturz && t) sys_protokoll_lesen(t, TEXT_MAX);
    if (t) ohne_farbcodes(t);
    if (t && s_absturz && strlen(t) > TEXT_MAX) t[TEXT_MAX] = 0;
    lv_label_set_text(s_inhalt, t && *t ? t : s_absturz ? "Bisher kein Absturz." : "Noch nichts mitgeschrieben.");
    free(t);
    lv_obj_update_layout(s_rolle);
    lv_obj_scroll_to_y(s_rolle, s_absturz ? 0 : LV_MAX(0, lv_obj_get_height(s_inhalt) - 400), LV_ANIM_OFF);
}

static void welches(lv_event_t *e)
{
    s_absturz = (intptr_t)lv_event_get_param(e);
    ui_neu_zeichnen();
}
static void frisch(lv_event_t *e) { protokoll_fuellen(); }
static void absturz_weg(lv_event_t *e)
{
    sys_absturz_loeschen();
    protokoll_fuellen();
}

void ui_protokoll_seite(lv_obj_t *s)
{
    static const char *const namen[] = { "Mitschrift", "Letzter Absturz" };
    ui_reiter(s, 890, namen, 2, s_absturz, welches);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    s_rolle = ui_rollfeld(k, 128, 98, 868, 404);
    s_inhalt = ui_text(s_rolle, 132, 110, &ui_mono_16, UI_FARBE_TEXT, "");
    lv_obj_set_width(s_inhalt, 852);
    lv_label_set_long_mode(s_inhalt, LV_LABEL_LONG_MODE_WRAP);
    ui_knopf(k, 142, 512, 260, 60, 0, &ui_figtree_600_19, s_absturz ? "Absturz löschen" : "Aktualisieren", s_absturz ? absturz_weg : frisch, NULL);
    ui_knopf(k, 620, 512, 358, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Bericht speichern", bericht, NULL);
    ui_seite_fertig(s);
    protokoll_fuellen();
}
