/* Aufgabenliste */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys_speicher.h"
#include "ui_intern.h"

typedef struct { bool fertig; char text[66 * 2]; } aufgabe_t;
#define AUFGABEN 200
static aufgabe_t *s_a;
static int s_anzahl, s_platz, s_index;
static lv_obj_t *s_liste, *s_leer;

static bool anhaengen(const char *text, bool fertig)
{
    if (s_anzahl == AUFGABEN) return false;
    if (s_anzahl == s_platz) {
        aufgabe_t *neu = realloc(s_a, (s_platz + 20) * sizeof *neu);
        if (!neu) return false;
        s_a = neu;
        s_platz += 20;
    }
    strlcpy(s_a[s_anzahl].text, text, sizeof s_a->text);
    s_a[s_anzahl++].fertig = fertig;
    return true;
}

static void pfad(char *z, size_t n) { snprintf(z, n, "%s/aufgaben.txt", sys_pfad_daten()); }

static void sichern(void)
{
    const size_t platz = s_anzahl * sizeof *s_a + 8;
    char p[40], *t = malloc(platz);
    int n = 0;
    for (int i = 0; t && i < s_anzahl; i++) n += snprintf(t + n, platz - n, "%c %s\n", s_a[i].fertig ? 'x' : '-', s_a[i].text);
    pfad(p, sizeof p);
    if (!t || !sys_datei_schreiben(p, t, n)) ui_hinweis("Aufgaben nicht gespeichert");
    free(t);
}

void ui_aufgaben_laden(void)
{
    char p[40];
    pfad(p, sizeof p);
    char *t = sys_datei_lesen(p, 64 * 1024, NULL), *rest = t;
    s_anzahl = 0;
    for (char *z; t && (z = strsep(&rest, "\n"));) if (strlen(z) > 2 && !anhaengen(z + 2, z[0] == 'x')) break;
    free(t);
}

int ui_aufgaben_offen(ui_eintrag_t *ziel, int platz)
{
    int n = 0;
    for (int i = 0; i < s_anzahl; i++) {
        if (s_a[i].fertig) continue;
        if (n < platz) strlcpy(ziel[n].titel, s_a[i].text, sizeof ziel[n].titel);
        n++;
    }
    return n;
}

bool ui_aufgabe(int i, ui_eintrag_t *z)
{
    if (i >= s_anzahl) return false;
    strlcpy(z->titel, s_a[i].text, sizeof z->titel);
    strcpy(z->rechts, s_a[i].fertig ? "Aufgabe, erledigt" : "Aufgabe");
    return true;
}

void ui_aufgabe_erledigen(int nr)
{
    for (int i = 0; i < s_anzahl; i++) {
        if (s_a[i].fertig || nr--) continue;
        s_a[i].fertig = true;
        sichern();
        return;
    }
}

/* ---- Seite ---- */

static void fuellen(int nr, ui_eintrag_t *z)
{
    strlcpy(z->titel, s_a[nr].text, sizeof z->titel);
    z->icon = s_a[nr].fertig ? &ui_icon_haken : &ui_icon_stopp;
    z->farbe = s_a[nr].fertig ? UI_AKZENT_TOOLS : UI_FARBE_TEXT_LEISE;
    z->blass = s_a[nr].fertig;
}

static void stellen(void)
{
    ui_liste_anzahl(s_liste, s_anzahl);
    lv_obj_set_flag(s_leer, LV_OBJ_FLAG_HIDDEN, s_anzahl);
}

static void text_da(const char *text)
{
    if (text && s_index < 0) {
        /* Neue stehen oben */
        if (anhaengen(text, false)) {
            const aufgabe_t neu = s_a[s_anzahl - 1];
            memmove(&s_a[1], &s_a[0], (s_anzahl - 1) * sizeof *s_a);
            s_a[0] = neu;
            sichern();
        }
    } else if (text) {
        strlcpy(s_a[s_index].text, text, sizeof s_a->text);
        sichern();
    }
    ui_oeffnen(UI_AUFGABEN);
}

static void fragen(int i)
{
    s_index = i;
    ui_zeigen(ui_eingabe(&(ui_eingabe_t){ .titel = i < 0 ? "Neue Aufgabe" : "Aufgabe ändern", .hinweis = "Was ist zu tun?", .vorgabe = i < 0 ? "" : s_a[i].text,
                                          .knopf = "Speichern", .mindestens = 1, .hoechstens = 60, .leiste = UI_APPS, .fertig = text_da }));
}

static void getippt(int nr, ui_teil_t teil)
{
    if (teil != UI_ICON) {
        fragen(nr);
        return;
    }
    s_a[nr].fertig = !s_a[nr].fertig;
    sichern();
    stellen();
}

static void neue(lv_event_t *e)
{
    if (s_anzahl == AUFGABEN) ui_hinweis("Mehr als 200 Aufgaben passen nicht");
    else fragen(-1);
}

static void aufraeumen(lv_event_t *e)
{
    int k = 0;
    for (int i = 0; i < s_anzahl; i++) if (!s_a[i].fertig) s_a[k++] = s_a[i];
    if (k == s_anzahl) return;
    s_anzahl = k;
    sichern();
    stellen();
}

lv_obj_t *ui_aufgaben(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_AUFGABEN);
    ui_kopf(s, "Aufgaben");
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    s_liste = ui_liste(k, 128, 96, 864, 394, 56, fuellen, getippt);
    s_leer = ui_text(k, 146, 130, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Nichts zu tun");
    ui_knopf(k, 142, 506, 260, 62, 0, &ui_figtree_600_19, "Erledigte löschen", aufraeumen, NULL);
    ui_knopf(k, 620, 506, 358, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neue Aufgabe", neue, NULL);
    stellen();
    ui_seite_fertig(s);
    return s;
}
