/* Stiftleiste J7: Pins lesen, schalten und messen */
#include <stdio.h>

#include "board.h"
#include "ui_intern.h"

static int s_pin;
static lv_obj_t *s_wert, *s_stand[BOARD_PIN_ANZAHL];
static const char *const ART[] = { "Frei", "Eingang", "Pull-up", "Pull-down", "Ausgang", "PWM", "Spannung" };

static void wert_text(int i, char *z, size_t n)
{
    const board_pin_t a = board_pin_art(i);
    const int w = board_pin_lesen(i);
    if (a == BOARD_PIN_FREI || w < 0) snprintf(z, n, "–");
    else if (a == BOARD_PIN_MESSEN) snprintf(z, n, "%d,%02d V", w / 1000, w % 1000 / 10);
    else if (a == BOARD_PIN_PWM) snprintf(z, n, "%d %%", w);
    else snprintf(z, n, "%s", w ? "High" : "Low");
}

static void stellen(lv_timer_t *t)
{
    char z[24];
    for (int i = 0; i < BOARD_PIN_ANZAHL; i++) {
        wert_text(i, z, sizeof z);
        ui_text_setzen(s_stand[i], z);
        if (i == s_pin) ui_text_setzen(s_wert, z);
    }
}

static void gewaehlt(lv_event_t *e)
{
    s_pin = (intptr_t)lv_event_get_user_data(e);
    ui_neu_zeichnen();
}

static void art_neu(lv_event_t *e)
{
    const board_pin_t a = (intptr_t)lv_event_get_user_data(e);
    if (board_pin_setzen(s_pin, a, a == BOARD_PIN_PWM ? 50 : 0) != ESP_OK) ui_hinweis(a == BOARD_PIN_PWM ? "Höchstens vier Pins mit PWM zugleich" : "Der Pin lässt sich nicht umstellen");
    ui_neu_zeichnen();
}

static void schalten(lv_event_t *e)
{
    board_pin_setzen(s_pin, BOARD_PIN_AUSGANG, ui_schalter_an(e));
    stellen(NULL);
}

static void pwm(lv_event_t *e)
{
    board_pin_setzen(s_pin, BOARD_PIN_PWM, lv_slider_get_value(lv_event_get_current_target(e)));
    stellen(NULL);
}

static void alle_frei(lv_event_t *e)
{
    for (int i = 0; i < BOARD_PIN_ANZAHL; i++) board_pin_setzen(i, BOARD_PIN_FREI, 0);
    ui_neu_zeichnen();
}

void ui_pins_seite(lv_obj_t *s)
{
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    lv_obj_t *f = ui_rollfeld(l, 120, 92, 270, 484);
    for (int i = 0; i < BOARD_PIN_ANZAHL; i++) {
        const int y = 94 + i * 56;
        const bool an = i == s_pin;
        const uint32_t c = an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT;
        lv_obj_t *o = ui_flaeche(f, 122, y, 266, 52, an ? UI_AKZENT_SYSTEM : 0xFFFFFF, an ? LV_OPA_COVER : LV_OPA_TRANSP, 18);
        if (!an) lv_obj_set_style_bg_opa(o, 31, LV_STATE_PRESSED);
        char z[16];
        snprintf(z, sizeof z, "GPIO %d", BOARD_PINS[i]);
        ui_text(o, 142, y + 26, &ui_figtree_600_19, c, z);
        s_stand[i] = ui_text_rechts(o, 262, 108, y + 26, &ui_figtree_400_16, an ? c : UI_FARBE_TEXT_LEISE, "");
        ui_bei_tipp(o, gewaehlt, (void *)(intptr_t)i);
    }
    char z[24];
    const board_pin_t a = board_pin_art(s_pin);
    snprintf(z, sizeof z, "GPIO %d", BOARD_PINS[s_pin]);
    ui_text(r, 444, 122, &ui_sora_600_24, UI_FARBE_TEXT, z);
    s_wert = ui_text_rechts(r, 700, 278, 122, &ui_sora_600_30, UI_FARBE_TEXT, "");
    for (int i = 0, n = 0; i < 7; i++) {
        if (i == BOARD_PIN_MESSEN && !board_pin_misst(s_pin)) continue;
        ui_knopf(r, 444 + n % 4 * 135, 164 + n / 4 * 70, 129, 60, i == (int)a ? UI_AKZENT_SYSTEM : 0, &ui_figtree_600_18, ART[i], art_neu, (void *)(intptr_t)i);
        n++;
    }
    if (a == BOARD_PIN_AUSGANG) {
        ui_text(r, 444, 350, &ui_figtree_600_19, UI_FARBE_TEXT, "Eingeschaltet");
        ui_schalter(r, 908, 350, board_pin_lesen(s_pin) > 0, schalten, NULL);
    } else if (a == BOARD_PIN_PWM) {
        ui_text(r, 444, 350, &ui_figtree_600_19, UI_FARBE_TEXT, "Tastverhältnis, 1 kHz");
        ui_regler(r, 456, 394, 510, 0, 100, board_pin_lesen(s_pin), pwm);
    } else if (a == BOARD_PIN_MESSEN && !board_pin_geeicht()) {
        ui_text(r, 444, 350, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE, "Ohne Werkskalibrierung des Chips, nur ungefähr");
    }
    lv_obj_t *t = ui_text(r, 444, 446, &ui_figtree_400_16, UI_FARBE_TEXT_LEISE,
                          "Die Pins arbeiten mit 3,3 V. Mehr Spannung beschädigt den Chip. Was hier eingestellt ist, bleibt bis zum Neustart.");
    lv_obj_set_width(t, 534);
    ui_knopf(r, 444, 508, 260, 62, 0, &ui_figtree_600_19, "Alle freigeben", alle_frei, NULL);
    ui_seite_fertig(s);
    stellen(NULL);
    ui_seite_takt(s, stellen, 200);
}
