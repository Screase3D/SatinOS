/* Dateien im internen Speicher und auf der SD-Karte */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "ui_intern.h"

#define EINTRAEGE 1000
typedef struct { char name[200]; uint32_t groesse, zeit; bool ordner, an; } datei_t;
static datei_t *s_d;
static int s_anzahl, s_platz, s_wahl = -1;  /* s_wahl zeigt rechts die Datei statt der Liste */
static bool s_sd, s_text, s_aussuchen;      /* s_aussuchen: Antippen wählt aus */
static char s_pfad[256];                    /* ab der Wurzel, ohne / am Ende */
static char *s_ablage;                      /* Pfade wie für sys_speicher_arbeit() */
static int s_ablage_anzahl;
static sys_arbeit_t s_ablage_was;

enum { NACH_NAME, NACH_ZEIT, NACH_GROESSE };
static int s_ordnung;

static const char *wurzel(void) { return s_sd ? sys_pfad_sd() : sys_pfad_daten(); }
static bool ganz(char *z, size_t n, const char *name)
{
    strlcpy(z, wurzel(), n);
    size_t l = strlcat(z, s_pfad, n);
    if (name) strlcat(z, "/", n), l = strlcat(z, name, n);
    return l < n;
}
static void neu(void) { ui_neu_zeichnen(); }

static int ordnen(const void *a, const void *b)
{
    const datei_t *x = a, *y = b;
    if (x->ordner != y->ordner) return y->ordner - x->ordner;
    const uint32_t v = s_ordnung == NACH_ZEIT ? x->zeit : x->groesse, w = s_ordnung == NACH_ZEIT ? y->zeit : y->groesse;
    if (s_ordnung != NACH_NAME && v != w) return v < w ? 1 : -1;
    return strcasecmp(x->name, y->name);
}

static void einlesen(void)
{
    char p[SYS_PFAD];
    s_anzahl = 0;
    DIR *d = ganz(p, sizeof p, NULL) ? opendir(p) : NULL;
    for (struct dirent *e; d && (e = readdir(d)) && s_anzahl < EINTRAEGE;) {
        if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof s_d->name || !strcmp(e->d_name, "System Volume Information")) continue;
        if (s_anzahl == s_platz) {
            datei_t *mehr = realloc(s_d, (s_platz * 2 + 40) * sizeof *mehr);
            if (!mehr) break;
            s_d = mehr;
            s_platz = s_platz * 2 + 40;
        }
        datei_t *z = &s_d[s_anzahl++];
        memset(z, 0, sizeof *z);
        strcpy(z->name, e->d_name);
        z->ordner = e->d_type == DT_DIR;
        struct stat st;
        if (ganz(p, sizeof p, z->name) && !stat(p, &st)) {
            z->groesse = z->ordner ? 0 : st.st_size;
            z->zeit = st.st_mtime;
        }
    }
    if (d) closedir(d);
    s_ordnung = sys_wert("dateien_nach", NACH_NAME);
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
static bool ist_text(const char *n) { return endet(n, ".txt .md .csv .log .ini .json .xml .yml .yaml .gcode .cfg .conf .sh .bat .html .css .js .c .h .cpp .ino .py "); }

static const lv_image_dsc_t *icon(const datei_t *d, uint32_t *farbe)
{
    const bool bild = sys_bild_name(d->name), ton = ist_ton(d->name);
    *farbe = d->ordner ? UI_AKZENT_BILDSCHIRM : bild ? UI_AKZENT_TOOLS : ton ? UI_PINK : UI_FARBE_TEXT_LEISE;
    return d->ordner ? &ui_icon_file : bild ? &ui_icon_photo : ton ? &ui_icon_music : &ui_icon_note;
}

/* ---- Auswahl und Ablage ---- */

static int ausgewaehlt(int *welche)
{
    int n = 0;
    for (int i = 0; i < s_anzahl; i++) if (s_d[i].an) n++, *welche = i;
    return n;
}

static void auswahl_ende(void)
{
    s_aussuchen = false;
    for (int i = 0; i < s_anzahl; i++) s_d[i].an = false;
}

/* Liste der ausgewählten Pfade, oder der einen offenen Datei */
static char *pfade(int *anzahl)
{
    char p[SYS_PFAD];
    size_t lang = 0;
    *anzahl = 0;
    for (int i = 0; i < s_anzahl; i++) if ((s_wahl < 0 ? s_d[i].an : i == s_wahl) && ganz(p, sizeof p, s_d[i].name)) lang += strlen(p) + 1;
    char *liste = lang ? calloc(1, lang + 1) : NULL, *z = liste;
    for (int i = 0; liste && i < s_anzahl; i++) {
        if (!(s_wahl < 0 ? s_d[i].an : i == s_wahl) || !ganz(p, sizeof p, s_d[i].name)) continue;
        strcpy(z, p);
        z += strlen(p) + 1;
        ++*anzahl;
    }
    return liste;
}

static void ablage_weg(void)
{
    free(s_ablage);
    s_ablage = NULL;
}

static void mitnehmen(lv_event_t *e)
{
    ablage_weg();
    s_ablage = pfade(&s_ablage_anzahl);
    if (!s_ablage) return;
    s_ablage_was = (intptr_t)lv_event_get_user_data(e);
    s_wahl = -1;
    auswahl_ende();
    neu();
    ui_hinweis("Zielordner öffnen und „Hier einfügen“ antippen");
}

/* Es geht nur eine Arbeit zugleich. Ablage und Auswahl bleiben dann stehen. */
static bool beschaeftigt(void)
{
    sys_arbeit_stand_t a;
    sys_speicher_stand(&a);
    if (a.laeuft) ui_hinweis("Erst muss die laufende Arbeit fertig sein");
    return a.laeuft;
}

static void einfuegen(lv_event_t *e)
{
    char ziel[SYS_PFAD];
    if (beschaeftigt() || !ganz(ziel, sizeof ziel, NULL)) return;
    char *liste = s_ablage;
    s_ablage = NULL; /* gehört jetzt der Arbeit */
    if (!sys_speicher_arbeit(s_ablage_was, liste, ziel)) ui_hinweis("Zu wenig Speicher");
    neu();
}
static void ablage_leeren(lv_event_t *e)
{
    ablage_weg();
    neu();
}

static void loeschen_ja(void)
{
    int n;
    if (ui_offen() != UI_DATEIEN || beschaeftigt()) return;
    if (!sys_speicher_arbeit(SYS_LOESCHEN, pfade(&n), NULL)) ui_hinweis("Zu wenig Speicher");
    s_wahl = -1;
    auswahl_ende();
    neu();
}
static void loeschen(lv_event_t *e)
{
    static char z[260];
    int i = s_wahl;
    const int n = s_wahl >= 0 ? 1 : ausgewaehlt(&i);
    if (!n) {
        ui_hinweis("Erst etwas auswählen");
        return;
    }
    if (n == 1) snprintf(z, sizeof z, "%s%s", s_d[i].name, s_d[i].ordner ? " samt allem, was darin liegt" : "");
    else snprintf(z, sizeof z, "%d Dateien oder Ordner. Sie lassen sich nicht wiederherstellen.", n);
    ui_frage(n > 1 ? "Alles löschen?" : s_d[i].ordner ? "Ordner löschen?" : "Datei löschen?", z, "Löschen", loeschen_ja);
}

static void mitnehmen_mehrere(lv_event_t *e)
{
    int i;
    if (ausgewaehlt(&i)) mitnehmen(e);
    else ui_hinweis("Erst etwas auswählen");
}

/* Name für neue Ordner und beim Umbenennen. Liefert false und sagt warum, wenn er nicht geht. */
static bool name_frei(const char *name, const char *alt, char *pfad, size_t platz)
{
    struct stat st;
    if (strpbrk(name, "/\\:*?\"<>|")) ui_hinweis("Der Name enthält ein Zeichen, das nicht erlaubt ist");
    else if (name[0] == '.' || name[strlen(name) - 1] == '.' || name[strlen(name) - 1] == ' ') ui_hinweis("Der Name darf nicht mit einem Punkt beginnen oder enden");
    else if (!ganz(pfad, platz, name) || strlen(name) >= sizeof s_d->name) ui_hinweis("Der Name ist zu lang");
    else if (!stat(pfad, &st) && (!alt || strcasecmp(name, alt))) ui_hinweis("Diesen Namen gibt es hier schon");
    else return true;
    return false;
}

static int s_benennen;
static void weg(lv_event_t *e);
static void eingeben(const ui_eingabe_t *e)
{
    lv_obj_t *s = ui_eingabe(e);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL); /* falls es von hier aus woanders hingeht */
    ui_zeigen(s);
}
static void umbenannt(const char *text)
{
    char von[SYS_PFAD], nach[SYS_PFAD];
    const char *alt = s_benennen < s_anzahl ? s_d[s_benennen].name : NULL;
    if (text && alt && strcmp(text, alt) && name_frei(text, alt, nach, sizeof nach) && ganz(von, sizeof von, alt)) {
        if (rename(von, nach)) ui_hinweis("Umbenennen hat nicht geklappt");
        s_wahl = -1;
        auswahl_ende();
    }
    ui_oeffnen(UI_DATEIEN);
}
static void umbenennen(lv_event_t *e)
{
    int i = s_wahl;
    if (s_wahl < 0 && ausgewaehlt(&i) != 1) {
        ui_hinweis("Umbenennen geht mit genau einem Eintrag");
        return;
    }
    s_benennen = i;
    eingeben(&(ui_eingabe_t){ .titel = "Umbenennen", .hinweis = s_d[i].ordner ? "Neuer Name" : "Neuer Name mit Endung", .vorgabe = s_d[i].name, .knopf = "Umbenennen",
                                          .mindestens = 1, .hoechstens = 120, .leiste = UI_DATEIEN, .fertig = umbenannt });
}

static void ordner_da(const char *text)
{
    char p[SYS_PFAD];
    if (text && name_frei(text, NULL, p, sizeof p) && mkdir(p, 0775)) ui_hinweis("Der Ordner ließ sich nicht anlegen");
    ui_oeffnen(UI_DATEIEN);
}
static void neuer_ordner(lv_event_t *e)
{
    eingeben(&(ui_eingabe_t){ .titel = "Neuer Ordner", .hinweis = "Name des Ordners", .knopf = "Anlegen", .mindestens = 1, .hoechstens = 60,
                                          .leiste = UI_DATEIEN, .fertig = ordner_da });
}

/* ---- Liste ---- */

static lv_obj_t *s_liste, *s_kopfzeile;

static void kopfzeile(void)
{
    char z[300];
    int i;
    if (s_aussuchen) snprintf(z, sizeof z, "%d ausgewählt", ausgewaehlt(&i));
    else snprintf(z, sizeof z, "%s%s%s", s_sd ? "SD-Karte" : "Intern", s_pfad, s_anzahl == EINTRAEGE ? "  (nur die ersten 1000)" : "");
    ui_text_setzen(s_kopfzeile, z);
}

static bool hoch_zeile(void) { return s_pfad[0] && !s_aussuchen; }

static void fuellen(int nr, ui_eintrag_t *z)
{
    if (hoch_zeile() && !nr--) {
        strcpy(z->titel, "Zurück");
        z->icon = &ui_icon_links;
        return;
    }
    const datei_t *d = &s_d[nr];
    strlcpy(z->titel, d->name, sizeof z->titel);
    z->icon = icon(d, &z->farbe);
    z->aktiv = s_aussuchen && d->an;
    if (z->aktiv) z->icon = &ui_icon_haken;
    if (s_ordnung == NACH_ZEIT && d->zeit > 1700000000) {
        struct tm t;
        const time_t zeit = d->zeit;
        localtime_r(&zeit, &t);
        snprintf(z->rechts, sizeof z->rechts, "%d.%d.%d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
    } else if (!d->ordner) {
        ui_groesse_text(d->groesse, z->rechts, sizeof z->rechts);
    }
}

static void getippt(int nr, ui_teil_t teil)
{
    if (hoch_zeile() && !nr--) {
        *strrchr(s_pfad, '/') = 0;
    } else if (s_aussuchen) {
        s_d[nr].an = !s_d[nr].an;
        ui_liste_anzahl(s_liste, s_anzahl);
        kopfzeile();
        return;
    } else if (!s_d[nr].ordner) {
        s_wahl = nr;
        s_text = false;
    } else if (strlen(s_pfad) + strlen(s_d[nr].name) + 2 < sizeof s_pfad) {
        strcat(s_pfad, "/");
        strcat(s_pfad, s_d[nr].name);
    }
    neu();
}

static void aussuchen(lv_event_t *e)
{
    if (s_aussuchen) auswahl_ende();
    else s_aussuchen = true;
    neu();
}
static void alle_an(lv_event_t *e)
{
    int i;
    const bool an = ausgewaehlt(&i) < s_anzahl;
    for (i = 0; i < s_anzahl; i++) s_d[i].an = an;
    ui_liste_anzahl(s_liste, s_anzahl);
    kopfzeile();
}
static void anders_ordnen(lv_event_t *e)
{
    sys_wert_setzen("dateien_nach", (s_ordnung + 1) % 3);
    neu();
}

static void liste(lv_obj_t *r)
{
    static const char *const nach[] = { "Nach Name", "Neueste oben", "Größte oben" };
    static uint8_t an[EINTRAEGE / 8 + 1];
    if (s_aussuchen) { /* die Auswahl überlebt ein Neuzeichnen, solange sich am Ordner nichts ändert */
        memset(an, 0, sizeof an);
        for (int i = 0; i < s_anzahl; i++) if (s_d[i].an) an[i / 8] |= 1 << i % 8;
    }
    const int vorher = s_anzahl;
    einlesen();
    for (int i = 0; s_aussuchen && vorher == s_anzahl && i < s_anzahl; i++) s_d[i].an = an[i / 8] >> i % 8 & 1;
    s_kopfzeile = ui_text_breite(r, 440, s_aussuchen ? 400 : 540, 112, &ui_figtree_600_17, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    kopfzeile();
    s_liste = ui_liste(r, 424, 134, 574, 364, 52, fuellen, getippt);
    ui_liste_anzahl(s_liste, s_anzahl + hoch_zeile());
    if (!s_anzahl && !s_pfad[0]) ui_text(r, 444, 160, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Hier liegt noch nichts");
    if (s_aussuchen) {
        static const struct { const char *name; lv_event_cb_t tipp; sys_arbeit_t was; } K[] = {
            { "Kopieren", mitnehmen_mehrere, SYS_KOPIEREN }, { "Verschieben", mitnehmen_mehrere, SYS_VERSCHIEBEN }, { "Umbenennen", umbenennen, 0 }, { "Löschen", loeschen, 0 },
        };
        ui_knopf(r, 872, 91, 120, 40, 0, &ui_figtree_600_17, "Alle", alle_an, NULL);
        for (int i = 0; i < 4; i++) ui_knopf(r, 430 + i * 125, 508, 120, 62, 0, &ui_figtree_600_17, K[i].name, K[i].tipp, (void *)(intptr_t)K[i].was);
        ui_iconknopf(r, 961, 539, 60, 0, &ui_icon_x, aussuchen, NULL);
    } else if (s_ablage) {
        char z[48];
        snprintf(z, sizeof z, "%d hier einfügen", s_ablage_anzahl);
        ui_knopf(r, 430, 508, 380, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, s_ablage_anzahl == 1 ? "Hier einfügen" : z, einfuegen, NULL);
        ui_knopf(r, 818, 508, 174, 62, 0, &ui_figtree_600_18, "Abbrechen", ablage_leeren, NULL);
    } else {
        ui_knopf(r, 430, 508, 182, 62, 0, &ui_figtree_600_18, "Auswählen", aussuchen, NULL);
        ui_knopf(r, 620, 508, 182, 62, 0, &ui_figtree_600_18, "Neuer Ordner", neuer_ordner, NULL);
        ui_knopf(r, 810, 508, 182, 62, 0, &ui_figtree_600_18, nach[s_ordnung], anders_ordnen, NULL);
    }
}

/* ---- Eine Datei ---- */

static sys_bild_t s_bild;
static lv_image_dsc_t s_bild_d;
static lv_obj_t *s_bild_o, *s_bild_text;

static void vorschau_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    if (f == SYS_BILD_ABGEBROCHEN || !s_bild_o) {
        free(b->punkte);
        return;
    }
    if (f != SYS_BILD_OK) {
        ui_text_setzen(s_bild_text, sys_bild_fehlertext(f));
        return;
    }
    char z[40];
    s_bild = *b;
    ui_bild_setzen(s_bild_o, &s_bild_d, b);
    snprintf(z, sizeof z, "%d x %d", b->echt_w, b->echt_h);
    ui_text_setzen(s_bild_text, z);
    lv_obj_align(s_bild_text, LV_ALIGN_BOTTOM_LEFT, 12, -8);
    lv_obj_set_style_bg_opa(s_bild_text, 170, 0);
}
static void vorschau_weg(lv_event_t *e)
{
    if (s_bild_o != lv_event_get_target(e)) return;
    s_bild_o = NULL;
    ui_bild_weg(vorschau_da);
    free(s_bild.punkte);
    s_bild.punkte = NULL;
}

static void fertig(lv_event_t *e)
{
    if (s_text) s_text = false;
    else s_wahl = -1;
    neu();
}

static void oeffnen(lv_event_t *e)
{
    char p[SYS_PFAD];
    const char *n = s_d[s_wahl].name;
    if (!ganz(p, sizeof p, n)) return;
    if (ist_ton(n)) {
        sys_musik_datei(p);
        ui_oeffnen(UI_MUSIK);
    } else if (sys_bild_name(n)) {
        ui_foto_oeffnen(s_sd, p + strlen(wurzel()));
    } else {
        s_text = true;
        neu();
    }
}
static void bearbeiten(lv_event_t *e)
{
    char p[SYS_PFAD];
    if (!ganz(p, sizeof p, s_d[s_wahl].name)) return;
    ui_text_bearbeiten(p);
    lv_obj_add_event_cb(lv_screen_active(), weg, LV_EVENT_DELETE, NULL);
}

static void datei(lv_obj_t *r)
{
    const datei_t *d = &s_d[s_wahl];
    const bool ton = ist_ton(d->name), bild = sys_bild_name(d->name), text = ist_text(d->name);
    char p[SYS_PFAD], z[64];
    ganz(p, sizeof p, d->name);
    if (s_text) {
        char *t = sys_datei_lesen(p, 24 * 1024, NULL);
        lv_obj_t *f = ui_rollfeld(r, 436, 100, 556, 396);
        lv_obj_set_width(ui_text(f, 436, 112, &ui_figtree_400_17, UI_FARBE_TEXT, t ? t : "Lässt sich nicht lesen"), 546);
        free(t);
        ui_knopf(r, 436, 508, 200, 62, 0, &ui_figtree_600_19, "Zurück", fertig, NULL);
        ui_knopf(r, 646, 508, 200, 62, 0, &ui_figtree_600_19, "Bearbeiten", bearbeiten, NULL);
        return;
    }
    uint32_t farbe;
    const lv_image_dsc_t *i = icon(d, &farbe);
    ui_icon(r, 458, 126, i, farbe);
    ui_text_breite(r, 486, 500, 116, &ui_figtree_600_20, UI_FARBE_TEXT, d->name, LV_TEXT_ALIGN_LEFT);
    ui_groesse_text(d->groesse, z, sizeof z);
    if (d->zeit > 1700000000) {
        struct tm t;
        const time_t zeit = d->zeit;
        localtime_r(&zeit, &t);
        const int n = strlen(z);
        snprintf(z + n, sizeof z - n, ", geändert am %d. %s %d", t.tm_mday, UI_MONATE[t.tm_mon], t.tm_year + 1900);
    }
    ui_text(r, 486, 142, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z);
    lv_obj_t *v = ui_flaeche(r, 436, 166, 556, 258, 0xFFFFFF, 14, 20);
    if (bild) {
        s_bild_o = lv_image_create(v);
        lv_obj_set_style_radius(s_bild_o, 14, 0);
        lv_obj_center(s_bild_o);
        lv_obj_add_event_cb(s_bild_o, vorschau_weg, LV_EVENT_DELETE, NULL);
        s_bild_text = ui_text(v, 460, 196, &ui_figtree_400_16, UI_FARBE_TEXT, "Vorschau wird geladen");
        lv_obj_set_style_bg_color(s_bild_text, lv_color_hex(0x04080C), 0);
        lv_obj_set_style_radius(s_bild_text, 8, 0);
        lv_obj_set_style_pad_hor(s_bild_text, 8, 0);
        ui_bild_holen(vorschau_da, 0, p, 548, 250, false, false);
    } else if (text) {
        char *t = sys_datei_lesen(p, 1200, NULL);
        lv_obj_t *f = ui_flaeche(v, 452, 176, 524, 238, 0, LV_OPA_TRANSP, 0);
        lv_obj_set_width(ui_text(f, 452, 188, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, t && *t ? t : "Die Datei ist leer"), 524);
        free(t);
    } else {
        ui_icon(v, 714, 295, ton ? &ui_icon_music_g : &ui_icon_file_g, 0x8496A2);
    }
    /* Öffnen, daneben bei Text das Bearbeiten */
    if (ton || bild || text) ui_knopf(r, 436, 436, text ? 273 : 556, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, ton ? "Abspielen" : bild ? "Anzeigen" : "Ansehen", oeffnen, NULL);
    if (text) ui_knopf(r, 719, 436, 273, 62, 0, &ui_figtree_600_19, "Bearbeiten", bearbeiten, NULL);
    ui_iconknopf(r, 467, 539, 60, 0, &ui_icon_links, fertig, NULL);
    static const struct { const char *name; lv_event_cb_t tipp; sys_arbeit_t was; } K[] = {
        { "Kopieren", mitnehmen, SYS_KOPIEREN }, { "Verschieben", mitnehmen, SYS_VERSCHIEBEN }, { "Umbenennen", umbenennen, 0 }, { "Löschen", loeschen, 0 },
    };
    for (int k = 0; k < 4; k++) ui_knopf(r, 504 + k * 123, 508, 119, 62, 0, &ui_figtree_600_17, K[k].name, K[k].tipp, (void *)(intptr_t)K[k].was);
}

/* ---- Links ---- */

static void ort(lv_event_t *e)
{
    s_sd = lv_event_get_user_data(e);
    s_pfad[0] = 0;
    s_wahl = -1;
    auswahl_ende();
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
    auswahl_ende();
    ablage_weg();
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

/* Läuft gerade Kopieren, Verschieben oder Löschen, steht es unter den beiden Speichern */
static lv_obj_t *s_arbeit_titel, *s_arbeit_name, *s_arbeit_balken;
static bool s_arbeit_da;

static void arbeit_halt(lv_event_t *e) { sys_speicher_abbrechen(); }

static void arbeit_stellen(lv_timer_t *t)
{
    static const char *const was[] = { "Kopiert", "Verschiebt", "Löscht", "Sichert", "Holt zurück" };
    sys_arbeit_stand_t a;
    sys_speicher_stand(&a);
    if (a.laeuft != s_arbeit_da) { /* angefangen oder fertig: auch die Liste ist jetzt eine andere */
        neu();
        return;
    }
    if (!s_arbeit_da) return;
    char z[64];
    if (a.stueck > 1) snprintf(z, sizeof z, "%s %d von %d", was[a.was], LV_MAX(1, a.nr), a.stueck);
    else snprintf(z, sizeof z, "%s", was[a.was]);
    ui_text_setzen(s_arbeit_titel, z);
    ui_text_setzen(s_arbeit_name, a.halt ? "wird abgebrochen" : a.name);
    ui_balken_stellen(s_arbeit_balken, a.alle ? a.fertig * 100 / a.alle : a.stueck ? a.nr * 100 / a.stueck : 0);
}

static void arbeit(lv_obj_t *l)
{
    sys_arbeit_stand_t a;
    sys_speicher_stand(&a);
    s_arbeit_da = a.laeuft;
    if (!a.laeuft) return;
    lv_obj_t *k = ui_flaeche(l, 124, 316, 262, 176, 0xFFFFFF, 18, 22);
    s_arbeit_titel = ui_text_breite(k, 142, 226, 342, &ui_figtree_600_19, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
    s_arbeit_name = ui_text_breite(k, 142, 226, 368, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
    s_arbeit_balken = ui_balken(k, 142, 392, 226, 10, UI_AKZENT_SYSTEM, 0);
    if (a.was < SYS_SICHERN) ui_knopf(k, 142, 420, 226, 56, 0, &ui_figtree_600_18, "Abbrechen", arbeit_halt, NULL);
    arbeit_stellen(NULL);
}

static char s_gezeigt[200]; /* Datei, von der aus es ins Vollbild ging */

static void weg(lv_event_t *e)
{
    /* Beim Wechsel innerhalb der App hat die neue Seite die Liste schon neu gefüllt */
    if (ui_offen() == UI_DATEIEN) return;
    if (s_d && s_wahl >= 0) strlcpy(s_gezeigt, s_d[s_wahl].name, sizeof s_gezeigt);
    free(s_d);
    s_d = NULL;
    s_anzahl = s_platz = 0;
    s_aussuchen = false;
    if (ui_offen() != UI_FOTOS) s_wahl = -1;
    ablage_weg();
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
    if (s_wahl >= 0 && !s_d) { /* zurück aus dem Vollbild: dieselbe Datei wieder zeigen */
        einlesen();
        s_wahl = -1;
        for (int i = 0; i < s_anzahl; i++) if (!strcmp(s_d[i].name, s_gezeigt)) s_wahl = i;
    }
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_DATEIEN);
    ui_kopf(s, "Dateien");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    orte(l);
    if (s_wahl < 0) liste(r);
    else datei(r);
    ui_seite_fertig(s);
    arbeit(l);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    ui_seite_takt(s, arbeit_stellen, 300);
    return s;
}
