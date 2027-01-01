/* Musik von der SD-Karte */
#include <stdio.h>
#include <string.h>

#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_werte.h"
#include "ui_intern.h"

static sys_musik_stand_t s_m;
static lv_obj_t *s_titel, *s_interpret, *s_zeit, *s_dauer, *s_regler, *s_knopf, *s_liste, *s_leer, *s_neu, *s_zufall, *s_wieder;
static bool s_eingelesen;

static void zeit_text(int s, char *z, size_t n) { snprintf(z, n, "%d:%02d", s / 60, s % 60); }

static void fuellen(int nr, ui_eintrag_t *z)
{
    sys_musik_name(nr, z->titel, sizeof z->titel);
    z->icon = nr == s_m.stelle && s_m.zustand == SYS_MUSIK_LAEUFT ? &ui_icon_ton : &ui_icon_music;
    z->farbe = UI_PINK;
    z->aktiv = nr == s_m.stelle;
}

static void getippt(int nr, ui_teil_t teil) { sys_musik_spielen(nr); }

static void druecken(lv_event_t *e)
{
    if (s_m.zustand == SYS_MUSIK_AUS) sys_musik_spielen(0);
    else sys_musik_pause(s_m.zustand == SYS_MUSIK_LAEUFT);
}
static void weiter(lv_event_t *e) { sys_musik_weiter((intptr_t)lv_event_get_user_data(e)); }
static void neu_lesen(lv_event_t *e) { sys_musik_einlesen(); }

static void spulen(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) sys_musik_springen(lv_slider_get_value(s_regler));
}

static void laut(lv_event_t *e)
{
    const int w = lv_slider_get_value(lv_event_get_current_target(e));
    sys_ton_laut_setzen(w);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) sys_wert_setzen("laut", w);
}

static void modus_faerben(void)
{
    lv_obj_set_style_image_recolor(lv_obj_get_child(s_zufall, 0), lv_color_hex(s_m.zufall ? UI_AKZENT_SYSTEM : UI_FARBE_TEXT), 0);
    lv_obj_set_style_image_recolor(lv_obj_get_child(s_wieder, 0), lv_color_hex(s_m.wiederholen ? UI_AKZENT_SYSTEM : UI_FARBE_TEXT), 0);
}

static void modus(lv_event_t *e)
{
    if (lv_event_get_user_data(e)) s_m.wiederholen ^= 1;
    else s_m.zufall ^= 1;
    sys_musik_modus(s_m.zufall, s_m.wiederholen);
    modus_faerben();
}

static void stellen(bool alles)
{
    char z[16];
    const bool an = s_m.zustand != SYS_MUSIK_AUS;
    ui_text_setzen(s_titel, an ? s_m.titel : s_m.fehler[0] ? s_m.fehler : "Nichts läuft");
    ui_text_setzen(s_interpret, an ? s_m.interpret : "");
    zeit_text(s_m.sekunde, z, sizeof z);
    ui_text_setzen(s_zeit, an ? z : "–");
    zeit_text(s_m.dauer, z, sizeof z);
    ui_text_setzen(s_dauer, an && s_m.dauer ? z : "–");
    if (!lv_slider_is_dragged(s_regler)) lv_slider_set_value(s_regler, s_m.dauer ? s_m.sekunde * 100 / s_m.dauer : 0, LV_ANIM_OFF);
    ui_iconknopf_bild(s_knopf, s_m.zustand == SYS_MUSIK_LAEUFT ? &ui_icon_pause : &ui_icon_play);
    if (!alles) return;
    ui_liste_anzahl(s_liste, s_m.anzahl);
    lv_obj_set_flag(s_leer, LV_OBJ_FLAG_HIDDEN, s_m.anzahl);
    lv_obj_set_flag(s_neu, LV_OBJ_FLAG_HIDDEN, s_m.anzahl);
    lv_label_set_text(s_leer, s_m.liest_ein ? "Karte wird gelesen" : !sys_sd_da() ? "Keine lesbare SD-Karte. Sie muss mit\nFAT32 formatiert sein." : "Keine Musik gefunden. MP3 und WAV\nkönnen überall auf der Karte liegen.");
}

static void nachsehen(lv_timer_t *t)
{
    sys_musik_stand_t n;
    sys_musik_stand(&n);
    const bool alles = n.liste_nr != s_m.liste_nr || n.stelle != s_m.stelle || n.zustand != s_m.zustand || n.liest_ein != s_m.liest_ein;
    s_m = n;
    stellen(alles);
}

lv_obj_t *ui_musik(void)
{
    sys_musik_stand(&s_m);
    if (!s_eingelesen || (!s_m.anzahl && !s_m.liest_ein)) sys_musik_einlesen();
    s_eingelesen = true;
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_MUSIK);
    ui_kopf(s, "Musik");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    lv_obj_t *bild = ui_flaeche(l, 207, 106, 96, 96, UI_PINK, LV_OPA_COVER, 30);
    ui_icon(bild, 255, 154, &ui_icon_music_g, UI_SCHRIFT_AUF_AKZENT);
    s_titel = ui_text_breite(l, 126, 258, 232, &ui_figtree_600_20, UI_FARBE_TEXT, "", LV_TEXT_ALIGN_CENTER);
    s_interpret = ui_text_breite(l, 126, 258, 260, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_CENTER);
    s_regler = ui_regler(l, 140, 300, 230, 0, 100, 0, spulen);
    s_zeit = ui_text(l, 134, 326, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
    s_dauer = ui_text_rechts(l, 276, 100, 326, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
    ui_iconknopf(l, 170, 390, 60, 0, &ui_icon_prv, weiter, (void *)(intptr_t)-1);
    s_knopf = ui_iconknopf(l, 255, 390, 80, UI_AKZENT_SYSTEM, &ui_icon_play, druecken, NULL);
    ui_iconknopf(l, 340, 390, 60, 0, &ui_icon_nxt, weiter, (void *)1);
    s_zufall = ui_iconknopf(l, 210, 474, 52, 0, &ui_icon_zufall, modus, NULL);
    s_wieder = ui_iconknopf(l, 300, 474, 52, 0, &ui_icon_neu, modus, (void *)1);
    ui_icon(l, 144, 544, &ui_icon_ton, UI_FARBE_TEXT_LEISE);
    ui_regler(l, 176, 544, 190, 0, 100, sys_ton_laut(), laut);
    s_liste = ui_liste(r, 424, 94, 574, 480, 54, fuellen, getippt);
    s_leer = ui_text(r, 444, 130, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "");
    s_neu = ui_knopf(r, 444, 200, 220, 58, 0, &ui_figtree_600_19, "Erneut suchen", neu_lesen, NULL);
    ui_seite_fertig(s);
    modus_faerben();
    stellen(true);
    if (s_m.stelle >= 0) ui_liste_zeigen(s_liste, s_m.stelle);
    ui_seite_takt(s, nachsehen, 250);
    return s;
}
