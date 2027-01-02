/* Der obere Teil von Einstellungen > Updates: Version, Neuigkeiten, Fortschritt. Die Zeilen darunter stehen bei den
 * übrigen in ui_einstellungen.c. */
#include <stdio.h>
#include <string.h>

#include "esp_system.h"
#include "sys_update.h"
#include "ui_intern.h"

#define X 441
#define B 540
static lv_obj_t *s_balken, *s_knopf;
static sys_update_stand_t s_u;

static void tun(lv_event_t *e)
{
    switch (s_u.zustand) {
    case SYS_UPDATE_VERFUEGBAR: sys_update_installieren(); break;
    case SYS_UPDATE_BEREIT: esp_restart(); break;
    case SYS_UPDATE_SUCHT: case SYS_UPDATE_LAEDT: case SYS_UPDATE_PRUEFT: break;
    default: sys_update_suchen();
    }
}

static void prozent(void)
{
    char p[8];
    snprintf(p, sizeof p, "%d %%", s_u.prozent);
    ui_knopf_text(s_knopf, p);
    lv_obj_set_width(s_balken, B * s_u.prozent / 100);
}

int ui_updates_oben(lv_obj_t *f, int y)
{
    sys_update_stand(&s_u);
    const bool neu = s_u.zustand == SYS_UPDATE_VERFUEGBAR || s_u.zustand == SYS_UPDATE_LAEDT ||
                     s_u.zustand == SYS_UPDATE_PRUEFT || s_u.zustand == SYS_UPDATE_BEREIT;
    static const char *const zeilen[] = { "Installiert", "Sucht auf GitHub", "Auf dem neuesten Stand", "Update verfügbar",
                                          "Wird geladen", "Wird geprüft", "Bereit zum Neustart" };
    static const char *const knoepfe[] = { "Nach Updates suchen", "Sucht", "Erneut suchen", "Installieren", "",
                                           "Wird geprüft", "Neu starten", "Erneut versuchen" };
    ui_text_breite(f, X, 320, y + 28, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, s_u.zustand == SYS_UPDATE_FEHLER ? s_u.fehler : zeilen[s_u.zustand],
                   LV_TEXT_ALIGN_LEFT);

    /* Groß nur die drei Zahlen, der Zusatz einer Vorabversion steht rechts */
    const char *v = neu ? s_u.version : sys_update_version();
    int a, b, c, n = 0;
    char gross[24] = "–", z[64] = "";
    if (sscanf(v, "%d.%d.%d%n", &a, &b, &c, &n) == 3) snprintf(gross, sizeof gross, "%d.%d.%d", a, b, c);
    lv_obj_set_style_text_letter_space(ui_text(f, X, y + 88, &ui_sora_200_92, UI_FARBE_TEXT, gross), -6, 0);
    ui_text_rechts(f, 761, 220, y + 28, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, !n ? "Testversion" : v[n] ? v : neu ? "GitHub-Release" : "");
    if (neu) {
        snprintf(z, sizeof z, "%d,%d MB, signiert", (int)(s_u.groesse / 1000000), (int)(s_u.groesse / 100000 % 10));
        ui_text_rechts(f, 761, 220, y + 54, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, z);
    }

    int unten = y + 142;
    for (int i = 0; neu && i < 4 && s_u.notizen[i][0]; i++) {
        ui_icon(f, X + 11, unten + 13, &ui_icon_haken, UI_AKZENT_SYSTEM);
        lv_obj_t *l = ui_text(f, X + 36, unten + 13, &ui_figtree_400_18, UI_FARBE_TEXT, s_u.notizen[i]);
        lv_obj_set_width(l, B - 36);
        lv_obj_update_layout(l);
        unten += lv_obj_get_height(l) + 10;
    }
    if (neu) unten += 8;
    s_balken = NULL;
    if (neu && s_u.zustand != SYS_UPDATE_VERFUEGBAR) {
        ui_flaeche(f, X, unten, B, 10, 0xFFFFFF, 46, 5);
        s_balken = ui_flaeche(f, X, unten, B, 10, UI_AKZENT_SYSTEM, LV_OPA_COVER, 5);
        unten += 22;
    }
    s_knopf = ui_knopf(f, X, unten, B, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, knoepfe[s_u.zustand], tun, NULL);
    if (s_u.zustand == SYS_UPDATE_LAEDT) prozent();
    return unten + 72;
}

bool ui_updates_takt(void)
{
    sys_update_stand_t n;
    sys_update_stand(&n);
    /* Wer beim Laden zusieht, soll nicht im Ruhemodus landen */
    if (n.zustand == SYS_UPDATE_LAEDT || n.zustand == SYS_UPDATE_PRUEFT) lv_display_trigger_activity(NULL);
    if (!memcmp(&n, &s_u, sizeof n)) return false;
    const bool nur_prozent = n.zustand == SYS_UPDATE_LAEDT && s_u.zustand == SYS_UPDATE_LAEDT;
    s_u = n;
    if (nur_prozent) prozent();
    return !nur_prozent;
}
