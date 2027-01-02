/* Bildschirmsperre mit PIN */
#include <string.h>

#include "sys_pin.h"
#include "ui_intern.h"

#define STELLEN 4

static enum { ENTSPERREN, NEU, WIEDERHOLEN, FRAGEN } s_art;
static void (*s_danach)(void);
static bool s_gesperrt;
static char s_pin[STELLEN + 1], s_erste[STELLEN + 1];
static int s_falsch;
static uint32_t s_warten_ab;
static lv_obj_t *s_punkte[STELLEN], *s_titel, *s_uhr;

bool ui_gesperrt(void) { return s_gesperrt; }
void ui_sperren(void) { s_gesperrt = sys_pin_da(); }

static void zeigen(const char *titel)
{
    const int n = strlen(s_pin);
    for (int i = 0; i < STELLEN; i++) lv_obj_set_style_bg_opa(s_punkte[i], i < n ? LV_OPA_COVER : 60, 0);
    if (titel) lv_label_set_text(s_titel, titel);
}

static void fertig(void)
{
    if (s_art == NEU) {
        strcpy(s_erste, s_pin);
        s_art = WIEDERHOLEN;
        s_pin[0] = 0;
        zeigen("PIN wiederholen");
        return;
    }
    if (s_art == WIEDERHOLEN) {
        if (strcmp(s_erste, s_pin)) {
            s_art = NEU;
            s_pin[0] = 0;
            zeigen("Stimmt nicht überein. Neue PIN wählen");
            return;
        }
        sys_pin_setzen(s_pin);
        memset(s_pin, 0, sizeof s_pin);
        memset(s_erste, 0, sizeof s_erste);
        ui_oeffnen(UI_EINSTELLUNGEN);
        ui_hinweis("PIN gesetzt");
        return;
    }
    const bool ok = sys_pin_stimmt(s_pin);
    memset(s_pin, 0, sizeof s_pin);
    if (ok) {
        s_falsch = 0;
        if (s_art == FRAGEN) {
            s_danach();
            return;
        }
        s_gesperrt = false;
        ui_entsperrt();
    } else {
        /* Nach fünf falschen Versuchen eine halbe Minute Pause */
        if (++s_falsch % 5 == 0) s_warten_ab = lv_tick_get() | 1;
        zeigen("PIN stimmt nicht");
    }
}

static bool warten(void)
{
    if (!s_warten_ab || s_art == NEU || s_art == WIEDERHOLEN) return false;
    const uint32_t um = lv_tick_elaps(s_warten_ab);
    if (um >= 30000) {
        s_warten_ab = 0;
        zeigen("PIN eingeben");
        return false;
    }
    lv_label_set_text_fmt(s_titel, "Noch %d Sekunden warten", (int)(30 - um / 1000));
    return true;
}

static void taste(lv_event_t *e)
{
    const int t = (intptr_t)lv_event_get_user_data(e), n = strlen(s_pin);
    if (warten()) return;
    if (t < 0) {
        if (n) s_pin[n - 1] = 0;
    } else if (n < STELLEN) {
        s_pin[n] = '0' + t;
        s_pin[n + 1] = 0;
    }
    zeigen(NULL);
    if (strlen(s_pin) == STELLEN) fertig();
}

static void abbrechen(lv_event_t *e) { ui_oeffnen(UI_EINSTELLUNGEN); }

static void stellen(lv_timer_t *t)
{
    warten();
    ui_zeit_t z;
    ui_zeit(&z);
    ui_text_setzen(s_uhr, z.uhr);
}

static lv_obj_t *seite(const char *titel)
{
    s_pin[0] = 0;
    lv_obj_t *s = ui_seite_beginnen();
    ui_zeit_t z;
    ui_zeit(&z);
    s_uhr = ui_text(s, 90, 240, &ui_sora_200_104, UI_FARBE_TEXT, z.uhr);
    lv_obj_set_style_text_letter_space(s_uhr, -6, 0);
    ui_text(s, 98, 318, &ui_figtree_600_22, UI_FARBE_TEXT, z.datum);
    lv_obj_t *k = ui_glas(s, 560, 30, 400, 540, 36);
    s_titel = ui_text_breite(k, 570, 380, 72, &ui_figtree_600_20, UI_FARBE_TEXT, titel, LV_TEXT_ALIGN_CENTER);
    for (int i = 0; i < STELLEN; i++) s_punkte[i] = ui_flaeche(k, 706 + i * 30, 104, 18, 18, 0xFFFFFF, 60, 9);
    for (int i = 0; i < 12; i++) {
        const int mx = 650 + i % 3 * 110, my = 190 + i / 3 * 98;
        static const char *const text[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "", "0", "" };
        if (i == 9) {
            if (s_art != ENTSPERREN) ui_iconknopf(k, mx, my, 84, 0, &ui_icon_x, abbrechen, NULL);
        } else if (i == 11) {
            ui_iconknopf(k, mx, my, 84, 0, &ui_icon_links, taste, (void *)(intptr_t)-1);
        } else {
            ui_knopf(k, mx - 42, my - 42, 84, 84, 0, &ui_sora_600_30, text[i], taste, (void *)(intptr_t)(i == 10 ? 0 : i + 1));
        }
    }
    ui_seite_fertig(s);
    ui_seite_takt(s, stellen, 500);
    stellen(NULL);
    return s;
}

lv_obj_t *ui_sperre(void)
{
    s_art = ENTSPERREN;
    return seite("PIN eingeben");
}

void ui_pin_fragen(void (*danach)(void))
{
    s_danach = danach;
    if (!sys_pin_da()) {
        danach();
        return;
    }
    s_art = FRAGEN;
    ui_zeigen(seite("PIN eingeben"));
}

void ui_pin_waehlen(void)
{
    s_art = NEU;
    ui_zeigen(seite("Neue PIN wählen"));
}
