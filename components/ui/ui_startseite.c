/* Startbildschirm nach design/prototype/Main.html.
 * Regel: keine erfundenen Werte. Was noch keine Quelle hat, fehlt oder zeigt einen Strich. */
#include <time.h>

#include "board.h"
#include "esp_check.h"
#include "sys_wlan.h"
#include "ui.h"
#include "ui_intern.h"

#define GAMING_HELL 0xFF9C8C

static lv_obj_t *s_uhr, *s_datum, *s_zusatz, *s_tools;
static lv_timer_t *s_takt;
static int s_zuletzt;

static void karte_getippt(lv_event_t *e) { ui_oeffnen((ui_bereich_t)(intptr_t)lv_event_get_user_data(e)); }

static void uhr_stellen(lv_timer_t *t)
{
    static const char *const tage[] = { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" };
    static const char *const monate[] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
                                          "September", "Oktober", "November", "Dezember" };
    const time_t jetzt = time(NULL);
    struct tm z;
    localtime_r(&jetzt, &z);
    /* Ohne gestellte Uhr beginnt die Zeit 1970 */
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    const bool netz = w.zustand == SYS_WLAN_VERBUNDEN;
    const int stand = z.tm_year < 125 ? 0 : 1 + z.tm_yday * 1440 + z.tm_hour * 60 + z.tm_min;
    if (stand * 2 + netz == s_zuletzt) return;
    s_zuletzt = stand * 2 + netz;
    lv_label_set_text(s_tools, netz ? "WLAN verbunden" : "Kein WLAN");
    if (stand) {
        lv_label_set_text_fmt(s_uhr, "%02d:%02d", z.tm_hour, z.tm_min);
        lv_label_set_text_fmt(s_datum, "%s, %d. %s", tage[z.tm_wday], z.tm_mday, monate[z.tm_mon]);
        lv_label_set_text(s_zusatz, "");
    } else {
        lv_label_set_text(s_uhr, "–:–");
        lv_label_set_text(s_datum, "Uhrzeit nicht gestellt");
        lv_label_set_text(s_zusatz, netz ? "Wird gerade geholt" : "Kein WLAN");
    }
    lv_obj_update_layout(s_uhr);
    const int x = lv_obj_get_x(s_uhr) + lv_obj_get_width(s_uhr) + 20;
    lv_obj_set_x(s_zusatz, x);
    /* Ohne zweite Zeile sitzt das Datum mittig zur Uhr */
    ui_setzen(s_datum, x, (stand ? 64 : 53) - ui_figtree_600_21.line_height / 2);
}

static void kopfzeile(lv_obj_t *s)
{
    s_uhr = ui_text(s, 112, 64, &ui_sora_200_92, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
    s_datum = ui_text(s, 336, 53, &ui_figtree_600_21, UI_FARBE_TEXT, "");
    s_zusatz = ui_text(s, 336, 78, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");

    lv_obj_t *apps = ui_glas(s, 958, 39, 50, 50, 25);
    ui_icon(apps, 983, 64, &ui_icon_apps, UI_FARBE_TEXT);
    lv_obj_add_flag(apps, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *glocke = ui_glas(s, 898, 39, 50, 50, 25);
    ui_icon(glocke, 923, 64, &ui_icon_bell, UI_FARBE_TEXT);
    lv_obj_add_flag(glocke, LV_OBJ_FLAG_CLICKABLE);

    /* Breite richtet sich wie im Entwurf nach dem Text: 20 + Icon 20 + 9 + Text + 20, dazu der Rand */
    static const char *const text = "Kein PC";
    lv_point_t g;
    lv_text_get_size(&g, text, &ui_figtree_600_17, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int w = 71 + g.x, x = 888 - w;
    lv_obj_t *pille = ui_glas(s, x, 38, w, 52, 26);
    ui_icon(pille, x + 31, 64, &ui_icon_usb, UI_FARBE_TEXT);
    ui_text(pille, x + 50, 64, &ui_figtree_600_17, UI_FARBE_TEXT, text);
}

static lv_obj_t *karte(lv_obj_t *s, int x, const char *titel, const char *zeile, uint32_t farbe,
                       const lv_image_dsc_t *icon, ui_bereich_t ziel)
{
    lv_obj_t *k = ui_glas(s, x, 128, 288, 352, 30);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, karte_getippt, LV_EVENT_CLICKED, (void *)(intptr_t)ziel);
    ui_text(k, x + 19, 419, &ui_sora_600_24, UI_FARBE_TEXT, titel);
    lv_obj_t *l = ui_text(k, x + 19, 450, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, zeile);
    if (ziel == UI_BEREICH_TOOLS) s_tools = l;
    ui_akzentknopf(k, x + 217, 409, 52, 26, farbe, 28, 0x77, icon);
    return k;
}

/* Gezeichnetes Motiv aus dem Entwurf, zeigt keine Daten */
static void motiv_bildschirm(lv_obj_t *k, int x, int y)
{
    lv_obj_t *m = ui_flaeche(k, x - 1, y - 1, 252, 196, 0, LV_OPA_TRANSP, 15);
    lv_obj_set_style_border_width(m, 1, 0);
    lv_obj_set_style_border_color(m, lv_color_white(), 0);
    lv_obj_set_style_border_opa(m, 51, 0);
    lv_obj_t *b = ui_flaeche(m, x, y, 250, 194, 0, LV_OPA_TRANSP, 14);
    lv_obj_set_style_bg_image_src(b, &ui_vorschau_bild, 0);

    ui_flaeche(b, x + 18, y + 23, 125, 121, 0xF5F8FA, LV_OPA_COVER, 6);
    ui_flaeche(b, x + 18, y + 23, 125, 12, 0xDCE5EB, LV_OPA_COVER, 6);
    ui_flaeche(b, x + 18, y + 29, 125, 11, 0xDCE5EB, LV_OPA_COVER, 0);
    ui_flaeche(b, x + 28, y + 51, 75, 9, 0x9DB0BC, LV_OPA_COVER, 3);
    ui_flaeche(b, x + 28, y + 66, 97, 8, 0xC7D3DA, LV_OPA_COVER, 3);
    ui_flaeche(b, x + 28, y + 81, 55, 8, 0xC7D3DA, LV_OPA_COVER, 3);
    ui_flaeche(b, x + 155, y + 39, 78, 97, 0x18222C, LV_OPA_COVER, 6);
    ui_flaeche(b, x + 163, y + 47, 62, 50, UI_AKZENT_SYSTEM, LV_OPA_COVER, 4);
    ui_flaeche(b, x + 163, y + 105, 62, 7, 0x5D707D, LV_OPA_COVER, 3);
}

static void geloescht(lv_event_t *e) { lv_timer_delete(s_takt); }

lv_obj_t *ui_startseite(void)
{
    lv_obj_t *s = ui_seite_beginnen(UI_BILD_START);

    ui_leiste(s, UI_BEREICH_START);
    kopfzeile(s);

    lv_obj_t *k = karte(s, 112, "Bildschirm", "Kein PC verbunden", UI_AKZENT_BILDSCHIRM, &ui_icon_cast, UI_BEREICH_BILDSCHIRM);
    motiv_bildschirm(k, 132, 148);

    k = karte(s, 416, "Gaming", "Keine Spieldaten", UI_AKZENT_GAMING, &ui_icon_play, UI_BEREICH_GAMING);
    lv_obj_t *zahl = ui_text(k, 435, 196, &ui_sora_200_104, UI_FARBE_TEXT, "–");
    lv_obj_update_layout(zahl);
    ui_text(k, 435 + lv_obj_get_width(zahl) + 8, 225, &ui_figtree_600_18, GAMING_HELL, "FPS");
    ui_flaeche(k, 435, 340, 250, 1, 0xFFFFFF, UI_GLAS_RAND, 0);

    k = karte(s, 720, "Tools", "Kein WLAN", UI_AKZENT_TOOLS, &ui_icon_pfeil, UI_BEREICH_TOOLS);
    ui_text(k, 739, 157, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "2,4-GHz-Band");
    ui_flaeche(k, 739, 340, 250, 1, 0xFFFFFF, UI_GLAS_RAND, 0);

    /* Statt der drei Hinweise aus dem Entwurf eine Karte, bis es Quellen gibt */
    lv_obj_t *h = ui_glas(s, 112, 496, 896, 88, 26);
    ui_text(h, 135, 529, &ui_figtree_600_18, UI_FARBE_TEXT, "Keine Mitteilungen");
    ui_text(h, 135, 553, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "Hinweise und Termine erscheinen hier");

    ui_seite_fertig(s);
    s_zuletzt = -1;
    uhr_stellen(NULL);
    s_takt = lv_timer_create(uhr_stellen, 1000, NULL);
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, NULL);
    return s;
}

esp_err_t ui_starten(void)
{
    ESP_RETURN_ON_ERROR(ui_hintergrund_laden(), "ui", "Hintergrund");
    ESP_RETURN_ON_FALSE(board_lvgl_lock(1000), ESP_ERR_TIMEOUT, "ui", "LVGL belegt");
    ui_zeigen(ui_startseite());
    lv_refr_now(NULL);
    /* Die übrigen Seitenbilder gleich mitrechnen, solange das Licht noch aus ist. Dann öffnen sie ohne Wartezeit. */
    lv_obj_delete(ui_einstellungen());
    lv_obj_delete(ui_updates());
    lv_obj_delete(ui_eingabe("", "", 0, 1, "", NULL));
    board_lvgl_unlock();
    return ESP_OK;
}
