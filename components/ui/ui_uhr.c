/* Wecker, Timer, Stoppuhr, Weltuhr. Wecker und Timer laufen weiter, wenn die Seite zu ist. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_timer.h"
#include "sys_meldung.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "sys_zeit.h"
#include "ui_intern.h"

static ui_wecker_t s_wecker[UI_WECKER_MAX];
static int s_anzahl;
static int s_minute = -1;           /* zuletzt geprüft, als ui_zeit_t.stand */
static int64_t s_timer_ende;        /* Mikrosekunden seit dem Start, 0 wenn er nicht läuft */
static int64_t s_timer_rest;        /* wenn er angehalten ist */
static int s_timer_laenge;          /* Sekunden */
static int64_t s_stopp_seit, s_stopp_bisher;
#define RUNDEN 30
static int64_t s_runden[RUNDEN];
static int s_runden_anzahl;
static time_t s_schlummer;
static int s_schlummer_ton;

/* ---- Speichern ---- */

static void pfad(char *z, size_t n) { snprintf(z, n, "%s/wecker.txt", sys_pfad_daten()); }

static void sichern(void)
{
    char p[40], t[UI_WECKER_MAX * 24];
    int n = 0;
    for (int i = 0; i < s_anzahl; i++) {
        const ui_wecker_t *w = &s_wecker[i];
        n += snprintf(t + n, sizeof t - n, "%d %d %d %d %d\n", w->stunde, w->minute, w->tage, w->ton, w->an);
    }
    pfad(p, sizeof p);
    if (!sys_datei_schreiben(p, t, n)) ui_hinweis("Wecker nicht gespeichert");
}

void ui_uhr_laden(void)
{
    char p[40];
    pfad(p, sizeof p);
    char *t = sys_datei_lesen(p, 4096, NULL);
    s_anzahl = 0;
    s_timer_laenge = sys_wert("timer", 300);
    for (char *z = t; z && *z && s_anzahl < UI_WECKER_MAX;) {
        int h, m, tage, ton, an;
        if (sscanf(z, "%d %d %d %d %d", &h, &m, &tage, &ton, &an) == 5 && h >= 0 && h < 24 && m >= 0 && m < 60) {
            s_wecker[s_anzahl++] = (ui_wecker_t){ h, m, tage & 127, ton >= 0 && ton < 3 ? ton : 0, an };
        }
        z = strchr(z, '\n');
        if (z) z++;
    }
    free(t);
}

/* ---- Klingeln ---- */

static lv_obj_t *s_klingel;
static bool s_klingel_wecker;
static uint32_t s_klingelt_seit;
static int s_klingel_ton;

bool ui_wecker_klingelt(void) { return s_klingel; }

static void klingel_zu(void)
{
    if (!s_klingel) return;
    sys_ton_stopp();
    lv_obj_delete_async(s_klingel);
    s_klingel = NULL;
}

static void aus(lv_event_t *e) { klingel_zu(); }

static void schlummern(lv_event_t *e)
{
    const int min = sys_wert("schlummern", 5);
    char z[48];
    s_schlummer = time(NULL) + min * 60;
    s_schlummer_ton = s_klingel_ton;
    klingel_zu();
    snprintf(z, sizeof z, "Weckt in %d Minuten noch einmal", min);
    ui_hinweis(z);
}

static void klingeln(const char *titel, int ton, bool wecker)
{
    klingel_zu();
    ui_wecken();
    s_klingelt_seit = lv_tick_get();
    s_klingel_ton = ton;
    s_klingel_wecker = wecker;
    lv_obj_t *o = s_klingel = ui_flaeche(lv_layer_top(), 0, 0, 1024, 600, 0x080E14, LV_OPA_COVER, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    ui_zeit_t z;
    ui_zeit(&z);
    ui_icon(o, 512, 120, wecker ? &ui_icon_wecker : &ui_icon_sanduhr, UI_AKZENT_SYSTEM);
    ui_text_breite(o, 112, 800, 170, &ui_sora_600_30, UI_FARBE_TEXT, titel, LV_TEXT_ALIGN_CENTER);
    lv_obj_t *l = ui_text_breite(o, 112, 800, 280, &ui_sora_200_104, UI_FARBE_TEXT, z.uhr, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_style_text_letter_space(l, -4, 0);
    char n[24];
    snprintf(n, sizeof n, "Noch %d Minuten", sys_wert("schlummern", 5));
    if (wecker) ui_knopf(o, 172, 420, 330, 96, 0, &ui_sora_600_24, n, schlummern, NULL);
    ui_knopf(o, wecker ? 522 : 347, 420, 330, 96, UI_AKZENT_SYSTEM, &ui_sora_600_24, "Aus", aus, NULL);
    if (wecker) sys_ton_wecker(ton, sys_wert("weck_laut", 70), sys_wert("weck_schwillt", 1));
    else sys_ton_wecker(ton, LV_MAX(40, sys_ton_laut()), false);
}

static bool faellig(const ui_wecker_t *w, const struct tm *z)
{
    return w->an && w->stunde == z->tm_hour && w->minute == z->tm_min && (!w->tage || w->tage >> (z->tm_wday + 6) % 7 & 1);
}

void ui_uhr_takt(void)
{
    if (s_klingel) {
        lv_display_trigger_activity(NULL);
        /* Nach fünf Minuten gibt er auf und hinterlässt eine Mitteilung */
        if (lv_tick_elaps(s_klingelt_seit) > 300000) {
            klingel_zu();
            sys_melden(SYS_MELDUNG_UHR, s_klingel_wecker ? "Wecker verpasst" : "Timer abgelaufen", "Hat fünf Minuten geklingelt.");
        }
    }
    if (s_timer_ende && esp_timer_get_time() >= s_timer_ende) {
        s_timer_ende = 0;
        klingeln("Timer abgelaufen", sys_wert("timer_ton", 1), false);
    }
    ui_zeit_t z;
    ui_zeit(&z);
    if (s_schlummer && z.stand && time(NULL) >= s_schlummer) {
        s_schlummer = 0;
        klingeln("Wecker", s_schlummer_ton, true);
    }
    if (!z.stand || z.stand == s_minute) return;
    /* Nach dem Einschalten oder Stellen der Uhr zählt erst die nächste volle Minute */
    const bool erste = s_minute < 0;
    s_minute = z.stand;
    if (erste) return;
    for (int i = 0; i < s_anzahl; i++) {
        if (!faellig(&s_wecker[i], &z.tm)) continue;
        if (!s_wecker[i].tage) {
            s_wecker[i].an = false;
            sichern();
        }
        klingeln("Wecker", s_wecker[i].ton, true);
        break;
    }
}

int ui_timer_rest(void)
{
    if (!s_timer_ende) return 0;
    const int64_t r = s_timer_ende - esp_timer_get_time();
    return r > 0 ? (int)((r + 999999) / 1000000) : 0;
}

/* Minuten bis zum nächsten Klingeln, -1 wenn er nicht mehr klingelt */
static int minuten_bis(const ui_wecker_t *w, const struct tm *z)
{
    if (!w->an) return -1;
    for (int t = 0; t < 8; t++) {
        const int m = t * 1440 + w->stunde * 60 + w->minute - z->tm_hour * 60 - z->tm_min;
        if (m > 0 && (!w->tage || w->tage >> (z->tm_wday + 6 + t) % 7 & 1)) return m;
    }
    return -1;
}

static int s_wann; /* Minuten bis zum zuletzt gesuchten nächsten Wecker */
int ui_wecker_minuten(void)
{
    char z[24];
    return ui_wecker_naechster(z, sizeof z) ? s_wann : -1;
}

bool ui_wecker_naechster(char *ziel, size_t platz)
{
    ui_zeit_t z;
    ui_zeit(&z);
    int bester = -1, wann = 0;
    for (int i = 0; z.stand && i < s_anzahl; i++) {
        const int m = minuten_bis(&s_wecker[i], &z.tm);
        if (m > 0 && (bester < 0 || m < wann)) bester = i, wann = m;
    }
    if (bester < 0) return false;
    s_wann = wann;
    const int tage = (z.tm.tm_hour * 60 + z.tm.tm_min + wann) / 1440;
    snprintf(ziel, platz, "%s%s%02d:%02d", tage ? UI_TAGE_KURZ[(z.tm.tm_wday + tage) % 7] : "", tage ? " " : "",
             s_wecker[bester].stunde, s_wecker[bester].minute);
    return true;
}

/* ---- Seite ---- */

static int s_reiter, s_index = -2;  /* -2 Liste, -1 neuer Wecker, sonst der, der gerade geändert wird */
static ui_wecker_t s_entwurf;
static lv_obj_t *s_karte, *s_gross, *s_klein, *s_balken;

static void neu(void) { ui_zeigen(ui_uhr()); }

static void zwei(int w, char *z, size_t n) { snprintf(z, n, "%02d", w); }

/* -- Wecker -- */

static void tage_text(const ui_wecker_t *w, char *z, size_t n)
{
    static const char *const kurz[] = { "Mo", "Di", "Mi", "Do", "Fr", "Sa", "So" };
    if (!w->tage) snprintf(z, n, "einmal");
    else if (w->tage == 127) snprintf(z, n, "täglich");
    else if (w->tage == 31) snprintf(z, n, "Montag bis Freitag");
    else if (w->tage == 96) snprintf(z, n, "am Wochenende");
    else {
        int k = 0;
        for (int i = 0; i < 7; i++) if (w->tage >> i & 1) k += snprintf(z + k, n - k, "%s%s", k ? ", " : "", kurz[i]);
    }
}

static void geschaltet(lv_event_t *e)
{
    s_wecker[(intptr_t)lv_event_get_user_data(e)].an = ui_schalter_an(e);
    sichern();
}

static void bearbeiten(lv_event_t *e)
{
    s_index = (intptr_t)lv_event_get_user_data(e);
    if (s_index >= 0) s_entwurf = s_wecker[s_index];
    else s_entwurf = (ui_wecker_t){ .stunde = 7, .tage = 31, .an = true };
    neu();
}

static void fertig(lv_event_t *e)
{
    const int was = (intptr_t)lv_event_get_user_data(e); /* 0 zurück, 1 speichern, 2 löschen */
    if (was == 1) {
        s_entwurf.an = true;
        s_wecker[s_index < 0 ? s_anzahl++ : s_index] = s_entwurf;
    } else if (was == 2) {
        s_anzahl--;
        memmove(&s_wecker[s_index], &s_wecker[s_index + 1], (s_anzahl - s_index) * sizeof *s_wecker);
    }
    if (was) sichern();
    if (was == 1) {
        ui_zeit_t z;
        ui_zeit(&z);
        const int m = z.stand ? minuten_bis(&s_entwurf, &z.tm) : -1;
        char t[60];
        if (m > 0) {
            if (m >= 1440) snprintf(t, sizeof t, "Klingelt in %d Tagen und %d Std", m / 1440, m / 60 % 24);
            else snprintf(t, sizeof t, "Klingelt in %d Std %d Min", m / 60, m % 60);
            ui_hinweis(t);
        } else if (!z.stand) {
            ui_hinweis("Gespeichert. Klingelt erst, wenn die Uhr gestellt ist");
        }
    }
    sys_ton_stopp();
    s_index = -2;
    neu();
}

static void stunde_neu(lv_event_t *e) { s_entwurf.stunde = (intptr_t)lv_event_get_param(e); }
static void minute_neu(lv_event_t *e) { s_entwurf.minute = (intptr_t)lv_event_get_param(e); }

static void tag_faerben(lv_obj_t *k, bool an)
{
    lv_obj_set_style_bg_color(k, lv_color_hex(an ? UI_AKZENT_SYSTEM : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(k, an ? LV_OPA_COVER : 26, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(k, 0), lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT), 0);
}

static void tag_getippt(lv_event_t *e)
{
    const int t = (intptr_t)lv_event_get_user_data(e);
    s_entwurf.tage ^= 1 << t;
    tag_faerben(lv_event_get_current_target(e), s_entwurf.tage >> t & 1);
}

static void ton_gewaehlt(lv_event_t *e)
{
    s_entwurf.ton = (intptr_t)lv_event_get_param(e);
    sys_ton(SYS_TON_WECKER_1 + s_entwurf.ton); /* Hörprobe, endet mit der Seite */
}

static void hoerprobe_aus(lv_event_t *e) { if (!s_klingel) sys_ton_stopp(); }

static void wecker_bearbeiten(lv_obj_t *s, lv_obj_t *k)
{
    static const char *const kurz[] = { "Mo", "Di", "Mi", "Do", "Fr", "Sa", "So" };
    static const char *const toene[] = { "Melodie", "Sanft", "Piepser" };
    ui_text(k, 142, 140, &ui_figtree_600_19, UI_FARBE_TEXT, "Uhrzeit");
    ui_schritte(k, 668, 140, 180, s_entwurf.stunde, 0, 23, 1, true, zwei, stunde_neu, NULL);
    ui_text(k, 676, 140, &ui_figtree_600_22, UI_FARBE_TEXT, ":");
    ui_schritte(k, 874, 140, 180, s_entwurf.minute, 0, 59, 1, true, zwei, minute_neu, NULL);
    ui_text(k, 142, 230, &ui_figtree_600_19, UI_FARBE_TEXT, "Tage");
    for (int i = 0; i < 7; i++) {
        lv_obj_t *t = ui_knopf(k, 488 + i * 70, 203, 62, 54, 0, &ui_figtree_600_18, kurz[i], tag_getippt, (void *)(intptr_t)i);
        tag_faerben(t, s_entwurf.tage >> i & 1);
    }
    ui_text(k, 488, 278, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "Ohne Tage klingelt er einmal.");
    ui_text(k, 142, 340, &ui_figtree_600_19, UI_FARBE_TEXT, "Ton");
    ui_auswahl(k, 488, 314, 482, toene, 3, s_entwurf.ton, ton_gewaehlt);
    ui_knopf(k, 142, 498, 200, 62, 0, &ui_figtree_600_19, "Zurück", fertig, NULL);
    if (s_index >= 0) ui_knopf(k, 354, 498, 200, 62, 0, &ui_figtree_600_19, "Löschen", fertig, (void *)2);
    ui_knopf(k, 620, 498, 358, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Speichern", fertig, (void *)1);
    lv_obj_add_event_cb(s, hoerprobe_aus, LV_EVENT_DELETE, NULL);
}

static void wecker_liste(lv_obj_t *k)
{
    lv_obj_t *f = ui_rollfeld(k, 132, 98, 856, 392);
    for (int i = 0; i < s_anzahl; i++) {
        const int y = 98 + i * 80, m = y + 40;
        char z[60], t[60];
        lv_obj_t *r = ui_flaeche(f, 132, y, 856, 76, 0xFFFFFF, LV_OPA_TRANSP, 20);
        lv_obj_set_style_bg_opa(r, 26, LV_STATE_PRESSED);
        if (i) ui_flaeche(f, 142, y - 2, 836, 1, 0xFFFFFF, 26, 0);
        snprintf(z, sizeof z, "%02d:%02d", s_wecker[i].stunde, s_wecker[i].minute);
        ui_text(r, 146, m, &ui_sora_600_30, UI_FARBE_TEXT, z);
        tage_text(&s_wecker[i], t, sizeof t);
        ui_text(r, 280, m, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, t);
        ui_bei_tipp(r, bearbeiten, (void *)(intptr_t)i);
        ui_schalter(r, 900, m, s_wecker[i].an, geschaltet, (void *)(intptr_t)i);
    }
    if (!s_anzahl) ui_text(f, 146, 138, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Noch kein Wecker gestellt");
    lv_obj_t *b = ui_knopf(k, 620, 502, 358, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neuer Wecker", bearbeiten, (void *)(intptr_t)-1);
    lv_obj_set_state(b, LV_STATE_DISABLED, s_anzahl == UI_WECKER_MAX);
}

/* -- Timer -- */

static void zeit_text(int s, char *z, size_t n)
{
    if (s >= 3600) snprintf(z, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(z, n, "%02d:%02d", s / 60, s % 60);
}

static void timer_zeigen(lv_timer_t *t)
{
    if (!s_gross) return;
    if (!s_timer_ende && !s_timer_rest) { /* gerade abgelaufen */
        neu();
        return;
    }
    const int rest = s_timer_ende ? ui_timer_rest() : (int)((s_timer_rest + 999999) / 1000000);
    char z[16];
    zeit_text(rest, z, sizeof z);
    ui_text_setzen(s_gross, z);
    ui_balken_stellen(s_balken, rest * 100 / LV_MAX(1, s_timer_laenge));
}

static void timer_los(lv_event_t *e)
{
    const int fest = (intptr_t)lv_event_get_user_data(e);
    if (fest) s_timer_laenge = fest;
    if (!s_timer_laenge) return;
    sys_wert_setzen("timer", s_timer_laenge);
    s_timer_ende = esp_timer_get_time() + s_timer_laenge * 1000000LL;
    s_timer_rest = 0;
    neu();
}

static void timer_halten(lv_event_t *e)
{
    if (s_timer_ende) {
        s_timer_rest = LV_MAX(1, s_timer_ende - esp_timer_get_time());
        s_timer_ende = 0;
    } else {
        s_timer_ende = esp_timer_get_time() + s_timer_rest;
        s_timer_rest = 0;
    }
    neu();
}

static void timer_weg(lv_event_t *e)
{
    s_timer_ende = s_timer_rest = 0;
    neu();
}

static void teil_neu(lv_event_t *e)
{
    const int mal = (intptr_t)lv_event_get_user_data(e), w = (intptr_t)lv_event_get_param(e);
    s_timer_laenge += (w - s_timer_laenge / mal % (mal == 3600 ? 24 : 60)) * mal;
}

static void timer_seite(lv_obj_t *s, lv_obj_t *k)
{
    if (s_timer_ende || s_timer_rest) {
        s_gross = ui_text_breite(k, 132, 856, 230, &ui_sora_200_104, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_CENTER);
        s_balken = ui_balken(k, 260, 340, 600, 12, UI_AKZENT_SYSTEM, 0);
        ui_knopf(k, 260, 430, 290, 74, 0, &ui_figtree_700_20, "Abbrechen", timer_weg, NULL);
        ui_knopf(k, 570, 430, 290, 74, UI_AKZENT_SYSTEM, &ui_figtree_700_20, s_timer_ende ? "Anhalten" : "Weiter", timer_halten, NULL);
        timer_zeigen(NULL);
        ui_seite_takt(s, timer_zeigen, 250);
        return;
    }
    static const struct { const char *name; int mal, bis; } teile[] = { { "Stunden", 3600, 23 }, { "Minuten", 60, 59 }, { "Sekunden", 1, 59 } };
    for (int i = 0; i < 3; i++) {
        const int x = 142 + i * 286;
        ui_text_breite(k, x, 264, 126, &ui_figtree_600_18, UI_FARBE_TEXT_LEISE, teile[i].name, LV_TEXT_ALIGN_CENTER);
        ui_schritte(k, x + 264, 170, 264, s_timer_laenge / teile[i].mal % (teile[i].bis + 1), 0, teile[i].bis, 1, true, zwei, teil_neu,
                    (void *)(intptr_t)teile[i].mal);
    }
    ui_knopf(k, 142, 226, 836, 68, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Starten", timer_los, NULL);
    ui_text(k, 142, 350, &ui_figtree_600_18, UI_FARBE_TEXT_LEISE, "Schnell starten");
    static const int fest[] = { 1, 3, 5, 8, 10, 15, 20, 30, 45, 60 };
    for (int i = 0; i < 10; i++) {
        char z[16];
        snprintf(z, sizeof z, "%d Min", fest[i]);
        ui_knopf(k, 142 + i % 5 * 169, 380 + i / 5 * 86, 160, 74, 0, &ui_figtree_600_19, z, timer_los, (void *)(intptr_t)(fest[i] * 60));
    }
}

/* -- Stoppuhr -- */

static int64_t gestoppt(void) { return s_stopp_bisher + (s_stopp_seit ? esp_timer_get_time() - s_stopp_seit : 0); }

static void hundertstel(int64_t us, char *z, size_t n)
{
    const int h = us / 10000;
    snprintf(z, n, "%02d:%02d,%02d", h / 6000, h / 100 % 60, h % 100);
}

static void stopp_zeigen(lv_timer_t *t)
{
    char z[24];
    hundertstel(gestoppt(), z, sizeof z);
    ui_text_setzen(s_gross, z);
}

static void stopp_los(lv_event_t *e)
{
    if (s_stopp_seit) {
        s_stopp_bisher = gestoppt();
        s_stopp_seit = 0;
    } else {
        s_stopp_seit = esp_timer_get_time();
    }
    neu();
}

static void stopp_runde(lv_event_t *e)
{
    if (!s_stopp_seit) {
        s_stopp_bisher = 0;
        s_runden_anzahl = 0;
        neu();
        return;
    }
    if (s_runden_anzahl == RUNDEN) memmove(s_runden, s_runden + 1, --s_runden_anzahl * sizeof *s_runden);
    s_runden[s_runden_anzahl++] = gestoppt();
    ui_liste_anzahl(s_klein, s_runden_anzahl);
}

static void runde_fuellen(int nr, ui_eintrag_t *z)
{
    const int i = s_runden_anzahl - 1 - nr;
    snprintf(z->titel, sizeof z->titel, "Runde %d", i + 1);
    hundertstel(s_runden[i] - (i ? s_runden[i - 1] : 0), z->rechts, sizeof z->rechts);
}

static void stopp_seite(lv_obj_t *s, lv_obj_t *k)
{
    s_gross = ui_text(k, 142, 240, &ui_sora_200_96, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_gross, -3, 0);
    stopp_zeigen(NULL);
    ui_knopf(k, 142, 420, 220, 74, 0, &ui_figtree_700_20, s_stopp_seit ? "Runde" : "Zurücksetzen", stopp_runde, NULL);
    ui_knopf(k, 374, 420, 220, 74, UI_AKZENT_SYSTEM, &ui_figtree_700_20, s_stopp_seit ? "Anhalten" : "Starten", stopp_los, NULL);
    ui_flaeche(k, 640, 104, 1, 460, 0xFFFFFF, 26, 0);
    s_klein = ui_liste(k, 660, 104, 328, 460, 52, runde_fuellen, NULL);
    ui_liste_anzahl(s_klein, s_runden_anzahl);
    if (s_stopp_seit) ui_seite_takt(s, stopp_zeigen, 70);
}

/* -- Weltuhr -- */

static void welt_fuellen(int nr, ui_eintrag_t *z)
{
    struct tm dort;
    ui_zeit_t hier;
    ui_zeit(&hier);
    snprintf(z->titel, sizeof z->titel, "%s", SYS_ZONEN_NAMEN[nr]);
    z->icon = &ui_icon_welt;
    z->farbe = nr == sys_zone() ? UI_AKZENT_SYSTEM : 0;
    if (!hier.stand) return;
    sys_zeit_in(nr, &dort);
    snprintf(z->rechts, sizeof z->rechts, "%s %02d:%02d", UI_TAGE_KURZ[dort.tm_wday], dort.tm_hour, dort.tm_min);
}

static void welt_takt(lv_timer_t *t)
{
    static int zuletzt;
    ui_zeit_t z;
    ui_zeit(&z);
    if (z.stand != zuletzt) ui_liste_anzahl(s_klein, SYS_ZONEN);
    zuletzt = z.stand;
}

/* -- Aufbau -- */

static void reiter(lv_event_t *e)
{
    s_reiter = (intptr_t)lv_event_get_param(e);
    s_index = -2;
    neu();
}

static void geloescht(lv_event_t *e) { if (lv_event_get_user_data(e) == s_karte) s_gross = s_klein = s_balken = NULL; }

lv_obj_t *ui_uhr(void)
{
    static const char *const namen[] = { "Wecker", "Timer", "Stoppuhr", "Weltuhr" };
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_UHR);
    ui_reiter(s, ui_kopf(s, "Uhr"), namen, 4, s_reiter, reiter);
    lv_obj_t *k = s_karte = ui_glas(s, UI_KARTE_GANZ);
    s_gross = s_klein = s_balken = NULL;
    if (s_reiter == 0 && s_index >= -1) {
        wecker_bearbeiten(s, k);
    } else if (s_reiter == 0) {
        wecker_liste(k);
    } else if (s_reiter == 1) {
        timer_seite(s, k);
    } else if (s_reiter == 2) {
        stopp_seite(s, k);
    } else {
        s_klein = ui_liste(k, 128, 96, 864, 476, 56, welt_fuellen, NULL);
        ui_liste_anzahl(s_klein, SYS_ZONEN);
        ui_seite_takt(s, welt_takt, 1000);
    }
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, k);
    return s;
}
