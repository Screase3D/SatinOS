/* Einstellungen. Links die Bereiche, rechts die Zeilen dazu. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "esp_system.h"
#include "sdkconfig.h"
#include "sys_info.h"
#include "sys_pc.h"
#include "sys_pin.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_update.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "sys_zeit.h"
#include "ui_intern.h"

enum { B_WLAN, B_PC, B_ANZEIGE, B_RUHE, B_DESIGN, B_START, B_TON, B_WECKER, B_MELDUNGEN, B_BEDIENUNG, B_ZEIT, B_SICHERHEIT, B_SPEICHER, B_UPDATES, B_SYSTEM, BEREICHE };
static const struct { const char *name; const lv_image_dsc_t *icon; } BEREICH[BEREICHE] = {
    { "WLAN", &ui_icon_wlan }, { "PC", &ui_icon_pc }, { "Anzeige", &ui_icon_sonne }, { "Ruhemodus", &ui_icon_mond }, { "Design", &ui_icon_design }, { "Startseite", &ui_icon_home },
    { "Ton", &ui_icon_ton }, { "Wecker", &ui_icon_wecker }, { "Mitteilungen", &ui_icon_bell }, { "Bedienung", &ui_icon_keys }, { "Datum und Zeit", &ui_icon_timer }, { "Sicherheit", &ui_icon_schloss },
    { "Speicher", &ui_icon_sd }, { "Updates", &ui_icon_neu }, { "System", &ui_icon_chip },
};

static int s_bereich = B_WLAN;
static bool s_liste;         /* rechts steht die Netzliste statt der Zeilen */
static lv_obj_t *s_karte, *s_feld, *s_nav[BEREICHE], *s_hinweis, *s_lebt[2], *s_anteil[SYS_LAUT_ARTEN];
static sys_wlan_stand_t s_wlan;
static char s_netz[33];      /* Netz, für das gerade ein Passwort eingegeben wird */
static uint32_t s_suche_nr;
static int s_zeilen, s_oben;  /* Zahl der Zeilen, y der ersten */
static const char *s_sprung;  /* Zeile, die die Suche gefunden hat */
static lv_obj_t *s_ziel;
static int s_stelle;          /* so weit war gerollt, bevor sich die Farben geändert haben */
static int s_schritt = -1;    /* der Ersteinrichtung, -1 sonst */

static void karte_fuellen(void);
static void nachzeichnen(lv_timer_t *t) { if (ui_offen() == UI_EINSTELLUNGEN && s_bereich == B_WLAN && s_liste) ui_neu_zeichnen(); }

void ui_einstellungen_bereich(const char *name)
{
    for (int i = 0; i < BEREICHE; i++) if (!strcmp(BEREICH[i].name, name)) s_bereich = i;
    s_liste = false;
}

/* ---- Zeilen rechts: x 441 bis 981, je 82 hoch. Was nicht passt, lässt sich schieben. ---- */

#define RECHTS 981
#define ZEILE 82

static lv_obj_t *s_grund; /* Fläche der letzten Zeile */

static int zeile(const char *name, const char *hinweis, lv_obj_t **hinweis_label)
{
    const int y = s_oben + s_zeilen * ZEILE, mitte = y + ZEILE / 2;
    s_grund = ui_flaeche(s_feld, 428, y + 3, 566, ZEILE - 5, 0xFFFFFF, LV_OPA_TRANSP, 18);
    if (s_sprung && !strcmp(s_sprung, name)) {
        s_ziel = s_grund;
        lv_obj_set_style_bg_opa(s_grund, 40, 0);
    }
    if (s_zeilen++) ui_flaeche(s_feld, 441, y, 540, 1, 0xFFFFFF, 26, 0);
    ui_text(s_feld, 441, hinweis ? mitte - 12 : mitte, &ui_figtree_600_19, UI_FARBE_TEXT, name);
    if (hinweis) {
        lv_obj_t *l = ui_text_breite(s_feld, 441, 380, mitte + 13, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, hinweis, LV_TEXT_ALIGN_LEFT);
        if (hinweis_label) *hinweis_label = l;
    }
    return mitte;
}

static lv_obj_t *wert(int mitte, const char *text)
{
    return ui_text_rechts(s_feld, 641, 340, mitte, &ui_sora_400_20, UI_FARBE_TEXT, text);
}

/* Bei einem einzigen Bedienelement nimmt die ganze Zeile den Finger an */
static void ganze_zeile(lv_obj_t *element) { ui_zeile_reagiert(s_grund, element); }

static void aktion(int mitte, const char *text, lv_event_cb_t tipp)
{
    const int w = ui_textbreite(text, &ui_figtree_600_17) + 42;
    ganze_zeile(ui_knopf(s_feld, RECHTS - w, mitte - 23, w, 46, 0, &ui_figtree_600_17, text, tipp, NULL));
}

/* Schalter und Auswahl, die nur einen Wert merken. nachher zieht ihn nach. */
typedef struct { const char *schluessel; void (*nachher)(void); } ziel_t;

static void merken(lv_event_t *e)
{
    const ziel_t *z = lv_event_get_user_data(e);
    sys_wert_setzen(z->schluessel, ui_schalter_an(e));
    if (z->nachher) z->nachher();
}

static void schalter(const char *name, const char *hinweis, int standard, const ziel_t *z)
{
    const int m = zeile(name, hinweis, NULL);
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, m, sys_wert(z->schluessel, standard), merken, (void *)z));
}

static void zahl_neu(lv_event_t *e)
{
    const ziel_t *z = lv_event_get_user_data(e);
    sys_wert_setzen(z->schluessel, (intptr_t)lv_event_get_param(e));
    if (z->nachher) z->nachher();
}

/* ---- WLAN ---- */

static const char *staerke(int rssi) { return rssi >= -60 ? "stark" : rssi >= -72 ? "mittel" : "schwach"; }

static void wlan_hinweis(char *z, size_t n)
{
    switch (s_wlan.zustand) {
    case SYS_WLAN_STARTET: snprintf(z, n, "Funkchip startet"); break;
    case SYS_WLAN_KEIN_FUNK: snprintf(z, n, "Funkchip antwortet nicht"); break;
    case SYS_WLAN_AUS: snprintf(z, n, "aus"); break;
    case SYS_WLAN_VERBINDET: snprintf(z, n, "verbindet mit %s", s_wlan.name); break;
    case SYS_WLAN_VERBUNDEN: snprintf(z, n, "verbunden mit %s", s_wlan.name); break;
    case SYS_WLAN_GETRENNT:
        if (s_wlan.fehler == SYS_WLAN_PASSWORT_FALSCH) snprintf(z, n, "Passwort für %s stimmt nicht", s_wlan.name);
        else if (s_wlan.fehler == SYS_WLAN_NICHT_GEFUNDEN) snprintf(z, n, "%s nicht gefunden", s_wlan.name);
        else if (s_wlan.fehler) snprintf(z, n, "%s nimmt die Verbindung nicht an", s_wlan.name);
        else snprintf(z, n, "nicht verbunden");
        break;
    }
}

static void wlan_geschaltet(lv_event_t *e)
{
    sys_wlan_schalten(ui_schalter_an(e));
}

static void liste_oeffnen(lv_event_t *e)
{
    s_liste = true;
    sys_wlan_suchen();
    karte_fuellen();
}

static void liste_zu(lv_event_t *e)
{
    s_liste = false;
    karte_fuellen();
}

static void neu_suchen(lv_event_t *e)
{
    sys_wlan_suchen();
}

static void vergessen(lv_event_t *e) { sys_wlan_vergessen(s_wlan.name); }

static void passwort_da(const char *text)
{
    if (text) {
        sys_wlan_verbinden(s_netz, text);
        s_liste = false;
    }
    ui_oeffnen(UI_EINSTELLUNGEN);
}

static sys_wlan_netz_t s_netze[24]; /* wie gezeichnet, die echte Liste kann schon weiter sein */

static void netz_getippt(lv_event_t *e)
{
    const sys_wlan_netz_t *n = &s_netze[(intptr_t)lv_event_get_user_data(e)];
    const bool falsch = s_wlan.fehler == SYS_WLAN_PASSWORT_FALSCH && !strcmp(s_wlan.name, n->name);
    if (n->offen || (n->bekannt && !falsch)) {
        sys_wlan_verbinden(n->name, n->offen ? "" : NULL);
        liste_zu(NULL);
        return;
    }
    strlcpy(s_netz, n->name, sizeof s_netz);
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = s_netz, .hinweis = "WLAN-Passwort, mindestens 8 Zeichen", .knopf = "Verbinden", .mindestens = 8,
                                          .hoechstens = 63, .geheim = true, .leiste = UI_EINSTELLUNGEN, .fertig = passwort_da }));
}

static void altes_weg(void)
{
    sys_wlan_vergessen(s_netz);
    lv_timer_set_repeat_count(lv_timer_create(nachzeichnen, 300, NULL), 1); /* das Löschen macht der WLAN-Task */
}
static void altes_netz(lv_event_t *e)
{
    strlcpy(s_netz, lv_event_get_user_data(e), sizeof s_netz);
    ui_frage("Netz vergessen?", "Das gespeicherte Passwort wird gelöscht.", "Vergessen", altes_weg);
}

static void verborgen_name(const char *text)
{
    if (!text) {
        ui_oeffnen(UI_EINSTELLUNGEN);
        return;
    }
    strlcpy(s_netz, text, sizeof s_netz);
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = s_netz, .hinweis = "WLAN-Passwort, mindestens 8 Zeichen", .knopf = "Verbinden", .mindestens = 8,
                                          .hoechstens = 63, .geheim = true, .leiste = UI_EINSTELLUNGEN, .fertig = passwort_da }));
}
static void verborgen(lv_event_t *e)
{
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Verborgenes Netz", .hinweis = "Name des Netzes, Groß- und Kleinschreibung zählt", .knopf = "Weiter",
                                          .mindestens = 1, .hoechstens = 32, .leiste = UI_EINSTELLUNGEN, .fertig = verborgen_name }));
}

static void netzliste(void)
{
    const sys_wlan_netz_t *n = s_netze;
    const int anzahl = sys_wlan_netze(s_netze, 24);
    lv_obj_t *f = ui_rollfeld(s_karte, 433, 103, 556, 385);
    for (int i = 0; i < anzahl; i++) {
        const int y = 103 + i * 79, mitte = y + 34;
        const bool aktiv = s_wlan.zustand == SYS_WLAN_VERBUNDEN && !strcmp(s_wlan.name, n[i].name);
        lv_obj_t *k = ui_flaeche(f, 433, y, 556, 69, aktiv ? UI_FARBE_TEXT : 0xFFFFFF, aktiv ? LV_OPA_COVER : 18, 24);
        lv_obj_set_style_border_width(k, 1, 0);
        lv_obj_set_style_border_color(k, lv_color_white(), 0);
        lv_obj_set_style_border_opa(k, 36, 0);
        if (!aktiv) lv_obj_set_style_bg_opa(k, 56, LV_STATE_PRESSED);
        ui_text_breite(k, 456, 330, mitte, &ui_figtree_600_20, aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT, n[i].name, LV_TEXT_ALIGN_LEFT);
        char z[48];
        snprintf(z, sizeof z, "%s%s", aktiv ? "verbunden, " : n[i].bekannt ? "gespeichert, " : n[i].offen ? "offen, " : "",
                 staerke(n[i].rssi));
        ui_text_rechts(k, 790, 176, mitte, &ui_figtree_400_16, aktiv ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT_LEISE, z);
        ui_bei_tipp(k, netz_getippt, (void *)(intptr_t)i);
    }
    /* Gespeicherte Netze, die gerade nicht zu sehen sind. Antippen löscht sie nach Rückfrage. */
    static char bekannt[SYS_WLAN_BEKANNTE][33];
    const int alle = sys_wlan_bekannte(bekannt);
    for (int i = 0, n2 = anzahl; i < alle; i++) {
        bool da = false;
        for (int j = 0; j < anzahl; j++) da |= !strcmp(n[j].name, bekannt[i]);
        if (da) continue;
        const int y = 103 + n2++ * 79, mitte = y + 34;
        lv_obj_t *k = ui_flaeche(f, 433, y, 556, 69, 0xFFFFFF, 8, 24);
        lv_obj_set_style_bg_opa(k, 40, LV_STATE_PRESSED);
        ui_text_breite(k, 456, 300, mitte, &ui_figtree_600_20, UI_FARBE_TEXT_LEISE, bekannt[i], LV_TEXT_ALIGN_LEFT);
        ui_text_rechts(k, 760, 206, mitte, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "nicht in Reichweite");
        ui_bei_tipp(k, altes_netz, bekannt[i]);
    }
    if (!anzahl && !alle) {
        ui_text(f, 456, 137, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, s_wlan.sucht ? "Netze werden gesucht" : "Keine Netze gefunden");
    }
    ui_knopf(s_karte, 433, 503, 150, 62, 0, &ui_figtree_600_19, "Zurück", liste_zu, NULL);
    ui_knopf(s_karte, 593, 503, 200, 62, 0, &ui_figtree_600_19, "Verborgenes Netz", verborgen, NULL);
    lv_obj_t *k = ui_knopf(s_karte, 803, 503, 186, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20,
                           s_wlan.sucht ? "Sucht" : "Neu suchen", neu_suchen, NULL);
    lv_obj_set_state(k, LV_STATE_DISABLED, s_wlan.sucht);
}

/* ---- Das verbundene Netz als QR-Code, den jede Handykamera versteht ---- */

static void teilen_zu(lv_event_t *e) { ui_oeffnen(UI_EINSTELLUNGEN); }

static char *maskiert(char *z, const char *t)
{
    for (; *t; *z++ = *t++) if (strchr("\\;,:\"", *t)) *z++ = '\\';
    *z = 0;
    return z;
}

static void teilen_zeigen(void)
{
    char passwort[65], code[240], *z = code;
    sys_wlan_stand(&s_wlan);
    if (s_wlan.zustand != SYS_WLAN_VERBUNDEN || !sys_wlan_passwort(s_wlan.name, passwort)) {
        ui_oeffnen(UI_EINSTELLUNGEN);
        ui_hinweis("Gerade nicht verbunden");
        return;
    }
    z += sprintf(z, "WIFI:T:%s;S:", passwort[0] ? "WPA" : "nopass");
    z = maskiert(z, s_wlan.name);
    if (passwort[0]) z = maskiert(z + sprintf(z, ";P:"), passwort);
    strcpy(z, ";;");
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_EINSTELLUNGEN);
    ui_kopf(s, "WLAN teilen");
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    lv_obj_t *q = lv_qrcode_create(k);
    lv_qrcode_set_size(q, 400);
    lv_qrcode_set_dark_color(q, lv_color_hex(UI_FARBE_GRUND));
    lv_qrcode_set_light_color(q, lv_color_white());
    lv_qrcode_set_quiet_zone(q, true);
    lv_qrcode_update(q, code, strlen(code));
    ui_setzen(q, 162, 134);
    ui_text_breite(k, 612, 370, 210, &ui_sora_600_24, UI_FARBE_TEXT, s_wlan.name, LV_TEXT_ALIGN_LEFT);
    lv_obj_set_width(ui_text(k, 612, 256, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE,
                             "Mit der Kamera eines Handys oder Tablets scannen, dann verbindet es sich mit diesem Netz.\n\nDer Code enthält das Passwort."), 360);
    ui_knopf(k, 612, 472, 200, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Fertig", teilen_zu, NULL);
    memset(passwort, 0, sizeof passwort);
    memset(code, 0, sizeof code);
    ui_seite_fertig(s);
    ui_zeigen(s);
}
static void teilen(lv_event_t *e) { ui_pin_fragen(teilen_zeigen); }

static void wlan_zeilen(void)
{
    char z[80] = "";
    wlan_hinweis(z, sizeof z);
    const bool da = s_wlan.zustand != SYS_WLAN_STARTET && s_wlan.zustand != SYS_WLAN_KEIN_FUNK;
    int m = zeile("WLAN", z, NULL);
    if (!da) return;
    const bool an = s_wlan.zustand != SYS_WLAN_AUS;
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, m, an, wlan_geschaltet, NULL));
    if (!an) return;
    m = zeile("Netz wählen", "Netze in der Nähe", NULL);
    aktion(m, "Öffnen", liste_oeffnen);
    if (s_wlan.zustand != SYS_WLAN_VERBUNDEN) return;
    m = zeile("IP-Adresse", NULL, NULL);
    wert(m, s_wlan.ip);
    snprintf(z, sizeof z, "%d dBm", s_wlan.rssi);
    m = zeile("Empfang", s_wlan.rssi ? z : "wird gemessen", &s_hinweis);
    if (s_wlan.rssi) wert(m, staerke(s_wlan.rssi));
    m = zeile("Netz teilen", "als QR-Code für Handy und Tablet", NULL);
    aktion(m, "Zeigen", teilen);
    m = zeile("Netz vergessen", "löscht das gespeicherte Passwort", NULL);
    aktion(m, "Vergessen", vergessen);
}

/* ---- PC ---- */

static void pc_usb(lv_event_t *e) { sys_pc_schalten(true, ui_schalter_an(e)); }
static void pc_netz(lv_event_t *e) { sys_pc_schalten(false, ui_schalter_an(e)); }
static void pc_bilder(lv_event_t *e)
{
    static const uint8_t ZAHL[] = { 15, 30, 60 };
    sys_wert_setzen("pc_bilder", ZAHL[(intptr_t)lv_event_get_param(e)]); /* gilt ab der nächsten Übertragung */
}
static void pc_auf(lv_event_t *e) { sys_wert_setzen("pc_auf", (intptr_t)lv_event_get_param(e)); }
static void pc_wach(lv_event_t *e) { sys_wert_setzen("pc_wach", ui_schalter_an(e)); }
static const uint8_t HEISS[] = { 0, 75, 80, 85, 90 };
static void pc_heiss(lv_event_t *e) { sys_wert_setzen("pc_heiss", HEISS[(intptr_t)lv_event_get_param(e)]); }
static void pcs_weg(void)
{
    sys_pc_vergessen();
    ui_neu_zeichnen();
}
static void pcs_vergessen(lv_event_t *e) { ui_frage("PCs vergessen?", "Sie müssen für WLAN neu gekoppelt werden. Über USB ändert sich nichts.", "Vergessen", pcs_weg); }

static void pc_zeilen(void)
{
    static const char *const zahlen[] = { "15", "30", "60" };
    char namen[SYS_PC_GEKOPPELTE][33], z[160] = "keine";
    sys_pc_stand_t p;
    sys_pc_stand(&p);
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, zeile("USB-Kabel", "Buchse „USB2.0“, ohne Kopplung", NULL), p.usb_an, pc_usb, NULL));
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, zeile("Über WLAN", "verschlüsselt, jeder PC fragt einmal", NULL), p.wlan_an, pc_netz, NULL));
    const int b = sys_wert("pc_bilder", 30);
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Bilder je Sekunde", "höchstens, weniger schont das WLAN", NULL), zahlen, 3, b < 30 ? 0 : b < 60 ? 1 : 2, pc_bilder);
    static const char *const auf[] = { "Nichts", "Werte", "Bildschirm" }, *const grad[] = { "Aus", "75", "80", "85", "90" };
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Beim Verbinden öffnen", "vom Start oder Ruhemodus aus", NULL), auf, 3, LV_CLAMP(0, sys_wert("pc_auf", 0), 2), pc_auf);
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, zeile("Messwerte bleiben an", "kein Ruhemodus, solange sie offen sind", NULL), sys_wert("pc_wach", 1), pc_wach, NULL));
    int h = 0;
    for (int i = 0; i < 5; i++) if (HEISS[i] == sys_wert("pc_heiss", 0)) h = i;
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Grafikkarte zu heiß", "Mitteilung ab so viel °C", NULL), grad, 5, h, pc_heiss);
    const int n = sys_pc_gekoppelte(namen);
    for (int i = 0, l = 0; i < n; i++) l += snprintf(z + l, sizeof z - l, i ? ", %s" : "%s", namen[i]);
    const int m = zeile("Gekoppelte PCs", z, NULL);
    if (n) aktion(m, "Vergessen", pcs_vergessen);
    zeile("Programm für Windows", "github.com/Screase3D/SatinOS/releases", NULL);
}

/* ---- Anzeige ---- */

static void heller(lv_event_t *e)
{
    const int p = lv_slider_get_value(lv_event_get_current_target(e));
    ui_helligkeit_setzen(p, lv_event_get_code(e) == LV_EVENT_RELEASED);
    lv_label_set_text_fmt(s_lebt[0], "%d %%", p);
}

static void minuten(int w, char *z, size_t n)
{
    static const char *const t[] = { "1 Minute", "2 Minuten", "5 Minuten", "10 Minuten", "30 Minuten", "Nie" };
    snprintf(z, n, "%s", t[w]);
}
static const int MINUTEN[] = { 1, 2, 5, 10, 30, 0 };
static int minuten_index(int w)
{
    for (int i = 0; i < 6; i++) if (MINUTEN[i] == w) return i;
    return 2;
}
static void minuten_neu(lv_event_t *e)
{
    sys_wert_setzen(lv_event_get_user_data(e), MINUTEN[(intptr_t)lv_event_get_param(e)]);
    ui_licht_werte();
}

static void prozent(int w, char *z, size_t n) { snprintf(z, n, "%d %%", w); }

static void stunde(int w, char *z, size_t n) { snprintf(z, n, "%02d:00", w); }
static void abend_neu(void)
{
    ui_licht_werte();
    ui_licht_takt();
    karte_fuellen();
}

static void drehen(void)
{
    board_drehen(sys_wert("gedreht", 0));
    lv_obj_invalidate(lv_screen_active());
}

static void anzeige_zeilen(void)
{
    static const ziel_t gedreht = { "gedreht", drehen }, abend = { "abend", abend_neu }, von = { "abend_von", ui_licht_werte }, bis = { "abend_bis", ui_licht_werte };
    int m = zeile("Helligkeit", NULL, NULL);
    ui_regler(s_feld, 640, m, 260, 5, 100, ui_helligkeit(), heller); /* ganz dunkel fände man den Regler nicht wieder */
    char z[8];
    snprintf(z, sizeof z, "%d %%", ui_helligkeit());
    s_lebt[0] = ui_text_rechts(s_feld, 921, 60, m, &ui_figtree_600_18, UI_FARBE_TEXT, z);
    schalter("Bild drehen", "um 180 Grad, für die andere Aufstellung", 0, &gedreht);
    schalter("Abends dunkler", "eigene Helligkeit, der Regler oben stellt dann sie", 0, &abend);
    if (!sys_wert("abend", 0)) return;
    ui_schritte(s_feld, RECHTS, zeile("Beginnt um", NULL, NULL), 210, sys_wert("abend_von", 20), 0, 23, 1, true, stunde, zahl_neu, (void *)&von);
    ui_schritte(s_feld, RECHTS, zeile("Endet um", NULL, NULL), 210, sys_wert("abend_bis", 7), 0, 23, 1, true, stunde, zahl_neu, (void *)&bis);
}

/* ---- Ruhemodus ---- */

static void stil_text(int w, char *z, size_t n) { snprintf(z, n, "%s", UI_RUHE_STIL[w]); }
static void stil_neu(lv_event_t *e)
{
    const int w = (intptr_t)lv_event_get_param(e);
    char z[8];
    sys_wert_setzen("ruhe_stil", w);
    sys_wert_text("album", z, sizeof z);
    if (w == UI_RUHE_STILE - 1 && !z[0]) ui_hinweis("Zeigt den Ordner, der zuletzt in der App Fotos offen war");
}
static void sekunden_text(int w, char *z, size_t n) { snprintf(z, n, w % 60 ? "%d Sekunden" : w == 60 ? "1 Minute" : "%d Minuten", w % 60 ? w : w / 60); }
static const int WECHSEL[] = { 5, 10, 20, 30, 60, 120, 300 };
static void wechsel_text(int w, char *z, size_t n) { sekunden_text(WECHSEL[w], z, n); }
static void wechsel_neu(lv_event_t *e) { sys_wert_setzen("foto_s", WECHSEL[(intptr_t)lv_event_get_param(e)]); }

static void ruhe_zeilen(void)
{
    static const ziel_t ruhe_hell = { "ruhe_hell", ui_licht_werte }, zeigen = { "ruhe_zeile", ui_licht_werte }, weckt = { "meldung_weckt", NULL }, schwarz = { "ruhe_schwarz", NULL };
    int m = zeile("Beginnt nach", "zeigt dann nur noch die Uhr", NULL);
    ui_schritte(s_feld, RECHTS, m, 250, minuten_index(sys_wert("ruhe_nach", 5)), 0, 5, 1, false, minuten, minuten_neu, "ruhe_nach");
    ui_schritte(s_feld, RECHTS, zeile("Aussehen", NULL, NULL), 250, LV_CLAMP(0, sys_wert("ruhe_stil", 0), UI_RUHE_STILE - 1), 0, UI_RUHE_STILE - 1, 1, true, stil_text, stil_neu, NULL);
    m = zeile("Helligkeit", "höchstens so hell wie sonst", NULL);
    ui_schritte(s_feld, RECHTS, m, 250, sys_wert("ruhe_hell", 30), 5, 100, 5, false, prozent, zahl_neu, (void *)&ruhe_hell);
    m = zeile("Display ganz aus", "so lange nach Beginn des Ruhemodus", NULL);
    ui_schritte(s_feld, RECHTS, m, 250, minuten_index(sys_wert("licht_aus", 0)), 0, 5, 1, false, minuten, minuten_neu, "licht_aus");
    schalter("Termin und Wecker zeigen", "eine Zeile über der Uhr", 1, &zeigen);
    schalter("Mitteilungen zeigen", "schaltet das Display dafür kurz an", 1, &weckt);
    schalter("Schwarzer Grund", "statt des Hintergrundbilds", 0, &schwarz);
    int i = 0;
    while (i < 6 && WECHSEL[i] < sys_wert("foto_s", 10)) i++;
    ui_schritte(s_feld, RECHTS, zeile("Fotos wechseln", "auch in der Diashow und auf der Startseite", NULL), 250, i, 0, 6, 1, false, wechsel_text, wechsel_neu, NULL);
}

/* ---- Bedienung ---- */

static void kalibrieren(lv_event_t *e) { ui_eichen(); }
static void touch_pruefen(lv_event_t *e) { ui_touchraster(); }
static void belegung(lv_event_t *e) { sys_wert_setzen("qwerty", (intptr_t)lv_event_get_param(e)); }

static void bedienung_zeilen(void)
{
    static const ziel_t gross = { "auto_gross", NULL }, taste = { "tastenton", ui_dienst_werte };
    static const char *const art[] = { "QWERTZ", "QWERTY" };
    char z[4];
    sys_wert_text("eichung", z, sizeof z);
    aktion(zeile("Touch kalibrieren", z[0] ? "ist auf deinen Finger eingestellt" : "neun Kreuze, falls der Finger daneben trifft", NULL), "Starten", kalibrieren);
    aktion(zeile("Touch prüfen", "zeigt Stellen, die nicht reagieren", NULL), "Starten", touch_pruefen);
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Tastatur", NULL, NULL), art, 2, sys_wert("qwerty", 0), belegung);
    schalter("Automatisch groß", "am Anfang eines Satzes", 1, &gross);
    schalter("Tastentöne", "leises Klicken bei jedem Tippen", 0, &taste);
}

/* ---- Design ---- */

static sys_bild_t s_klein; /* Vorschau des eigenen Bildes */
static lv_image_dsc_t s_klein_d;
static lv_obj_t *s_klein_o;

static void klein_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    if (f != SYS_BILD_OK) return;
    free(s_klein.punkte);
    s_klein = *b;
    if (s_klein_o) ui_bild_setzen(s_klein_o, &s_klein_d, b);
}
static void klein_weg(lv_event_t *e)
{
    if (s_klein_o != lv_event_get_target(e)) return;
    s_klein_o = NULL;
    ui_bild_weg(klein_da);
    free(s_klein.punkte);
    s_klein.punkte = NULL;
}

static void design_neu(void)
{
    if (ui_hintergrund_stellen() != ESP_OK) ui_hinweis("Hintergrund lässt sich nicht laden");
    if (s_feld) s_stelle = lv_obj_get_scroll_y(s_feld);
    ui_neu_zeichnen();
    s_stelle = 0;
}
static void hintergrund(lv_event_t *e)
{
    const int i = (intptr_t)lv_event_get_user_data(e);
    if (i == UI_HINTERGRUND_EIGENES && !ui_hintergrund_eigenes_da(NULL, 0)) {
        ui_oeffnen(UI_FOTOS);
        ui_hinweis("Ein Bild öffnen und „Als Hintergrund“ antippen");
        return;
    }
    sys_wert_setzen("hintergrund", i);
    design_neu();
}
static void akzent(lv_event_t *e)
{
    sys_wert_setzen("akzent", (intptr_t)lv_event_get_user_data(e));
    design_neu();
}
static void glas(lv_event_t *e)
{
    sys_wert_setzen("glas", (intptr_t)lv_event_get_param(e));
    design_neu();
}
static void abdunkeln(lv_event_t *e)
{
    const int p = lv_slider_get_value(lv_event_get_current_target(e));
    lv_label_set_text_fmt(s_lebt[0], "%d %%", p);
    if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    sys_wert_setzen("dunkel", p);
    design_neu();
}
static void farbton(lv_event_t *e)
{
    const int g = lv_slider_get_value(lv_event_get_current_target(e));
    lv_obj_set_style_bg_color(s_lebt[1], lv_color_hex(ui_farbton(g)), 0);
    if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    sys_wert_setzen("farbton", g);
    design_neu();
}
static void farbe_aus_bild(lv_event_t *e)
{
    const int g = ui_hintergrund_farbton();
    if (g < 0) {
        ui_hinweis("Der Hintergrund hat keine kräftige Farbe");
        return;
    }
    sys_wert_setzen("farbton", g);
    sys_wert_setzen("akzent", UI_AKZENT_EIGENER);
    design_neu();
}

static void design_zeilen(void)
{
    static const char *const dicht[] = { "Klar", "Normal", "Dicht" };
    const int gewaehlt = sys_wert("hintergrund", 0), farbe = sys_wert("akzent", 0);
    char pfad[64], z[8];
    ui_text(s_feld, 441, 118, &ui_figtree_600_19, UI_FARBE_TEXT, "Hintergrund");
    for (int i = 0; i <= UI_HINTERGRUND_EIGENES; i++) {
        const int x = 441 + i % 3 * 184, y = 146 + i / 3 * 140;
        const bool an = i == gewaehlt, eigenes = i == UI_HINTERGRUND_EIGENES;
        lv_obj_t *k = ui_flaeche(s_feld, x, y, 172, 102, 0x1C2630, LV_OPA_COVER, 16);
        if (i < (int)(sizeof ui_vorschau / sizeof *ui_vorschau)) lv_obj_set_style_bg_image_src(k, &ui_vorschau[i], 0);
        if (eigenes) {
            if (ui_hintergrund_eigenes_da(pfad, sizeof pfad)) {
                s_klein_o = lv_image_create(k);
                lv_obj_set_style_radius(s_klein_o, 14, 0);
                lv_obj_center(s_klein_o);
                lv_obj_add_event_cb(s_klein_o, klein_weg, LV_EVENT_DELETE, NULL);
                if (s_klein.punkte) ui_bild_setzen(s_klein_o, &s_klein_d, &s_klein);
                else ui_bild_holen(klein_da, 0, pfad, 168, 98, true, false);
            } else {
                ui_icon(k, x + 86, y + 51, &ui_icon_plus, UI_FARBE_TEXT);
            }
        }
        lv_obj_set_style_border_width(k, an ? 3 : 1, 0);
        lv_obj_set_style_border_color(k, lv_color_hex(an ? UI_AKZENT_SYSTEM : 0xFFFFFF), 0);
        lv_obj_set_style_border_opa(k, an ? LV_OPA_COVER : 60, 0);
        ui_text_breite(s_feld, x, 172, y + 116, &ui_figtree_400_16, an ? UI_FARBE_TEXT : UI_FARBE_TEXT_LEISE, eigenes ? "Eigenes Foto" : UI_HINTERGRUENDE[i], LV_TEXT_ALIGN_CENTER);
        ui_bei_tipp(k, hintergrund, (void *)(intptr_t)i);
    }
    ui_text(s_feld, 441, 452, &ui_figtree_600_19, UI_FARBE_TEXT, "Akzentfarbe");
    for (int i = 0; i <= UI_AKZENT_EIGENER; i++) {
        const int x = 441 + i * 69;
        const uint32_t f = i < UI_AKZENT_ANZAHL ? UI_AKZENTE[i] : ui_farbton(sys_wert("farbton", 200));
        lv_obj_t *k = ui_flaeche(s_feld, x, 482, 56, 56, f, LV_OPA_COVER, 28);
        if (i == farbe) ui_icon(k, x + 28, 510, &ui_icon_haken, UI_SCHRIFT_AUF_AKZENT);
        else if (i == UI_AKZENT_EIGENER) ui_icon(k, x + 28, 510, &ui_icon_design, UI_SCHRIFT_AUF_AKZENT);
        ui_bei_tipp(k, akzent, (void *)(intptr_t)i);
    }
    s_oben = 560;
    if (farbe == UI_AKZENT_EIGENER) {
        const int m = zeile("Farbton", NULL, NULL), g = sys_wert("farbton", 200);
        /* Das Band zeigt dieselben Farben, die später herauskommen */
        for (int i = 0; i < 36; i++) ui_flaeche(s_feld, 590 + i * 9, m + 20, 9, 6, ui_farbton(i * 10 + 5), LV_OPA_COVER, 0);
        s_lebt[1] = ui_flaeche(s_feld, RECHTS - 44, m - 22, 44, 44, ui_farbton(g), LV_OPA_COVER, 22);
        ui_regler(s_feld, 590, m - 4, 324, 0, 359, g, farbton);
    }
    aktion(zeile("Farbe aus dem Hintergrund", "nimmt die auffälligste Farbe des Bildes", NULL), "Übernehmen", farbe_aus_bild);
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Glasflächen", "wie viel vom Hintergrund durchscheint", NULL), dicht, 3, LV_CLAMP(0, sys_wert("glas", 1), 2), glas);
    if (gewaehlt != UI_HINTERGRUND_EIGENES) return;
    const int d = sys_wert("dunkel", 35), m = zeile("Foto abdunkeln", NULL, NULL);
    ui_regler(s_feld, 640, m, 260, 0, 80, d, abdunkeln);
    snprintf(z, sizeof z, "%d %%", d);
    s_lebt[0] = ui_text_rechts(s_feld, 921, 60, m, &ui_figtree_600_18, UI_FARBE_TEXT, z);
}

/* ---- Startseite und Leiste ---- */

static void gross_text(int w, char *z, size_t n) { snprintf(z, n, "%s", UI_KARTEN_GROSS[w]); }
static void klein_text(int w, char *z, size_t n) { snprintf(z, n, "%s", UI_KARTEN_KLEIN[w]); }
static void platz_text(int w, char *z, size_t n)
{
    const uint8_t *f;
    snprintf(z, n, "%s", w < ui_apps_liste(&f) ? ui_app(f[w])->name : "Frei");
}
static void platz_neu(lv_event_t *e)
{
    const uint8_t *f;
    const int alle = ui_apps_liste(&f), hier = (intptr_t)lv_event_get_user_data(e), w = (intptr_t)lv_event_get_param(e);
    char z[UI_LEISTE_FREI + 1] = "";
    for (int i = 0; i < UI_LEISTE_FREI; i++) {
        const ui_bereich_t b = ui_leiste_platz(i);
        z[i] = b < UI_BEREICHE ? ui_app_kennung_von(b) : 'x';
    }
    z[hier] = w < alle ? ui_app_kennung_von(f[w]) : 'x';
    sys_wert_text_setzen("leiste", z);
    ui_leiste_platz(-1); /* zu sehen ab der nächsten Seite, sonst rutscht hier die Zeile unter dem Finger weg */
}

static void start_zeilen(void)
{
    static const ziel_t l = { "start_l", NULL }, r = { "start_r", NULL }, k[] = { { "start_1", NULL }, { "start_2", NULL }, { "start_3", NULL } };
    static const char *const namen[] = { "Unten links", "Unten in der Mitte", "Unten rechts" };
    static const char *const plaetze[] = { "Leiste, 1. Platz", "Leiste, 2. Platz", "Leiste, 3. Platz", "Leiste, 4. Platz" };
    const uint8_t *f;
    const int alle = ui_apps_liste(&f);
    ui_schritte(s_feld, RECHTS, zeile("Große Karte links", NULL, NULL), 270, LV_CLAMP(0, sys_wert("start_l", 0), UI_KARTEN_GROSS_ANZAHL - 1), 0, UI_KARTEN_GROSS_ANZAHL - 1, 1, true, gross_text, zahl_neu, (void *)&l);
    ui_schritte(s_feld, RECHTS, zeile("Große Karte rechts", NULL, NULL), 270, LV_CLAMP(0, sys_wert("start_r", 1), UI_KARTEN_GROSS_ANZAHL - 1), 0, UI_KARTEN_GROSS_ANZAHL - 1, 1, true, gross_text, zahl_neu, (void *)&r);
    for (int i = 0; i < 3; i++) {
        ui_schritte(s_feld, RECHTS, zeile(namen[i], NULL, NULL), 270, LV_CLAMP(0, sys_wert(k[i].schluessel, i), UI_KARTEN_KLEIN_ANZAHL - 1), 0, UI_KARTEN_KLEIN_ANZAHL - 1, 1, true, klein_text, zahl_neu, (void *)&k[i]);
    }
    for (int i = 0; i < UI_LEISTE_FREI; i++) {
        int hier = 0;
        while (hier < alle && f[hier] != ui_leiste_platz(i)) hier++;
        ui_schritte(s_feld, RECHTS, zeile(plaetze[i], i ? NULL : "die vier mittleren Knöpfe links", NULL), 270, hier, 0, alle, 1, true, platz_text, platz_neu, (void *)(intptr_t)i);
    }
}

/* ---- Ton ---- */

static void lauter(lv_event_t *e)
{
    const int p = lv_slider_get_value(lv_event_get_current_target(e));
    sys_ton_laut_setzen(p);
    lv_label_set_text_fmt(s_lebt[0], "%d %%", p);
    if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    sys_wert_setzen("laut", p);
    sys_ton(SYS_TON_HINWEIS);
}

static void timer_ton(lv_event_t *e)
{
    const int i = (intptr_t)lv_event_get_param(e);
    sys_wert_setzen("timer_ton", i);
    sys_ton_wecker(i, LV_MAX(40, sys_ton_laut()), false);
    s_lebt[1] = lv_event_get_current_target(e); /* Hörprobe endet mit der Karte */
}
static void probe_aus(lv_event_t *e) { if (!ui_wecker_klingelt()) sys_ton_stopp(); }

static void anteil(lv_event_t *e)
{
    lv_obj_t *r = lv_event_get_current_target(e);
    const int i = (intptr_t)lv_obj_get_user_data(r);
    const bool los = lv_event_get_code(e) == LV_EVENT_RELEASED;
    sys_ton_anteil_setzen(i, lv_slider_get_value(r), los);
    lv_label_set_text_fmt(s_anteil[i], "%d %%", (int)lv_slider_get_value(r));
    if (los && i != SYS_LAUT_MUSIK) sys_ton(i == SYS_LAUT_TIPPEN ? SYS_TON_KLICK : SYS_TON_HINWEIS);
}

static void ton_zeilen(void)
{
    static const ziel_t hinweis = { "ton_hinweis", NULL };
    int m = zeile("Lautstärke", NULL, NULL);
    ui_regler(s_feld, 640, m, 260, 0, 100, sys_ton_laut(), lauter);
    char z[8];
    snprintf(z, sizeof z, "%d %%", sys_ton_laut());
    s_lebt[0] = ui_text_rechts(s_feld, 921, 60, m, &ui_figtree_600_18, UI_FARBE_TEXT, z);
    static const char *const arten[] = { "Musik", "Mitteilungen", "Tippen" };
    for (int i = 0; i < SYS_LAUT_ARTEN; i++) {
        m = zeile(arten[i], i ? NULL : "Anteil an der Lautstärke", NULL);
        lv_obj_set_user_data(ui_regler(s_feld, 640, m, 260, 0, 100, sys_ton_anteil(i), anteil), (void *)(intptr_t)i);
        snprintf(z, sizeof z, "%d %%", sys_ton_anteil(i));
        s_anteil[i] = ui_text_rechts(s_feld, 921, 60, m, &ui_figtree_600_18, UI_FARBE_TEXT, z);
    }
    schalter("Ton bei Mitteilungen", NULL, 1, &hinweis);
}

/* ---- Wecker ---- */

static void min_text(int w, char *z, size_t n) { snprintf(z, n, "%d Min", w); }
static void weck_laut(lv_event_t *e)
{
    sys_wert_setzen("weck_laut", (intptr_t)lv_event_get_param(e));
    sys_ton_wecker(0, (intptr_t)lv_event_get_param(e), false);
    s_lebt[1] = lv_event_get_current_target(e);
}

static void wecker_zeilen(void)
{
    static const ziel_t schwillt = { "weck_schwillt", NULL }, schlummern = { "schlummern", NULL };
    static const char *const toene[] = { "Melodie", "Sanft", "Piepser" };
    lv_obj_t *o = ui_schritte(s_feld, RECHTS, zeile("Lautstärke", "gilt auch, wenn der Ton sonst aus ist", NULL), 210, sys_wert("weck_laut", 70), 20, 100, 10, false, prozent, weck_laut, NULL);
    lv_obj_add_event_cb(o, probe_aus, LV_EVENT_DELETE, NULL);
    schalter("Langsam lauter", "fängt leise an, nach 40 Sekunden voll", 1, &schwillt);
    ui_schritte(s_feld, RECHTS, zeile("Schlummern", "Pause bis zum nächsten Klingeln", NULL), 210, sys_wert("schlummern", 5), 5, 30, 5, false, min_text, zahl_neu, (void *)&schlummern);
    o = ui_auswahl_rechts(s_feld, RECHTS, zeile("Ton des Timers", NULL, NULL), toene, 3, sys_wert("timer_ton", 1), timer_ton);
    lv_obj_add_event_cb(o, probe_aus, LV_EVENT_DELETE, NULL);
}

/* ---- Mitteilungen ---- */

static void meldungen_zeilen(void)
{
    static const ziel_t still = { "stoeren", NULL }, nacht = { "nachtruhe", karte_fuellen }, von = { "nacht_von", NULL }, bis = { "nacht_bis", NULL };
    schalter("Nicht stören", "keine Töne, keine Einblendungen", 0, &still);
    schalter("Nachtruhe", "nachts still und im Ruhemodus ganz dunkel", 0, &nacht);
    if (!sys_wert("nachtruhe", 0)) return;
    ui_schritte(s_feld, RECHTS, zeile("Beginnt um", NULL, NULL), 210, sys_wert("nacht_von", 22), 0, 23, 1, true, stunde, zahl_neu, (void *)&von);
    ui_schritte(s_feld, RECHTS, zeile("Endet um", NULL, NULL), 210, sys_wert("nacht_bis", 7), 0, 23, 1, true, stunde, zahl_neu, (void *)&bis);
}

/* ---- Datum und Zeit ---- */

static void zone_text(int w, char *z, size_t n) { snprintf(z, n, "%s", SYS_ZONEN_NAMEN[w]); }
static void zone_neu(lv_event_t *e) { sys_zone_setzen((intptr_t)lv_event_get_param(e)); }
static void zeit_auto(lv_event_t *e)
{
    sys_zeit_auto(ui_schalter_an(e));
    karte_fuellen();
}

static struct tm jetzt(void)
{
    ui_zeit_t z;
    ui_zeit(&z);
    return z.stand ? z.tm : (struct tm){ .tm_year = 127, .tm_mday = 1, .tm_hour = 12 };
}
static void stellen(lv_event_t *e)
{
    const int was = (intptr_t)lv_event_get_user_data(e), w = (intptr_t)lv_event_get_param(e);
    struct tm t = jetzt();
    if (was == 0) t.tm_hour = w;
    else if (was == 1) t.tm_min = w;
    sys_zeit_stellen(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
}
static void zwei(int w, char *z, size_t n) { snprintf(z, n, "%02d", w); }
/* Wert ist die Zahl der Tage seit 2026 */
static time_t tag_null(void)
{
    struct tm t = { .tm_year = 126, .tm_mday = 1, .tm_hour = 12, .tm_isdst = -1 };
    return mktime(&t);
}
static void datum_text(int w, char *z, size_t n)
{
    const time_t t = tag_null() + w * 86400LL;
    struct tm d;
    localtime_r(&t, &d);
    snprintf(z, n, "%d. %s %d", d.tm_mday, UI_MONATE[d.tm_mon], d.tm_year + 1900);
}
static void datum_neu(lv_event_t *e)
{
    const time_t t = tag_null() + (intptr_t)lv_event_get_param(e) * 86400LL;
    struct tm d, j = jetzt();
    localtime_r(&t, &d);
    sys_zeit_stellen(d.tm_year + 1900, d.tm_mon + 1, d.tm_mday, j.tm_hour, j.tm_min);
}

static void zeit_zeilen(void)
{
    const bool autom = sys_wert("zeit_auto", 1);
    int m = zeile("Automatisch", "holt die Uhrzeit aus dem Internet", NULL);
    ganze_zeile(ui_schalter(s_feld, RECHTS - 70, m, autom, zeit_auto, NULL));
    m = zeile("Zeitzone", "Sommerzeit stellt sich von selbst um", NULL);
    ui_schritte(s_feld, RECHTS, m, 250, sys_zone(), 0, SYS_ZONEN - 1, 1, true, zone_text, zone_neu, NULL);
    if (autom) return;
    struct tm t = jetzt();
    m = zeile("Uhrzeit", NULL, NULL);
    ui_schritte(s_feld, RECHTS - 180, m, 170, t.tm_hour, 0, 23, 1, true, zwei, stellen, NULL);
    ui_schritte(s_feld, RECHTS, m, 170, t.tm_min, 0, 59, 1, true, zwei, stellen, (void *)1);
    t.tm_hour = 12;
    t.tm_isdst = -1;
    const int tag = (mktime(&t) - tag_null() + 43200) / 86400;
    ui_schritte(s_feld, RECHTS, zeile("Datum", NULL, NULL), 350, tag, 0, 20000, 1, false, datum_text, datum_neu, NULL);
}

/* ---- Sicherheit ---- */

static void pin_neu(lv_event_t *e) { ui_pin_waehlen(); }
static void pin_weg_ja(void)
{
    sys_pin_setzen(NULL);
    ui_neu_zeichnen();
}
static void pin_weg(lv_event_t *e) { ui_frage("PIN entfernen?", "Das Display fragt dann nicht mehr nach.", "Entfernen", pin_weg_ja); }

static void sperr_text(int w, char *z, size_t n)
{
    if (w) snprintf(z, n, "nach %d Min", w);
    else snprintf(z, n, "sofort");
}

static void sicherheit_zeilen(void)
{
    const bool da = sys_pin_da();
    aktion(zeile("PIN", da ? "wird nach Ruhemodus und Einschalten verlangt" : "vier Ziffern, sperrt nach jedem Ruhemodus", NULL), da ? "Ändern" : "Einrichten", pin_neu);
    static const ziel_t nach = { "sperr_nach", ui_licht_werte };
    if (da) {
        ui_schritte(s_feld, RECHTS, zeile("Sperren", "gerechnet ab Beginn des Ruhemodus", NULL), 250, sys_wert("sperr_nach", 0), 0, 30, 5, false, sperr_text, zahl_neu, (void *)&nach);
        aktion(zeile("PIN entfernen", NULL, NULL), "Entfernen", pin_weg);
    }
    lv_obj_t *l = ui_text(s_feld, 441, s_oben + s_zeilen * ZEILE + 30, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE,
                          "Die PIN hält neugierige Blicke ab. Die Daten selbst sind nicht verschlüsselt. Wer das Gerät öffnet und den "
                          "Speicher ausliest, kommt an sie heran.");
    lv_obj_set_width(l, 540);
}

/* ---- Speicher ---- */

static void auswerfen(lv_event_t *e)
{
    sys_musik_aus();
    sys_sd_auswerfen();
    karte_fuellen();
    ui_hinweis("Die Karte darf jetzt heraus");
}
static void karte_suchen(lv_event_t *e)
{
    if (!sys_sd_suchen()) ui_hinweis("Keine lesbare SD-Karte gefunden. Sie braucht FAT32.");
    karte_fuellen();
}
static void sichern(lv_event_t *e) { if (sys_speicher_arbeit(SYS_SICHERN, NULL, NULL)) ui_hinweis("Sicherung läuft"); }
static void zurueck_ja(void) { if (sys_speicher_arbeit(SYS_WIEDERHERSTELLEN, NULL, NULL)) ui_hinweis("Wird wiederhergestellt, danach startet das Gerät neu"); }
static void zurueck(lv_event_t *e)
{
    ui_frage("Sicherung zurückholen?", "Ersetzt Notizen, Termine, Aufgaben und Wecker durch den Stand der SD-Karte.", "Zurückholen", zurueck_ja);
}

static void platz_zeile(const char *name, bool sd)
{
    uint64_t belegt, gesamt;
    char z[64], a[16], b[16];
    if (!sys_speicher_platz(sd, &belegt, &gesamt)) {
        const int m = zeile(name, sd ? "nicht eingelegt" : "nicht verfügbar", NULL);
        if (sd) aktion(m, "Suchen", karte_suchen);
        return;
    }
    ui_groesse_text(gesamt - belegt, a, sizeof a);
    ui_groesse_text(gesamt, b, sizeof b);
    snprintf(z, sizeof z, "%s von %s frei", a, b);
    const int m = zeile(name, z, NULL);
    ui_balken(s_feld, 760, m - 5, RECHTS - 760, 10, UI_AKZENT_SYSTEM, gesamt ? belegt * 100 / gesamt : 0);
}

static void speicher_zeilen(void)
{
    platz_zeile("Interner Speicher", false);
    platz_zeile("SD-Karte", true);
    if (!sys_sd_da()) return;
    aktion(zeile("Auswerfen", "vor dem Herausziehen", NULL), "Auswerfen", auswerfen);
    aktion(zeile("Sicherung", "Notizen, Termine, Aufgaben und Wecker", NULL), "Erstellen", sichern);
    if (sys_sicherung_da()) aktion(zeile("Wiederherstellen", "aus der Sicherung auf der SD-Karte", NULL), "Zurückholen", zurueck);
}

/* ---- Updates ---- */

static void kanal(lv_event_t *e)
{
    sys_update_stand_t u;
    sys_wert_setzen("beta", (intptr_t)lv_event_get_param(e));
    sys_update_stand(&u);
    if (u.zustand != SYS_UPDATE_LAEDT && u.zustand != SYS_UPDATE_PRUEFT && u.zustand != SYS_UPDATE_BEREIT) sys_update_suchen();
}
static void alte_version(void) { sys_update_zurueck(); }
static void alte_version_fragen(lv_event_t *e)
{
    ui_frage("Zur vorherigen Version?", "Das Display startet neu. Notizen und Einstellungen bleiben.", "Zurückkehren", alte_version);
}

static void update_zeilen(void)
{
    static const ziel_t taeglich = { "taeglich", NULL }, nachts = { "nachts", NULL };
    static const char *const kanaele[] = { "Stabil", "Beta" };
    char v[40], z[120];
    s_oben = ui_updates_oben(s_feld, 88);
    ui_auswahl_rechts(s_feld, RECHTS, zeile("Kanal", "Beta bekommt Neues früher", NULL), kanaele, 2, sys_wert("beta", 0), kanal);
    schalter("Täglich suchen", "meldet sich, wenn es etwas Neues gibt", 1, &taeglich);
    schalter("Nachts installieren", "gegen 3 Uhr, startet dabei neu", 0, &nachts);
    const bool vorherige = sys_update_vorherige(v, sizeof v);
    if (vorherige) {
        snprintf(z, sizeof z, "%s liegt noch bereit", v);
        aktion(zeile("Vorherige Version", z, NULL), "Zurückkehren", alte_version_fragen);
    }
    if (sys_update_gescheitert(v, sizeof v)) snprintf(z, sizeof z, "Version %s ist nicht gestartet, deshalb läuft wieder diese.", v);
    else snprintf(z, sizeof z, "Startet eine neue Version nicht, kehrt das Display von selbst zur alten zurück.");
    lv_obj_set_width(ui_text(s_feld, 441, s_oben + s_zeilen * ZEILE + 30, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z), 540);
}

/* ---- System ---- */

#if CONFIG_SATINOS_ENTWICKLUNG
static void flackertest(lv_event_t *e) { ui_flackertest(); }
#endif
static void einrichten(lv_event_t *e) { ui_einrichten(true); }
static void neu_starten_ja(void) { esp_restart(); }
static void neu_starten(lv_event_t *e) { ui_frage("Neu starten?", "Dauert ein paar Sekunden.", "Neu starten", neu_starten_ja); }
static void aus_ja(void)
{
    /* Die Uhr des Chips geht im Schlaf ungenauer. Lieber etwas zu früh aufwachen, die Uhrzeit holt dann das WLAN. */
    const int m = ui_wecker_minuten();
    sys_ausschalten(m < 0 ? 0 : LV_MAX(5, m * 60 - 120 - m));
}
static void ausschalten(lv_event_t *e)
{
    char z[200], w[24];
    if (ui_wecker_naechster(w, sizeof w)) snprintf(z, sizeof z, "Kurz vor dem Wecker um %s startet das Display von selbst, sonst mit RESET. Timer und Erinnerungen ruhen.", w);
    else snprintf(z, sizeof z, "Wieder an geht es mit RESET oder dem Schalter am Gerät. Timer und Erinnerungen ruhen.");
    ui_frage("Ausschalten?", z, "Ausschalten", aus_ja);
}
static void werkszustand(lv_event_t *e)
{
    ui_frage("Alles löschen?", "Notizen, Termine, Wecker, WLAN und alle Einstellungen gehen verloren. Die SD-Karte bleibt, wie sie ist.", "Löschen", sys_werkszustand);
}
static void name_da(const char *text)
{
    /* Im Netz gelten nur Buchstaben, Ziffern und der Bindestrich */
    char z[33];
    int n = 0;
    for (const char *p = text ? text : ""; *p && n < 32; p++) {
        if ((*p >= '0' && *p <= '9') || ((*p | 32) >= 'a' && (*p | 32) <= 'z')) z[n++] = *p;
        else if ((*p == ' ' || *p == '-') && n) z[n++] = '-';
    }
    while (n && z[n - 1] == '-') n--;
    z[n] = 0;
    if (n) sys_wert_text_setzen("name", z);
    ui_oeffnen(UI_EINSTELLUNGEN);
    if (n) ui_hinweis("Gilt ab dem nächsten Start");
    else if (text) ui_hinweis("Der Name braucht Buchstaben oder Ziffern");
}
static void name_fragen(lv_event_t *e)
{
    char z[33];
    sys_wert_text("name", z, sizeof z);
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Gerätename", .hinweis = "So heißt das Display im Netzwerk", .vorgabe = z[0] ? z : "satinos",
                                          .knopf = "Speichern", .mindestens = 1, .hoechstens = 32, .leiste = UI_EINSTELLUNGEN, .fertig = name_da }));
}

static void system_zeilen(void)
{
    char z[48];
    wert(zeile("SatinOS", sys_wert("beta", 0) ? "Beta-Kanal" : "stabiler Kanal", NULL), sys_update_version());
    sys_wert_text("name", z, 33);
    aktion(zeile("Gerätename", z[0] ? z : "satinos", NULL), "Ändern", name_fragen);
    wert(zeile("Platine", "ESP32-P4 mit ESP32-C6", NULL), "V1.2");
    sys_info_t i;
    sys_info(&i);
    snprintf(z, sizeof z, "%d Std %d Min", (int)(i.laufzeit_s / 3600), (int)(i.laufzeit_s / 60 % 60));
    wert(zeile("Läuft seit", i.neustart, NULL), z);
    aktion(zeile("Ersteinrichtung", "WLAN, Uhrzeit, Touch und Design der Reihe nach", NULL), "Starten", einrichten);
    aktion(zeile("Ausschalten", "wacht zum nächsten Wecker auf", NULL), "Ausschalten", ausschalten);
    aktion(zeile("Neu starten", NULL, NULL), "Neu starten", neu_starten);
    aktion(zeile("Werkseinstellungen", "löscht alle Daten auf dem Gerät", NULL), "Zurücksetzen", werkszustand);
#if CONFIG_SATINOS_ENTWICKLUNG
    aktion(zeile("Flackertest", "sieben Schritte, je acht Sekunden", NULL), "Starten", flackertest);
#endif
}

/* ---- Ersteinrichtung: dieselben Karten, nur der Reihe nach ---- */

static const struct { const char *name; const lv_image_dsc_t *icon; uint8_t bereich; } SCHRITT[] = {
    { "Willkommen", &ui_icon_home, B_SYSTEM }, { "WLAN", &ui_icon_wlan, B_WLAN }, { "Datum und Zeit", &ui_icon_timer, B_ZEIT },
    { "Bedienung", &ui_icon_keys, B_BEDIENUNG }, { "Design", &ui_icon_design, B_DESIGN }, { "Sicherheit", &ui_icon_schloss, B_SICHERHEIT },
    { "Fertig", &ui_icon_fahne, B_SYSTEM },
};
#define SCHRITTE (int)(sizeof SCHRITT / sizeof *SCHRITT)

static bool funk_bereit(void)
{
    sys_wlan_stand(&s_wlan);
    return s_wlan.zustand != SYS_WLAN_STARTET && s_wlan.zustand != SYS_WLAN_KEIN_FUNK && s_wlan.zustand != SYS_WLAN_AUS;
}

static void schritt_gehen(int i)
{
    s_schritt = i;
    s_bereich = SCHRITT[i].bereich;
    /* Ohne Verbindung gleich die Netze zeigen */
    s_liste = s_bereich == B_WLAN && funk_bereit() && s_wlan.zustand != SYS_WLAN_VERBUNDEN;
    if (s_liste) sys_wlan_suchen();
}

static void einrichtung_ende(lv_event_t *e)
{
    sys_wert_setzen("eingerichtet", 1);
    ui_einrichten(false);
    ui_oeffnen(UI_START);
}

static void weiter(lv_event_t *e)
{
    if (s_schritt == SCHRITTE - 1) {
        einrichtung_ende(NULL);
        return;
    }
    schritt_gehen(s_schritt + 1);
    ui_neu_zeichnen();
}

void ui_einrichten(bool an)
{
    if (an) {
        schritt_gehen(0);
        ui_oeffnen(UI_EINSTELLUNGEN);
    } else if (s_schritt >= 0) {
        s_schritt = -1;
        s_bereich = B_WLAN;
        s_liste = false;
    }
}

static void willkommen(void)
{
    ui_text(s_karte, 441, 136, &ui_sora_600_30, UI_FARBE_TEXT, "Willkommen bei SatinOS");
    lv_obj_t *l = ui_text(s_karte, 441, 196, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE,
                          "In ein paar Schritten ist das Display eingerichtet: WLAN, Uhrzeit, Touch, Aussehen und auf Wunsch eine PIN. "
                          "Jeder Schritt darf leer bleiben, alles lässt sich später in den Einstellungen ändern.\n\n"
                          "Ohne WLAN fehlen nur Updates, die automatische Uhrzeit und alles, was selbst ins Netz muss. Der Rest läuft auf dem Gerät.");
    lv_obj_set_width(l, 540);
    lv_obj_set_style_text_line_space(l, 4, 0);
    ui_knopf(s_karte, 441, 508, 540, 62, 0, &ui_figtree_600_19, "Einrichtung überspringen", einrichtung_ende, NULL);
}

static void geschafft(void)
{
    char ruhe[80];
    const int n = sys_wert("ruhe_nach", 5);
    if (n) snprintf(ruhe, sizeof ruhe, "Nach %d %s zeigt das Display nur die Uhr. Ein Tipp weckt es.", n, n == 1 ? "Minute" : "Minuten");
    else strcpy(ruhe, "Ist abgeschaltet, das Display bleibt an.");
    const struct { const lv_image_dsc_t *icon; const char *name, *text; } z[] = {
        { &ui_icon_apps, "Apps", "Alle Programme, zweiter Knopf in der Leiste links." },
        { &ui_icon_lupe, "Suche", "Lupe oben bei den Apps. Findet auch Einstellungen und Dateien." },
        { &ui_icon_quick, "Schnellzugriff", "Ganz unten in der Leiste: Helligkeit, Lautstärke und mehr." },
        { &ui_icon_mond, "Ruhemodus", ruhe },
        { &ui_icon_welt, "Im Browser", "Unter Tools: das Display vom PC oder Handy aus bedienen." },
    };
    ui_text(s_karte, 441, 126, &ui_sora_600_30, UI_FARBE_TEXT, "Alles bereit");
    for (int i = 0; i < 5; i++) {
        const int m = 196 + i * 76;
        ui_flaeche(s_karte, 441, m - 26, 52, 52, 0xFFFFFF, 26, 18);
        ui_icon(s_karte, 467, m, z[i].icon, UI_AKZENT_SYSTEM);
        ui_text(s_karte, 511, m - 12, &ui_figtree_600_19, UI_FARBE_TEXT, z[i].name);
        ui_text_breite(s_karte, 511, 474, m + 13, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z[i].text, LV_TEXT_ALIGN_LEFT);
    }
}

/* ---- Was die Suche findet. Nur Zeilen, die immer da sind. ---- */

static const ui_einstellung_t EINSTELLUNG[] = {
    { "WLAN", "WLAN", "wifi netzwerk internet verbinden passwort ip-adresse empfang" }, { "Netz teilen", "WLAN", "qr code passwort gast handy" }, { "Helligkeit", "Anzeige", "display licht bildschirm dunkel hell" },
    { "Bild drehen", "Anzeige", "180 grad kopf ausrichtung" }, { "Abends dunkler", "Anzeige", "nacht helligkeit zeitplan" },
    { "Beginnt nach", "Ruhemodus", "ruhemodus bildschirmschoner standby minuten" }, { "Helligkeit", "Ruhemodus", "ruhemodus dunkel" },
    { "Display ganz aus", "Ruhemodus", "abschalten strom sparen" }, { "Termin und Wecker zeigen", "Ruhemodus", "uhr" },
    { "Mitteilungen zeigen", "Ruhemodus", "wecken einblenden" }, { "Aussehen", "Ruhemodus", "uhr stil zeiger analog fotos bilderrahmen zifferblatt" },
    { "Schwarzer Grund", "Ruhemodus", "dunkel hintergrund" }, { "Fotos wechseln", "Ruhemodus", "diashow bilderrahmen dauer" }, { "Hintergrund", "Design", "hintergrundbild bild wallpaper" },
    { "Akzentfarbe", "Design", "farbe aussehen thema" }, { "Farbe aus dem Hintergrund", "Design", "akzent farbton" }, { "Glasflächen", "Design", "transparenz durchsichtig" },
    { "Große Karte links", "Startseite", "widget startseite karten termine fotos monat" }, { "Unten links", "Startseite", "widget startseite karten" },
    { "Leiste, 1. Platz", "Startseite", "knöpfe links apps anheften favoriten" }, { "Musik", "Ton", "lautstärke anteil" }, { "Mitteilungen", "Ton", "lautstärke hinweis" }, { "Tippen", "Ton", "lautstärke tastenton" }, { "Lautstärke", "Ton", "laut leise stumm lautsprecher" },
    { "Ton bei Mitteilungen", "Ton", "hinweis klang" }, { "Lautstärke", "Wecker", "wecker alarm laut" }, { "Langsam lauter", "Wecker", "alarm sanft" },
    { "Schlummern", "Wecker", "snooze pause alarm" }, { "Ton des Timers", "Wecker", "melodie klang" }, { "Nicht stören", "Mitteilungen", "ruhe still lautlos" },
    { "Nachtruhe", "Mitteilungen", "nacht still dunkel zeitplan" }, { "Touch kalibrieren", "Bedienung", "finger genau daneben kreuze" },
    { "Touch prüfen", "Bedienung", "finger tote stellen test" }, { "Tastatur", "Bedienung", "qwertz qwerty belegung" },
    { "Automatisch groß", "Bedienung", "großbuchstaben tastatur" }, { "Tastentöne", "Bedienung", "klicken ton" },
    { "Automatisch", "Datum und Zeit", "uhrzeit datum internet ntp uhr stellen" }, { "Zeitzone", "Datum und Zeit", "sommerzeit uhrzeit land" },
    { "PIN", "Sicherheit", "sperre code passwort schutz" }, { "Interner Speicher", "Speicher", "platz frei belegt" },
    { "SD-Karte", "Speicher", "auswerfen sicherung wiederherstellen backup karte" }, { "Kanal", "Updates", "updates version aktualisieren beta stabil" }, { "Täglich suchen", "Updates", "updates automatisch" },
    { "Nachts installieren", "Updates", "updates automatisch" },
    { "Gerätename", "System", "hostname netzwerk name" }, { "Läuft seit", "System", "laufzeit neustart uptime" },
    { "Ersteinrichtung", "System", "assistent willkommen" }, { "Ausschalten", "System", "herunterfahren schlafen aus tiefschlaf" }, { "Neu starten", "System", "reboot neustart" },
    { "Werkseinstellungen", "System", "zurücksetzen löschen reset" }, { "USB-Kabel", "PC", "windows computer verbinden" },
    { "Über WLAN", "PC", "windows computer koppeln funk" }, { "Bilder je Sekunde", "PC", "windows bildschirm übertragen fps flüssig" }, { "Beim Verbinden öffnen", "PC", "windows automatisch starten" }, { "Messwerte bleiben an", "PC", "timeout wach ruhemodus" }, { "Grafikkarte zu heiß", "PC", "gpu temperatur warnung" }, { "Gekoppelte PCs", "PC", "windows vergessen trennen" },
};
const ui_einstellung_t *ui_einstellung(int i) { return i < (int)(sizeof EINSTELLUNG / sizeof *EINSTELLUNG) ? &EINSTELLUNG[i] : NULL; }

void ui_einstellung_oeffnen(int i)
{
    ui_einrichten(false);
    ui_einstellungen_bereich(EINSTELLUNG[i].bereich);
    s_sprung = EINSTELLUNG[i].name;
    ui_oeffnen(UI_EINSTELLUNGEN);
    s_sprung = NULL;
}

/* ---- Aufbau ---- */

static void karte_fuellen(void)
{
    static void (*const fuellen[BEREICHE])(void) = { wlan_zeilen, pc_zeilen, anzeige_zeilen, ruhe_zeilen, design_zeilen, start_zeilen, ton_zeilen, wecker_zeilen, meldungen_zeilen,
                                                     bedienung_zeilen, zeit_zeilen, sicherheit_zeilen, speicher_zeilen, update_zeilen, system_zeilen };
    lv_obj_clean(s_karte);
    s_hinweis = s_lebt[0] = s_lebt[1] = NULL;
    s_zeilen = 0;
    s_oben = 88;
    sys_wlan_stand(&s_wlan);
    s_suche_nr = s_wlan.suche_nr;
    for (int i = 0; i < (s_schritt < 0 ? BEREICHE : SCHRITTE); i++) {
        const bool an = i == (s_schritt < 0 ? s_bereich : s_schritt);
        const lv_color_t f = lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT);
        lv_obj_set_style_bg_opa(s_nav[i], an ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_image_recolor(lv_obj_get_child(s_nav[i], 0), f, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_nav[i], 1), f, 0);
    }
    if (s_schritt == 0 || s_schritt == SCHRITTE - 1) {
        if (s_schritt) geschafft();
        else willkommen();
        return;
    }
    if (s_bereich == B_WLAN && s_liste) {
        netzliste();
        return;
    }
    s_feld = ui_rollfeld(s_karte, 424, 86, 574, 496);
    s_ziel = NULL;
    fuellen[s_bereich]();
    if (!s_ziel && !s_stelle) return;
    lv_obj_update_layout(s_feld);
    if (s_ziel) lv_obj_scroll_to_view(s_ziel, LV_ANIM_OFF);
    else lv_obj_scroll_to_y(s_feld, s_stelle, LV_ANIM_OFF);
}

static void nachsehen(lv_timer_t *t)
{
    sys_wlan_stand_t n;
    if (s_bereich == B_UPDATES && s_schritt < 0 && ui_updates_takt()) karte_fuellen();
    if (s_bereich != B_WLAN) return;
    sys_wlan_stand(&n);
    const bool anders = n.zustand != s_wlan.zustand || n.fehler != s_wlan.fehler || strcmp(n.name, s_wlan.name) ||
                        strcmp(n.ip, s_wlan.ip) || (!n.rssi != !s_wlan.rssi) ||
                        (s_liste && (n.suche_nr != s_suche_nr || n.sucht != s_wlan.sucht));
    if (s_schritt >= 0 && s_wlan.zustand == SYS_WLAN_STARTET && n.zustand != SYS_WLAN_STARTET) schritt_gehen(s_schritt);
    if (anders) {
        karte_fuellen();
    } else if (s_hinweis && n.rssi != s_wlan.rssi) {
        s_wlan.rssi = n.rssi;
        lv_label_set_text_fmt(s_hinweis, "%d dBm", n.rssi);
    }
}

static void bereich_getippt(lv_event_t *e)
{
    const int b = (intptr_t)lv_event_get_user_data(e);
    if (s_schritt >= 0) {
        schritt_gehen(b);
        ui_neu_zeichnen();
        return;
    }
    s_bereich = b;
    s_liste = false;
    karte_fuellen();
}

lv_obj_t *ui_einstellungen(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_EINSTELLUNGEN);
    const bool einrichtung = s_schritt >= 0;
    ui_kopf(s, einrichtung ? "Ersteinrichtung" : "Einstellungen");
    if (!einrichtung) ui_suchknopf(s);
    lv_obj_t *links = ui_glas(s, UI_KARTE_LINKS), *nav = ui_rollfeld(links, 116, 90, 278, einrichtung ? 408 : 488);
    if (einrichtung) ui_knopf(links, 126, 508, 258, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, s_schritt == SCHRITTE - 1 ? "Los geht's" : "Weiter", weiter, NULL);
    for (int i = 0; i < (einrichtung ? SCHRITTE : BEREICHE); i++) {
        const int y = 92 + i * 56, m = y + 26;
        s_nav[i] = ui_flaeche(nav, 122, y, 266, 52, UI_AKZENT_SYSTEM, LV_OPA_TRANSP, 18);
        ui_icon(s_nav[i], 148, m, !einrichtung ? BEREICH[i].icon : i < s_schritt ? &ui_icon_haken : SCHRITT[i].icon, UI_FARBE_TEXT);
        ui_text(s_nav[i], 174, m, &ui_figtree_600_18, UI_FARBE_TEXT, einrichtung ? SCHRITT[i].name : BEREICH[i].name);
        ui_bei_tipp(s_nav[i], bereich_getippt, (void *)(intptr_t)i);
    }
    s_karte = ui_glas(s, UI_KARTE_RECHTS);
    ui_seite_fertig(s);
    karte_fuellen();
    lv_obj_update_layout(nav);
    /* Der Nachbar soll auch zu sehen sein, damit klar ist, dass es weitergeht */
    const int hier = einrichtung ? s_schritt : s_bereich, letzter = (einrichtung ? SCHRITTE : BEREICHE) - 1;
    lv_obj_scroll_to_view(s_nav[LV_MIN(hier + 1, letzter)], LV_ANIM_OFF);
    lv_obj_scroll_to_view(s_nav[hier], LV_ANIM_OFF);
    ui_seite_takt(s, nachsehen, 300);
    return s;
}
