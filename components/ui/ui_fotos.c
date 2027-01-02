/* Fotos: Ordner mit Bildern, Übersicht, Vollbild und Diashow. Dazu der Rahmen, der auf der Startseite und im Ruhemodus Bilder zeigt. */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_speicher.h"
#include "sys_werte.h"
#include "ui_intern.h"

/* ---- Alle Bilder eines Ordners. Der Ordner steht als "S/DCIM/100CANON" oder "I/Bilder", S für die SD-Karte. ---- */

#define BILDER 4000
typedef struct { char ordner[260], *text; uint32_t *stelle; int anzahl; } sammlung_t;
static sammlung_t s_s, s_rahmen; /* der App, des Rahmens */
static const char *s_sortiert;
static bool s_rueckwaerts;

static const char *wurzel(const char *ordner) { return ordner[0] == 'S' ? sys_pfad_sd() : sys_pfad_daten(); }
static int nach_name(const void *a, const void *b)
{
    const int v = strcasecmp(s_sortiert + *(const uint32_t *)a, s_sortiert + *(const uint32_t *)b);
    return s_rueckwaerts ? -v : v;
}
static void leeren(sammlung_t *s)
{
    free(s->text);
    free(s->stelle);
    s->text = NULL;
    s->stelle = NULL;
    s->anzahl = 0;
}
static const char *name(const sammlung_t *s, int i) { return s->text + s->stelle[i]; }
static void pfad(const sammlung_t *s, int i, char *z, size_t n) { snprintf(z, n, "%s%s/%s", wurzel(s->ordner), s->ordner + 1, name(s, i)); }

/* Die Datei des Systems für den eigenen Hintergrund ist kein Foto zum Ansehen oder Löschen */
static bool foto(const char *ordner, const char *datei) { return sys_bild_name(datei) && (strcmp(ordner, "I") || strcmp(datei, "hintergrund.jpg")); }

static bool einlesen(sammlung_t *s)
{
    char p[SYS_PFAD];
    size_t lang = 0, platz = 0;
    int plaetze = 0;
    leeren(s);
    snprintf(p, sizeof p, "%s%s", wurzel(s->ordner), s->ordner[0] ? s->ordner + 1 : "");
    DIR *d = s->ordner[0] && (s->ordner[0] != 'S' || sys_sd_da()) ? opendir(p) : NULL;
    for (struct dirent *e; d && (e = readdir(d)) && s->anzahl < BILDER;) {
        if (e->d_type == DT_DIR || !foto(s->ordner, e->d_name)) continue;
        const size_t n = strlen(e->d_name) + 1;
        if (lang + n > platz) {
            char *mehr = realloc(s->text, platz = platz * 2 + 4096);
            if (!mehr) break;
            s->text = mehr;
        }
        if (s->anzahl == plaetze) {
            uint32_t *mehr = realloc(s->stelle, (plaetze = plaetze * 2 + 100) * sizeof *mehr);
            if (!mehr) break;
            s->stelle = mehr;
        }
        memcpy(s->text + lang, e->d_name, n);
        s->stelle[s->anzahl++] = lang;
        lang += n;
    }
    if (d) closedir(d);
    s_sortiert = s->text;
    s_rueckwaerts = sys_wert("fotos_ab", 0);
    if (s->anzahl) qsort(s->stelle, s->anzahl, sizeof *s->stelle, nach_name);
    return s->anzahl;
}

static void ordner_waehlen(const char *ordner)
{
    char alt[260];
    strlcpy(s_s.ordner, ordner, sizeof s_s.ordner);
    sys_wert_text("album", alt, sizeof alt);
    if (strcmp(alt, ordner)) sys_wert_text_setzen("album", ordner); /* der Rahmen nimmt denselben */
}

/* ---- Ordner mit Bildern suchen, häppchenweise im Takt ---- */

#define ALBEN 150
#define WARTEN 600
static struct { char *ordner; int anzahl; } s_alben[ALBEN];
static int s_alben_anzahl;
static char **s_warten; /* noch nicht durchsucht */
static int s_warten_anzahl;
static DIR *s_dir;
static char *s_hier;    /* wird gerade durchsucht */
static int s_hier_anzahl;
static bool s_gesucht;

static void warten(const char *ordner, const char *unter)
{
    char p[260];
    if (s_warten_anzahl == WARTEN || snprintf(p, sizeof p, unter ? "%s/%s" : "%s", ordner, unter) >= 250) return;
    if ((s_warten[s_warten_anzahl] = strdup(p))) s_warten_anzahl++;
}

static int nach_ordner(const void *a, const void *b)
{
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    return x[0] != y[0] ? y[0] - x[0] : strcasecmp(x, y); /* Karte zuerst */
}

static void suche_weg(void)
{
    if (s_dir) closedir(s_dir);
    s_dir = NULL;
    free(s_hier);
    s_hier = NULL;
    while (s_warten_anzahl) free(s_warten[--s_warten_anzahl]);
    free(s_warten);
    s_warten = NULL;
}
static void alben_weg(void)
{
    suche_weg();
    while (s_alben_anzahl) free(s_alben[--s_alben_anzahl].ordner);
    s_gesucht = false;
}

/* false, wenn alles durchsucht ist. neu: es kam ein Album dazu */
static bool suche_schritt(bool *neu)
{
    if (!s_warten) return false;
    if (!s_dir) {
        if (!s_warten_anzahl) return false;
        char p[SYS_PFAD];
        s_hier = s_warten[--s_warten_anzahl];
        s_hier_anzahl = 0;
        snprintf(p, sizeof p, "%s%s", wurzel(s_hier), s_hier + 1);
        s_dir = opendir(p);
    }
    const struct dirent *e = s_dir ? readdir(s_dir) : NULL;
    if (e) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "System Volume Information")) return true;
        if (e->d_type == DT_DIR) warten(s_hier, e->d_name);
        else if (foto(s_hier, e->d_name)) s_hier_anzahl++;
        return true;
    }
    if (s_dir) closedir(s_dir);
    s_dir = NULL;
    if (s_hier_anzahl && s_alben_anzahl < ALBEN) {
        s_alben[s_alben_anzahl].ordner = s_hier;
        s_alben[s_alben_anzahl++].anzahl = s_hier_anzahl;
        qsort(s_alben, s_alben_anzahl, sizeof *s_alben, nach_ordner);
        *neu = true;
    } else {
        free(s_hier);
    }
    s_hier = NULL;
    return true;
}

static const char *ordnername(const char *o) { return strchr(o, '/') ? strrchr(o, '/') + 1 : o[0] == 'S' ? "SD-Karte" : "Intern"; }

/* ---- Übersicht ---- */

#define SPALTEN 5
#define KACHEL 110
#define SCHRITT 116
#define KACHELN 30      /* mehr sind nie zu sehen */
#define VORRAT 48       /* Vorschauen im Speicher, je 24 KB */
static struct { lv_obj_t *o, *bild, *icon; int nr; } s_k[KACHELN];
static struct { sys_bild_t b; lv_image_dsc_t d; int nr; uint32_t zuletzt; } s_v[VORRAT];
static uint8_t *s_kaputt;
static lv_obj_t *s_alben_liste, *s_raster, *s_leer;
static bool s_uebersicht;
static int s_gross = -1; /* dieses Bild füllt das Display, -1 Übersicht */

static void vorrat_weg(void)
{
    for (int i = 0; i < VORRAT; i++) {
        free(s_v[i].b.punkte);
        s_v[i].b.punkte = NULL;
        s_v[i].nr = -1;
    }
}
static int vorrat(int nr)
{
    for (int i = 0; i < VORRAT; i++) if (s_v[i].b.punkte && s_v[i].nr == nr) return i;
    return -1;
}

static void kachel_stellen(int i)
{
    const int nr = s_k[i].nr, v = nr < 0 ? -1 : vorrat(nr);
    lv_obj_set_flag(s_k[i].o, LV_OBJ_FLAG_HIDDEN, nr < 0);
    if (nr < 0) return;
    lv_obj_set_pos(s_k[i].o, nr % SPALTEN * SCHRITT, nr / SPALTEN * SCHRITT);
    lv_obj_set_flag(s_k[i].bild, LV_OBJ_FLAG_HIDDEN, v < 0);
    lv_obj_set_flag(s_k[i].icon, LV_OBJ_FLAG_HIDDEN, v >= 0 || !s_kaputt || !s_kaputt[nr]);
    if (v >= 0) lv_image_set_src(s_k[i].bild, &s_v[v].d);
}

static void vorschau_da(int nr, sys_bild_fehler_t f, sys_bild_t *b);
static void naechste_vorschau(void)
{
    if (!s_uebersicht || !ui_bild_frei() || !s_s.anzahl) return;
    int best = -1;
    for (int i = 0; i < KACHELN; i++) {
        const int nr = s_k[i].nr;
        if (nr < 0 || (s_kaputt && s_kaputt[nr])) continue;
        const int v = vorrat(nr);
        if (v >= 0) s_v[v].zuletzt = lv_tick_get(); /* was zu sehen ist, bleibt */
        else if (best < 0 || nr < best) best = nr;
    }
    if (best < 0) return;
    char p[SYS_PFAD];
    pfad(&s_s, best, p, sizeof p);
    ui_bild_holen(vorschau_da, best, p, KACHEL, KACHEL, true, true);
}

static void vorschau_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    if (f == SYS_BILD_OK) {
        int alt = 0;
        for (int i = 1; i < VORRAT; i++) {
            if (!s_v[alt].b.punkte) break;
            if (!s_v[i].b.punkte || s_v[i].zuletzt < s_v[alt].zuletzt) alt = i;
        }
        const int vorher = s_v[alt].b.punkte ? s_v[alt].nr : -1;
        free(s_v[alt].b.punkte);
        s_v[alt].b = *b;
        s_v[alt].nr = nr;
        s_v[alt].zuletzt = lv_tick_get();
        ui_bild_setzen(NULL, &s_v[alt].d, b);
        for (int i = 0; s_uebersicht && i < KACHELN; i++) if (s_k[i].nr == nr || (vorher >= 0 && s_k[i].nr == vorher)) kachel_stellen(i);
    } else if (f != SYS_BILD_ABGEBROCHEN && s_kaputt && nr < s_s.anzahl) {
        s_kaputt[nr] = 1;
        for (int i = 0; s_uebersicht && i < KACHELN; i++) if (s_k[i].nr == nr) kachel_stellen(i);
    }
    naechste_vorschau();
}

static void raster_stellen(bool alles)
{
    const int reihe = LV_MAX(0, lv_obj_get_scroll_y(s_raster) / SCHRITT);
    for (int nr = reihe * SPALTEN; nr < reihe * SPALTEN + KACHELN; nr++) {
        const int i = nr % KACHELN, soll = nr < s_s.anzahl ? nr : -1;
        if (!alles && s_k[i].nr == soll) continue;
        s_k[i].nr = soll;
        kachel_stellen(i);
    }
    naechste_vorschau();
}
static void gerollt(lv_event_t *e) { raster_stellen(false); }

static void kachel_getippt(lv_event_t *e)
{
    s_gross = s_k[(intptr_t)lv_event_get_user_data(e)].nr;
    if (s_gross >= 0) ui_neu_zeichnen();
}

static void album_lesen(void)
{
    vorrat_weg();
    free(s_kaputt);
    einlesen(&s_s);
    s_kaputt = s_s.anzahl ? calloc(1, s_s.anzahl) : NULL;
}

static void album_fuellen(int nr, ui_eintrag_t *z)
{
    strlcpy(z->titel, ordnername(s_alben[nr].ordner), sizeof z->titel);
    snprintf(z->rechts, sizeof z->rechts, "%d", s_alben[nr].anzahl);
    z->aktiv = !strcmp(s_alben[nr].ordner, s_s.ordner);
}
static void album_getippt(int nr, ui_teil_t teil)
{
    ordner_waehlen(s_alben[nr].ordner);
    ui_bild_weg(vorschau_da);
    album_lesen();
    ui_neu_zeichnen();
}

static void umdrehen(lv_event_t *e)
{
    sys_wert_setzen("fotos_ab", !sys_wert("fotos_ab", 0));
    ui_bild_weg(vorschau_da);
    album_lesen();
    ui_neu_zeichnen();
}

static void leer_stellen(void)
{
    ui_text_setzen(s_leer, s_s.anzahl ? "" : s_gesucht ? "Keine Bilder gefunden. Lege sie auf die SD-Karte oder schicke sie\nvom PC oder Handy über Tools > Im Browser." : "Bilder werden gesucht");
}

static void suchen(lv_timer_t *t)
{
    const uint32_t los = lv_tick_get();
    bool neu = false, weiter = true;
    naechste_vorschau();
    if (s_gesucht) return;
    while ((weiter = suche_schritt(&neu)) && lv_tick_elaps(los) < 6) {}
    if (!weiter) {
        suche_weg();
        s_gesucht = true;
    }
    if (neu && !s_s.anzahl) { /* noch nichts offen: das erste zeigen */
        ordner_waehlen(s_alben[0].ordner);
        album_lesen();
        ui_neu_zeichnen();
        return;
    }
    if (neu) ui_liste_anzahl(s_alben_liste, s_alben_anzahl);
    if (!weiter) leer_stellen();
}

static void weg(lv_event_t *e)
{
    if (ui_offen() == UI_FOTOS) return;
    s_uebersicht = false;
    ui_bild_weg(vorschau_da);
    vorrat_weg();
    alben_weg();
    free(s_kaputt);
    s_kaputt = NULL;
    leeren(&s_s);
}

static lv_obj_t *vollbild(void);

static lv_obj_t *uebersicht(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_FOTOS);
    ui_kopf(s, "Fotos");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    s_alben_liste = ui_liste(l, 120, 94, 270, 402, 54, album_fuellen, album_getippt);
    ui_liste_anzahl(s_alben_liste, s_alben_anzahl);
    for (int i = 0; i < s_alben_anzahl; i++) if (!strcmp(s_alben[i].ordner, s_s.ordner)) ui_liste_zeigen(s_alben_liste, i);
    ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, sys_wert("fotos_ab", 0) ? "Name Z bis A" : "Name A bis Z", umdrehen, NULL);
    s_raster = ui_rollfeld(r, 424, 94, 574, 480);
    ui_flaeche(s_raster, 424, 94, 1, LV_MAX(1, (s_s.anzahl + SPALTEN - 1) / SPALTEN * SCHRITT - 6), 0, LV_OPA_TRANSP, 0);
    for (int i = 0; i < KACHELN; i++) {
        lv_obj_t *o = s_k[i].o = ui_flaeche(s_raster, 424, 94, KACHEL, KACHEL, 0xFFFFFF, 16, 0);
        s_k[i].nr = -1;
        s_k[i].bild = lv_image_create(o);
        lv_obj_set_style_radius(s_k[i].bild, 16, 0); /* wie die Kachel, sonst stehen die Ecken über */
        lv_obj_center(s_k[i].bild);
        s_k[i].icon = ui_icon(o, 424 + KACHEL / 2, 94 + KACHEL / 2, &ui_icon_photo, 0x8496A2);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        ui_bei_tipp(o, kachel_getippt, (void *)(intptr_t)i);
    }
    lv_obj_add_event_cb(s_raster, gerollt, LV_EVENT_SCROLL, NULL);
    s_leer = ui_text(r, 446, 130, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
    leer_stellen();
    ui_seite_fertig(s);
    return s;
}

/* ---- Vollbild: drei Blätter nebeneinander, das gezeigte und seine Nachbarn ---- */

enum { LEER, GROB, DA, FEHLT }; /* GROB: schon etwas zu sehen, das scharfe Bild kommt noch */
static struct { lv_obj_t *o, *bild, *text; sys_bild_t b; lv_image_dsc_t d; int nr; uint8_t stand; } s_blatt[3];
static lv_obj_t *s_band, *s_tafeln, *s_titel, *s_zahl, *s_lupe, *s_nah;
static sys_bild_t s_nah_b;
static lv_image_dsc_t s_nah_d;
static int s_bestellt = -1, s_nah_teiler;
static bool s_ohne[3]; /* diese Datei hat kein Vorschaubild der Kamera */
static bool s_schau, s_tafeln_zu;
static uint32_t s_seit;
static ui_bereich_t s_von = UI_BEREICHE; /* dorthin geht es zurück, UI_BEREICHE: zur Übersicht */

static void blatt_leeren(int i)
{
    free(s_blatt[i].b.punkte);
    s_blatt[i].b.punkte = NULL;
    s_blatt[i].stand = LEER;
}

static void nah_weg(void)
{
    if (s_nah) lv_obj_delete(s_nah);
    s_nah = NULL;
    free(s_nah_b.punkte);
    s_nah_b.punkte = NULL;
}

static bool nachbar(int nr) { return nr >= 0 && nr < s_s.anzahl; }

/* Das kleine Bild k weich auf die Größe ziehen, in der das scharfe gleich erscheint. Eine Kachel zeigt nur das mittlere Quadrat. */
static bool grob_ziehen(const sys_bild_t *k, bool kachel, sys_bild_t *z)
{
    const int ew = LV_MAX(k->echt_w, 1), eh = LV_MAX(k->echt_h, 1);
    int w = 1024, h = eh * 1024 / ew;
    if (h > 600) h = 600, w = ew * 600 / eh;
    if (!k->klein && ew <= 1024 && eh <= 600) w = ew, h = eh; /* größer als das Original zeigt es auch das scharfe nicht */
    w = LV_MAX(w, 16);
    h = LV_MAX(h, 16);
    if (kachel) w = h = LV_MIN(w, h);
    *z = (sys_bild_t){ .w = w, .h = h, .echt_w = k->echt_w, .echt_h = k->echt_h, .punkte = malloc(w * h * 2) };
    uint8_t *zeilen = malloc(w * 3 * 2), *oben = zeilen, *unten = zeilen + w * 3;
    if (!z->punkte || !zeilen) {
        free(z->punkte);
        free(zeilen);
        return false;
    }
    uint16_t *aus = z->punkte;
    for (int y = 0, da = -2; y < h; y++) {
        const int q = LV_MAX(0, (y * 2 + 1) * k->h * 128 / h - 128), y0 = q >> 8, gy = q & 255;
        for (int n = da == y0 ? 2 : da + 1 == y0 ? 1 : 0; n < 2; n++) { /* eine oder beide Zeilen neu in die Breite ziehen */
            if (!n || da + 1 == y0) { uint8_t *t = oben; oben = unten; unten = t; }
            uint8_t *p = n ? unten : oben;
            const uint16_t *e = (const uint16_t *)k->punkte + LV_MIN(y0 + n, k->h - 1) * k->w;
            for (int x = 0; x < w; x++, p += 3) {
                const int v = LV_MAX(0, (x * 2 + 1) * k->w * 128 / w - 128), x0 = v >> 8, g = v & 255, x1 = LV_MIN(x0 + 1, k->w - 1);
                const int a = e[x0], b = e[x1];
                p[0] = ((a >> 11) * (256 - g) + (b >> 11) * g) >> 5;
                p[1] = ((a >> 5 & 63) * (256 - g) + (b >> 5 & 63) * g) >> 6;
                p[2] = ((a & 31) * (256 - g) + (b & 31) * g) >> 5;
            }
        }
        da = y0;
        for (int i = 0; i < w * 3; i += 3) {
            const int r = oben[i] * (256 - gy) + unten[i] * gy, g = oben[i + 1] * (256 - gy) + unten[i + 1] * gy, b = oben[i + 2] * (256 - gy) + unten[i + 2] * gy;
            *aus++ = r >> 11 << 11 | g >> 10 << 5 | b >> 11;
        }
    }
    free(zeilen);
    return true;
}

static void blatt_stellen(int i);
static void blatt_da(int nr, sys_bild_fehler_t f, sys_bild_t *b);
static void blaetter_laden(void)
{
    const int folge[] = { s_gross, s_gross + 1, s_gross - 1 };
    for (int k = 0; k < 3; k++) {
        const int nr = folge[k], i = (nr + 3) % 3;
        if (!nachbar(nr) || s_blatt[i].nr != nr || s_blatt[i].stand >= DA) continue;
        if (s_bestellt == nr) return;
        if (k && (!ui_bild_frei() || s_nah)) return; /* die Nachbarn haben Zeit */
        char p[SYS_PFAD];
        pfad(&s_s, nr, p, sizeof p);
        s_bestellt = nr;
        ui_bild_holen(blatt_da, nr, p, 1024, 600, false, !s_ohne[i]);
        return;
    }
}

static void tafeln_stellen(void)
{
    char z[40];
    const int i = s_gross % 3;
    lv_obj_set_flag(s_tafeln, LV_OBJ_FLAG_HIDDEN, s_tafeln_zu);
    ui_text_setzen(s_titel, name(&s_s, s_gross));
    snprintf(z, sizeof z, s_blatt[i].stand == GROB ? "lädt, %d von %d" : "%d von %d", s_gross + 1, s_s.anzahl);
    ui_text_setzen(s_zahl, z);
    /* Größer geht es nur, wenn die Datei mehr Punkte hat, als zu sehen sind */
    lv_obj_set_state(s_lupe, LV_STATE_DISABLED, s_blatt[i].stand != DA || s_blatt[i].b.echt_w <= s_blatt[i].b.w * 11 / 10);
}

static void blatt_stellen(int i)
{
    const bool da = s_blatt[i].stand == DA || s_blatt[i].stand == GROB;
    lv_obj_set_flag(s_blatt[i].bild, LV_OBJ_FLAG_HIDDEN, !da);
    if (da) ui_bild_setzen(s_blatt[i].bild, &s_blatt[i].d, &s_blatt[i].b);
    if (da) ui_text_setzen(s_blatt[i].text, "");
    else if (s_blatt[i].stand == LEER) ui_text_setzen(s_blatt[i].text, "Wird geladen");
}

static void blatt_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    const int i = (nr + 3) % 3;
    static int nochmal = -1;
    if (s_bestellt == nr) s_bestellt = -1;
    if (s_gross < 0 || s_blatt[i].nr != nr || f == SYS_BILD_ABGEBROCHEN) {
        free(b->punkte);
    } else if (f == SYS_BILD_SPEICHER && nochmal != nr) { /* Platz schaffen und noch einmal */
        nochmal = nr;
        ui_seiten_vergessen();
        vorrat_weg();
        for (int k = 0; k < 3; k++) if (s_blatt[k].nr != s_gross) blatt_leeren(k), blatt_stellen(k);
    } else if (f == SYS_BILD_OK && b->klein) { /* gleich noch einmal, dann das ganze Foto */
        sys_bild_t g;
        s_ohne[i] = true;
        if (grob_ziehen(b, false, &g)) {
            blatt_leeren(i);
            s_blatt[i].b = g;
            s_blatt[i].stand = GROB;
            blatt_stellen(i);
            if (nr == s_gross) tafeln_stellen();
        }
        free(b->punkte);
    } else {
        blatt_leeren(i);
        s_blatt[i].b = *b;
        s_blatt[i].stand = f == SYS_BILD_OK ? DA : FEHLT;
        blatt_stellen(i);
        if (f != SYS_BILD_OK) ui_text_setzen(s_blatt[i].text, sys_bild_fehlertext(f));
        if (nr == s_gross) s_seit = lv_tick_get(), tafeln_stellen();
    }
    if (s_gross >= 0) blaetter_laden();
}

static void blaetter_legen(void)
{
    for (int nr = s_gross - 1; nr <= s_gross + 1; nr++) {
        const int i = (nr + 3) % 3;
        if (s_blatt[i].nr != nr) {
            blatt_leeren(i);
            s_blatt[i].nr = nr;
            s_ohne[i] = false;
            const int v = nachbar(nr) ? vorrat(nr) : -1;
            if (v >= 0 && grob_ziehen(&s_v[v].b, true, &s_blatt[i].b)) s_blatt[i].stand = GROB;
        }
        lv_obj_set_flag(s_blatt[i].o, LV_OBJ_FLAG_HIDDEN, !nachbar(nr));
        if (!nachbar(nr)) continue;
        lv_obj_set_x(s_blatt[i].o, nr * 1024);
        blatt_stellen(i);
    }
    s_seit = lv_tick_get();
    tafeln_stellen();
    blaetter_laden();
}

static void geblaettert(lv_event_t *e)
{
    const int nr = (lv_obj_get_scroll_x(s_band) + 512) / 1024;
    if (!nachbar(nr) || nr == s_gross) return;
    s_gross = nr;
    blaetter_legen();
}

static void gehe_zu(int nr)
{
    s_gross = nr;
    lv_obj_scroll_to_x(s_band, nr * 1024, LV_ANIM_OFF);
    blaetter_legen();
}

static void schau_ende(void)
{
    s_schau = s_tafeln_zu = false;
    tafeln_stellen();
}

static void bild_getippt(lv_event_t *e)
{
    if (s_schau) {
        schau_ende();
        return;
    }
    s_tafeln_zu = !s_tafeln_zu;
    tafeln_stellen();
}

static void zurueck(lv_event_t *e)
{
    const ui_bereich_t ziel = s_von;
    s_von = UI_BEREICHE;
    s_gross = -1;
    s_schau = false;
    if (ziel == UI_BEREICHE) ui_neu_zeichnen();
    else ui_oeffnen(ziel);
}

static void nah_getippt(lv_event_t *e)
{
    nah_weg();
    tafeln_stellen();
    blaetter_laden();
}

static void nah_da(int nr, sys_bild_fehler_t f, sys_bild_t *b);
static void nah_holen(void)
{
    const sys_bild_t *b = &s_blatt[s_gross % 3].b;
    /* Zwei bis vier Megabyte. Das reicht für das Dreifache der Punkte, die zu sehen sind. */
    const float k = sqrtf(2.2e6f / s_nah_teiler / ((float)b->echt_w * b->echt_h));
    char p[SYS_PFAD];
    pfad(&s_s, s_gross, p, sizeof p);
    ui_bild_holen(nah_da, s_gross, p, LV_MIN(1, k) * b->echt_w, LV_MIN(1, k) * b->echt_h, false, false);
}
static void nah_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    if (f == SYS_BILD_SPEICHER && nr == s_gross && s_nah_teiler == 1) {
        s_nah_teiler = 2;
        nah_holen();
        return;
    }
    if (f != SYS_BILD_OK || nr != s_gross) {
        free(b->punkte);
        if (f != SYS_BILD_ABGEBROCHEN && f != SYS_BILD_OK) ui_hinweis(sys_bild_fehlertext(f));
        return;
    }
    nah_weg();
    s_nah_b = *b;
    s_nah = ui_rollfeld(lv_screen_active(), 0, 0, 1024, 600);
    lv_obj_set_scroll_dir(s_nah, LV_DIR_ALL);
    lv_obj_set_scrollbar_mode(s_nah, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_color(s_nah, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_nah, LV_OPA_COVER, 0);
    lv_obj_t *i = lv_image_create(s_nah);
    ui_bild_setzen(i, &s_nah_d, b);
    lv_obj_set_pos(i, LV_MAX(0, (1024 - b->w) / 2), LV_MAX(0, (600 - b->h) / 2));
    lv_obj_update_layout(s_nah);
    lv_obj_scroll_to(s_nah, LV_MAX(0, (b->w - 1024) / 2), LV_MAX(0, (b->h - 600) / 2), LV_ANIM_OFF);
    lv_obj_add_event_cb(s_nah, nah_getippt, LV_EVENT_CLICKED, NULL);
}

static void naeher(lv_event_t *e)
{
    /* Die Nachbarn machen Platz und kommen danach wieder */
    for (int k = 0; k < 3; k++) if (s_blatt[k].nr != s_gross) blatt_leeren(k), blatt_stellen(k);
    s_bestellt = -1;
    s_nah_teiler = 1;
    ui_seiten_vergessen();
    nah_holen();
}

static void diashow(lv_event_t *e)
{
    s_schau = s_tafeln_zu = true;
    s_seit = lv_tick_get();
    tafeln_stellen();
}

static void hintergrund(lv_event_t *e)
{
    char p[SYS_PFAD];
    pfad(&s_s, s_gross, p, sizeof p);
    ui_hintergrund_foto(p);
}

static void loeschen_ja(void)
{
    char p[SYS_PFAD];
    if (ui_offen() != UI_FOTOS || s_gross < 0) return;
    pfad(&s_s, s_gross, p, sizeof p);
    if (!sys_datei_loeschen(p)) {
        ui_hinweis("Löschen hat nicht geklappt");
        return;
    }
    for (int k = 0; k < 3; k++) blatt_leeren(k), s_blatt[k].nr = -5;
    for (int i = 0; i < s_alben_anzahl; i++) if (!strcmp(s_alben[i].ordner, s_s.ordner)) s_alben[i].anzahl--;
    album_lesen();
    s_gross = LV_MIN(s_gross, s_s.anzahl - 1);
    ui_neu_zeichnen();
}
static void loeschen(lv_event_t *e) { ui_frage("Bild löschen?", name(&s_s, s_gross), "Löschen", loeschen_ja); }

static int wechsel_ms(void) { return LV_CLAMP(3, sys_wert("foto_s", 10), 600) * 1000; }

static void schau_takt(lv_timer_t *t)
{
    blaetter_laden();
    if (!s_schau) return;
    lv_display_trigger_activity(NULL); /* solange sie läuft, schläft das Display nicht ein */
    const int i = s_gross % 3;
    if (s_blatt[i].stand < DA || lv_tick_elaps(s_seit) < (s_blatt[i].stand == DA ? (uint32_t)wechsel_ms() : 1500)) return;
    gehe_zu((s_gross + 1) % s_s.anzahl);
}

static void voll_weg(lv_event_t *e)
{
    s_nah = NULL; /* ist mit der Seite verschwunden */
    nah_weg();
    if (ui_offen() == UI_FOTOS && s_gross >= 0) return;
    ui_bild_weg(blatt_da);
    ui_bild_weg(nah_da);
    s_bestellt = -1;
    for (int i = 0; i < 3; i++) blatt_leeren(i), s_blatt[i].nr = -5;
}

static lv_obj_t *tafel(int x, int y, int w, int h)
{
    lv_obj_t *o = ui_flaeche(s_tafeln, x, y, w, h, 0x18232D, LV_OPA_COVER, h / 2);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); /* daneben getippt blendet nicht aus */
    return o;
}

static lv_obj_t *vollbild(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    lv_obj_set_style_bg_color(s, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    s_band = ui_rollfeld(s, 0, 0, 1024, 600);
    lv_obj_set_scroll_dir(s_band, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(s_band, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_x(s_band, LV_SCROLL_SNAP_CENTER);
    lv_obj_add_flag(s_band, LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_remove_flag(ui_flaeche(s_band, 0, 0, s_s.anzahl * 1024, 1, 0, LV_OPA_TRANSP, 0), LV_OBJ_FLAG_SNAPPABLE);
    for (int i = 0; i < 3; i++) {
        s_blatt[i].o = ui_flaeche(s_band, 0, 0, 1024, 600, 0, LV_OPA_TRANSP, 0);
        s_blatt[i].bild = lv_image_create(s_blatt[i].o);
        lv_obj_center(s_blatt[i].bild);
        s_blatt[i].text = ui_text_breite(s_blatt[i].o, 112, 800, 300, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_CENTER);
    }
    lv_obj_add_event_cb(s_band, geblaettert, LV_EVENT_SCROLL_END, NULL);
    lv_obj_add_event_cb(s_band, bild_getippt, LV_EVENT_CLICKED, NULL);
    s_tafeln = ui_flaeche(s, 0, 0, 1024, 600, 0, LV_OPA_TRANSP, 0);
    lv_obj_t *o = tafel(16, 12, 992, 68), *u = tafel(132, 508, 760, 80);
    ui_iconknopf(o, 52, 46, 52, 0, &ui_icon_links, zurueck, NULL);
    s_titel = ui_text_breite(o, 96, 640, 46, &ui_figtree_600_20, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_LEFT);
    s_zahl = ui_text_rechts(o, 740, 240, 46, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
    ui_knopf(u, 144, 520, 170, 56, 0, &ui_figtree_600_18, "Diashow", diashow, NULL);
    s_lupe = ui_knopf(u, 324, 520, 170, 56, 0, &ui_figtree_600_18, "Vergrößern", naeher, NULL);
    ui_knopf(u, 504, 520, 196, 56, 0, &ui_figtree_600_18, "Als Hintergrund", hintergrund, NULL);
    ui_knopf(u, 710, 520, 170, 56, 0, &ui_figtree_600_18, "Löschen", loeschen, NULL);
    lv_obj_update_layout(s_band);
    gehe_zu(s_gross);
    lv_obj_add_event_cb(s, voll_weg, LV_EVENT_DELETE, NULL);
    ui_seite_takt(s, schau_takt, 200);
    return s;
}

void ui_foto_oeffnen(bool sd, const char *voll)
{
    const char *n = strrchr(voll, '/');
    char o[260];
    if (!n || snprintf(o, sizeof o, "%c%.*s", sd ? 'S' : 'I', (int)(n - voll), voll) >= 250) return;
    s_von = ui_offen();
    ordner_waehlen(o);
    album_lesen();
    s_gross = -1;
    for (int i = 0; i < s_s.anzahl; i++) if (!strcmp(name(&s_s, i), n + 1)) s_gross = i;
    for (int i = 0; i < 3; i++) blatt_leeren(i), s_blatt[i].nr = -5;
    if (s_gross < 0) s_von = UI_BEREICHE;
    s_schau = s_tafeln_zu = false;
    ui_oeffnen(UI_FOTOS);
}

lv_obj_t *ui_fotos(void)
{
    if (!s_s.ordner[0]) sys_wert_text("album", s_s.ordner, sizeof s_s.ordner);
    if (!s_s.anzahl) {
        album_lesen();
        for (int i = 0; i < 3; i++) blatt_leeren(i), s_blatt[i].nr = -5;
    }
    if (s_gross >= s_s.anzahl) s_gross = -1;
    s_uebersicht = s_gross < 0;
    lv_obj_t *s;
    if (s_gross >= 0) {
        ui_bild_weg(vorschau_da);
        s = vollbild();
    } else {
        s_schau = false;
        if (!s_gesucht && !s_warten && (s_warten = calloc(WARTEN, sizeof *s_warten))) {
            warten("I", NULL);
            if (sys_sd_da()) warten("S", NULL); /* kommt zuerst dran */
        }
        s = uebersicht();
        raster_stellen(true);
        ui_seite_takt(s, suchen, 30);
    }
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}

/* ---- Rahmen ---- */

static struct { lv_obj_t *o; int w, h, nr, radius, fehler; sys_bild_t b; lv_image_dsc_t d; uint32_t seit; bool wartet; } s_r;

static void rahmen_da(int nr, sys_bild_fehler_t f, sys_bild_t *b)
{
    s_r.wartet = false;
    if (f == SYS_BILD_ABGEBROCHEN) return;
    s_r.nr = nr + 1;
    s_r.seit = lv_tick_get();
    if (f != SYS_BILD_OK) {
        if (++s_r.fehler < 5) s_r.seit -= wechsel_ms(); /* gleich das nächste versuchen */
        return;
    }
    s_r.fehler = 0;
    void *alt = s_r.b.punkte;
    s_r.b = *b;
    ui_bild_setzen(s_r.o, &s_r.d, b);
    free(alt);
}

static void rahmen_takt(lv_timer_t *t)
{
    if (s_r.wartet || !s_rahmen.anzahl || !ui_bild_frei() || (s_r.b.punkte && (s_rahmen.anzahl == 1 || lv_tick_elaps(s_r.seit) < (uint32_t)wechsel_ms()))) return;
    if (!s_r.b.punkte && s_r.fehler && lv_tick_elaps(s_r.seit) < (uint32_t)wechsel_ms()) return;
    char p[SYS_PFAD];
    s_r.nr %= s_rahmen.anzahl;
    pfad(&s_rahmen, s_r.nr, p, sizeof p);
    s_r.wartet = true;
    ui_bild_holen(rahmen_da, s_r.nr, p, s_r.w, s_r.h, true, false);
}

static void rahmen_weg(void)
{
    ui_bild_weg(rahmen_da);
    free(s_r.b.punkte);
    leeren(&s_rahmen);
    memset(&s_r, 0, sizeof s_r);
}
static void rahmen_geloescht(lv_event_t *e) { if (s_r.o == lv_event_get_target(e)) rahmen_weg(); }

bool ui_foto_rahmen(lv_obj_t *seite, lv_obj_t *eltern, int x, int y, int w, int h, int radius)
{
    rahmen_weg(); /* der einer früheren Seite */
    sys_wert_text("album", s_rahmen.ordner, sizeof s_rahmen.ordner);
    if (!einlesen(&s_rahmen)) return false;
    s_r.w = w;
    s_r.h = h;
    s_r.nr = lv_rand(0, s_rahmen.anzahl - 1);
    s_r.o = lv_image_create(eltern);
    lv_obj_set_size(s_r.o, w, h);
    lv_obj_set_style_radius(s_r.o, radius, 0);
    ui_setzen(s_r.o, x, y);
    lv_obj_add_event_cb(s_r.o, rahmen_geloescht, LV_EVENT_DELETE, NULL);
    ui_seite_takt(seite, rahmen_takt, 100);
    return true;
}
