/* Kalender mit eigenen Terminen. Gespeichert als lesbare Textdatei, ein Termin je Zeile. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_meldung.h"
#include "sys_speicher.h"
#include "ui_intern.h"

enum { NIE, TAEGLICH, WOECHENTLICH, MONATLICH, JAEHRLICH };
typedef struct {
    int16_t jahr;
    int8_t monat, tag, stunde, minute; /* stunde -1 heißt ganztägig */
    int8_t wdh, vorher;                /* vorher ist ein Index in VORHER */
    char titel[66 * 2];
} termin_t;
#define TERMINE 200
static const int VORHER[] = { -1, 0, 10, 60, 1440 };
static termin_t *s_termine; /* wächst in Schritten, leer kostet es nichts */
static int s_anzahl, s_platz;
static int s_minute;

typedef struct { int j, m, t; } tag_t;
static tag_t s_tag;         /* gewählt */
static int s_jahr, s_monat; /* gezeigt */
static int s_index = -1;    /* Termin, der rechts bearbeitet wird */
static int s_heute[TERMINE], s_heute_anzahl;
static lv_obj_t *s_liste;

/* ---- Rechnen ---- */

static bool schalt(int j) { return (j % 4 == 0 && j % 100) || j % 400 == 0; }
static int monatstage(int j, int m)
{
    static const int8_t t[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return t[m - 1] + (m == 2 && schalt(j));
}

/* Tage seit dem 1.3.0000, zum Vergleichen und für den Wochentag */
static int nummer(int j, int m, int t)
{
    if (m < 3) j--, m += 12;
    return 365 * j + j / 4 - j / 100 + j / 400 + (153 * (m - 3) + 2) / 5 + t - 1;
}
static int wochentag(int j, int m, int t) { return (nummer(j, m, t) + 2) % 7; } /* 0 Montag */

static bool am(const termin_t *e, int j, int m, int t)
{
    const int n = nummer(j, m, t) - nummer(e->jahr, e->monat, e->tag);
    if (n < 0) return false;
    switch (e->wdh) {
    case TAEGLICH: return true;
    case WOECHENTLICH: return n % 7 == 0;
    /* Der 31. fällt in kurzen Monaten auf den letzten Tag */
    case MONATLICH: return t == LV_MIN(e->tag, monatstage(j, m));
    case JAEHRLICH: return m == e->monat && t == LV_MIN(e->tag, monatstage(j, m));
    default: return n == 0;
    }
}

static int vergleichen(const void *a, const void *b)
{
    const termin_t *x = &s_termine[*(const int *)a], *y = &s_termine[*(const int *)b];
    const int d = (x->stunde * 60 + x->minute) - (y->stunde * 60 + y->minute);
    return d ? d : *(const int *)a - *(const int *)b;
}

static int termine_am(int j, int m, int t, int *ziel)
{
    int n = 0;
    for (int i = 0; i < s_anzahl; i++) if (am(&s_termine[i], j, m, t)) ziel[n++] = i;
    qsort(ziel, n, sizeof *ziel, vergleichen);
    return n;
}

/* ---- Speichern ---- */

static termin_t *anhaengen(void)
{
    if (s_anzahl == TERMINE) return NULL;
    if (s_anzahl == s_platz) {
        termin_t *neu = realloc(s_termine, (s_platz + 20) * sizeof *neu);
        if (!neu) return NULL;
        s_termine = neu;
        s_platz += 20;
    }
    memset(&s_termine[s_anzahl], 0, sizeof *s_termine);
    return &s_termine[s_anzahl++];
}

static void pfad(char *z, size_t n) { snprintf(z, n, "%s/termine.txt", sys_pfad_daten()); }

static void sichern(void)
{
    const size_t platz = s_anzahl * 200 + 1;
    char p[40], *t = malloc(platz);
    int n = 0;
    for (int i = 0; t && i < s_anzahl; i++) {
        const termin_t *e = &s_termine[i];
        n += snprintf(t + n, platz - n, "%04d-%02d-%02d %d %d %d %d\t%s\n", e->jahr, e->monat, e->tag, e->stunde, e->minute, e->wdh,
                      e->vorher, e->titel);
    }
    pfad(p, sizeof p);
    if (!t || !sys_datei_schreiben(p, t, n)) ui_hinweis("Termine nicht gespeichert");
    free(t);
}

void ui_kalender_laden(void)
{
    char p[40];
    pfad(p, sizeof p);
    char *t = sys_datei_lesen(p, 64 * 1024, NULL);
    s_anzahl = 0;
    for (char *z = t; z && *z;) {
        char *ende = strchr(z, '\n'), *text = strchr(z, '\t');
        if (ende) *ende = 0;
        int j, m, d, h, min, w, v;
        if (text && (!ende || text < ende) && sscanf(z, "%d-%d-%d %d %d %d %d", &j, &m, &d, &h, &min, &w, &v) == 7 && j > 1900 && j < 2200 &&
            m >= 1 && m <= 12 && d >= 1 && d <= monatstage(j, m) && h >= -1 && h < 24 && min >= 0 && min < 60 && w >= 0 && w <= JAEHRLICH &&
            v >= 0 && v < 5) {
            termin_t *e = anhaengen();
            if (!e) break;
            *e = (termin_t){ j, m, d, h, min, w, v, "" };
            strlcpy(e->titel, text + 1, sizeof e->titel);
        }
        z = ende ? ende + 1 : NULL;
    }
    free(t);
}

/* ---- Erinnern und Vorschau ---- */

static void wann_text(const termin_t *e, int tage, int j, int m, int t, char *z, size_t n)
{
    char uhr[16] = "";
    if (e->stunde >= 0) snprintf(uhr, sizeof uhr, ", %02d:%02d", e->stunde, e->minute);
    if (tage < 2) snprintf(z, n, "%s%s", tage ? "Morgen" : "Heute", uhr);
    else if (tage < 7) snprintf(z, n, "%s%s", UI_TAGE[(wochentag(j, m, t) + 1) % 7], uhr);
    else snprintf(z, n, "%d. %s%s", t, UI_MONATE[m - 1], uhr);
}

void ui_kalender_takt(void)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (!z.stand || z.stand == s_minute) return;
    s_minute = z.stand;
    const time_t jetzt = time(NULL);
    for (int i = 0; i < s_anzahl; i++) {
        const termin_t *e = &s_termine[i];
        const int vorher = VORHER[e->vorher];
        if (vorher < 0) continue;
        struct tm d;
        const time_t dann = jetzt + vorher * 60;
        localtime_r(&dann, &d);
        /* Ganztägige melden sich um neun Uhr */
        if (d.tm_hour != (e->stunde < 0 ? 9 : e->stunde) || d.tm_min != (e->stunde < 0 ? 0 : e->minute)) continue;
        const int j = d.tm_year + 1900, m = d.tm_mon + 1, t = d.tm_mday;
        if (!am(e, j, m, t)) continue;
        char text[60];
        wann_text(e, nummer(j, m, t) - nummer(z.tm.tm_year + 1900, z.tm.tm_mon + 1, z.tm.tm_mday), j, m, t, text, sizeof text);
        sys_melden(SYS_MELDUNG_KALENDER, e->titel, text);
    }
}

int ui_termine_naechste(ui_eintrag_t *ziel, int platz)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (!z.stand || !s_anzahl) return 0;
    int j = z.tm.tm_year + 1900, m = z.tm.tm_mon + 1, t = z.tm.tm_mday, n = 0;
    int *treffer = malloc(s_anzahl * sizeof *treffer);
    for (int tage = 0; treffer && tage < 31 && n < platz; tage++) {
        const int k = termine_am(j, m, t, treffer);
        for (int i = 0; i < k && n < platz; i++) {
            const termin_t *e = &s_termine[treffer[i]];
            if (!tage && e->stunde >= 0 && e->stunde * 60 + e->minute < z.tm.tm_hour * 60 + z.tm.tm_min) continue;
            ziel[n] = (ui_eintrag_t){ .icon = &ui_icon_cal, .farbe = UI_AKZENT_GAMING };
            strlcpy(ziel[n].titel, e->titel, sizeof ziel[n].titel);
            wann_text(e, tage, j, m, t, ziel[n].unter, sizeof ziel[n].unter);
            n++;
        }
        if (++t > monatstage(j, m)) {
            t = 1;
            if (++m > 12) m = 1, j++;
        }
    }
    free(treffer);
    return n;
}

/* ---- Seite ---- */

static void neu(void) { ui_zeigen(ui_kalender()); }

static void blaettern(lv_event_t *e)
{
    const int r = (intptr_t)lv_event_get_user_data(e);
    s_monat += r;
    if (s_monat < 1) s_monat = 12, s_jahr--;
    if (s_monat > 12) s_monat = 1, s_jahr++;
    neu();
}

static void heute(lv_event_t *e)
{
    s_tag.j = 0;
    neu();
}

static void tag_getippt(lv_event_t *e)
{
    const int n = (intptr_t)lv_event_get_user_data(e);
    s_tag = (tag_t){ s_jahr, s_monat, n };
    neu();
}

static void monat(lv_obj_t *k)
{
    char z[40];
    snprintf(z, sizeof z, "%s %d", UI_MONATE[s_monat - 1], s_jahr);
    ui_text(k, 440, 120, &ui_sora_600_24, UI_FARBE_TEXT, z);
    ui_knopf(k, 750, 97, 100, 46, 0, &ui_figtree_600_17, "Heute", heute, NULL);
    ui_iconknopf(k, 888, 120, 48, 0, &ui_icon_links, blaettern, (void *)(intptr_t)-1);
    ui_iconknopf(k, 948, 120, 48, 0, &ui_icon_rechts, blaettern, (void *)1);
    for (int i = 0; i < 7; i++) {
        ui_text_breite(k, 434 + i * 80, 76, 170, &ui_figtree_600_17, UI_FARBE_TEXT_LEISE, UI_TAGE_KURZ[(i + 1) % 7], LV_TEXT_ALIGN_CENTER);
    }
    ui_zeit_t jetzt;
    ui_zeit(&jetzt);
    const int erster = wochentag(s_jahr, s_monat, 1), tage = monatstage(s_jahr, s_monat), reihen = (erster + tage + 6) / 7;
    const int h = 382 / reihen;
    /* Einmal durch alle Termine, statt für jeden Tag neu zu suchen */
    uint32_t belegt = 0;
    for (int i = 0; i < s_anzahl; i++) for (int t = 1; t <= tage; t++) if (am(&s_termine[i], s_jahr, s_monat, t)) belegt |= 1u << t;
    for (int t = 1; t <= tage; t++) {
        const int p = erster + t - 1, x = 434 + p % 7 * 80, y = 190 + p / 7 * h;
        const bool gewaehlt = s_tag.j == s_jahr && s_tag.m == s_monat && s_tag.t == t;
        const bool ist_heute = jetzt.stand && jetzt.tm.tm_year + 1900 == s_jahr && jetzt.tm.tm_mon + 1 == s_monat && jetzt.tm.tm_mday == t;
        lv_obj_t *f = ui_flaeche(k, x, y, 76, h - 4, gewaehlt ? UI_AKZENT_SYSTEM : 0xFFFFFF, gewaehlt ? LV_OPA_COVER : ist_heute ? 46 : LV_OPA_TRANSP, 18);
        if (!gewaehlt) lv_obj_set_style_bg_opa(f, 64, LV_STATE_PRESSED);
        snprintf(z, sizeof z, "%d", t);
        ui_text_breite(f, x, 76, y + h / 2 - 6, &ui_figtree_600_20, gewaehlt ? UI_SCHRIFT_AUF_AKZENT : p % 7 > 4 ? UI_FARBE_TEXT_LEISE : UI_FARBE_TEXT, z,
                       LV_TEXT_ALIGN_CENTER);
        if (belegt >> t & 1) ui_flaeche(f, x + 35, y + h / 2 + 10, 7, 7, gewaehlt ? UI_SCHRIFT_AUF_AKZENT : UI_AKZENT_SYSTEM, LV_OPA_COVER, 4);
        ui_bei_tipp(f, tag_getippt, (void *)(intptr_t)t);
    }
}

void ui_monatsblatt(lv_obj_t *k, int x, int y, int w, int h)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (!z.stand) {
        ui_text(k, x + 12, y + 20, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Die Uhr ist noch nicht gestellt");
        return;
    }
    const int j = z.tm.tm_year + 1900, m = z.tm.tm_mon + 1, erster = wochentag(j, m, 1), tage = monatstage(j, m);
    const int b = w / 7, zh = (h - 26) / ((erster + tage + 6) / 7), d = LV_MIN(40, zh);
    uint32_t belegt = 0;
    for (int i = 0; i < s_anzahl; i++) for (int t = 1; t <= tage; t++) if (am(&s_termine[i], j, m, t)) belegt |= 1u << t;
    for (int i = 0; i < 7; i++) ui_text_breite(k, x + i * b, b, y + 10, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, UI_TAGE_KURZ[(i + 1) % 7], LV_TEXT_ALIGN_CENTER);
    for (int t = 1; t <= tage; t++) {
        const int p = erster + t - 1, tx = x + p % 7 * b, ty = y + 26 + p / 7 * zh + zh / 2;
        const bool heute = t == z.tm.tm_mday;
        char n[4];
        if (heute) ui_flaeche(k, tx + (b - d) / 2, ty - d / 2, d, d, UI_AKZENT_SYSTEM, LV_OPA_COVER, d / 2);
        snprintf(n, sizeof n, "%d", t);
        ui_text_breite(k, tx, b, ty, &ui_figtree_600_18, heute ? UI_SCHRIFT_AUF_AKZENT : p % 7 > 4 ? UI_FARBE_TEXT_LEISE : UI_FARBE_TEXT, n, LV_TEXT_ALIGN_CENTER);
        if (belegt >> t & 1) ui_flaeche(k, tx + b / 2 - 3, ty + 12, 6, 6, heute ? UI_SCHRIFT_AUF_AKZENT : UI_AKZENT_SYSTEM, LV_OPA_COVER, 3);
    }
}

/* -- Termin bearbeiten -- */

static termin_t s_entwurf;

static void titel_da(const char *text)
{
    if (text) strlcpy(s_entwurf.titel, text, sizeof s_entwurf.titel);
    else if (s_index == s_anzahl) s_index = -1;
    neu();
}

static void titel_fragen(void)
{
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = s_index == s_anzahl ? "Neuer Termin" : "Termin umbenennen", .hinweis = "Was steht an?",
                                          .vorgabe = s_entwurf.titel, .knopf = "Weiter", .mindestens = 1, .hoechstens = 60,
                                          .leiste = UI_APPS, .fertig = titel_da }));
}

static void umbenennen(lv_event_t *e) { titel_fragen(); }

static void neuer(lv_event_t *e)
{
    if (s_anzahl == TERMINE) {
        ui_hinweis("Mehr als 200 Termine passen nicht");
        return;
    }
    ui_zeit_t z;
    ui_zeit(&z);
    s_entwurf = (termin_t){ s_tag.j, s_tag.m, s_tag.t, z.stand && z.tm.tm_hour < 23 ? z.tm.tm_hour + 1 : 12, 0, NIE, 2, "" };
    s_index = s_anzahl;
    titel_fragen();
}

static void eintrag_getippt(int nr, ui_teil_t teil)
{
    s_index = s_heute[nr];
    s_entwurf = s_termine[s_index];
    neu();
}

static void form_fertig(lv_event_t *e)
{
    const int was = (intptr_t)lv_event_get_user_data(e); /* 0 zurück, 1 speichern, 2 löschen */
    if (was == 1) {
        if (s_index == s_anzahl && !anhaengen()) return;
        s_termine[s_index] = s_entwurf;
        s_tag = (tag_t){ s_entwurf.jahr, s_entwurf.monat, s_entwurf.tag };
        s_jahr = s_tag.j;
        s_monat = s_tag.m;
    } else if (was == 2) {
        s_anzahl--;
        memmove(&s_termine[s_index], &s_termine[s_index + 1], (s_anzahl - s_index) * sizeof *s_termine);
    }
    if (was) sichern();
    s_index = -1;
    neu();
}

static void datum_text(int w, char *z, size_t n)
{
    snprintf(z, n, "%s, %d. %s %d", UI_TAGE_KURZ[(wochentag(s_entwurf.jahr, s_entwurf.monat, s_entwurf.tag) + 1) % 7], s_entwurf.tag,
             UI_MONATE[s_entwurf.monat - 1], s_entwurf.jahr);
}

/* Das Datum zählt als Tagesnummer. Umgerechnet wird vor dem Anzeigen, deshalb läuft es hier über den Text. */
static int s_datum_nr;
static void datum_schritt(int w, char *z, size_t n)
{
    for (; s_datum_nr < w; s_datum_nr++) {
        if (++s_entwurf.tag > monatstage(s_entwurf.jahr, s_entwurf.monat)) {
            s_entwurf.tag = 1;
            if (++s_entwurf.monat > 12) s_entwurf.monat = 1, s_entwurf.jahr++;
        }
    }
    for (; s_datum_nr > w; s_datum_nr--) {
        if (!--s_entwurf.tag) {
            if (!--s_entwurf.monat) s_entwurf.monat = 12, s_entwurf.jahr--;
            s_entwurf.tag = monatstage(s_entwurf.jahr, s_entwurf.monat);
        }
    }
    datum_text(w, z, n);
}

static void stunde_text(int w, char *z, size_t n)
{
    if (w < 0) snprintf(z, n, "ganztägig");
    else snprintf(z, n, "%02d", w);
}
static void stunde_neu(lv_event_t *e)
{
    s_entwurf.stunde = (intptr_t)lv_event_get_param(e);
    if (s_entwurf.stunde < 0) s_entwurf.minute = 0;
}
static void minute_text(int w, char *z, size_t n) { snprintf(z, n, "%02d", w); }
static void minute_neu(lv_event_t *e) { if (s_entwurf.stunde >= 0) s_entwurf.minute = (intptr_t)lv_event_get_param(e); }
static void wdh_text(int w, char *z, size_t n)
{
    static const char *const t[] = { "Nie", "Täglich", "Wöchentlich", "Monatlich", "Jährlich" };
    snprintf(z, n, "%s", t[w]);
}
static void wdh_neu(lv_event_t *e) { s_entwurf.wdh = (intptr_t)lv_event_get_param(e); }
static void vorher_text(int w, char *z, size_t n)
{
    static const char *const t[] = { "Keine", "Zum Termin", "10 Minuten vorher", "1 Stunde vorher", "1 Tag vorher" };
    snprintf(z, n, "%s", t[w]);
}
static void vorher_neu(lv_event_t *e) { s_entwurf.vorher = (intptr_t)lv_event_get_param(e); }
static void nichts(lv_event_t *e) { }

static void formular(lv_obj_t *k)
{
    static const char *const namen[] = { "Datum", "Uhrzeit", "Wiederholen", "Erinnerung" };
    lv_obj_t *t = ui_flaeche(k, 430, 98, 562, 62, 0xFFFFFF, 18, 20);
    lv_obj_set_style_bg_opa(t, 56, LV_STATE_PRESSED);
    ui_text_breite(t, 450, 480, 129, &ui_sora_600_24, UI_FARBE_TEXT, s_entwurf.titel, LV_TEXT_ALIGN_LEFT);
    ui_icon(t, 962, 129, &ui_icon_stift, UI_FARBE_TEXT_LEISE);
    ui_bei_tipp(t, umbenennen, NULL);
    for (int i = 0; i < 4; i++) ui_text(k, 444, 212 + i * 72, &ui_figtree_600_19, UI_FARBE_TEXT, namen[i]);
    s_datum_nr = nummer(s_entwurf.jahr, s_entwurf.monat, s_entwurf.tag);
    ui_schritte(k, 988, 212, 380, s_datum_nr, nummer(2000, 1, 1), nummer(2150, 1, 1), 1, false, datum_schritt, nichts, NULL);
    ui_schritte(k, 814, 284, 206, s_entwurf.stunde, -1, 23, 1, true, stunde_text, stunde_neu, NULL);
    ui_schritte(k, 988, 284, 166, s_entwurf.minute, 0, 55, 5, true, minute_text, minute_neu, NULL);
    ui_schritte(k, 988, 356, 380, s_entwurf.wdh, 0, 4, 1, true, wdh_text, wdh_neu, NULL);
    ui_schritte(k, 988, 428, 380, s_entwurf.vorher, 0, 4, 1, true, vorher_text, vorher_neu, NULL);
    ui_knopf(k, 430, 506, 160, 62, 0, &ui_figtree_600_19, "Zurück", form_fertig, NULL);
    if (s_index < s_anzahl) ui_knopf(k, 602, 506, 160, 62, 0, &ui_figtree_600_19, "Löschen", form_fertig, (void *)2);
    ui_knopf(k, 774, 506, 218, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Speichern", form_fertig, (void *)1);
}

static void eintrag(int nr, ui_eintrag_t *z)
{
    const termin_t *e = &s_termine[s_heute[nr]];
    strlcpy(z->titel, e->titel, sizeof z->titel);
    if (e->stunde < 0) strlcpy(z->unter, "ganztägig", sizeof z->unter);
    else snprintf(z->unter, sizeof z->unter, "%02d:%02d", e->stunde, e->minute);
    if (e->wdh) {
        char w[20];
        wdh_text(e->wdh, w, sizeof w);
        w[0] |= 32; /* mitten im Satz klein */
        const int n = strlen(z->unter);
        snprintf(z->unter + n, sizeof z->unter - n, ", %s", w);
    }
    z->aktiv = s_heute[nr] == s_index;
}

bool ui_termin(int i, ui_eintrag_t *z)
{
    if (i >= s_anzahl) return false;
    const termin_t *e = &s_termine[i];
    strlcpy(z->titel, e->titel, sizeof z->titel);
    snprintf(z->rechts, sizeof z->rechts, "%s%d. %s %d", e->wdh ? "seit " : "", e->tag, UI_MONATE[e->monat - 1], e->jahr);
    return true;
}

void ui_termin_oeffnen(int i)
{
    if (i < s_anzahl) {
        s_index = i;
        s_entwurf = s_termine[i];
        s_tag = (tag_t){ s_entwurf.jahr, s_entwurf.monat, s_entwurf.tag };
        s_jahr = s_tag.j;
        s_monat = s_tag.m;
    }
    ui_oeffnen(UI_KALENDER);
}

lv_obj_t *ui_kalender(void)
{
    ui_zeit_t z;
    ui_zeit(&z);
    if (!s_tag.j) {
        s_tag = z.stand ? (tag_t){ z.tm.tm_year + 1900, z.tm.tm_mon + 1, z.tm.tm_mday } : (tag_t){ 2027, 1, 1 };
        s_jahr = s_tag.j;
        s_monat = s_tag.m;
    }
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_KALENDER);
    ui_kopf(s, "Kalender");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    char t[60];
    ui_text(l, 134, 120, &ui_sora_600_24, UI_FARBE_TEXT, UI_TAGE[(wochentag(s_tag.j, s_tag.m, s_tag.t) + 1) % 7]);
    snprintf(t, sizeof t, "%d. %s %d", s_tag.t, UI_MONATE[s_tag.m - 1], s_tag.j);
    ui_text(l, 134, 148, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, t);
    s_heute_anzahl = termine_am(s_tag.j, s_tag.m, s_tag.t, s_heute);
    if (s_index > s_anzahl) s_index = -1;
    s_liste = ui_liste(l, 120, 172, 270, 322, 62, eintrag, eintrag_getippt);
    ui_liste_anzahl(s_liste, s_heute_anzahl);
    if (!s_heute_anzahl) ui_text(l, 134, 196, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Keine Termine");
    ui_knopf(l, 126, 508, 258, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neuer Termin", neuer, NULL);
    if (s_index >= 0) formular(r);
    else monat(r);
    ui_seite_fertig(s);
    return s;
}
