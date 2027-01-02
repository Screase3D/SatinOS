/* Mitteilungen */
#include <stdio.h>
#include <string.h>

#include "sys_meldung.h"
#include "ui_intern.h"

static sys_meldung_t s_m[SYS_MELDUNGEN];
static int s_anzahl;
static lv_obj_t *s_liste, *s_leer;

static void fuellen(int nr, ui_eintrag_t *z)
{
    static const struct { const lv_image_dsc_t *icon; uint32_t farbe; } art[SYS_MELDUNG_ARTEN] = {
        [SYS_MELDUNG_SYSTEM] = { &ui_icon_chip, UI_FARBE_TEXT }, [SYS_MELDUNG_UPDATE] = { &ui_icon_neu, UI_AKZENT_TOOLS },
        [SYS_MELDUNG_UHR] = { &ui_icon_timer, UI_ORANGE }, [SYS_MELDUNG_KALENDER] = { &ui_icon_cal, UI_AKZENT_GAMING },
        [SYS_MELDUNG_SPEICHER] = { &ui_icon_sd, UI_AKZENT_BILDSCHIRM }, [SYS_MELDUNG_WLAN] = { &ui_icon_wlan, UI_TUERKIS },
    };
    const sys_meldung_t *m = &s_m[nr];
    z->icon = art[m->art].icon;
    z->farbe = art[m->art].farbe;
    z->aktion = &ui_icon_x;
    strlcpy(z->titel, m->titel, sizeof z->titel);
    strlcpy(z->unter, m->text, sizeof z->unter);
    if (!m->zeit) return;
    struct tm t;
    ui_zeit_t jetzt;
    ui_zeit(&jetzt);
    localtime_r(&m->zeit, &t);
    if (t.tm_yday == jetzt.tm.tm_yday) snprintf(z->rechts, sizeof z->rechts, "%02d:%02d", t.tm_hour, t.tm_min);
    else snprintf(z->rechts, sizeof z->rechts, "%s %02d:%02d", UI_TAGE_KURZ[t.tm_wday], t.tm_hour, t.tm_min);
}

static void lesen(void)
{
    s_anzahl = sys_meldungen(s_m, SYS_MELDUNGEN);
    ui_liste_anzahl(s_liste, s_anzahl);
    lv_obj_set_flag(s_leer, LV_OBJ_FLAG_HIDDEN, s_anzahl);
}

static void getippt(int nr, ui_teil_t teil)
{
    if (teil == UI_AKTION) {
        sys_meldung_loeschen(s_m[nr].nr);
        lesen();
        return;
    }
    switch (s_m[nr].art) {
    case SYS_MELDUNG_UPDATE:
        ui_einstellungen_bereich("Updates");
        ui_oeffnen(UI_EINSTELLUNGEN);
        break;
    case SYS_MELDUNG_UHR: ui_oeffnen(UI_UHR); break;
    case SYS_MELDUNG_KALENDER: ui_oeffnen(UI_KALENDER); break;
    case SYS_MELDUNG_SPEICHER: ui_oeffnen(UI_DATEIEN); break;
    default: break;
    }
}

static void alle_weg(lv_event_t *e)
{
    sys_meldung_loeschen(0);
    lesen();
}

lv_obj_t *ui_mitteilungen(void)
{
    sys_meldungen_gelesen();
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_MITTEILUNGEN);
    ui_kopf(s, "Mitteilungen");
    lv_obj_t *k = ui_glas(s, UI_KARTE_GANZ);
    s_liste = ui_liste(k, 128, 96, 864, 394, 66, fuellen, getippt);
    s_leer = ui_text(k, 146, 130, &ui_figtree_400_20, UI_FARBE_TEXT_LEISE, "Keine Mitteilungen");
    ui_knopf(k, 142, 506, 260, 62, 0, &ui_figtree_600_19, "Alle löschen", alle_weg, NULL);
    ui_seite_fertig(s);
    lesen();
    return s;
}
