/* Suche über alles: Apps, Einstellungen, Werkzeuge, Aufgaben, Termine, Server, Notizen mit Inhalt und Dateinamen.
 * Das Verzeichnis entsteht beim Öffnen. Die Dateien kommen häppchenweise im Takt dazu, damit das Tippen nie stockt. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_server.h"
#include "sys_speicher.h"
#include "ui_intern.h"

enum { A_APP, A_EINSTELLUNG, A_WERKZEUG, A_AUFGABE, A_TERMIN, A_SERVER, A_NOTIZ, A_DATEI, A_ORDNER, A_WURZEL };
typedef struct {
    uint8_t art;
    bool sd;
    int16_t nr;
    uint32_t titel, rechts, such; /* Stellen in s_t. rechts ist bei Dateien der ganze Pfad. */
} fund_t;

#define EINTRAEGE 3000
#define TREFFER 200
#define TEXT_HOECHSTENS (2 << 20)
static fund_t *s_f;
static int s_anzahl, s_ordner;      /* s_ordner: so weit sind die Ordner gelesen */
static char *s_t;                   /* alle Texte hintereinander */
static size_t s_lang, s_platz;
static DIR *s_dir;
static int s_dir_nr;
static uint16_t s_treffer[TREFFER];
static int s_treffer_anzahl;
static char s_frage[130];
static bool s_tastatur = true, s_neues;
static uint32_t s_zuletzt;
static lv_obj_t *s_feld, *s_strich, *s_liste, *s_leer;

/* ---- Verzeichnis ---- */

static uint32_t text_dazu(const char *t, size_t n)
{
    if (s_lang + n + 1 > s_platz) {
        const size_t platz = LV_MAX(s_platz * 2, s_lang + n + 1);
        char *neu = platz > TEXT_HOECHSTENS ? NULL : realloc(s_t, platz);
        if (!neu) return 0; /* Stelle 0 ist immer leer */
        s_t = neu;
        s_platz = platz;
    }
    memcpy(s_t + s_lang, t, n);
    s_t[s_lang + n] = 0;
    s_lang += n + 1;
    return s_lang - n - 1;
}

/* Alles klein und ohne Punkte und Akzente. Wird nie länger als vorher. */
static void vereinfachen(char *t)
{
    static const char LATEIN[] = "aaaaaa\0ceeeeiiii\0nooooo\0ouuuuy"; /* ab À, 0 bleibt wie es ist */
    char *z = t;
    for (const uint8_t *p = (const uint8_t *)t; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') {
            *z++ = *p | 32;
        } else if (*p == 0xC3 && p[1]) {
            const int i = p[1] & 31;
            p++;
            if (*p == 0x9F) *z++ = 's', *z++ = 's';
            else if (i < (int)sizeof LATEIN - 1 && LATEIN[i]) *z++ = LATEIN[i];
            else *z++ = 0xC3, *z++ = *p;
        } else {
            *z++ = *p;
        }
    }
    *z = 0;
}

static fund_t *dazu(int art, int nr, const char *titel, const char *rechts, const char *auch)
{
    if (s_anzahl == EINTRAEGE) return NULL;
    fund_t *f = &s_f[s_anzahl];
    *f = (fund_t){ .art = art, .nr = nr, .titel = text_dazu(titel, strlen(titel)), .rechts = text_dazu(rechts, strlen(rechts)) };
    /* Titel, Zeilenende, dann alles andere. So erkennt die Suche, was im Titel steht. */
    const size_t n = strlen(titel), m = strlen(auch);
    char *such = malloc(n + m + 2);
    if (!such) return NULL;
    memcpy(such, titel, n);
    such[n] = '\n';
    memcpy(such + n + 1, auch, m + 1);
    vereinfachen(such);
    f->such = text_dazu(such, strlen(such));
    free(such);
    if (!f->such) return NULL;
    s_anzahl++;
    return f;
}

static void festes(void)
{
    static const struct { uint8_t app; const char *auch; } AUCH[] = {
        { UI_UHR, "wecker alarm timer stoppuhr weltuhr" }, { UI_KALENDER, "termine datum" }, { UI_AUFGABEN, "todo liste erledigen" }, { UI_NOTIZEN, "text schreiben" },
        { UI_MUSIK, "mp3 lieder abspielen" }, { UI_REKORDER, "aufnahme mikrofon" }, { UI_DATEIEN, "ordner sd-karte" },
        { UI_PC, "windows computer bildschirm monitor cpu gpu auslastung usb" }, { UI_TERMINAL, "ssh seriell uart konsole server" }, { UI_TOOLS, "werkzeuge" }, { UI_MITTEILUNGEN, "nachrichten hinweise" },
    };
    for (int b = 0; b < UI_BEREICHE; b++) {
        const ui_app_t *a = ui_app(b);
        const char *auch = "";
        for (size_t i = 0; i < sizeof AUCH / sizeof *AUCH; i++) if (AUCH[i].app == b) auch = AUCH[i].auch;
        if (a) dazu(A_APP, b, a->name, "App", auch);
    }
    char z[200];
    const ui_einstellung_t *e;
    for (int i = 0; (e = ui_einstellung(i)); i++) {
        const bool selbst = !strcmp(e->name, e->bereich);
        char auch[200];
        snprintf(z, sizeof z, "%s", selbst ? "Einstellungen" : e->bereich);
        snprintf(auch, sizeof auch, "%s %s", e->bereich, e->auch);
        dazu(A_EINSTELLUNG, i, e->name, z, auch);
    }
    const ui_werkzeug_t *w;
    for (int i = 0; (w = ui_werkzeug_nr(i)); i++) dazu(A_WERKZEUG, i, w->name, "Tools", w->was);
    ui_eintrag_t t = { 0 };
    for (int i = 0; ui_aufgabe(i, &t); i++) dazu(A_AUFGABE, i, t.titel, t.rechts, "");
    for (int i = 0; ui_termin(i, &t); i++) dazu(A_TERMIN, i, t.titel, t.rechts, t.rechts);
    sys_server_t v;
    for (int i = 0; sys_server(i, &v); i++) dazu(A_SERVER, i, v.name, "Server", v.adresse);
    memset(&v, 0, sizeof v);
    for (int sd = 0; sd < 2; sd++) {
        fund_t *f = (sd ? sys_sd_da() : sys_daten_da()) ? dazu(A_WURZEL, 0, "", "", "") : NULL;
        if (f) f->sd = sd;
    }
}

static const char *wurzel(bool sd) { return sd ? sys_pfad_sd() : sys_pfad_daten(); }

static void notiz_dazu(const char *pfad, int nr)
{
    char ganz[400], titel[136];
    snprintf(ganz, sizeof ganz, "%s%s", wurzel(false), pfad);
    char *t = sys_datei_lesen(ganz, 32 * 1024, NULL);
    if (!t) return;
    strlcpy(titel, t, sizeof titel);
    titel[strcspn(titel, "\n")] = 0;
    dazu(A_NOTIZ, nr, titel[0] ? titel : "Ohne Titel", "Notiz", t);
    free(t);
}

/* Ein Eintrag aus dem Ordner, der gerade an der Reihe ist. false, wenn alles gelesen ist. */
static bool naechste_datei(void)
{
    char p[360];
    if (!s_dir) {
        while (s_ordner < s_anzahl && s_f[s_ordner].art < A_ORDNER) s_ordner++;
        if (s_ordner == s_anzahl) return false;
        s_dir_nr = s_ordner++;
        snprintf(p, sizeof p, "%s%s", wurzel(s_f[s_dir_nr].sd), s_t + s_f[s_dir_nr].rechts);
        s_dir = opendir(p);
        return true;
    }
    const struct dirent *e = readdir(s_dir);
    if (!e) {
        closedir(s_dir);
        s_dir = NULL;
        return true;
    }
    if (e->d_name[0] == '.' || !strcmp(e->d_name, "System Volume Information")) return true;
    const bool sd = s_f[s_dir_nr].sd, ordner = e->d_type == DT_DIR;
    /* Der Pfad muss auch in die Dateien-App passen */
    if (snprintf(p, 256, "%s/%s", s_t + s_f[s_dir_nr].rechts, e->d_name) >= 256) return true;
    int nr;
    if (!sd && !ordner && sscanf(p, "/notizen/%d.txt", &nr) == 1) {
        notiz_dazu(p, nr);
    } else if (sd || strcmp(p, "/notizen") || !ordner) {
        fund_t *f = dazu(ordner ? A_ORDNER : A_DATEI, 0, e->d_name, p, "");
        if (f) f->sd = sd;
    } else {
        dazu(A_WURZEL, 0, "", p, ""); /* der Ordner der Notizen selbst soll nicht auftauchen */
    }
    s_neues = true;
    return s_anzahl < EINTRAEGE;
}

static void verzeichnis_weg(void)
{
    if (s_dir) closedir(s_dir);
    s_dir = NULL;
    free(s_f);
    free(s_t);
    s_f = NULL;
    s_t = NULL;
    s_anzahl = s_ordner = s_treffer_anzahl = 0;
    s_lang = s_platz = 0;
}

static bool verzeichnis_neu(void)
{
    verzeichnis_weg();
    s_f = calloc(EINTRAEGE, sizeof *s_f);
    s_t = malloc(s_platz = 128 * 1024);
    if (!s_f || !s_t) {
        verzeichnis_weg();
        return false;
    }
    s_t[0] = 0;
    s_lang = 1;
    festes();
    return true;
}

/* ---- Suchen ---- */

/* 0 Titel beginnt so, 1 ein Wort im Titel beginnt so, 2 irgendwo im Titel, 3 im Rest, -1 gar nicht */
static int rang(const char *such, const char *ganz, char *const *wort, int worte)
{
    const char *ende = strchr(such, '\n'), *erstes = NULL;
    for (int i = 0; i < worte; i++) {
        const char *p = strstr(such, wort[i]);
        if (!p) return -1;
        if (!i) erstes = p;
    }
    if (!strncmp(such, ganz, strlen(ganz))) return 0;
    if (erstes > ende) return 3;
    return erstes == such || strchr(" -_./", erstes[-1]) ? 1 : 2;
}

static void suchen(void)
{
    char ganz[130], z[130], *wort[8], *rest = NULL;
    int worte = 0;
    strlcpy(ganz, s_frage, sizeof ganz);
    vereinfachen(ganz);
    strcpy(z, ganz);
    for (char *w = strtok_r(z, " ", &rest); w && worte < 8; w = strtok_r(NULL, " ", &rest)) wort[worte++] = w;
    s_treffer_anzahl = 0;
    for (int r = 0; r < 4 && worte; r++) {
        for (int i = 0; i < s_anzahl && s_treffer_anzahl < TREFFER; i++) {
            if (s_f[i].art != A_WURZEL && rang(s_t + s_f[i].such, ganz, wort, worte) == r) s_treffer[s_treffer_anzahl++] = i;
        }
    }
    s_neues = false;
    s_zuletzt = lv_tick_get();
    ui_liste_anzahl(s_liste, s_treffer_anzahl);
    lv_obj_set_flag(s_leer, LV_OBJ_FLAG_HIDDEN, s_treffer_anzahl);
    const bool laeuft = s_dir || s_ordner < s_anzahl;
    ui_text_setzen(s_leer, !worte ? "Apps, Einstellungen, Notizen, Termine, Aufgaben, Server, Dateien" : laeuft ? "Sucht noch in den Dateien" : "Nichts gefunden");
}

static void takt(lv_timer_t *t)
{
    if (!s_f) return;
    const uint32_t los = lv_tick_get();
    while (lv_tick_elaps(los) < 6) {
        if (naechste_datei()) continue;
        s_ordner = s_anzahl; /* auch wenn kein Platz mehr war */
        if (s_dir) closedir(s_dir);
        s_dir = NULL;
        s_neues = true;
        lv_timer_pause(t);
        break;
    }
    if (s_frage[0] && s_neues && (lv_tick_elaps(s_zuletzt) > 400 || s_ordner == s_anzahl)) suchen();
}

/* ---- Seite ---- */

static void fuellen(int nr, ui_eintrag_t *z)
{
    static const lv_image_dsc_t *const ICON[] = { [A_EINSTELLUNG] = &ui_icon_gear, [A_AUFGABE] = &ui_icon_todo, [A_TERMIN] = &ui_icon_cal,
                                                  [A_SERVER] = &ui_icon_terminal, [A_NOTIZ] = &ui_icon_note, [A_DATEI] = &ui_icon_sd, [A_ORDNER] = &ui_icon_file };
    const fund_t *f = &s_f[s_treffer[nr]];
    strlcpy(z->titel, s_t + f->titel, sizeof z->titel);
    if (f->art == A_APP) {
        z->icon = ui_app(f->nr)->icon;
        z->farbe = ui_app(f->nr)->farbe;
    } else if (f->art == A_WERKZEUG) {
        z->icon = &ui_icon_tools;
        z->farbe = UI_AKZENT_TOOLS;
    } else {
        z->icon = ICON[f->art];
        z->farbe = UI_FARBE_TEXT_LEISE;
    }
    if (f->art < A_DATEI) {
        strlcpy(z->rechts, s_t + f->rechts, sizeof z->rechts);
        return;
    }
    /* Bei Dateien der Ordner, in dem sie liegen */
    const char *p = s_t + f->rechts, *ende = strrchr(p, '/'), *vor = ende;
    while (vor > p && vor[-1] != '/') vor--;
    if (ende > p && ende - vor < 36) snprintf(z->rechts, sizeof z->rechts, "%.*s", (int)(ende - vor), vor);
    else strcpy(z->rechts, ende > p ? "Ordner" : f->sd ? "SD-Karte" : "Intern");
}

static void getippt(int nr, ui_teil_t teil)
{
    const fund_t f = s_f[s_treffer[nr]];
    char p[256];
    switch (f.art) {
    case A_APP:
        if (f.nr == UI_TOOLS) ui_werkzeug(NULL);
        else ui_oeffnen(f.nr);
        break;
    case A_EINSTELLUNG: ui_einstellung_oeffnen(f.nr); break;
    case A_WERKZEUG: ui_werkzeug(ui_werkzeug_nr(f.nr)); break;
    case A_AUFGABE: ui_oeffnen(UI_AUFGABEN); break;
    case A_TERMIN: ui_termin_oeffnen(f.nr); break;
    case A_SERVER: ui_server_waehlen(f.nr); break;
    case A_NOTIZ: ui_notiz_oeffnen(f.nr); break;
    default:
        strlcpy(p, s_t + f.rechts, sizeof p);
        if (f.art == A_DATEI && sys_bild_name(p)) {
            char voll[SYS_PFAD];
            snprintf(voll, sizeof voll, "%s%s", f.sd ? sys_pfad_sd() : sys_pfad_daten(), p);
            ui_foto_oeffnen(f.sd, p);
            if (ui_offen() == UI_FOTOS) break;
        }
        ui_datei_oeffnen(f.sd, p, f.art == A_ORDNER);
        break;
    }
}

static void frage_zeigen(void)
{
    lv_label_set_text(s_feld, s_frage[0] ? s_frage : "Suchen");
    lv_obj_set_style_text_color(s_feld, lv_color_hex(s_frage[0] ? UI_FARBE_TEXT : UI_FARBE_TEXT_LEISE), 0);
    const int b = s_frage[0] ? ui_textbreite(s_frage, &ui_figtree_400_20) : 0, x = LV_MIN(0, 700 - b);
    lv_obj_set_x(s_feld, b ? x : 8); /* der Platzhalter macht der Schreibmarke Platz */
    lv_obj_set_x(s_strich, x + b + (b ? 2 : 0));
}

static void umschalten(bool tastatur)
{
    s_tastatur = tastatur;
    ui_neu_zeichnen();
}

static void taste(const char *z)
{
    int n = strlen(s_frage);
    if (*z == '\n') {
        umschalten(false);
        return;
    }
    if (*z == '\b') {
        if (!n) return;
        do n--; while (n && ((uint8_t)s_frage[n] & 0xC0) == 0x80);
        s_frage[n] = 0;
    } else {
        if (n + strlen(z) > 100) return;
        strcpy(s_frage + n, z);
    }
    frage_zeigen();
    suchen();
    lv_obj_scroll_to_y(s_liste, 0, LV_ANIM_OFF);
}

static void leeren(lv_event_t *e)
{
    if (!s_frage[0]) {
        ui_oeffnen(UI_APPS);
        return;
    }
    s_frage[0] = 0;
    umschalten(true);
}
static void feld_getippt(lv_event_t *e) { if (!s_tastatur) umschalten(true); }

static void weg(lv_event_t *e)
{
    if (ui_offen() != UI_SUCHE) verzeichnis_weg(); /* beim Umschalten der Tastatur bleibt es */
}

static void lupe(lv_event_t *e)
{
    s_frage[0] = 0;
    s_tastatur = true;
    ui_oeffnen(UI_SUCHE);
}
void ui_suchknopf(lv_obj_t *s) { lv_obj_set_ext_click_area(ui_iconknopf(s, 866, 42, 48, 0, &ui_icon_lupe, lupe, NULL), 8); }

lv_obj_t *ui_suche(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_SUCHE);
    lv_obj_t *k = ui_glas(s, 112, 16, 896, s_tastatur ? 260 : 568, 30);
    lv_obj_t *f = ui_flaeche(k, 126, 26, 796, 52, 0xFFFFFF, 18, 20);
    ui_icon(f, 154, 52, &ui_icon_lupe, UI_FARBE_TEXT_LEISE);
    lv_obj_t *fenster = ui_flaeche(f, 182, 34, 720, 36, 0, LV_OPA_TRANSP, 0);
    s_feld = ui_text(fenster, 182, 52, &ui_figtree_400_20, UI_FARBE_TEXT, "");
    s_strich = ui_flaeche(fenster, 182, 40, 3, 23, UI_AKZENT_SYSTEM, s_tastatur ? LV_OPA_COVER : LV_OPA_TRANSP, 2);
    ui_bei_tipp(f, feld_getippt, NULL);
    ui_iconknopf(k, 964, 52, 52, 0, &ui_icon_x, leeren, NULL);
    s_liste = ui_liste(k, 120, 84, 880, s_tastatur ? 188 : 494, 48, fuellen, getippt);
    s_leer = ui_text(k, 142, 116, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
    if (s_tastatur) ui_tastatur(s, "Suchen", taste);
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    if (!s_f && !verzeichnis_neu()) {
        ui_text_setzen(s_leer, "Zu wenig Speicher für die Suche");
        return s;
    }
    frage_zeigen();
    suchen();
    ui_seite_takt(s, takt, 20);
    return s;
}
