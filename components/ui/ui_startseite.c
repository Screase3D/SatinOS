/* Startbildschirm: Uhr, zwei große und drei kleine Karten. Welche, steht in den Einstellungen. Was keine Quelle hat, steht nicht da. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sys_pc.h"
#include "sys_info.h"
#include "sys_meldung.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "ui_intern.h"

enum { G_TERMINE, G_AUFGABEN, G_NOTIZEN, G_MONAT, G_FOTOS };
enum { K_WECKER, K_MUSIK, K_CHIP, K_SPEICHER, K_WLAN, K_MELDUNGEN, K_KARTE, K_PC };
const char *const UI_KARTEN_GROSS[] = { "Termine", "Aufgaben", "Notizen", "Monat", "Fotos" };
const char *const UI_KARTEN_KLEIN[] = { "Wecker", "Musik", "Chip", "Intern", "WLAN", "Mitteilungen", "SD-Karte", "PC" };

#define ZEILEN 4
static lv_obj_t *s_uhr, *s_datum, *s_zusatz, *s_termine, *s_aufgaben, *s_offen, *s_ohne_termine, *s_ohne_aufgaben, *s_play;
static struct { int art; lv_obj_t *gross, *text; } s_k[3];
static int s_zuletzt, s_notiz[ZEILEN];

static void getippt(lv_event_t *e)
{
    const ui_bereich_t b = (intptr_t)lv_event_get_user_data(e);
    if (b == UI_TOOLS) ui_werkzeug(NULL);
    else ui_oeffnen(b);
}
static void bereich_getippt(lv_event_t *e)
{
    ui_einstellungen_bereich(lv_event_get_user_data(e));
    ui_oeffnen(UI_EINSTELLUNGEN);
}
static void termin_getippt(int nr, ui_teil_t teil) { ui_oeffnen(UI_KALENDER); }
static void notiz_getippt(int nr, ui_teil_t teil) { ui_notiz_oeffnen(s_notiz[nr]); }

static ui_eintrag_t *s_e; /* nur während des Füllens */
static void fuellen(int nr, ui_eintrag_t *z) { *z = s_e[nr]; }

static void listen(void)
{
    ui_eintrag_t e[ZEILEN];
    s_e = e;
    if (s_termine) {
        memset(e, 0, sizeof e);
        const int t = ui_termine_naechste(e, ZEILEN);
        ui_liste_anzahl(s_termine, t);
        lv_obj_set_flag(s_ohne_termine, LV_OBJ_FLAG_HIDDEN, t);
    }
    if (s_aufgaben) {
        memset(e, 0, sizeof e);
        const int a = ui_aufgaben_offen(e, ZEILEN);
        for (int i = 0; i < ZEILEN; i++) e[i].icon = &ui_icon_stopp, e[i].farbe = UI_AKZENT_BILDSCHIRM;
        ui_liste_anzahl(s_aufgaben, LV_MIN(a, ZEILEN));
        lv_obj_set_flag(s_ohne_aufgaben, LV_OBJ_FLAG_HIDDEN, a);
        char z[32];
        snprintf(z, sizeof z, "%d offen", a);
        ui_text_setzen(s_offen, a ? z : "");
    }
    s_e = NULL;
}

static void aufgabe_getippt(int nr, ui_teil_t teil)
{
    if (teil != UI_ICON) {
        ui_oeffnen(UI_AUFGABEN);
        return;
    }
    ui_aufgabe_erledigen(nr);
    listen();
}

/* Text der kleinen Karten. Manches ändert sich selten und kostet beim Nachsehen, das kommt nur alle drei Sekunden dran. */
static void klein_stellen(int i, bool auch_teures)
{
    char a[160] = "", b[80] = "", x[16];
    sys_musik_stand_t m;
    sys_wlan_stand_t w;
    sys_info_t n;
    uint64_t belegt, gesamt;
    const int rest = ui_timer_rest();
    switch (s_k[i].art) {
    case K_WECKER:
        if (rest) {
            snprintf(a, sizeof a, rest >= 3600 ? "%d:%02d:%02d" : "%.0d%02d:%02d", rest / 3600, rest / 60 % 60, rest % 60);
            strcpy(b, "Timer läuft");
        } else if (ui_wecker_naechster(a, sizeof a)) {
            strcpy(b, "Nächster Wecker");
        } else {
            strcpy(a, "–");
            strcpy(b, "Kein Wecker gestellt");
        }
        break;
    case K_MUSIK:
        sys_musik_stand(&m);
        if (m.zustand == SYS_MUSIK_AUS) {
            strcpy(a, "Musik");
            strcpy(b, "Nichts läuft");
        } else {
            strlcpy(a, m.titel, sizeof a);
            strlcpy(b, m.interpret[0] ? m.interpret : m.zustand == SYS_MUSIK_PAUSE ? "angehalten" : "läuft", sizeof b);
        }
        ui_iconknopf_bild(s_play, m.zustand == SYS_MUSIK_LAEUFT ? &ui_icon_pause : &ui_icon_play);
        break;
    case K_CHIP:
        if (!auch_teures) return;
        sys_info(&n);
        if (isnan(n.grad)) strcpy(a, "–");
        else snprintf(a, sizeof a, "%d °C", (int)lroundf(n.grad));
        snprintf(b, sizeof b, "Chip, %d %% Last", LV_MAX(n.last[0], n.last[1]));
        break;
    case K_SPEICHER:
    case K_PC: {
        static sys_pc_werte_t w; /* zu groß für den Stapel */
        if (!sys_pc_werte(&w)) {
            strcpy(a, "PC");
            strcpy(b, "nicht verbunden");
            break;
        }
        const float c = w.wert[SYS_PC_CPU], g = w.wert[SYS_PC_GPU], h = w.wert[SYS_PC_GPU_TEMP];
        if (isnan(c)) strcpy(a, "CPU –");
        else snprintf(a, sizeof a, "CPU %.0f %%", c);
        if (isnan(g)) strcpy(b, "GPU –");
        else if (isnan(h)) snprintf(b, sizeof b, "GPU %.0f %%", g);
        else snprintf(b, sizeof b, "GPU %.0f %%, %.0f °C", g, h);
        break;
    }
    case K_KARTE:
        if (!auch_teures) return;
        if (sys_speicher_platz(s_k[i].art == K_KARTE, &belegt, &gesamt)) {
            ui_groesse_text(gesamt - belegt, a, sizeof a);
            ui_groesse_text(gesamt, x, sizeof x);
            snprintf(b, sizeof b, "frei von %s", x);
        } else {
            strcpy(a, "–");
            strcpy(b, s_k[i].art == K_KARTE ? "keine SD-Karte" : "nicht verfügbar");
        }
        break;
    case K_WLAN:
        sys_wlan_stand(&w);
        strlcpy(a, w.zustand == SYS_WLAN_VERBUNDEN ? w.name : "WLAN", sizeof a);
        if (w.zustand == SYS_WLAN_VERBUNDEN && w.rssi) snprintf(b, sizeof b, "%s, %d dBm", w.ip, w.rssi);
        else strlcpy(b, w.zustand == SYS_WLAN_VERBUNDEN ? w.ip : w.zustand == SYS_WLAN_AUS ? "aus" : "nicht verbunden", sizeof b);
        break;
    case K_MELDUNGEN: {
        const int u = sys_meldungen_ungelesen();
        sys_meldung_t l;
        snprintf(a, sizeof a, u ? "%d neu" : "Nichts Neues", u);
        strlcpy(b, sys_meldungen(&l, 1) ? l.titel : "Keine Mitteilungen", sizeof b);
        break;
    }
    }
    ui_text_setzen(s_k[i].gross, a);
    ui_text_setzen(s_k[i].text, b);
}

static void stellen(lv_timer_t *t)
{
    static int takt;
    ui_zeit_t z;
    ui_zeit(&z);
    if (z.stand != s_zuletzt) {
        s_zuletzt = z.stand;
        lv_label_set_text(s_uhr, z.uhr);
        lv_label_set_text(s_datum, z.datum);
        sys_wlan_stand_t w;
        sys_wlan_stand(&w);
        lv_label_set_text(s_zusatz, z.stand ? "" : w.zustand == SYS_WLAN_VERBUNDEN ? "Wird gerade geholt" : "WLAN verbinden oder in den Einstellungen stellen");
        lv_obj_update_layout(s_uhr);
        const int x = 112 + lv_obj_get_width(s_uhr) + 20;
        lv_obj_set_x(s_zusatz, x);
        ui_setzen(s_datum, x, (z.stand ? 64 : 53) - ui_figtree_600_21.line_height / 2);
        listen();
    }
    const bool teuer = !t || ++takt % 3 == 0;
    for (int i = 0; i < 3; i++) klein_stellen(i, teuer);
}

static void play(lv_event_t *e)
{
    sys_musik_stand_t m;
    sys_musik_stand(&m);
    if (m.zustand == SYS_MUSIK_AUS) ui_oeffnen(UI_MUSIK);
    else sys_musik_pause(m.zustand == SYS_MUSIK_LAEUFT);
}

static void gross(lv_obj_t *s, int x, int art)
{
    static const ui_bereich_t ziel[] = { UI_KALENDER, UI_AUFGABEN, UI_NOTIZEN, UI_KALENDER, UI_FOTOS };
    lv_obj_t *k = ui_glas(s, x, 128, 440, 340, 28), *liste = NULL;
    ui_bei_tipp(k, getippt, (void *)(intptr_t)ziel[art]);
    if (art == G_FOTOS) {
        if (!ui_foto_rahmen(s, k, x + 12, 140, 416, 316, 18)) {
            ui_icon(k, x + 220, 270, &ui_icon_photo_g, UI_FARBE_TEXT_LEISE);
            ui_text_breite(k, x + 20, 400, 330, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "In der App Fotos einen Ordner wählen", LV_TEXT_ALIGN_CENTER);
        }
        return;
    }
    ui_zeit_t z;
    ui_zeit(&z);
    ui_text(k, x + 24, 160, &ui_sora_600_24, UI_FARBE_TEXT, art == G_MONAT && z.stand ? UI_MONATE[z.tm.tm_mon] : UI_KARTEN_GROSS[art]);
    if (art == G_MONAT) {
        ui_monatsblatt(k, x + 14, 186, 412, 270);
    } else if (art == G_TERMINE) {
        s_ohne_termine = ui_text(k, x + 24, 208, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Nichts geplant");
        liste = s_termine = ui_liste(k, x + 10, 184, 420, 272, 66, fuellen, termin_getippt);
    } else if (art == G_AUFGABEN) {
        s_offen = ui_text_rechts(k, x + 292, 124, 160, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");
        s_ohne_aufgaben = ui_text(k, x + 24, 208, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Nichts zu tun");
        liste = s_aufgaben = ui_liste(k, x + 10, 184, 420, 272, 66, fuellen, aufgabe_getippt);
    } else {
        ui_eintrag_t e[ZEILEN] = { 0 };
        const int n = ui_notizen_letzte(e, s_notiz, ZEILEN);
        for (int i = 0; i < n; i++) e[i].icon = &ui_icon_note, e[i].farbe = UI_GELB;
        s_e = e;
        liste = ui_liste(k, x + 10, 184, 420, 272, 66, fuellen, notiz_getippt);
        ui_liste_anzahl(liste, n);
        s_e = NULL;
        if (!n) ui_text(k, x + 24, 208, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Noch keine Notizen");
    }
    if (liste) lv_obj_add_flag(liste, LV_OBJ_FLAG_EVENT_BUBBLE); /* ein Tipp ins Leere der Liste zählt für die Karte */
}

static void klein(lv_obj_t *s, int i, int art)
{
    static const struct { const lv_image_dsc_t *icon; uint32_t farbe; ui_bereich_t ziel; const char *einstellung; } K[] = {
        { &ui_icon_wecker, UI_ORANGE, UI_UHR, NULL }, { &ui_icon_music, UI_PINK, UI_MUSIK, NULL }, { &ui_icon_chip, UI_AKZENT_TOOLS, UI_TOOLS, NULL },
        { &ui_icon_file, UI_AKZENT_BILDSCHIRM, UI_DATEIEN, NULL }, { &ui_icon_wlan, UI_TUERKIS, 0, "WLAN" }, { &ui_icon_bell, 0xB79BFF, UI_MITTEILUNGEN, NULL },
        { &ui_icon_sd, UI_AKZENT_BILDSCHIRM, UI_DATEIEN, NULL }, { &ui_icon_pc, UI_AKZENT_BILDSCHIRM, UI_PC, NULL },
    };
    const int x = 112 + i * 304, platz = art == K_MUSIK ? 130 : 192;
    lv_obj_t *k = ui_glas(s, x, 484, 288, 100, 28);
    if (K[art].einstellung) ui_bei_tipp(k, bereich_getippt, (void *)K[art].einstellung);
    else ui_bei_tipp(k, getippt, (void *)(intptr_t)K[art].ziel);
    lv_obj_t *f = ui_flaeche(k, x + 18, 508, 52, 52, K[art].farbe, LV_OPA_COVER, 18);
    ui_icon(f, x + 44, 534, K[art].icon, UI_SCHRIFT_AUF_AKZENT);
    s_k[i].art = art;
    s_k[i].gross = ui_text_breite(k, x + 84, platz, 522, &ui_figtree_600_21, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
    s_k[i].text = ui_text_breite(k, x + 84, platz, 549, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    if (art == K_MUSIK) s_play = ui_iconknopf(k, x + 250, 534, 52, 0, &ui_icon_play, play, NULL);
}

lv_obj_t *ui_startseite(void)
{
    static const char *const platz[] = { "start_1", "start_2", "start_3" };
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_START);
    s_uhr = ui_text(s, 112, 64, &ui_sora_200_92, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
    s_datum = ui_text(s, 336, 53, &ui_figtree_600_21, UI_FARBE_TEXT, "");
    s_zusatz = ui_text(s, 336, 78, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");
    s_termine = s_aufgaben = s_play = NULL;
    const int l = LV_CLAMP(0, sys_wert("start_l", G_TERMINE), UI_KARTEN_GROSS_ANZAHL - 1), r = LV_CLAMP(0, sys_wert("start_r", G_AUFGABEN), UI_KARTEN_GROSS_ANZAHL - 1);
    gross(s, 112, l);
    gross(s, 568, r);
    for (int i = 0; i < 3; i++) klein(s, i, LV_CLAMP(0, sys_wert(platz[i], i), UI_KARTEN_KLEIN_ANZAHL - 1));
    ui_seite_fertig(s);
    s_zuletzt = -1;
    stellen(NULL);
    ui_seite_takt(s, stellen, 1000);
    return s;
}
