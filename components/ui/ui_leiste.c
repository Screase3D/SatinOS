#include "esp_log.h"
#include "ui_intern.h"

static const char *TAG = "ui";

void ui_oeffnen(ui_bereich_t bereich)
{
    static const char *const namen[UI_BEREICHE] = { "Start", "Bildschirm", "Gaming", "Tools", "Dashboard",
                                                    "Einstellungen", "Schnellzugriff" };
    static ui_bereich_t offen = UI_BEREICH_START;
    if (bereich == UI_BEREICH_EINSTELLUNGEN) {
        ui_zeigen(ui_einstellungen());
    } else if (bereich == UI_BEREICH_START) {
        if (offen != UI_BEREICH_START) ui_zeigen(ui_startseite());
    } else if (bereich == UI_BEREICH_RUHEMODUS) {
        if (offen != UI_BEREICH_RUHEMODUS) ui_zeigen(ui_ruhemodus());
    } else {
        ESP_LOGI(TAG, "%s: noch nicht gebaut", namen[bereich]);
        return;
    }
    offen = bereich;
}

void ui_zeigen(lv_obj_t *seite)
{
    lv_obj_t *alt = lv_screen_active();
    lv_screen_load(seite);
    if (alt) lv_obj_delete_async(alt); /* der Aufruf kommt oft aus einem Knopf der alten Seite */
}

static void getippt(lv_event_t *e) { ui_oeffnen((ui_bereich_t)(intptr_t)lv_event_get_user_data(e)); }

void ui_leiste(lv_obj_t *seite, ui_bereich_t aktiv)
{
    static const struct { const lv_image_dsc_t *icon; int y; } knoepfe[UI_BEREICHE] = {
        { &ui_icon_home, 28 }, { &ui_icon_screen, 90 }, { &ui_icon_pad, 152 }, { &ui_icon_tools, 214 },
        { &ui_icon_dash, 276 }, { &ui_icon_gear, 458 }, { &ui_icon_quick, 520 },
    };
    lv_obj_t *leiste = ui_glas(seite, 16, 16, 76, 568, 28);
    for (int i = 0; i < UI_BEREICHE; i++) {
        lv_obj_t *k;
        if (i == aktiv) {
            k = ui_akzentknopf(leiste, 28, knoepfe[i].y, 52, 18, UI_AKZENT_SYSTEM, 26, 0x88, knoepfe[i].icon);
        } else {
            k = ui_flaeche(leiste, 28, knoepfe[i].y, 52, 52, 0xFFFFFF, LV_OPA_TRANSP, 18);
            lv_obj_set_style_bg_opa(k, 31, LV_STATE_PRESSED);
            ui_icon(k, 54, knoepfe[i].y + 26, knoepfe[i].icon, UI_FARBE_TEXT);
        }
        lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(k, getippt, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}
