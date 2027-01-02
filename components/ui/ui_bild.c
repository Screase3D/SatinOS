/* Warteschlange vor sys_lader.h: Wer ein Bild braucht, bestellt es hier und bekommt es später im LVGL-Task. */
#include <stdlib.h>
#include <string.h>

#include "ui_intern.h"

#define PLAETZE 4
typedef struct { ui_bild_da_t da; int nr; sys_auftrag_t *a; } posten_t;
static posten_t s_p[PLAETZE]; /* s_p[0] läuft gerade, wenn s_laeuft */
static int s_anzahl;
static bool s_laeuft;
static lv_timer_t *s_takt;

static void raus(int i)
{
    free(s_p[i].a);
    memmove(&s_p[i], &s_p[i + 1], (--s_anzahl - i) * sizeof *s_p);
}

static void anstossen(void)
{
    if (!s_laeuft && s_anzahl) s_laeuft = sys_lader_start(s_p[0].a);
    if (s_anzahl) lv_timer_resume(s_takt);
}

static void takt(lv_timer_t *t)
{
    sys_bild_fehler_t f;
    sys_bild_t b;
    if (s_laeuft && sys_lader_holen(&f, &b)) {
        const posten_t p = s_p[0];
        s_laeuft = false;
        raus(0);
        anstossen(); /* während der Empfänger das Bild einbaut, geht es schon weiter */
        if (p.da) p.da(p.nr, f, &b);
        else free(b.punkte);
    }
    anstossen();
    if (!s_anzahl) lv_timer_pause(s_takt);
}

bool ui_bild_frei(void) { return !s_anzahl; }

void ui_bild_auftrag(ui_bild_da_t da, int nr, const sys_auftrag_t *a)
{
    if (!s_takt) s_takt = lv_timer_create(takt, 15, NULL);
    sys_auftrag_t *neu = s_anzahl < PLAETZE ? malloc(sizeof *neu) : NULL;
    if (!neu) {
        free(a->punkte);
        da(nr, SYS_BILD_SPEICHER, &(sys_bild_t){ 0 });
        return;
    }
    *neu = *a;
    if (s_laeuft && s_p[0].a->art == SYS_BILD_LADEN && a->art == SYS_BILD_LADEN) sys_lader_abbrechen(false);
    s_p[s_anzahl++] = (posten_t){ da, nr, neu };
    anstossen();
}

void ui_bild_holen(ui_bild_da_t da, int nr, const char *pfad, int w, int h, bool fuellen, bool vorschau)
{
    sys_auftrag_t a = { .art = SYS_BILD_LADEN, .wunsch = { .w = w, .h = h, .fuellen = fuellen, .vorschau = vorschau } };
    strlcpy(a.pfad, pfad, sizeof a.pfad);
    ui_bild_auftrag(da, nr, &a);
}

void ui_bild_weg(ui_bild_da_t da)
{
    for (int i = s_anzahl - 1; i >= 0; i--) {
        if (s_p[i].da != da) continue;
        if (i || !s_laeuft) {
            raus(i);
        } else {
            s_p[0].da = NULL;
            sys_lader_abbrechen(false);
        }
    }
}

void ui_bild_setzen(lv_obj_t *o, lv_image_dsc_t *d, const sys_bild_t *b)
{
    *d = (lv_image_dsc_t){ .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = b->w, .h = b->h, .stride = b->w * 2 },
                           .data_size = b->w * b->h * 2, .data = b->punkte };
    if (!o) return;
    lv_image_set_src(o, NULL); /* dieselbe Adresse mit neuem Inhalt soll auffallen */
    lv_image_set_src(o, d);
}
