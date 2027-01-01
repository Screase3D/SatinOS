/* Dateien im internen Speicher und auf der SD-Karte */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "sys_speicher.h"
#include "sys_ton.h"
#include "ui_intern.h"

#define EINTRAEGE 400
typedef struct { char name[96]; uint32_t groesse; bool ordner; } datei_t;
static datei_t *s_d;
static int s_anzahl, s_platz, s_wahl = -1;  /* s_wahl zeigt rechts die Datei statt der Liste */
static bool s_sd, s_text;
static char s_pfad[256];                    /* ab der Wurzel, ohne / am Ende */

static const char *wurzel(void) { return s_sd ? sys_pfad_sd() : sys_pfad_daten(); }
static bool ganz(char *z, size_t n, const char *name)
{
    return snprintf(z, n, "%s%s%s%s", wurzel(), s_pfad, name ? "/" : "", name ? name : "") < (int)n;
}
static void neu(void) { ui_zeigen(ui_dateien()); }

static int ordnen(const void *a, const void *b)
{
    const datei_t *x = a, *y = b;
    return x->ordner != y->ordner ? y->ordner - x->ordner : strcasecmp(x->name, y->name);
}

static void einlesen(void)
{
    char p[360];
    s_anzahl = 0;
    DIR *d = ganz(p, sizeof p, NULL) ? opendir(p) : NULL;
    for (struct dirent *e; d && (e = readdir(d)) && s_anzahl < EINTRAEGE;) {
        if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof s_d->name || !strcmp(e->d_name, "System Volume Information")) continue;
        if (s_anzahl == s_platz) {
            datei_t *mehr = realloc(s_d, (s_platz + 40) * sizeof *mehr);
            if (!mehr) break;
            s_d = mehr;
            s_platz += 40;
        }
        datei_t *z = &s_d[s_anzahl++];
        strcpy(z->name, e->d_name);
        z->ordner = e->d_type == DT_DIR;
        struct stat st;
        z->groesse = !z->ordner && ganz(p, sizeof p, z->name) && !stat(p, &st) ? st.st_size : 0;
    }
    if (d) closedir(d);
    if (s_anzahl) qsort(s_d, s_anzahl, sizeof *s_d, ordnen);
}

static bool endet(const char *name, const char *liste)
{
    const char *p = strrchr(name, '.');
    char z[12];
    if (!p || strlen(p) > 8) return false;
    snprintf(z, sizeof z, "%s ", p);
    for (char *c = z; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    return strstr(liste, z);
}
static bool ist_ton(const char *n) { return endet(n, ".mp3 .wav "); }
static bool ist_text(const char *n) { return endet(n, ".txt .md .csv .log .ini .json .xml .yml .yaml .gcode .cfg .c .h .py "); }

/* ---- Liste ---- */

static void fuellen(int nr, ui_eintrag_t *z)
{
    if (s_pfad[0] && !nr--) {
        strcpy(z->titel, "Zurück");
        z->icon = &ui_icon_links;
        return;
    }
    const datei_t *d = &s_d[nr];
    strlcpy(z->titel, d->name, sizeof z->titel);
    z->icon = d->ordner ? &ui_icon_file : ist_ton(d->name) ? &ui_icon_music : &ui_icon_note;
    z->farbe = d->ordner ? UI_AKZENT_BILDSCHIRM : ist_ton(d->name) ? UI_PINK : UI_FARBE_TEXT_LEISE;
    if (!d->ordner) ui_groesse_text(d->groesse, z->rechts, sizeof z->rechts);
}

static void getippt(int nr, ui_teil_t teil)
{
    if (s_pfad[0] && !nr--) {
        *strrchr(s_pfad, '/') = 0;
    } else if (!s_d[nr].ordner) {
        s_wahl = nr;
        s_text = false;
    } else if (strlen(s_pfad) + strlen(s_d[nr].name) + 2 < sizeof s_pfad) {
        strcat(s_pfad, "/");
        strcat(s_pfad, s_d[nr].name);
    }
    neu();
}

/* ---- Eine Datei ---- */

static void fertig(lv_event_t *e)
{
    if (s_text) s_text = false;
    else s_wahl = -1;
    neu();
}

static void oeffnen(lv_event_t *e)
{
    char p[360];
    if (!ganz(p, sizeof p, s_d[s_wahl].name)) return;
    if (ist_ton(s_d[s_wahl].name)) {
        sys_musik_datei(p);
        ui_oeffnen(UI_MUSIK);
    } else {
        s_text = true;
        neu();
    }
}

static void loeschen_ja(void)
{
    char p[360];
    if (ui_offen() != UI_DATEIEN || s_wahl < 0 || !ganz(p, sizeof p, s_d[s_wahl].name)) return;
    if (!sys_datei_loeschen(p)) ui_hinweis("Löschen hat nicht geklappt");
    s_wahl = -1;
    neu();
}
static void loeschen(lv_event_t *e) { ui_frage("Datei löschen?", s_d[s_wahl].name, "Löschen", loeschen_ja); }

static void umbenannt(const char *text)
{
    char von[360], nach[360];
    struct stat st;
    if (text && strpbrk(text, "/\\:*?\"<>|")) {
        ui_hinweis("Der Name enthält ein Zeichen, das nicht erlaubt ist");
    } else if (text && strcmp(text, s_d[s_wahl].name) && ganz(von, sizeof von, s_d[s_wahl].name) && ganz(nach, sizeof nach, text)) {
        if (!stat(nach, &st) && strcasecmp(text, s_d[s_wahl].name)) ui_hinweis("Eine Datei mit diesem Namen gibt es schon");
        else if (rename(von, nach)) ui_hinweis("Umbenennen hat nicht geklappt");
        else s_wahl = -1;
    }
    ui_oeffnen(UI_DATEIEN);
}
static void umbenennen(lv_event_t *e)
{
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = "Umbenennen", .hinweis = "Neuer Name mit Endung", .vorgabe = s_d[s_wahl].name, .knopf = "Umbenennen",
                                          .mindestens = 1, .hoechstens = 60, .leiste = UI_APPS, .fertig = umbenannt }));
}

static void kopieren(lv_event_t *e)
{
    char von[360], nach[360];
    struct stat st;
    uint64_t belegt, gesamt;
    const datei_t *d = &s_d[s_wahl];
    if (!ganz(von, sizeof von, d->name)) return;
    if (!sys_speicher_platz(!s_sd, &belegt, &gesamt) || gesamt - belegt < d->groesse + 65536) {
        ui_hinweis("Am Ziel ist nicht genug Platz");
        return;
    }
    snprintf(nach, sizeof nach, "%s/%s", s_sd ? sys_pfad_daten() : sys_pfad_sd(), d->name);
    if (!stat(nach, &st)) ui_hinweis("Die Datei liegt dort schon");
    else ui_hinweis(sys_speicher_arbeit(SYS_KOPIEREN, von, nach) ? "Wird kopiert" : "Es wird noch etwas anderes kopiert");
}

static void datei(lv_obj_t *r)
{
    const datei_t *d = &s_d[s_wahl];
    char p[360], z[64];
    ganz(p, sizeof p, d->name);
    if (s_text) {
        char *text = sys_datei_lesen(p, 24 * 1024, NULL);
        lv_obj_t *f = ui_rollfeld(r, 436, 100, 556, 396);
        lv_obj_t *t = ui_text(f, 436, 112, &ui_figtree_400_17, UI_FARBE_TEXT, text ? text : "Lässt sich nicht lesen");
        lv_obj_set_width(t, 546);
        free(text);
        ui_knopf(r, 436, 508, 200, 62, 0, &ui_figtree_600_19, "Zurück", fertig, NULL);
        return;
    }
    ui_icon(r, 462, 128, ist_ton(d->name) ? &ui_icon_music : &ui_icon_note, UI_AKZENT_SYSTEM);
    ui_text_breite(r, 490, 496, 128, &ui_figtree_600_22, UI_FARBE_TEXT, d->name, LV_TEXT_ALIGN_LEFT);
    struct stat st;
    ui_groesse_text(d->groesse, z, sizeof z);
    if (!stat(p, &st) && st.st_mtime > 1700000000) {
        struct tm t;
        localtime_r(&st.st_mtime, &t);
        const int n = strlen(z);
        snprintf(z + n, sizeof z - n, ", geändert am %d. %s %d", t.tm_mday, UI_MONATE[t.tm_mon], t.tm_year + 1900);
    }
    ui_text(r, 490, 158, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, z);
    int y = 200;
    if (ist_ton(d->name) || ist_text(d->name)) {
        ui_knopf(r, 444, y, 536, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, ist_ton(d->name) ? "Abspielen" : "Ansehen", oeffnen, NULL);
        y += 74;
    }
    ui_knopf(r, 444, y, 536, 62, 0, &ui_figtree_600_19, "Umbenennen", umbenennen, NULL);
    if (s_sd ? sys_daten_da() : sys_sd_da()) {
        ui_knopf(r, 444, y += 74, 536, 62, 0, &ui_figtree_600_19, s_sd ? "In den internen Speicher kopieren" : "Auf die SD-Karte kopieren", kopieren, NULL);
    }
    ui_knopf(r, 444, y + 74, 536, 62, 0, &ui_figtree_600_19, "Löschen", loeschen, NULL);
    ui_knopf(r, 436, 508, 200, 62, 0, &ui_figtree_600_19, "Zurück", fertig, NULL);
}

/* ---- Links ---- */

static void ort(lv_event_t *e)
{
    s_sd = lv_event_get_user_data(e);
    s_pfad[0] = 0;
    s_wahl = -1;
    if (s_sd) sys_sd_suchen();
    neu();
}

static void auswerfen(lv_event_t *e)
{
    sys_musik_aus();
    sys_sd_auswerfen();
    s_sd = false;
    s_pfad[0] = 0;
    s_wahl = -1;
    neu();
    ui_hinweis("Die Karte darf jetzt heraus");
}

static void orte(lv_obj_t *l)
{
    static const char *const namen[] = { "Intern", "SD-Karte" };
    for (int i = 0; i < 2; i++) {
        const bool an = i == s_sd;
        const int y = 96 + i * 108;
        uint64_t belegt = 0, gesamt = 0;
        const bool da = sys_speicher_platz(i, &belegt, &gesamt);
        const uint32_t f = an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT;
        lv_obj_t *k = ui_flaeche(l, 124, y, 262, 98, an ? UI_AKZENT_SYSTEM : 0xFFFFFF, an ? LV_OPA_COVER : 18, 22);
        if (!an) lv_obj_set_style_bg_opa(k, 56, LV_STATE_PRESSED);
        ui_icon(k, 152, y + 28, i ? &ui_icon_sd : &ui_icon_chip, f);
        ui_text(k, 176, y + 28, &ui_figtree_600_19, f, namen[i]);
        char z[64], a[16], b[16];
        ui_groesse_text(gesamt - belegt, a, sizeof a);
        ui_groesse_text(gesamt, b, sizeof b);
        snprintf(z, sizeof z, "%s von %s frei", a, b);
        ui_text(k, 142, y + 56, &ui_figtree_400_16, an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT_LEISE, da ? z : i ? "nicht eingelegt" : "nicht verfügbar");
        if (da) ui_balken(k, 142, y + 76, 226, 8, f, gesamt ? belegt * 100 / gesamt : 0);
        ui_bei_tipp(k, ort, (void *)(intptr_t)i);
    }
    if (sys_sd_da()) ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, "SD-Karte auswerfen", auswerfen, NULL);
}

static void weg(lv_event_t *e)
{
    /* Beim Wechsel innerhalb der App hat die neue Seite die Liste schon neu gefüllt */
    if (ui_offen() == UI_DATEIEN) return;
    free(s_d);
    s_d = NULL;
    s_anzahl = s_platz = 0;
    s_wahl = -1;
}

void ui_datei_oeffnen(bool sd, const char *pfad, bool ordner)
{
    const char *name = strrchr(pfad, '/');
    s_sd = sd;
    s_text = false;
    s_wahl = -1;
    strlcpy(s_pfad, pfad, sizeof s_pfad);
    if (!ordner && name && name - pfad < (int)sizeof s_pfad) {
        s_pfad[name - pfad] = 0;
        einlesen();
        for (int i = 0; i < s_anzahl; i++) if (!strcmp(s_d[i].name, name + 1)) s_wahl = i;
    }
    ui_oeffnen(UI_DATEIEN);
}

lv_obj_t *ui_dateien(void)
{
    if (s_sd && !sys_sd_da()) s_sd = false, s_pfad[0] = 0, s_wahl = -1;
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_DATEIEN);
    ui_kopf(s, "Dateien");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    orte(l);
    if (s_wahl < 0 || !s_d) {
        s_wahl = -1;
        einlesen();
        ui_text_breite(r, 440, 540, 112, &ui_figtree_600_17, UI_FARBE_TEXT_LEISE, s_pfad[0] ? s_pfad + 1 : s_sd ? "SD-Karte" : "Intern", LV_TEXT_ALIGN_LEFT);
        lv_obj_t *liste = ui_liste(r, 424, 132, 574, 442, 54, fuellen, getippt);
        ui_liste_anzahl(liste, s_anzahl + (s_pfad[0] != 0));
        if (!s_anzahl && !s_pfad[0]) ui_text(r, 444, 156, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Hier liegt noch nichts");
    } else {
        datei(r);
    }
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}
