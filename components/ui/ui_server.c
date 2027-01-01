/* Terminal, Auswahl: serielle Buchsen, SSH-Server, eigener Schlüssel und gespeicherte Befehle */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "sys_server.h"
#include "sys_speicher.h"
#include "sys_terminal.h"
#include "sys_werte.h"
#include "ui_intern.h"

#define RECHTS 984

static int s_wahl = -1;      /* 0 seriell, ab 1 die Server */
static sys_server_t s_neu;   /* beim Anlegen, bis alles beisammen ist */

static void seite(void) { ui_oeffnen(UI_TERMINAL); }

/* ---- Verbinden ---- */

static const int BAUD[] = { 9600, 19200, 38400, 57600, 74880, 115200, 230400, 460800, 921600, 1500000 };
#define BAUDS (int)(sizeof BAUD / sizeof *BAUD)

static void passwort_da(const char *t)
{
    if (t) sys_term_ssh(s_wahl - 1, t);
    seite();
}

static void verbinden(lv_event_t *e)
{
    sys_server_t v;
    sys_term_schliessen();
    if (!s_wahl) {
        sys_term_seriell(sys_wert("buchse", 0), BAUD[LV_CLAMP(0, sys_wert("baud", 5), BAUDS - 1)], sys_wert("zeilenende", 0));
    } else if (sys_server(s_wahl - 1, &v)) {
        if (!v.benutzer[0] || !v.adresse[0]) {
            ui_hinweis("Adresse und Benutzer fehlen noch");
            return;
        }
        if (v.anmeldung == SYS_ANMELDUNG_FRAGEN || (v.anmeldung == SYS_ANMELDUNG_PASSWORT && !v.passwort[0])) {
            char h[140];
            snprintf(h, sizeof h, "Passwort von %s auf %s", v.benutzer, v.adresse);
            ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = v.name, .hinweis = h, .knopf = "Verbinden", .mindestens = 1, .hoechstens = 64, .geheim = true,
                                                  .leiste = UI_TERMINAL, .fertig = passwort_da }));
            return;
        }
        sys_term_ssh(s_wahl - 1, NULL);
    }
    seite();
}
void ui_server_verbinden(void) { verbinden(NULL); }

/* ---- Server ändern ---- */

typedef enum { F_NAME, F_ADRESSE, F_PORT, F_BENUTZER, F_PASSWORT } feld_t;
static feld_t s_feld;

static void feld_da(const char *t)
{
    sys_server_t v;
    if (t && sys_server(s_wahl - 1, &v)) {
        switch (s_feld) {
        case F_NAME: strlcpy(v.name, t, sizeof v.name); break;
        case F_ADRESSE:
            if (strcmp(v.adresse, t)) v.bekannt = false;
            strlcpy(v.adresse, t, sizeof v.adresse);
            break;
        case F_PORT: {
            const int p = atoi(t);
            if (p < 1 || p > 65535) ui_hinweis("Ein Port liegt zwischen 1 und 65535");
            else v.port = p;
            break;
        }
        case F_BENUTZER: strlcpy(v.benutzer, t, sizeof v.benutzer); break;
        case F_PASSWORT: strlcpy(v.passwort, t, sizeof v.passwort); break;
        }
        sys_server_setzen(s_wahl - 1, &v);
    }
    memset(&v, 0, sizeof v);
    seite();
}

static void feld_aendern(lv_event_t *e)
{
    static const struct { const char *titel, *hinweis; int min, max; } F[] = {
        [F_NAME] = { "Name", "So heißt der Server in der Liste", 1, 32 }, [F_ADRESSE] = { "Adresse", "IP-Adresse oder Name im Netz", 1, 64 },
        [F_PORT] = { "Port", "Üblich ist 22", 1, 5 }, [F_BENUTZER] = { "Benutzer", "Name des Kontos auf dem Server", 1, 32 },
        [F_PASSWORT] = { "Passwort", "Wird unverschlüsselt auf dem Gerät gespeichert", 1, 64 } };
    sys_server_t v;
    if (!sys_server(s_wahl - 1, &v)) return;
    s_feld = (intptr_t)lv_event_get_user_data(e);
    char port[8];
    snprintf(port, sizeof port, "%d", v.port);
    const char *alt[] = { v.name, v.adresse, port, v.benutzer, "" };
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = F[s_feld].titel, .hinweis = F[s_feld].hinweis, .vorgabe = alt[s_feld], .knopf = "Speichern",
                                          .mindestens = F[s_feld].min, .hoechstens = F[s_feld].max, .geheim = s_feld == F_PASSWORT,
                                          .leiste = UI_TERMINAL, .fertig = feld_da }));
    ui_tastatur_gross(false); /* Namen auf Servern sind fast immer klein */
}

static void anmeldung_neu(lv_event_t *e)
{
    sys_server_t v;
    if (!sys_server(s_wahl - 1, &v)) return;
    v.anmeldung = (intptr_t)lv_event_get_param(e);
    sys_server_setzen(s_wahl - 1, &v);
    ui_neu_zeichnen();
}

static void loeschen_ja(void)
{
    sys_server_loeschen(s_wahl - 1);
    s_wahl--;
    seite();
}
static void loeschen(lv_event_t *e) { ui_frage("Server löschen?", "Adresse, Passwort und der gemerkte Schlüssel des Servers gehen verloren.", "Löschen", loeschen_ja); }

/* ---- Neuer Server: eine Zeile wie bei ssh, benutzer@adresse:port ---- */

static void benutzer_da(const char *t)
{
    if (t) {
        strlcpy(s_neu.benutzer, t, sizeof s_neu.benutzer);
        const int nr = sys_server_anzahl();
        if (sys_server_setzen(nr, &s_neu)) s_wahl = nr + 1;
        else ui_hinweis("Server nicht gespeichert");
    }
    seite();
}

static void adresse_da(const char *t)
{
    if (!t) {
        seite();
        return;
    }
    char z[130];
    strlcpy(z, t, sizeof z);
    char *at = strchr(z, '@'), *adresse = at ? at + 1 : z, *port = strchr(adresse, ':');
    if (at) *at = 0;
    if (port) *port++ = 0;
    memset(&s_neu, 0, sizeof s_neu);
    strlcpy(s_neu.adresse, adresse, sizeof s_neu.adresse);
    strlcpy(s_neu.name, adresse, sizeof s_neu.name);
    s_neu.port = port && atoi(port) > 0 && atoi(port) < 65536 ? atoi(port) : 22;
    if (at && z[0]) {
        benutzer_da(z);
        return;
    }
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = s_neu.adresse, .hinweis = "Benutzer auf diesem Server", .knopf = "Speichern", .mindestens = 1,
                                          .hoechstens = 32, .leiste = UI_TERMINAL, .fertig = benutzer_da }));
    ui_tastatur_gross(false);
}

static void neuer(lv_event_t *e)
{
    if (sys_server_anzahl() >= SYS_SERVER_MAX) {
        ui_hinweis("Mehr als 12 Server passen nicht");
        return;
    }
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Neuer Server", .hinweis = "Adresse, oder gleich benutzer@adresse:port", .knopf = "Weiter", .mindestens = 1,
                                          .hoechstens = 100, .leiste = UI_TERMINAL, .fertig = adresse_da }));
    ui_tastatur_gross(false);
}

/* ---- Eigener Schlüssel ---- */

static void schluessel_zeigen(void);
static void schluessel_ja(void)
{
    if (!sys_schluessel_neu()) ui_hinweis("Der Schlüssel ließ sich nicht anlegen");
    schluessel_zeigen();
}
static void schluessel_neu(lv_event_t *e)
{
    char z[SYS_SCHLUESSEL_ZEILE];
    sys_schluessel_zeile(z, sizeof z);
    if (z[0]) ui_frage("Neuen Schlüssel anlegen?", "Der bisherige ist dann weg. Server, die ihn kennen, lassen das Display nicht mehr hinein.", "Neu anlegen", schluessel_ja);
    else schluessel_ja();
}
static void schluessel_datei(lv_event_t *e)
{
    char z[SYS_SCHLUESSEL_ZEILE + 1], p[80];
    sys_schluessel_zeile(z, SYS_SCHLUESSEL_ZEILE);
    strcat(z, "\n");
    snprintf(p, sizeof p, "%s/satinos.pub", sys_pfad_daten());
    ui_hinweis(sys_datei_schreiben(p, z, strlen(z)) ? "Liegt als satinos.pub im internen Speicher" : "Nicht gespeichert, Speicher voll?");
}
static void zurueck(lv_event_t *e) { seite(); }
static void schluessel_getippt(lv_event_t *e) { schluessel_zeigen(); }

static void schluessel_zeigen(void)
{
    char z[SYS_SCHLUESSEL_ZEILE];
    sys_schluessel_zeile(z, sizeof z);
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_TERMINAL);
    ui_kopf_zurueck(s, "Eigener Schlüssel", zurueck);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    lv_obj_t *t = ui_text(k, 142, 122, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE,
                          "Damit meldet sich das Display ohne Passwort an. Auf den Server gehört nur die Zeile unten, in die Datei ~/.ssh/authorized_keys. "
                          "Am einfachsten geht das so: einmal mit Passwort verbinden, dann im Terminal unter Befehle „Schlüssel auf diesem Server eintragen“.");
    lv_obj_set_width(t, 836);
    lv_obj_set_style_text_line_space(t, 4, 0);
    if (z[0]) {
        ui_flaeche(k, 142, 236, 836, 104, UI_FARBE_GRUND, LV_OPA_COVER, 20);
        lv_obj_t *l = ui_text(k, 162, 266, &ui_mono_16, UI_FARBE_TEXT, z);
        lv_obj_set_width(l, 800);
        lv_obj_t *w = ui_text(k, 142, 376, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE,
                              "Der geheime Teil bleibt auf dem Gerät und liegt dort unverschlüsselt. Ist das Display weg, die Zeile auf den Servern löschen.");
        lv_obj_set_width(w, 836);
        ui_knopf(k, 142, 508, 300, 60, 0, &ui_figtree_600_19, "Neu anlegen", schluessel_neu, NULL);
        ui_knopf(k, 454, 508, 524, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Zeile als Datei speichern", schluessel_datei, NULL);
    } else {
        ui_knopf(k, 142, 508, 836, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Schlüssel anlegen", schluessel_neu, NULL);
    }
    ui_seite_fertig(s);
    ui_zeigen(s);
}

/* ---- Befehle: eine Textdatei, eine Zeile je Befehl, auch im Browser zu ändern ---- */

#define BEFEHLE 60
static char *s_text, *s_befehl[BEFEHLE];
static int s_befehle;

static void befehle_pfad(char *p, size_t n) { snprintf(p, n, "%s/befehle.txt", sys_pfad_daten()); }

static void befehle_laden(void)
{
    char p[48];
    befehle_pfad(p, sizeof p);
    free(s_text);
    s_text = sys_datei_lesen(p, 8000, NULL);
    if (!s_text) s_text = strdup("uptime\ndf -h\nfree -h\ndocker ps\njournalctl -n 30 --no-pager\nsudo apt update && sudo apt upgrade\n");
    s_befehle = 0;
    char *rest = NULL;
    for (char *t = s_text ? strtok_r(s_text, "\r\n", &rest) : NULL; t && s_befehle < BEFEHLE; t = strtok_r(NULL, "\r\n", &rest)) s_befehl[s_befehle++] = t;
}

static void befehle_sichern(const char *neuer, int ohne)
{
    char p[48], *t = calloc(1, 8200);
    size_t n = 0;
    if (!t) return;
    for (int i = 0; i < s_befehle; i++) if (i != ohne && n < 8000) n += snprintf(t + n, 8200 - n, "%s\n", s_befehl[i]);
    if (neuer && n < 8000) n += snprintf(t + n, 8200 - n, "%s\n", neuer);
    befehle_pfad(p, sizeof p);
    if (!sys_datei_schreiben(p, t, LV_MIN(n, 8199))) ui_hinweis("Nicht gespeichert, Speicher voll?");
    free(t);
}

static void befehl_fuellen(int nr, ui_eintrag_t *z)
{
    if (!nr) {
        strcpy(z->titel, "Schlüssel auf diesem Server eintragen");
        strcpy(z->unter, "für die Anmeldung ohne Passwort");
        z->icon = &ui_icon_schloss;
        return;
    }
    strlcpy(z->titel, s_befehl[nr - 1], sizeof z->titel);
    z->icon = &ui_icon_play;
    z->aktion = &ui_icon_muell;
}

static void befehl_getippt(int nr, ui_teil_t teil)
{
    if (nr && teil == UI_AKTION) {
        befehle_sichern(NULL, nr - 1);
        ui_befehle();
        return;
    }
    if (nr) {
        sys_term_senden(s_befehl[nr - 1], strlen(s_befehl[nr - 1]));
    } else {
        char z[SYS_SCHLUESSEL_ZEILE], b[SYS_SCHLUESSEL_ZEILE + 160];
        sys_schluessel_zeile(z, sizeof z);
        if (!z[0] && sys_schluessel_neu()) sys_schluessel_zeile(z, sizeof z);
        if (!z[0]) return;
        snprintf(b, sizeof b, "mkdir -p ~/.ssh && chmod 700 ~/.ssh && echo '%s' >> ~/.ssh/authorized_keys && chmod 600 ~/.ssh/authorized_keys", z);
        sys_term_senden(b, strlen(b));
    }
    sys_term_senden("\r", 1);
    seite();
}

static void befehl_da(const char *t)
{
    if (t) {
        befehle_laden(); /* die Liste ist mit ihrer Seite verschwunden */
        befehle_sichern(t, -1);
    }
    ui_befehle();
}
static void befehl_neu(lv_event_t *e)
{
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Neuer Befehl", .hinweis = "Wird beim Antippen eingegeben und mit Enter abgeschickt", .knopf = "Speichern",
                                          .mindestens = 1, .hoechstens = 120, .leiste = UI_TERMINAL, .fertig = befehl_da }));
    ui_tastatur_gross(false);
}
static void befehle_weg(lv_event_t *e)
{
    free(s_text);
    s_text = NULL;
    s_befehle = 0;
}

void ui_befehle(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_TERMINAL);
    ui_kopf_zurueck(s, "Befehle", zurueck);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    lv_obj_t *alt = lv_screen_active();
    lv_obj_remove_event_cb(alt, befehle_weg); /* sonst nähme die alte Seite der neuen den Text weg */
    befehle_laden();
    lv_obj_t *l = ui_liste(k, 126, 96, 868, 400, 64, befehl_fuellen, befehl_getippt);
    ui_liste_anzahl(l, s_befehle + 1);
    ui_knopf(k, 142, 508, 836, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neuer Befehl", befehl_neu, NULL);
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, befehle_weg, LV_EVENT_DELETE, NULL);
    ui_zeigen(s);
}

/* ---- Auswahl ---- */

static void fuellen(int nr, ui_eintrag_t *z)
{
    sys_server_t v;
    z->aktiv = nr == s_wahl;
    if (!nr) {
        strcpy(z->titel, "Serielle Konsole");
        strcpy(z->unter, "Buchsen J2 und J10");
        z->icon = &ui_icon_serial;
    } else if (sys_server(nr - 1, &v)) {
        strlcpy(z->titel, v.name, sizeof z->titel);
        snprintf(z->unter, sizeof z->unter, "%s", v.benutzer);
        z->icon = &ui_icon_terminal;
    }
}

void ui_server_waehlen(int i)
{
    s_wahl = i + 1;
    seite();
}

static void gewaehlt(int nr, ui_teil_t teil)
{
    s_wahl = nr;
    ui_neu_zeichnen();
}

/* Name links, rechts ein Wert oder Bedienelement. Liefert die Mitte. */
static int zeile(lv_obj_t *r, int nr, const char *name, const char *wert, feld_t feld)
{
    const int y = 92 + nr * 66, m = y + 33;
    lv_obj_t *o = ui_flaeche(r, 426, y + 2, 570, 62, 0xFFFFFF, LV_OPA_TRANSP, 18);
    if (nr) ui_flaeche(r, 441, y, 540, 1, 0xFFFFFF, 26, 0);
    ui_text(o, 441, m, &ui_figtree_600_19, UI_FARBE_TEXT, name);
    if (!wert) return m;
    lv_obj_set_style_bg_opa(o, 20, LV_STATE_PRESSED);
    ui_text_rechts(o, 571, 380, m, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, wert);
    ui_icon(o, 972, m, &ui_icon_rechts, UI_FARBE_TEXT_LEISE);
    ui_bei_tipp(o, feld_aendern, (void *)(intptr_t)feld);
    return m;
}

static void baud_text(int w, char *z, size_t n) { snprintf(z, n, "%d", BAUD[w]); }
static void baud_neu(lv_event_t *e) { sys_wert_setzen("baud", (intptr_t)lv_event_get_param(e)); }
static void buchse_neu(lv_event_t *e)
{
    sys_wert_setzen("buchse", (intptr_t)lv_event_get_param(e));
    ui_neu_zeichnen();
}
static void ende_neu(lv_event_t *e) { sys_wert_setzen("zeilenende", (intptr_t)lv_event_get_param(e)); }

void ui_server_seite(lv_obj_t *s)
{
    static const char *const buchsen[] = { "J2", "J10" }, *const enden[] = { "CR", "LF", "CR LF" }, *const arten[] = { "Fragen", "Passwort", "Schlüssel" };
    ui_kopf(s, "Terminal");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    const int n = sys_server_anzahl();
    if (s_wahl < 0 || s_wahl > n) s_wahl = n ? 1 : 0;
    lv_obj_t *liste = ui_liste(l, 120, 94, 270, 402, 64, fuellen, gewaehlt);
    ui_liste_anzahl(liste, n + 1);
    ui_liste_zeigen(liste, s_wahl);
    ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, "Neuer Server", neuer, NULL);

    sys_server_t v;
    if (!s_wahl) {
        const int b = sys_wert("buchse", 0) == 1;
        ui_auswahl_rechts(r, RECHTS, zeile(r, 0, "Buchse", NULL, 0), buchsen, 2, b, buchse_neu);
        ui_schritte(r, RECHTS, zeile(r, 1, "Baud", NULL, 0), 260, LV_CLAMP(0, sys_wert("baud", 5), BAUDS - 1), 0, BAUDS - 1, 1, false, baud_text, baud_neu, NULL);
        ui_auswahl_rechts(r, RECHTS, zeile(r, 2, "Enter schickt", NULL, 0), enden, 3, sys_wert("zeilenende", 0), ende_neu);
        char z[260];
        snprintf(z, sizeof z, "%s, dazu GND. 8 Datenbits, keine Parität, 1 Stoppbit.\n\nDie Pins arbeiten mit 3,3 V. Geräte mit 5 V oder echtem RS-232 brauchen einen Pegelwandler.",
                 BOARD_BUCHSEN[b]);
        lv_obj_t *t = ui_text(r, 441, 322, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, z);
        lv_obj_set_width(t, 540);
        ui_knopf(r, 438, 508, 546, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Öffnen", verbinden, NULL);
    } else if (sys_server(s_wahl - 1, &v)) {
        char port[8];
        snprintf(port, sizeof port, "%d", v.port);
        zeile(r, 0, "Name", v.name, F_NAME);
        zeile(r, 1, "Adresse", v.adresse, F_ADRESSE);
        zeile(r, 2, "Port", port, F_PORT);
        zeile(r, 3, "Benutzer", v.benutzer, F_BENUTZER);
        ui_auswahl_rechts(r, RECHTS, zeile(r, 4, "Anmeldung", NULL, 0), arten, 3, LV_MIN(v.anmeldung, 2), anmeldung_neu);
        if (v.anmeldung == SYS_ANMELDUNG_PASSWORT) zeile(r, 5, "Passwort", v.passwort[0] ? "gespeichert" : "fehlt noch", F_PASSWORT);
        else if (v.anmeldung == SYS_ANMELDUNG_SCHLUESSEL) {
            const int m = zeile(r, 5, "Eigener Schlüssel", NULL, 0);
            ui_knopf(r, RECHTS - 140, m - 25, 140, 50, 0, &ui_figtree_600_17, "Anzeigen", schluessel_getippt, NULL);
        }
        ui_knopf(r, 438, 508, 170, 62, 0, &ui_figtree_600_19, "Löschen", loeschen, NULL);
        ui_knopf(r, 620, 508, 364, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Verbinden", verbinden, NULL);
        memset(&v, 0, sizeof v);
    }
    ui_seite_fertig(s);
}
