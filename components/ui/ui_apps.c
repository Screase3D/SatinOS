/* App-Übersicht */
#include <string.h>

#include "sys_werte.h"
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
    [UI_FOTOS] = { "Fotos", &ui_icon_photo, &ui_icon_photo_g, UI_AKZENT_TOOLS },
    [UI_TOOLS] = { "Tools", &ui_icon_tools, &ui_icon_tools_g, 0xFF9B7A },
    [UI_MITTEILUNGEN] = { "Mitteilungen", &ui_icon_bell, &ui_icon_bell_g, 0xB79BFF },
    [UI_TERMINAL] = { "Terminal", &ui_icon_terminal, &ui_icon_terminal_g, 0xB4C2CC },
    [UI_PC] = { "PC", &ui_icon_pc, &ui_icon_pc_g, UI_AKZENT_BILDSCHIRM },
    [UI_EINSTELLUNGEN] = { "Einstellungen", &ui_icon_gear, &ui_icon_gear_g, 0xB4C2CC },
};
/* So stehen sie ab Werk. Die eigene Reihenfolge steht als ein Buchstabe je App in den Einstellungen. */
static const uint8_t AB_WERK[] = { UI_UHR, UI_KALENDER, UI_AUFGABEN, UI_NOTIZEN, UI_FOTOS, UI_MUSIK, UI_DATEIEN, UI_RECHNER,
                                   UI_REKORDER, UI_PC, UI_TERMINAL, UI_TOOLS, UI_MITTEILUNGEN, UI_EINSTELLUNGEN };
#define APPS_ANZAHL (int)sizeof AB_WERK
/* Feste Kennung, die Nummern in ui_bereich_t verschieben sich mit neuen Apps */
static const char KENNUNG[UI_BEREICHE] = { [UI_UHR] = 'u', [UI_KALENDER] = 'k', [UI_AUFGABEN] = 'a', [UI_NOTIZEN] = 'n', [UI_FOTOS] = 'f', [UI_MUSIK] = 'm',
                                           [UI_DATEIEN] = 'd', [UI_RECHNER] = 'r', [UI_REKORDER] = 's', [UI_TERMINAL] = 't', [UI_PC] = 'p', [UI_TOOLS] = 'w',
                                           [UI_MITTEILUNGEN] = 'b', [UI_EINSTELLUNGEN] = 'e' };
static uint8_t s_folge[UI_BEREICHE];
static bool s_ordnen;
static int s_erste = -1; /* beim Anordnen schon angetippt */

ui_bereich_t ui_app_kennung(char k)
{
    for (int i = 0; k && i < UI_BEREICHE; i++) if (KENNUNG[i] == k) return i;
    return UI_BEREICHE;
}
char ui_app_kennung_von(ui_bereich_t b) { return KENNUNG[b]; }
int ui_apps_liste(const uint8_t **folge)
{
    *folge = AB_WERK;
    return APPS_ANZAHL;
}

static void folge_laden(void)
{
    char z[32];
    int n = 0;
    bool da[UI_BEREICHE] = { false };
    sys_wert_text("app_folge", z, sizeof z);
    for (const char *p = z; *p; p++) {
        const int b = ui_app_kennung(*p);
        if (b < UI_BEREICHE && !da[b]) da[s_folge[n++] = b] = true;
    }
    /* Neue Apps kommen ans Ende, ohne eigene Reihenfolge entsteht so die ab Werk */
    for (int i = 0; i < APPS_ANZAHL; i++) if (!da[AB_WERK[i]]) s_folge[n++] = AB_WERK[i];
}

const ui_app_t *ui_app(ui_bereich_t b) { return b < UI_BEREICHE && APPS[b].name ? &APPS[b] : NULL; }

static void getippt(lv_event_t *e)
{
    const int i = (intptr_t)lv_event_get_user_data(e);
    if (!s_ordnen) {
        ui_oeffnen(s_folge[i]);
        return;
    }
    if (s_erste >= 0 && s_erste != i) {
        const uint8_t t = s_folge[i];
        char z[UI_BEREICHE + 1] = "";
        s_folge[i] = s_folge[s_erste];
        s_folge[s_erste] = t;
        for (int k = 0; k < APPS_ANZAHL; k++) z[k] = KENNUNG[s_folge[k]];
        sys_wert_text_setzen("app_folge", z);
    }
    s_erste = s_erste < 0 ? i : -1;
    ui_neu_zeichnen();
}

static void anordnen(lv_event_t *e)
{
    s_ordnen = !s_ordnen;
    s_erste = -1;
    ui_neu_zeichnen();
}
static void weg(lv_event_t *e) { if (ui_offen() != UI_APPS) s_ordnen = false; }

lv_obj_t *ui_apps(void)
{
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_APPS);
    folge_laden();
    ui_kopf(s, s_ordnen ? "Zwei Apps antippen, sie tauschen" : "Apps");
    if (!s_ordnen) ui_suchknopf(s);
    ui_knopf(s, s_ordnen ? 744 : 688, 18, 146, 48, s_ordnen ? UI_AKZENT_SYSTEM : 0, &ui_figtree_600_17, s_ordnen ? "Fertig" : "Anordnen", anordnen, NULL);
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    for (int i = 0; i < APPS_ANZAHL; i++) {
        const ui_app_t *a = &APPS[s_folge[i]];
        const int x = 122 + i % 7 * 126, y = 116 + i / 7 * 226, m = x + 60;
        lv_obj_t *f = ui_flaeche(k, x, y, 120, 200, 0xFFFFFF, s_ordnen ? i == s_erste ? 70 : 14 : LV_OPA_TRANSP, 26);
        lv_obj_set_style_bg_opa(f, 26, LV_STATE_PRESSED);
        lv_obj_t *kachel = ui_flaeche(f, m - 46, y + 22, 92, 92, a->farbe, LV_OPA_COVER, 28);
        ui_icon(kachel, m, y + 68, a->gross, UI_SCHRIFT_AUF_AKZENT);
        ui_text_breite(f, x + 1, 118, y + 146, &ui_figtree_600_17, UI_FARBE_TEXT, a->name, LV_TEXT_ALIGN_CENTER);
        ui_bei_tipp(f, getippt, (void *)(intptr_t)i);
    }
    ui_seite_fertig(s);
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, NULL);
    return s;
}
