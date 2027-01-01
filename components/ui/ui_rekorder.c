/* Sprachaufnahmen. Mit SD-Karte landen sie dort, sonst im internen Speicher. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "board.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "ui_intern.h"

#define AUFNAHMEN 100
typedef struct { char name[40]; uint32_t groesse; } aufnahme_t;
static aufnahme_t *s_a;
static int s_anzahl, s_loeschen;
static bool s_lief;
static char s_spielt[40];
static lv_obj_t *s_zeit, *s_pegel, *s_knopf, *s_liste, *s_leer, *s_hinweis;

static void ordner(char *z, size_t n)
{
    if (sys_sd_da()) snprintf(z, n, "%s/Aufnahmen", sys_pfad_sd());
    else snprintf(z, n, "%s/aufnahmen", sys_pfad_daten());
}

static int nach_name(const void *a, const void *b) { return strcmp(((const aufnahme_t *)b)->name, ((const aufnahme_t *)a)->name); }

static void einlesen(void)
{
    char o[48], p[128];
    ordner(o, sizeof o);
    s_anzahl = 0;
    if (!s_a) s_a = malloc(AUFNAHMEN * sizeof *s_a);
    DIR *d = s_a ? opendir(o) : NULL;
    for (struct dirent *e; d && (e = readdir(d)) && s_anzahl < AUFNAHMEN;) {
        const size_t n = strlen(e->d_name);
        struct stat st;
        if (n < 5 || n >= sizeof s_a->name || strcasecmp(e->d_name + n - 4, ".wav")) continue;
        strcpy(s_a[s_anzahl].name, e->d_name);
        snprintf(p, sizeof p, "%s/%s", o, s_a[s_anzahl].name);
        if (stat(p, &st)) continue;
        s_a[s_anzahl++].groesse = st.st_size;
    }
    if (d) closedir(d);
    qsort(s_a, s_a ? s_anzahl : 0, sizeof *s_a, nach_name);
    ui_liste_anzahl(s_liste, s_anzahl);
    lv_obj_set_flag(s_leer, LV_OBJ_FLAG_HIDDEN, s_anzahl);
}

static void fuellen(int nr, ui_eintrag_t *z)
{
    strlcpy(z->titel, s_a[nr].name, sizeof z->titel);
    z->titel[strlen(z->titel) - 4] = 0;
    const int s = s_a[nr].groesse / (BOARD_MIKRO_HZ * 2);
    char g[16];
    ui_groesse_text(s_a[nr].groesse, g, sizeof g);
    snprintf(z->unter, sizeof z->unter, "%d:%02d, %s", s / 60, s % 60, g);
    z->aktiv = !strcmp(s_spielt, s_a[nr].name);
    z->aktion = &ui_icon_muell;
    z->icon = z->aktiv ? &ui_icon_stopp : &ui_icon_play;
}

static void loeschen_ja(void)
{
    char o[48], p[128];
    ordner(o, sizeof o);
    snprintf(p, sizeof p, "%s/%s", o, s_a[s_loeschen].name);
    remove(p);
    if (ui_offen() == UI_REKORDER) einlesen();
}

static void getippt(int nr, ui_teil_t teil)
{
    if (teil != UI_AKTION) {
        const bool aus = !strcmp(s_spielt, s_a[nr].name);
        s_spielt[0] = 0;
        if (aus) {
            sys_musik_aus();
        } else {
            char o[48], p[128];
            ordner(o, sizeof o);
            snprintf(p, sizeof p, "%s/%s", o, s_a[nr].name);
            strcpy(s_spielt, s_a[nr].name);
            sys_musik_datei(p);
        }
        ui_liste_anzahl(s_liste, s_anzahl);
        return;
    }
    s_loeschen = nr;
    ui_frage("Aufnahme löschen?", s_a[nr].name, "Löschen", loeschen_ja);
}

static void druecken(lv_event_t *e)
{
    int s, p;
    if (sys_aufnahme_laeuft(&s, &p)) {
        sys_aufnahme_stopp();
        return;
    }
    char o[48], pfad[96], name[40];
    ui_zeit_t z;
    ui_zeit(&z);
    sys_musik_aus(); /* sonst nimmt das Mikrofon den Lautsprecher mit auf */
    ordner(o, sizeof o);
    mkdir(o, 0777);
    if (z.stand) {
        snprintf(name, sizeof name, "%04d-%02d-%02d %02d.%02d.%02d", z.tm.tm_year + 1900, z.tm.tm_mon + 1, z.tm.tm_mday, z.tm.tm_hour, z.tm.tm_min, z.tm.tm_sec);
    } else {
        snprintf(name, sizeof name, "Aufnahme %lu", (unsigned long)lv_tick_get());
    }
    snprintf(pfad, sizeof pfad, "%s/%s.wav", o, name);
    if (!sys_aufnahme_start(pfad)) ui_hinweis("Aufnahme startet nicht");
}

static void stellen(lv_timer_t *t)
{
    int s, p;
    const bool an = sys_aufnahme_laeuft(&s, &p);
    char z[16];
    snprintf(z, sizeof z, "%02d:%02d", s / 60, s % 60);
    ui_text_setzen(s_zeit, z);
    ui_balken_stellen(s_pegel, an ? p : 0);
    ui_iconknopf_bild(s_knopf, an ? &ui_icon_stopp_g : &ui_icon_mic_g);
    ui_text_setzen(s_hinweis, an ? "Nimmt auf" : sys_sd_da() ? "Speichert auf der SD-Karte" : "Speichert intern");
    if (an) lv_display_trigger_activity(NULL);
    if (s_lief && !an) einlesen();
    s_lief = an;
    sys_musik_stand_t m;
    sys_musik_stand(&m);
    static bool spielte;
    if (spielte && m.zustand == SYS_MUSIK_AUS && s_spielt[0]) {
        s_spielt[0] = 0;
        ui_liste_anzahl(s_liste, s_anzahl);
    }
    spielte = m.zustand != SYS_MUSIK_AUS;
}

static void weg(lv_event_t *e)
{
    free(s_a);
    s_a = NULL;
    s_anzahl = 0;
}

lv_obj_t *ui_rekorder(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_REKORDER);
    ui_kopf(s, "Rekorder");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    s_zeit = ui_text_breite(l, 116, 278, 200, &ui_sora_200_92, UI_FARBE_TEXT, "00:00", LV_TEXT_ALIGN_CENTER);
    lv_obj_set_style_text_letter_space(s_zeit, -5, 0);
    s_pegel = ui_balken(l, 145, 282, 220, 10, UI_AKZENT_TOOLS, 0);
    s_knopf = ui_iconknopf(l, 255, 390, 120, 0xFF6464, &ui_icon_mic_g, druecken, NULL);
    s_hinweis = ui_text_breite(l, 126, 258, 500, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_CENTER);
    s_liste = ui_liste(r, 424, 94, 574, 480, 64, fuellen, getippt);
    s_leer = ui_text(r, 444, 130, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Noch keine Aufnahmen");
    ui_seite_fertig(s);
    einlesen();
    stellen(NULL);
    ui_seite_takt(s, stellen, 150);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}
