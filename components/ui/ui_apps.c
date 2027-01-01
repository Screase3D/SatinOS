/* App-Übersicht */
#include "ui_intern.h"

static const ui_app_t APPS[UI_BEREICHE] = {
    [UI_UHR] = { "Uhr", &ui_icon_timer, &ui_icon_timer_g, UI_ORANGE },
    [UI_KALENDER] = { "Kalender", &ui_icon_cal, &ui_icon_cal_g, UI_AKZENT_GAMING },
    [UI_AUFGABEN] = { "Aufgaben", &ui_icon_todo, &ui_icon_todo_g, UI_AKZENT_BILDSCHIRM },
    [UI_NOTIZEN] = { "Notizen", &ui_icon_note, &ui_icon_note_g, UI_GELB },
    [UI_RECHNER] = { "Rechner", &ui_icon_calc, &ui_icon_calc_g, UI_TUERKIS },
    [UI_MUSIK] = { "Musik", &ui_icon_music, &ui_icon_music_g, UI_PINK },
    [UI_REKORDER] = { "Rekorder", &ui_icon_mic, &ui_icon_mic_g, 0xFF6464 },
    [UI_DATEIEN] = { "Dateien", &ui_icon_file, &ui_icon_file_g, UI_AKZENT_BILDSCHIRM },
    [UI_TOOLS] = { "Tools", &ui_icon_tools, &ui_icon_tools_g, UI_AKZENT_TOOLS },
    [UI_MITTEILUNGEN] = { "Mitteilungen", &ui_icon_bell, &ui_icon_bell_g, 0xB79BFF },
    [UI_UPDATES] = { "Updates", &ui_icon_neu, &ui_icon_neu_g, UI_AKZENT_TOOLS },
    [UI_TERMINAL] = { "Terminal", &ui_icon_terminal, &ui_icon_terminal_g, 0xB4C2CC },
    [UI_EINSTELLUNGEN] = { "Einstellungen", &ui_icon_gear, &ui_icon_gear_g, 0xB4C2CC },
};
static const uint8_t ORDNUNG[] = { UI_UHR, UI_KALENDER, UI_AUFGABEN, UI_NOTIZEN, UI_RECHNER, UI_MUSIK, UI_REKORDER, UI_DATEIEN,
                                   UI_TERMINAL, UI_TOOLS, UI_MITTEILUNGEN, UI_EINSTELLUNGEN };

const ui_app_t *ui_app(ui_bereich_t b) { return b < UI_BEREICHE && APPS[b].name ? &APPS[b] : NULL; }

static void getippt(lv_event_t *e) { ui_oeffnen((ui_bereich_t)(intptr_t)lv_event_get_user_data(e)); }

lv_obj_t *ui_apps(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_APPS);
    ui_kopf(s, "Apps");
    ui_suchknopf(s);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    for (int i = 0; i < (int)sizeof ORDNUNG; i++) {
        const ui_app_t *a = &APPS[ORDNUNG[i]];
        const int x = 130 + i % 6 * 144, y = 124 + i / 6 * 220, m = x + 70;
        lv_obj_t *f = ui_flaeche(k, x, y, 140, 190, 0xFFFFFF, LV_OPA_TRANSP, 26);
        lv_obj_set_style_bg_opa(f, 26, LV_STATE_PRESSED);
        lv_obj_t *kachel = ui_flaeche(f, m - 46, y + 18, 92, 92, a->farbe, LV_OPA_COVER, 28);
        ui_icon(kachel, m, y + 64, a->gross, UI_SCHRIFT_AUF_AKZENT);
        ui_text_breite(f, x + 2, 136, y + 138, &ui_figtree_600_18, UI_FARBE_TEXT, a->name, LV_TEXT_ALIGN_CENTER);
        ui_bei_tipp(f, getippt, (void *)(intptr_t)ORDNUNG[i]);
    }
    ui_seite_fertig(s);
    return s;
}
