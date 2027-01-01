/* Updates nach design/prototype/Updates.html */
#include <stdio.h>
#include <string.h>

#include "esp_system.h"
#include "sys_update.h"
#include "sys_werte.h"
#include "ui_intern.h"

static lv_obj_t *s_karte, *s_zeile, *s_version, *s_rechts, *s_notizen, *s_balken, *s_knopf;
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

static void kanal(lv_event_t *e)
{
    sys_wert_setzen("beta", (intptr_t)lv_event_get_param(e));
    if (s_u.zustand != SYS_UPDATE_LAEDT && s_u.zustand != SYS_UPDATE_PRUEFT && s_u.zustand != SYS_UPDATE_BEREIT) sys_update_suchen();
}

static void merken(lv_event_t *e)
{
    sys_wert_setzen(lv_event_get_user_data(e), lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_CHECKED));
}

static void zurueck(lv_event_t *e) { sys_update_zurueck(); }

static void anzeigen(void)
{
    const bool neu = s_u.zustand == SYS_UPDATE_VERFUEGBAR || s_u.zustand == SYS_UPDATE_LAEDT ||
                     s_u.zustand == SYS_UPDATE_PRUEFT || s_u.zustand == SYS_UPDATE_BEREIT;
    static const char *const zeilen[] = { "Installiert", "Sucht auf GitHub", "Auf dem neuesten Stand", "Update verfügbar",
                                          "Wird geladen", "Wird geprüft", "Bereit zum Neustart" };
    static const char *const knoepfe[] = { "Nach Updates suchen", "Sucht", "Erneut suchen", "Installieren", "",
                                           "Wird geprüft", "Neu starten", "Erneut versuchen" };
    lv_label_set_text(s_zeile, s_u.zustand == SYS_UPDATE_FEHLER ? s_u.fehler : zeilen[s_u.zustand]);

    /* Groß nur die drei Zahlen, der Zusatz einer Vorabversion steht rechts */
    const char *v = neu ? s_u.version : sys_update_version();
    int a, b, c, n = 0;
    char gross[24] = "–";
    if (sscanf(v, "%d.%d.%d%n", &a, &b, &c, &n) == 3) snprintf(gross, sizeof gross, "%d.%d.%d", a, b, c);
    lv_label_set_text(s_version, gross);
    if (neu) {
        lv_label_set_text_fmt(s_rechts, "%s\n%d,%d MB, signiert", s_u.vorab ? v : "GitHub-Release",
                              (int)(s_u.groesse / 1000000), (int)(s_u.groesse / 100000 % 10));
    } else {
        lv_label_set_text(s_rechts, n && !v[n] ? "" : n ? v : "Testversion");
    }

    lv_obj_clean(s_notizen);
    for (int i = 0, y = 275; neu && i < 4 && s_u.notizen[i][0]; i++) {
        ui_icon(s_notizen, 152, y + 11, &ui_icon_haken, UI_AKZENT_SYSTEM);
        lv_obj_t *l = ui_text(s_notizen, 177, y + 11, &ui_figtree_400_18, UI_FARBE_TEXT, s_u.notizen[i]);
        lv_obj_set_width(l, 427);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 12;
    }
    lv_obj_set_width(s_balken, 463 * (s_u.zustand == SYS_UPDATE_LAEDT ? s_u.prozent :
                                      s_u.zustand == SYS_UPDATE_PRUEFT || s_u.zustand == SYS_UPDATE_BEREIT ? 100 : 0) / 100);
    if (s_u.zustand == SYS_UPDATE_LAEDT) {
        char p[8];
        snprintf(p, sizeof p, "%d %%", s_u.prozent);
        ui_knopf_text(s_knopf, p);
    } else {
        ui_knopf_text(s_knopf, knoepfe[s_u.zustand]);
    }
}

static void nachsehen(lv_timer_t *t)
{
    sys_update_stand_t n;
    sys_update_stand(&n);
    /* Wer beim Laden zusieht, soll nicht im Ruhemodus landen */
    if (n.zustand == SYS_UPDATE_LAEDT || n.zustand == SYS_UPDATE_PRUEFT) lv_display_trigger_activity(NULL);
    if (!memcmp(&n, &s_u, sizeof n)) return;
    const bool nur_prozent = n.zustand == SYS_UPDATE_LAEDT && s_u.zustand == SYS_UPDATE_LAEDT;
    s_u = n;
    if (nur_prozent) {
        char p[8];
        snprintf(p, sizeof p, "%d %%", n.prozent);
        ui_knopf_text(s_knopf, p);
        lv_obj_set_width(s_balken, 463 * n.prozent / 100);
    } else {
        anzeigen();
    }
}

static void geloescht(lv_event_t *e) { lv_timer_delete(lv_event_get_user_data(e)); }

lv_obj_t *ui_updates(void)
{
    static const char *const kanaele[] = { "Stabil", "Beta" };
    lv_obj_t *s = ui_seite_beginnen(UI_BILD_UPDATES);
    ui_leiste(s, UI_BEREICH_EINSTELLUNGEN);
    ui_einstellungen_kopf(s, "Updates", 1);

    s_karte = ui_glas(s, 112, 84, 521, 500, 30);
    s_zeile = ui_text(s_karte, 141, 119, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, "");
    s_version = ui_text(s_karte, 141, 178, &ui_sora_200_96, UI_FARBE_TEXT, "");
    lv_obj_set_style_text_letter_space(s_version, -6, 0);
    s_rechts = ui_text(s_karte, 404, 121, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "");
    lv_obj_set_width(s_rechts, 200);
    lv_obj_set_style_text_align(s_rechts, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_line_space(s_rechts, 4, 0);
    s_notizen = ui_flaeche(s_karte, 141, 260, 463, 200, 0, LV_OPA_TRANSP, 0);
    ui_flaeche(s_karte, 141, 473, 463, 12, 0xFFFFFF, 46, 6);
    s_balken = ui_flaeche(s_karte, 141, 473, 0, 12, UI_AKZENT_SYSTEM, LV_OPA_COVER, 6);
    s_knopf = ui_knopf(s_karte, 141, 499, 463, 60, UI_AKZENT_SYSTEM, &ui_figtree_700_20, "", tun, NULL);

    lv_obj_t *o = ui_glas(s, 649, 84, 359, 274, 30);
    ui_text(o, 674, 111, &ui_figtree_600_18, UI_FARBE_TEXT, "Kanal");
    ui_auswahl(o, 674, 132, 309, kanaele, 2, sys_wert("beta", 0), kanal);
    ui_flaeche(o, 674, 191, 309, 1, 0xFFFFFF, 26, 0);
    ui_text(o, 674, 231, &ui_figtree_600_18, UI_FARBE_TEXT, "Täglich suchen");
    ui_schalter(o, 913, 231, sys_wert("taeglich", 1), merken, "taeglich");
    ui_flaeche(o, 674, 270, 309, 1, 0xFFFFFF, 26, 0);
    ui_text(o, 674, 310, &ui_figtree_600_18, UI_FARBE_TEXT, "Nachts installieren");
    ui_schalter(o, 913, 310, sys_wert("nachts", 0), merken, "nachts");

    lv_obj_t *u = ui_glas(s, 649, 374, 359, 210, 30);
    char v[32], z[160];
    ui_text(u, 674, 410, &ui_figtree_600_18, UI_FARBE_TEXT, "Installiert");
    ui_text_rechts(u, 783, 200, 408, &ui_sora_400_22, UI_FARBE_TEXT, sys_update_version());
    const bool vorherige = sys_update_vorherige(v, sizeof v);
    if (sys_update_gescheitert(v, sizeof v)) snprintf(z, sizeof z, "Version %s ist nicht gestartet, deshalb läuft wieder diese.", v);
    else if (vorherige) snprintf(z, sizeof z, "Davor lief %s. Startet eine neue Version nicht, kehrt das Display von selbst zurück.", v);
    else snprintf(z, sizeof z, "Bleibt beim nächsten Update als Sicherung erhalten. Startet die neue Version nicht, läuft wieder diese.");
    lv_obj_t *l = ui_text(u, 674, 447, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, z);
    lv_obj_set_width(l, 309);
    lv_obj_set_style_text_line_space(l, 2, 0);
    lv_obj_t *k = ui_knopf(u, 674, 515, 309, 48, 0, &ui_figtree_600_17, "Zur vorherigen Version", zurueck, NULL);
    lv_obj_set_state(k, LV_STATE_DISABLED, !vorherige);

    ui_seite_fertig(s);
    sys_update_stand(&s_u);
    anzeigen();
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, lv_timer_create(nachsehen, 200, NULL));
    return s;
}
