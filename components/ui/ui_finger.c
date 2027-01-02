/* Vom Finger zum Bedienelement. Ein Finger trifft nicht auf den Pixel genau, deshalb:
 * - Wer knapp neben ein Element tippt, erwischt das nächstgelegene (Fangbereich).
 * - Kleines Verrutschen beim Tippen zählt nicht als Schieben, auf Knöpfen in rollbaren Flächen etwas mehr.
 * - Wer weit von einem Knopf wegzieht, hat es sich anders überlegt.
 * - Ein Tipp auf eine Seite, die beim Auflegen schon verlassen war, löst auf der neuen nichts aus. */
#include <stdio.h>

#include "board.h"
#include "esp_timer.h"
#include "sys_werte.h"
#include "ui_intern.h"

#define FANG 24      /* Pixel, 5,1 sind ein Millimeter */
#define FANG_KLEIN 12 /* von einer großen Fläche auf ein kleines Element darin */
#define RUHIG 8
#define RUHIG_REGLER 3
#define RUHIG_KNOPF 14
#define RUHIG_KURZ 22 /* auf Knöpfen am Anfang: Ein schneller Tipp rollt über die Fingerkuppe ab */
#define KURZ_MS 180
#define ABBRUCH 40   /* so weit außerhalb des Knopfs */

static struct { bool liegt, verworfen, los, knopf; lv_point_t start, versatz, roh; int ruhig; uint32_t seit; lv_area_t feld; } s_f;
static uint32_t s_seite_seit;
static bool s_seite_neu;

static lv_obj_t *unter(lv_point_t p)
{
    lv_obj_t *o = lv_indev_search_obj(lv_layer_top(), &p);
    return o ? o : lv_indev_search_obj(lv_screen_active(), &p);
}

/* Die kürzere Kante des Elements, 0 wenn dort nichts zum Tippen ist */
static int ziel(lv_point_t p, bool regler)
{
    lv_obj_t *o = unter(p);
    if (!o || lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) || lv_obj_has_state(o, LV_STATE_DISABLED)) return 0;
    if (lv_obj_check_type(o, &lv_slider_class)) return regler ? 1 : 0;
    return lv_obj_get_event_count(o) ? LV_MIN(lv_obj_get_width(o), lv_obj_get_height(o)) : 0;
}

static void fangen(void)
{
    static const int8_t RICHTUNG[16][2] = { { 0, 16 }, { 0, -16 }, { 16, 0 }, { -16, 0 }, { 11, 11 }, { -11, 11 }, { 11, -11 }, { -11, -11 },
                                            { 6, 15 }, { -6, 15 }, { 6, -15 }, { -6, -15 }, { 15, 6 }, { 15, -6 }, { -15, 6 }, { -15, -6 } };
    const int hier = ziel(s_f.start, true);
    s_f.versatz = (lv_point_t){ 0 };
    if (hier && hier < 110) return;
    for (int r = 4; r <= (hier ? FANG_KLEIN : FANG); r += 4) {
        for (int i = 0; i < 16; i++) {
            const lv_point_t v = { RICHTUNG[i][0] * r / 16, RICHTUNG[i][1] * r / 16 };
            const int da = ziel((lv_point_t){ s_f.start.x + v.x, s_f.start.y + v.y }, false);
            if (!da || (hier && da * 2 > hier)) continue;
            s_f.versatz = v;
            return;
        }
    }
}

/* Erst nach der ersten Bewegung fragen: Bei einem schnellen Wisch ist der Finger schon dann weit weg, und ob daraus ein
 * Rollen wird, entscheidet LVGL mit genau diesem Punkt. */
static bool im_feld(lv_point_t p) { return p.x >= s_f.feld.x1 && p.x <= s_f.feld.x2 && p.y >= s_f.feld.y1 && p.y <= s_f.feld.y2; }

static void weggezogen(lv_indev_t *indev)
{
    if (!s_f.knopf || lv_indev_get_scroll_obj(indev) || im_feld(s_f.roh)) return;
    s_f.knopf = false;
    lv_indev_wait_release(indev);
}

static void lesen(lv_indev_t *indev, lv_indev_data_t *d)
{
    board_finger_t m;
    bool neu = board_touch_holen(&m);
    while (neu && s_f.verworfen) { /* Rest eines verworfenen Tipps */
        if (!m.liegt) s_f.verworfen = false;
        neu = board_touch_holen(&m);
    }
    if (neu && m.liegt && !s_f.liegt) {
        if (s_seite_neu || (int32_t)(m.ms - s_seite_seit) < 0) {
            s_f.verworfen = true;
            neu = false;
            board_touch_wecken();
        } else {
            lv_obj_t *o = unter(s_f.start = s_f.roh = (lv_point_t){ m.x, m.y });
            s_f.liegt = true;
            s_f.seit = m.ms;
            s_f.los = false;
            s_f.knopf = false;
            s_f.ruhig = o && lv_obj_check_type(o, &lv_slider_class) ? RUHIG_REGLER : RUHIG;
            fangen();
            o = unter((lv_point_t){ s_f.start.x + s_f.versatz.x, s_f.start.y + s_f.versatz.y });
            s_f.knopf = o && lv_obj_has_flag(o, UI_ABBRECHBAR);
            if (s_f.knopf) {
                s_f.ruhig = RUHIG_KNOPF;
                lv_obj_get_coords(o, &s_f.feld);
                lv_area_increase(&s_f.feld, ABBRUCH, ABBRUCH);
            }
        }
    } else if (neu && m.liegt) {
        const bool vorher = s_f.los;
        s_f.roh = (lv_point_t){ m.x, m.y };
        const int ruhig = s_f.knopf && m.ms - s_f.seit < KURZ_MS ? RUHIG_KURZ : s_f.ruhig;
        if (LV_ABS(m.x - s_f.start.x) > ruhig || LV_ABS(m.y - s_f.start.y) > ruhig) s_f.los = true;
        if (vorher) weggezogen(indev);
    } else if (neu) {
        weggezogen(indev);
        s_f.liegt = false;
    }
    const lv_point_t p = s_f.los ? s_f.roh : s_f.start;
    d->point.x = LV_CLAMP(0, p.x + s_f.versatz.x, 1023);
    d->point.y = LV_CLAMP(0, p.y + s_f.versatz.y, 599);
    d->state = s_f.liegt ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (neu) board_touch_wecken(); /* vielleicht wartet schon die nächste Meldung */
}

static void gezeichnet(lv_event_t *e)
{
    if (!s_seite_neu) return;
    s_seite_neu = false;
    s_seite_seit = esp_timer_get_time() / 1000;
}

void ui_finger_neue_seite(void) { s_seite_neu = true; }

void ui_eichung_laden(void)
{
    char z[40];
    board_eichung_t e = BOARD_EICHUNG_WERK, n;
    sys_wert_text("eichung", z, sizeof z);
    if (sscanf(z, "%d %d %d %d", &n.mx, &n.vx, &n.my, &n.vy) == 4) e = n;
    board_touch_eichen(&e);
}

lv_indev_t *ui_finger_start(void)
{
    ui_eichung_laden();
    lv_indev_t *i = lv_indev_create();
    lv_indev_set_type(i, LV_INDEV_TYPE_POINTER);
    lv_indev_set_mode(i, LV_INDEV_MODE_EVENT); /* gelesen wird nur, wenn board_touch_wecken() ruft */
    lv_indev_set_read_cb(i, lesen);
    lv_indev_set_scroll_limit(i, 12);
    lv_display_add_event_cb(lv_display_get_default(), gezeichnet, LV_EVENT_REFR_READY, NULL);
    return i;
}
