/* Notizen. Jede ist eine eigene Textdatei, die erste Zeile dient als Titel. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "sys_speicher.h"
#include "ui_intern.h"

#define NOTIZEN 200
#define LAENGE 8000
static int s_nr[NOTIZEN];
static char (*s_titel)[64];
static int s_anzahl, s_offen;   /* s_offen ist die Nummer der Datei, 0 ohne */
static char s_datei[SYS_PFAD];   /* der Editor bearbeitet diese Textdatei statt einer Notiz */
static lv_obj_t *s_feld;
static bool s_geaendert;

static void pfad(int nr, char *z, size_t n) { snprintf(z, n, "%s/notizen/%05d.txt", sys_pfad_daten(), nr); }
static int absteigend(const void *a, const void *b) { return *(const int *)b - *(const int *)a; }

static void einlesen(void)
{
    char p[48];
    snprintf(p, sizeof p, "%s/notizen", sys_pfad_daten());
    DIR *d = opendir(p);
    s_anzahl = 0;
    for (struct dirent *e; d && (e = readdir(d)) && s_anzahl < NOTIZEN;) {
        int nr;
        if (sscanf(e->d_name, "%d.txt", &nr) == 1 && nr > 0) s_nr[s_anzahl++] = nr;
    }
    if (d) closedir(d);
    qsort(s_nr, s_anzahl, sizeof *s_nr, absteigend);
    free(s_titel);
    s_titel = s_anzahl ? calloc(s_anzahl, sizeof *s_titel) : NULL;
    for (int i = 0; s_titel && i < s_anzahl; i++) {
        pfad(s_nr[i], p, sizeof p);
        FILE *f = fopen(p, "r");
        if (f && fgets(s_titel[i], sizeof *s_titel, f)) s_titel[i][strcspn(s_titel[i], "\n")] = 0;
        if (f) fclose(f);
        if (!s_titel[i][0]) strcpy(s_titel[i], "Ohne Titel");
    }
}

static void weg(lv_event_t *e)
{
    free(s_titel);
    s_titel = NULL;
}

/* ---- Schreiben ---- */

static void editor_zu(lv_event_t *e)
{
    /* Auch wenn das Display einschläft, geht nichts verloren */
    const char *text = lv_textarea_get_text(lv_event_get_target(e));
    char p[48];
    if (!s_geaendert) return;
    s_geaendert = false;
    if (s_datei[0]) {
        if (!sys_datei_schreiben(s_datei, text, strlen(text))) ui_hinweis("Nicht gespeichert, Speicher voll?");
        return;
    }
    if (!*text) {
        if (!s_offen) return;
        pfad(s_offen, p, sizeof p);
        remove(p);
        s_offen = 0;
        return;
    }
    if (!s_offen) {
        einlesen();
        weg(NULL);
        s_offen = s_anzahl ? s_nr[0] + 1 : 1;
        snprintf(p, sizeof p, "%s/notizen", sys_pfad_daten());
        mkdir(p, 0777);
    }
    pfad(s_offen, p, sizeof p);
    if (!sys_datei_schreiben(p, text, strlen(text))) ui_hinweis("Notiz nicht gespeichert, Speicher voll?");
}

static void taste(const char *z)
{
    s_geaendert = true;
    if (*z == '\b') lv_textarea_delete_char(s_feld);
    else lv_textarea_add_text(s_feld, z);
    /* Nach einem Satzende geht es groß weiter */
    const char *t = lv_textarea_get_text(s_feld);
    int b = 0;
    for (uint32_t rest = lv_textarea_get_cursor_pos(s_feld); rest; rest--) do b++; while (((uint8_t)t[b] & 0xC0) == 0x80);
    const bool leer = b > 0 && t[b - 1] == ' ';
    if (leer) b--;
    ui_tastatur_gross(!b || t[b - 1] == '\n' || (leer && strchr(".!?", t[b - 1])));
}

static void speichern_zu(lv_event_t *e)
{
    lv_obj_t *f = s_feld;
    s_feld = NULL;
    lv_obj_delete(f); /* speichert */
    ui_oeffnen(s_datei[0] ? UI_DATEIEN : UI_NOTIZEN);
}

static void editor(char *text, bool gross)
{
    s_geaendert = false;
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, s_datei[0] ? UI_DATEIEN : UI_NOTIZEN);
    lv_obj_t *k = ui_glas(s, 112, 16, 896, 260, 30);
    lv_obj_t *f = s_feld = lv_textarea_create(k);
    lv_obj_remove_style_all(f);
    lv_obj_set_size(f, 740, 228);
    ui_setzen(f, 138, 32);
    lv_obj_set_style_text_font(f, &ui_figtree_400_20, 0);
    lv_obj_set_style_text_color(f, lv_color_hex(UI_FARBE_TEXT), 0);
    lv_obj_set_style_text_line_space(f, 4, 0);
    lv_obj_set_style_border_side(f, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_width(f, 3, LV_PART_CURSOR);
    lv_obj_set_style_border_color(f, lv_color_hex(UI_AKZENT_SYSTEM), LV_PART_CURSOR);
    lv_obj_set_style_border_opa(f, LV_OPA_COVER, LV_PART_CURSOR);
    lv_obj_set_scrollbar_mode(f, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(f, LV_DIR_VER);
    lv_textarea_set_max_length(f, LAENGE);
    lv_textarea_set_text(f, text ? text : "");
    free(text);
    lv_obj_add_event_cb(f, editor_zu, LV_EVENT_DELETE, NULL);
    ui_iconknopf(k, 950, 66, 60, UI_AKZENT_SYSTEM, &ui_icon_haken, speichern_zu, NULL);
    ui_tastatur(s, "Zeile", taste);
    ui_seite_fertig(s);
    ui_tastatur_gross(gross);
    lv_obj_add_state(f, LV_STATE_FOCUSED); /* zeigt die Schreibmarke */
    ui_zeigen(s);
}

static void schreiben(bool neu)
{
    char p[48], *text = NULL;
    if (neu) s_offen = 0;
    if (s_offen) {
        pfad(s_offen, p, sizeof p);
        text = sys_datei_lesen(p, LAENGE + 1, NULL);
    }
    s_datei[0] = 0;
    editor(text, !s_offen);
}

/* Nur reiner Text in UTF-8. Alles andere käme verändert zurück auf die Karte. */
static bool lesbar(const char *t, size_t n)
{
    for (size_t i = 0; i < n;) {
        const uint8_t c = t[i++];
        if (c < 32 && c != '\n' && c != '\t' && c != '\r') return false;
        int mehr = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        if (mehr < 0) return false;
        while (mehr--) if (i >= n || ((uint8_t)t[i++] & 0xC0) != 0x80) return false;
    }
    return true;
}

void ui_text_bearbeiten(const char *pfad)
{
    size_t n = 0;
    char *text = sys_datei_lesen(pfad, LAENGE + 1, &n);
    if (!text || n > LAENGE || !lesbar(text, n)) {
        ui_hinweis(!text ? "Lässt sich nicht lesen" : n > LAENGE ? "Zu lang, hier gehen höchstens 8000 Zeichen" : "Die Datei enthält mehr als reinen Text");
        free(text);
        return;
    }
    strlcpy(s_datei, pfad, sizeof s_datei);
    editor(text, false);
}

/* ---- Übersicht ---- */

static void fuellen(int nr, ui_eintrag_t *z)
{
    strlcpy(z->titel, s_titel ? s_titel[nr] : "", sizeof z->titel);
    z->aktiv = s_nr[nr] == s_offen;
}

void ui_notiz_oeffnen(int nr)
{
    s_offen = nr;
    ui_oeffnen(UI_NOTIZEN);
}

int ui_notizen_letzte(ui_eintrag_t *z, int *nummern, int platz)
{
    einlesen();
    const int n = LV_MIN(platz, s_anzahl);
    for (int i = 0; s_titel && i < n; i++) {
        strlcpy(z[i].titel, s_titel[i], sizeof z->titel);
        nummern[i] = s_nr[i];
    }
    weg(NULL);
    return n;
}

static void getippt(int nr, ui_teil_t teil) { ui_notiz_oeffnen(s_nr[nr]); }

static void neue(lv_event_t *e)
{
    if (s_anzahl == NOTIZEN) ui_hinweis("Mehr als 200 Notizen passen nicht");
    else schreiben(true);
}
static void aendern(lv_event_t *e) { schreiben(false); }

static void loeschen_ja(void)
{
    char p[48];
    pfad(s_offen, p, sizeof p);
    remove(p);
    s_offen = 0;
    ui_oeffnen(UI_NOTIZEN);
}
static void loeschen(lv_event_t *e) { ui_frage("Notiz löschen?", "Sie lässt sich nicht wiederherstellen.", "Löschen", loeschen_ja); }

lv_obj_t *ui_notizen(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_NOTIZEN);
    ui_kopf(s, "Notizen");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    einlesen();
    int i = 0;
    while (i < s_anzahl && s_nr[i] != s_offen) i++;
    if (i == s_anzahl) s_offen = s_anzahl ? s_nr[i = 0] : 0;
    lv_obj_t *liste = ui_liste(l, 120, 94, 270, 402, 54, fuellen, getippt);
    ui_liste_anzahl(liste, s_anzahl);
    if (s_offen) ui_liste_zeigen(liste, i);
    ui_knopf(l, 126, 508, 258, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "Neue Notiz", neue, NULL);
    if (s_offen) {
        char p[48];
        pfad(s_offen, p, sizeof p);
        char *text = sys_datei_lesen(p, LAENGE + 1, NULL);
        lv_obj_t *f = ui_rollfeld(r, 442, 104, 540, 390);
        lv_obj_t *t = ui_text(f, 442, 118, &ui_figtree_400_20, UI_FARBE_TEXT, text ? text : "");
        lv_obj_set_width(t, 530);
        lv_obj_set_style_text_line_space(t, 4, 0);
        free(text);
        ui_knopf(r, 442, 508, 200, 62, 0, &ui_figtree_600_19, "Löschen", loeschen, NULL);
        ui_knopf(r, 654, 508, 328, 62, 0, &ui_figtree_600_19, "Bearbeiten", aendern, NULL);
    } else {
        ui_text(r, 442, 130, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, sys_daten_da() ? "Noch keine Notizen" : "Interner Speicher nicht verfügbar");
    }
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}
