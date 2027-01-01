/* Zugriff aus dem Browser: einschalten, Adresse und Code zeigen, Eingaben von dort annehmen */
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_web.h"
#include "sys_werte.h"
#include "ui_intern.h"

static sys_web_stand_t s_w;
static lv_obj_t *s_rest;

static void schalten(lv_event_t *e)
{
    sys_web_schalten(ui_schalter_an(e));
    ui_neu_zeichnen();
}
static void immer(lv_event_t *e) { sys_wert_setzen("web_immer", ui_schalter_an(e)); }
static void abmelden(lv_event_t *e)
{
    sys_web_abmelden();
    ui_neu_zeichnen();
}

static void rest_zeigen(void)
{
    char z[64];
    if (s_w.rest_min) snprintf(z, sizeof z, "%d verbunden, schaltet sich nach %d Min Ruhe ab", s_w.angemeldet, s_w.rest_min);
    else snprintf(z, sizeof z, "%d verbunden", s_w.angemeldet);
    ui_text_setzen(s_rest, z);
}

static void nachsehen(lv_timer_t *t)
{
    sys_web_stand_t n;
    sys_web_stand(&n);
    const bool anders = n.an != s_w.an || n.laeuft != s_w.laeuft || strcmp(n.adresse, s_w.adresse) || strcmp(n.code, s_w.code);
    if (anders) {
        ui_neu_zeichnen();
        return;
    }
    s_w = n;
    if (s_rest) rest_zeigen();
}

void ui_web_seite(lv_obj_t *s)
{
    sys_web_stand(&s_w);
    s_rest = NULL;
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    ui_text(l, 134, 126, &ui_figtree_600_19, UI_FARBE_TEXT, "Zugriff");
    ui_schalter(l, 306, 126, s_w.an, schalten, NULL);
    ui_text(l, 134, 190, &ui_figtree_600_19, UI_FARBE_TEXT, "Immer an");
    ui_schalter(l, 306, 190, sys_wert("web_immer", 0), immer, NULL);
    lv_obj_t *t = ui_text(l, 134, 246, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE,
                          "Für PC, Tablet und Handy im selben Netz: Dateien und Musik aufspielen, Notizen tippen, den Bildschirm sehen und bedienen.\n\n"
                          "Die Übertragung ist nicht verschlüsselt. In fremden Netzen besser ausgeschaltet lassen.");
    lv_obj_set_width(t, 244);
    if (s_w.an) ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, "Alle abmelden", abmelden, NULL);
    if (s_w.laeuft) {
        lv_obj_t *q = lv_qrcode_create(r);
        lv_qrcode_set_size(q, 232);
        lv_qrcode_set_dark_color(q, lv_color_hex(UI_FARBE_GRUND));
        lv_qrcode_set_light_color(q, lv_color_white());
        lv_qrcode_set_quiet_zone(q, true);
        lv_qrcode_update(q, s_w.adresse, strlen(s_w.adresse));
        ui_setzen(q, 444, 112);
        ui_text(r, 706, 130, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Mit dem Handy scannen");
        ui_text(r, 706, 156, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "oder im Browser öffnen:");
        ui_text(r, 706, 196, &ui_figtree_600_22, UI_FARBE_TEXT, s_w.adresse);
        ui_text(r, 444, 392, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "Code zum Anmelden");
        char z[12];
        snprintf(z, sizeof z, "%.3s %.3s", s_w.code, s_w.code + 3);
        ui_text(r, 444, 456, &ui_sora_200_92, UI_FARBE_TEXT, z);
        s_rest = ui_text_breite(r, 444, 536, 546, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "", LV_TEXT_ALIGN_LEFT);
        rest_zeigen();
    } else {
        ui_text_breite(r, 444, 536, 320, &ui_sora_600_24, UI_FARBE_TEXT, s_w.an ? "Wartet auf das WLAN" : "Ausgeschaltet", LV_TEXT_ALIGN_CENTER);
        ui_text_breite(r, 444, 536, 356, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, s_w.an ? "Die Adresse erscheint hier, sobald es verbunden ist." : "Zum Starten links einschalten.", LV_TEXT_ALIGN_CENTER);
    }
    ui_seite_fertig(s);
    ui_seite_takt(s, nachsehen, 500);
}

/* ---- Eingaben aus dem Browser, kommen aus dem Task des Servers ---- */

static void text(const char *t)
{
    if (!board_lvgl_lock(1000)) return;
    ui_tastatur_text(t);
    board_lvgl_unlock();
}

static void geaendert(const char *pfad)
{
    if (strcasestr(pfad, "/Musik")) sys_musik_einlesen();
    if (!board_lvgl_lock(1000)) return;
    if (ui_offen() == UI_DATEIEN) ui_neu_zeichnen();
    board_lvgl_unlock();
}

void ui_web_start(void) { sys_web_bedienung(&(sys_web_bedienung_t){ board_touch_melden, text, geaendert }); }
