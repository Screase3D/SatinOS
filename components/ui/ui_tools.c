/* Werkzeuge: Auslastung, Funkanalyse, Netzwerk, I2C */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "sys_info.h"
#include "sys_netz.h"
#include "sys_speicher.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "ui_intern.h"

static void neu(void) { ui_neu_zeichnen(); }

/* ---- System ---- */

static lv_obj_t *s_kurve, *s_w[6], *s_balken[2];
static lv_chart_series_t *s_reihe[2];

static void system_stellen(lv_timer_t *t)
{
    sys_info_t i;
    char z[48], a[16], b[16];
    sys_info(&i);
    if (t) for (int k = 0; k < 2; k++) lv_chart_set_next_value(s_kurve, s_reihe[k], i.last[k]);
    snprintf(z, sizeof z, "%d %%  /  %d %%", i.last[0], i.last[1]);
    ui_text_setzen(s_w[0], t ? z : "–"); /* der erste Wert umfasst die Zeit seit der letzten Seite */
    const uint32_t frei[] = { i.intern_frei, i.psram_frei }, gesamt[] = { i.intern_gesamt, i.psram_gesamt };
    for (int k = 0; k < 2; k++) {
        ui_groesse_text(frei[k], a, sizeof a);
        ui_groesse_text(gesamt[k], b, sizeof b);
        snprintf(z, sizeof z, "%s von %s frei", a, b);
        ui_text_setzen(s_w[1 + k], z);
        ui_balken_stellen(s_balken[k], gesamt[k] ? 100 - (int)((uint64_t)frei[k] * 100 / gesamt[k]) : 0);
    }
    if (isnan(i.grad)) strcpy(z, "–");
    else snprintf(z, sizeof z, "%d °C", (int)lroundf(i.grad));
    ui_text_setzen(s_w[3], z);
    const uint32_t m = i.laufzeit_s / 60;
    if (m >= 1440) snprintf(z, sizeof z, "%d %s %d Std", (int)(m / 1440), m < 2880 ? "Tag" : "Tage", (int)(m / 60 % 24));
    else snprintf(z, sizeof z, "%d Std %d Min", (int)(m / 60), (int)(m % 60));
    ui_text_setzen(s_w[4], z);
    snprintf(z, sizeof z, "%d MHz", i.takt_mhz);
    ui_text_setzen(s_w[5], z);
}

static void system_seite(lv_obj_t *s)
{
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    ui_text(k, 142, 118, &ui_figtree_600_19, UI_FARBE_TEXT, "Auslastung der beiden Kerne");
    s_w[0] = ui_text_rechts(k, 678, 300, 118, &ui_sora_400_20, UI_FARBE_TEXT, "–");
    lv_obj_t *c = s_kurve = lv_chart_create(k);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 836, 170);
    ui_setzen(c, 142, 146);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c, 60);
    lv_chart_set_axis_range(c, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(c, 5, 0);
    lv_obj_set_style_line_width(c, 1, LV_PART_MAIN);
    lv_obj_set_style_line_color(c, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_line_opa(c, 30, LV_PART_MAIN);
    lv_obj_set_style_line_width(c, 3, LV_PART_ITEMS);
    s_reihe[0] = lv_chart_add_series(c, lv_color_hex(UI_AKZENT_SYSTEM), LV_CHART_AXIS_PRIMARY_Y);
    s_reihe[1] = lv_chart_add_series(c, lv_color_hex(UI_AKZENT_BILDSCHIRM), LV_CHART_AXIS_PRIMARY_Y);
    static const char *const namen[] = { "Schneller Speicher", "PSRAM", "Chiptemperatur", "Läuft seit", "Takt", "Letzter Start" };
    for (int i = 0; i < 6; i++) {
        const int x = 142 + i % 2 * 434, y = 366 + i / 2 * 72, w = 402;
        ui_text(k, x, y, &ui_figtree_600_18, UI_FARBE_TEXT, namen[i]);
        lv_obj_t *l = ui_text_rechts(k, x + 160, w - 160, y, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "–");
        if (i < 5) s_w[i + 1] = l;
        if (i < 2) s_balken[i] = ui_balken(k, x, y + 22, w, 8, UI_AKZENT_TOOLS, 0);
        if (i == 5) {
            sys_info_t info;
            sys_info(&info);
            lv_label_set_text(l, info.neustart);
        }
    }
    ui_seite_fertig(s);
    system_stellen(NULL);
    ui_seite_takt(s, system_stellen, 1000);
}

/* ---- Funk ---- */

static sys_wlan_punkt_t s_punkte[40];
static int s_punkt_anzahl;
static uint32_t s_suche_nr;
static lv_obj_t *s_funk, *s_liste, *s_rat, *s_suchknopf;

static void punkt_fuellen(int nr, ui_eintrag_t *z)
{
    const sys_wlan_punkt_t *p = &s_punkte[nr];
    strlcpy(z->titel, p->name[0] ? p->name : "verstecktes Netz", sizeof z->titel);
    snprintf(z->unter, sizeof z->unter, "Kanal %d%s, %s", p->kanal, p->breit ? ", 40 MHz" : "", p->schutz);
    snprintf(z->rechts, sizeof z->rechts, "%d dBm", p->rssi);
}

static void funk_zeichnen(void)
{
    s_punkt_anzahl = sys_wlan_punkte(s_punkte, 40);
    ui_liste_anzahl(s_liste, s_punkt_anzahl);
    lv_obj_clean(s_funk);
    int stark[14], zahl[14] = { 0 }, last[14] = { 0 };
    for (int c = 0; c < 14; c++) stark[c] = -100;
    for (int i = 0; i < s_punkt_anzahl; i++) {
        const sys_wlan_punkt_t *p = &s_punkte[i];
        if (p->kanal < 1 || p->kanal > 13) continue;
        zahl[p->kanal]++;
        stark[p->kanal] = LV_MAX(stark[p->kanal], p->rssi);
        /* Ein Netz stört auch die vier Kanäle links und rechts, je weiter weg, desto weniger */
        for (int c = 1; c <= 13; c++) {
            const int d = LV_ABS(c - p->kanal);
            if (d < 5) last[c] += LV_MAX(0, p->rssi + 95) * (5 - d);
        }
    }
    for (int c = 1; c <= 13; c++) {
        const int x = 134 + (c - 1) * 38, h = LV_CLAMP(4, (stark[c] + 95) * 260 / 65, 260);
        char z[16];
        ui_flaeche(s_funk, x, 420 - h, 30, h, zahl[c] ? UI_AKZENT_TOOLS : 0xFFFFFF, zahl[c] ? 210 : 30, 6);
        snprintf(z, sizeof z, "%d", c);
        ui_text_breite(s_funk, x, 30, 438, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z, LV_TEXT_ALIGN_CENTER);
        if (!zahl[c]) continue;
        snprintf(z, sizeof z, "%d", zahl[c]);
        ui_text_breite(s_funk, x, 30, 420 - h - 14, &ui_figtree_600_17, UI_FARBE_TEXT, z, LV_TEXT_ALIGN_CENTER);
    }
    int bester = 1;
    if (last[6] < last[bester]) bester = 6;
    if (last[11] < last[bester]) bester = 11;
    if (s_punkt_anzahl) lv_label_set_text_fmt(s_rat, "Von 1, 6 und 11 ist Kanal %d am wenigsten belegt.", bester);
    else lv_label_set_text(s_rat, "Noch keine Messung");
}

static void funk_takt(lv_timer_t *t)
{
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    lv_obj_set_state(s_suchknopf, LV_STATE_DISABLED, w.sucht);
    ui_knopf_text(s_suchknopf, w.sucht ? "Misst" : "Neu messen");
    if (w.suche_nr == s_suche_nr) return;
    s_suche_nr = w.suche_nr;
    funk_zeichnen();
}

static void suchen(lv_event_t *e)
{
    sys_wlan_suchen();
    funk_takt(NULL);
}

static void funk_seite(lv_obj_t *s)
{
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    ui_text(k, 134, 118, &ui_figtree_600_19, UI_FARBE_TEXT, "2,4-GHz-Band");
    s_funk = ui_flaeche(k, 126, 134, 510, 320, 0, LV_OPA_TRANSP, 0);
    s_rat = ui_text(k, 134, 480, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");
    s_suchknopf = ui_knopf(k, 134, 508, 240, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neu messen", suchen, NULL);
    ui_flaeche(k, 650, 104, 1, 460, 0xFFFFFF, 26, 0);
    s_liste = ui_liste(k, 660, 96, 336, 476, 62, punkt_fuellen, NULL);
    ui_seite_fertig(s);
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    s_suche_nr = w.suche_nr;
    funk_zeichnen();
    sys_wlan_suchen();
    ui_seite_takt(s, funk_takt, 400);
}

/* ---- Netzwerk ---- */

static char s_ziel[64];
static sys_scan_t s_scan;
static int s_geraet = -1;
static lv_obj_t *s_ping_werte, *s_ping_bild, *s_ping_knopf, *s_scan_knopf, *s_porte;
static sys_ping_t s_ping;

static void ping_zeichnen(void)
{
    int da = 0, summe = 0, kurz = 0, lang = 0;
    lv_obj_clean(s_ping_bild);
    for (int i = 0; i < s_ping.anzahl; i++) if (s_ping.ms[i] >= 0) {
        kurz = da ? LV_MIN(kurz, s_ping.ms[i]) : s_ping.ms[i];
        lang = LV_MAX(lang, s_ping.ms[i]);
        summe += s_ping.ms[i];
        da++;
    }
    for (int i = 0; i < s_ping.anzahl; i++) {
        const int ms = s_ping.ms[i], h = ms < 0 ? 100 : LV_CLAMP(4, ms * 100 / LV_MAX(20, lang), 100);
        ui_flaeche(s_ping_bild, 134 + i * 8, 400 - h, 6, h, ms < 0 ? UI_AKZENT_GAMING : UI_AKZENT_TOOLS, ms < 0 ? 90 : 220, 2);
    }
    if (s_ping.fehler[0]) lv_label_set_text(s_ping_werte, s_ping.fehler);
    else if (da) lv_label_set_text_fmt(s_ping_werte, "im Mittel %d ms, %d bis %d ms\n%d von %d kamen an\n%s", summe / da, kurz, lang, da, s_ping.anzahl, s_ping.ip);
    else lv_label_set_text(s_ping_werte, s_ping.anzahl ? "Keine Antwort" : s_ping.laeuft ? "Wartet auf Antwort" : "");
}

static void geraet_fuellen(int nr, ui_eintrag_t *z)
{
    const sys_geraet_t *g = &s_scan.geraete[nr];
    snprintf(z->titel, sizeof z->titel, "%d.%d.%d.%d", g->ip[0], g->ip[1], g->ip[2], g->ip[3]);
    snprintf(z->rechts, sizeof z->rechts, "%02X:%02X:%02X:%02X:%02X:%02X", g->mac[0], g->mac[1], g->mac[2], g->mac[3], g->mac[4], g->mac[5]);
    z->icon = &ui_icon_net;
    z->farbe = UI_AKZENT_TOOLS;
}

static void porte_zeigen(void)
{
    uint32_t offen;
    const bool laeuft = sys_porte_stand(&offen);
    char z[220] = "";
    int n = 0;
    for (int i = 0; i < SYS_PORTE; i++) {
        if (offen >> i & 1) n += snprintf(z + n, sizeof z - n, "%s%d %s", n ? ", " : "", SYS_PORT_LISTE[i].port, SYS_PORT_LISTE[i].name);
    }
    ui_text_setzen(s_porte, n ? z : laeuft ? "Wird geprüft" : "Keiner der 16 üblichen Dienste antwortet");
}

static void netz_takt(lv_timer_t *t)
{
    sys_ping_t p;
    sys_ping_stand(&p);
    if (memcmp(&p, &s_ping, sizeof p)) {
        s_ping = p;
        ping_zeichnen();
        ui_knopf_text(s_ping_knopf, p.laeuft ? "Anhalten" : "Starten");
    }
    if (s_porte) porte_zeigen();
    static sys_scan_t n;
    sys_scan_stand(&n);
    if (s_scan_knopf && (n.laeuft != s_scan.laeuft || n.prozent != s_scan.prozent || n.anzahl != s_scan.anzahl)) {
        const bool mehr = n.anzahl != s_scan.anzahl;
        s_scan = n;
        char z[24];
        snprintf(z, sizeof z, n.laeuft ? "%d %%" : "Suchen", n.prozent);
        ui_knopf_text(s_scan_knopf, z);
        if (mehr) ui_liste_anzahl(s_liste, n.anzahl);
    }
}

static bool verbunden(void)
{
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    if (w.zustand != SYS_WLAN_VERBUNDEN) ui_hinweis("Dafür braucht es WLAN");
    return w.zustand == SYS_WLAN_VERBUNDEN;
}

static void ping_getippt(lv_event_t *e)
{
    if (s_ping.laeuft) sys_ping_stopp();
    else if (verbunden()) sys_ping_start(s_ziel, 30);
}

static void ziel_da(const char *text)
{
    if (text) {
        strlcpy(s_ziel, text, sizeof s_ziel);
        sys_wert_text_setzen("ping", s_ziel);
    }
    ui_oeffnen(UI_TOOLS);
}
static void ziel_fragen(lv_event_t *e)
{
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Ziel", .hinweis = "Name oder IP-Adresse", .vorgabe = s_ziel, .knopf = "Übernehmen", .mindestens = 1,
                                          .hoechstens = 60, .leiste = UI_TOOLS, .fertig = ziel_da }));
}

static void scan_getippt(lv_event_t *e) { if (verbunden()) sys_scan_start(); }

static void geraet_getippt(int nr, ui_teil_t teil)
{
    s_geraet = nr;
    sys_porte_start(s_scan.geraete[nr].ip);
    neu();
}

static void geraet_tun(lv_event_t *e)
{
    const sys_geraet_t *g = &s_scan.geraete[s_geraet];
    switch ((intptr_t)lv_event_get_user_data(e)) {
    case 0: s_geraet = -1; neu(); return;
    case 1:
        snprintf(s_ziel, sizeof s_ziel, "%d.%d.%d.%d", g->ip[0], g->ip[1], g->ip[2], g->ip[3]);
        sys_ping_start(s_ziel, 30);
        neu();
        return;
    case 2: ui_hinweis(sys_wecken(g->mac) ? "Wecksignal gesendet" : "Senden hat nicht geklappt"); return;
    case 3: sys_porte_start(g->ip); return;
    }
}

static void netz_seite(lv_obj_t *s)
{
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    if (!s_ziel[0]) sys_wert_text("ping", s_ziel, sizeof s_ziel);
    if (!s_ziel[0]) strcpy(s_ziel, "github.com");
    ui_text(l, 134, 116, &ui_sora_600_24, UI_FARBE_TEXT, "Ping");
    lv_obj_t *z = ui_flaeche(l, 126, 142, 258, 54, 0xFFFFFF, 22, 18);
    lv_obj_set_style_bg_opa(z, 64, LV_STATE_PRESSED);
    ui_text_breite(z, 142, 196, 169, &ui_figtree_600_18, UI_FARBE_TEXT, s_ziel, LV_TEXT_ALIGN_LEFT);
    ui_icon(z, 360, 169, &ui_icon_stift, UI_FARBE_TEXT_LEISE);
    ui_bei_tipp(z, ziel_fragen, NULL);
    s_ping_bild = ui_flaeche(l, 126, 290, 264, 114, 0, LV_OPA_TRANSP, 0);
    s_ping_werte = ui_text(l, 134, 434, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
    lv_obj_set_width(s_ping_werte, 250);
    lv_obj_set_style_text_line_space(s_ping_werte, 3, 0);
    sys_ping_stand(&s_ping);
    s_ping_knopf = ui_knopf(l, 126, 508, 258, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, s_ping.laeuft ? "Anhalten" : "Starten", ping_getippt, NULL);
    sys_scan_stand(&s_scan);
    s_porte = s_scan_knopf = NULL;
    if (s_geraet >= s_scan.anzahl) s_geraet = -1;
    if (s_geraet >= 0) {
        ui_eintrag_t e = { 0 };
        geraet_fuellen(s_geraet, &e);
        ui_text(r, 444, 120, &ui_sora_600_24, UI_FARBE_TEXT, e.titel);
        ui_text(r, 444, 150, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, e.rechts);
        ui_text(r, 444, 206, &ui_figtree_600_19, UI_FARBE_TEXT, "Offene Dienste");
        s_porte = ui_text(r, 444, 236, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
        lv_obj_set_width(s_porte, 536);
        porte_zeigen();
        ui_knopf(r, 444, 360, 262, 62, 0, &ui_figtree_600_19, "Anpingen", geraet_tun, (void *)1);
        ui_knopf(r, 718, 360, 262, 62, 0, &ui_figtree_600_19, "Aufwecken", geraet_tun, (void *)2);
        ui_knopf(r, 444, 434, 536, 62, 0, &ui_figtree_600_19, "Dienste erneut prüfen", geraet_tun, (void *)3);
        ui_knopf(r, 436, 508, 200, 62, 0, &ui_figtree_600_19, "Zurück", geraet_tun, NULL);
    } else {
        ui_text(r, 444, 120, &ui_sora_600_24, UI_FARBE_TEXT, "Geräte im Netz");
        s_scan_knopf = ui_knopf(r, 840, 96, 144, 50, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Suchen", scan_getippt, NULL);
        s_liste = ui_liste(r, 424, 160, 574, 414, 52, geraet_fuellen, geraet_getippt);
        ui_liste_anzahl(s_liste, s_scan.anzahl);
    }
    ui_seite_fertig(s);
    ping_zeichnen();
    ui_seite_takt(s, netz_takt, 300);
}

/* ---- I2C ---- */

static void i2c_suchen(lv_event_t *e) { neu(); }

static void i2c_seite(lv_obj_t *s)
{
    uint8_t a[32];
    const int n = board_i2c_suchen(a, 32);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    char z[200];
    for (int i = 0; i < 16; i++) {
        snprintf(z, sizeof z, "%X", i);
        ui_text_breite(k, 180 + i * 49, 46, 112, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z, LV_TEXT_ALIGN_CENTER);
    }
    for (int i = 0; i < 8; i++) {
        snprintf(z, sizeof z, "%X0", i);
        ui_text(k, 140, 146 + i * 42, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z);
    }
    for (int i = 0x08; i < 0x78; i++) {
        bool da = false;
        for (int j = 0; j < n; j++) da |= a[j] == i;
        const int x = 180 + i % 16 * 49, y = 128 + i / 16 * 42;
        lv_obj_t *f = ui_flaeche(k, x, y, 46, 38, da ? UI_AKZENT_SYSTEM : 0xFFFFFF, da ? LV_OPA_COVER : 14, 10);
        if (!da) continue;
        snprintf(z, sizeof z, "%02X", i);
        ui_text_breite(f, x, 46, y + 19, &ui_figtree_600_18, UI_SCHRIFT_AUF_AKZENT, z, LV_TEXT_ALIGN_CENTER);
    }
    snprintf(z, sizeof z, "%d %s am Bus. Der Touch sitzt auf 5D oder 14.", n, n == 1 ? "Baustein" : "Bausteine");
    ui_text(k, 142, 490, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, z);
    ui_knopf(k, 142, 512, 240, 58, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Erneut suchen", i2c_suchen, NULL);
    ui_seite_fertig(s);
}

/* ---- Übersicht ---- */

static void oeffnen(lv_event_t *e)
{
    const ui_werkzeug_t *w = lv_event_get_user_data(e);
    ui_werkzeug(w);
}

static const ui_werkzeug_t *s_offen;

void ui_werkzeug(const ui_werkzeug_t *w)
{
    s_offen = w;
    ui_oeffnen(UI_TOOLS);
}

static void zur_uebersicht(lv_event_t *e) { ui_werkzeug(NULL); }

static const ui_werkzeug_t WERKZEUGE[] = {
    { "System", "Auslastung und Wärme", &ui_icon_chip_g, UI_ORANGE, system_seite },
    { "Gerätetest", "Hardware prüfen", &ui_icon_test_g, UI_AKZENT_TOOLS, ui_test_seite },
    { "Protokoll", "Mitschrift und Abstürze", &ui_icon_note_g, UI_GELB, ui_protokoll_seite },
    { "Im Browser", "Zugriff vom PC und Handy", &ui_icon_welt_g, 0x6FB1FF, ui_web_seite },
    { "WLAN-Analyse", "Kanäle und Empfang", &ui_icon_wlan_g, 0xB49AFF, funk_seite },
    { "Netzwerk", "Ping, Geräte, Dienste", &ui_icon_net_g, UI_TUERKIS, netz_seite },
    { "Anschlüsse", "Pins schalten und messen", &ui_icon_pins_g, UI_PINK, ui_pins_seite },
    { "I2C", "Bausteine am Bus", &ui_icon_lupe_g, 0xB9C6D0, i2c_seite },
};
#define ANZAHL (int)(sizeof WERKZEUGE / sizeof *WERKZEUGE)

const ui_werkzeug_t *ui_werkzeug_nr(int i) { return i < ANZAHL ? &WERKZEUGE[i] : NULL; }

lv_obj_t *ui_tools(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_TOOLS);
    if (s_offen) {
        ui_kopf_zurueck(s, s_offen->name, zur_uebersicht);
        s_offen->seite(s);
        return s;
    }
    ui_kopf(s, "Tools");
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    for (int i = 0; i < ANZAHL; i++) {
        const int x = 134 + i % 4 * 216, y = 106 + i / 4 * 234;
        lv_obj_t *o = ui_flaeche(k, x, y, 204, 222, 0xFFFFFF, 18, 26);
        lv_obj_set_style_bg_opa(o, 50, LV_STATE_PRESSED);
        ui_flaeche(o, x + 20, y + 22, 76, 76, WERKZEUGE[i].farbe, LV_OPA_COVER, 24);
        ui_icon(o, x + 58, y + 60, WERKZEUGE[i].icon, UI_SCHRIFT_AUF_AKZENT);
        ui_text(o, x + 20, y + 132, &ui_figtree_600_19, UI_FARBE_TEXT, WERKZEUGE[i].name);
        lv_obj_t *l = ui_text(o, x + 20, y + 162, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, WERKZEUGE[i].was);
        lv_obj_set_width(l, 172);
        ui_bei_tipp(o, oeffnen, (void *)&WERKZEUGE[i]);
    }
    ui_seite_fertig(s);
    return s;
}
