/* Taschenrechner mit Punkt vor Strich, Klammern und Verlauf */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_intern.h"

static char s_text[80];     /* Eingabe, UTF-8 wie angezeigt */
static bool s_neu;          /* das Ergebnis steht da, die nächste Ziffer fängt neu an */
#define VERLAUF 12
static struct { char rechnung[80], ergebnis[32]; } s_verlauf[VERLAUF]; /* neuestes zuerst */
static int s_verlauf_anzahl;
static lv_obj_t *s_feld, *s_vorschau, *s_liste;

/* ---- Rechnen: einfacher Abstieg über die Rangfolge ---- */

static const char *s_p;
static bool s_falsch;
static int s_tiefe;

static bool nimm(const char *z)
{
    const size_t n = strlen(z);
    if (strncmp(s_p, z, n)) return false;
    s_p += n;
    return true;
}

static double summe(void);

static double wert(void)
{
    double w = 0;
    if (++s_tiefe > 30) s_falsch = true;
    if (s_falsch) {
        w = 0;
    } else if (nimm("−")) {
        w = -wert();
    } else if (nimm("(")) {
        w = summe();
        nimm(")"); /* darf am Ende fehlen */
    } else if (*s_p >= '0' && *s_p <= '9') {
        char z[40];
        int n = 0;
        while (((*s_p >= '0' && *s_p <= '9') || *s_p == ',') && n < 39) z[n++] = *s_p == ',' ? '.' : *s_p, s_p++;
        z[n] = 0;
        char *ende;
        w = strtod(z, &ende);
        if (*ende) s_falsch = true;
    } else {
        s_falsch = true;
    }
    for (;;) {
        if (nimm("²")) w *= w;
        else if (nimm("%")) w /= 100;
        else break;
    }
    s_tiefe--;
    return w;
}

static double produkt(void)
{
    double w = wert();
    while (!s_falsch) {
        if (nimm("×")) w *= wert();
        else if (nimm("÷")) w /= wert();
        else if (*s_p == '(') w *= wert();
        else break;
    }
    return w;
}

static double summe(void)
{
    double w = produkt();
    while (!s_falsch) {
        if (nimm("+")) w += produkt();
        else if (nimm("−")) w -= produkt();
        else break;
    }
    return w;
}

static bool rechnen(const char *text, char *ziel, size_t platz)
{
    s_p = text;
    s_falsch = false;
    s_tiefe = 0;
    const double w = summe();
    if (s_falsch || *s_p || !isfinite(w)) return false;
    char z[32];
    snprintf(z, sizeof z, fabs(w) >= 1e12 ? "%.8g" : "%.10g", fabs(w) < 1e-12 ? 0 : w);
    /* Komma statt Punkt, langes Minus */
    size_t n = 0;
    for (const char *p = z; *p && n + 4 < platz; p++) {
        if (*p == '-') memcpy(ziel + n, "−", 3), n += 3;
        else ziel[n++] = *p == '.' ? ',' : *p;
    }
    ziel[n] = 0;
    return true;
}

/* ---- Seite ---- */

static void zeigen(void)
{
    char e[32];
    /* Passt die Zahl nicht mehr in die Zeile, wird die Schrift kleiner */
    lv_obj_set_style_text_font(s_feld, strlen(s_text) < 24 ? &ui_sora_600_30 : &ui_figtree_600_22, 0);
    ui_text_setzen(s_feld, s_text[0] ? s_text : "0");
    ui_text_setzen(s_vorschau, !s_neu && s_text[0] && rechnen(s_text, e, sizeof e) && strcmp(e, s_text) ? e : "");
}

static void fuellen(int nr, ui_eintrag_t *z)
{
    strlcpy(z->titel, s_verlauf[nr].ergebnis, sizeof z->titel);
    strlcpy(z->unter, s_verlauf[nr].rechnung, sizeof z->unter);
}

static void anhaengen(const char *z)
{
    if (strlen(s_text) + strlen(z) < sizeof s_text - 1) strcat(s_text, z);
}

static void aus_verlauf(int nr, ui_teil_t teil)
{
    if (s_neu) s_text[0] = 0;
    s_neu = false;
    anhaengen(s_verlauf[nr].ergebnis);
    zeigen();
}

static bool operator_am_ende(int *stelle)
{
    static const char *const o[] = { "+", "−", "×", "÷" };
    const int n = strlen(s_text);
    for (int i = 0; i < 4; i++) {
        const int l = strlen(o[i]);
        if (n >= l && !strcmp(s_text + n - l, o[i])) {
            *stelle = n - l;
            return true;
        }
    }
    return false;
}

static void taste(lv_event_t *e)
{
    const char *z = lv_event_get_user_data(e);
    int n = strlen(s_text), o;
    if (!strcmp(z, "C")) {
        s_text[0] = 0;
        s_neu = false;
    } else if (!strcmp(z, "<")) {
        if (s_neu) s_text[0] = 0;
        else if (n) {
            do n--; while (n && ((uint8_t)s_text[n] & 0xC0) == 0x80);
            s_text[n] = 0;
        }
        s_neu = false;
    } else if (!strcmp(z, "=")) {
        char erg[32];
        if (s_neu || !s_text[0]) return;
        if (!rechnen(s_text, erg, sizeof erg)) {
            ui_text_setzen(s_vorschau, "Das geht nicht auf");
            return;
        }
        if (s_verlauf_anzahl < VERLAUF) s_verlauf_anzahl++;
        memmove(&s_verlauf[1], &s_verlauf[0], (s_verlauf_anzahl - 1) * sizeof *s_verlauf);
        strlcpy(s_verlauf[0].rechnung, s_text, sizeof s_verlauf[0].rechnung);
        strlcpy(s_verlauf[0].ergebnis, erg, sizeof s_verlauf[0].ergebnis);
        strlcpy(s_text, erg, sizeof s_text);
        s_neu = true;
        ui_liste_anzahl(s_liste, s_verlauf_anzahl);
    } else {
        const bool op = strchr("+", *z) || !strcmp(z, "−") || !strcmp(z, "×") || !strcmp(z, "÷");
        if (s_neu && !op && strcmp(z, "²") && strcmp(z, "%")) s_text[0] = 0;
        s_neu = false;
        /* Ein zweites Rechenzeichen ersetzt das erste, nur das Minus darf dahinter stehen */
        if (op && operator_am_ende(&o) && (strcmp(z, "−") || s_text[o] == '+' || !strcmp(s_text + o, "−"))) s_text[o] = 0;
        if (op && !s_text[0] && strcmp(z, "−")) anhaengen("0");
        anhaengen(z);
    }
    zeigen();
}

static void verlauf_leeren(lv_event_t *e)
{
    s_verlauf_anzahl = 0;
    ui_liste_anzahl(s_liste, 0);
}

lv_obj_t *ui_rechner(void)
{
    static const char *const tasten[5][5] = {
        { "C", "(", ")", "%", "÷" }, { "7", "8", "9", "²", "×" }, { "4", "5", "6", "<", "−" }, { "1", "2", "3", NULL, "+" }, { "0", "00", ",", NULL, "=" },
    };
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_RECHNER);
    ui_kopf(s, "Rechner");
    lv_obj_t *l = ui_glas(s, UI_KARTE_LINKS), *r = ui_glas(s, UI_KARTE_RECHTS);
    ui_text(l, 134, 116, &ui_figtree_600_19, UI_FARBE_TEXT, "Verlauf");
    s_liste = ui_liste(l, 120, 140, 270, 354, 60, fuellen, aus_verlauf);
    ui_knopf(l, 126, 508, 258, 62, 0, &ui_figtree_600_19, "Verlauf leeren", verlauf_leeren, NULL);
    lv_obj_t *fenster = ui_flaeche(r, 430, 98, 562, 92, 0, 60, 22);
    s_feld = ui_text_rechts(fenster, 446, 530, 130, &ui_sora_600_30, UI_FARBE_TEXT, "");
    s_vorschau = ui_text_rechts(fenster, 446, 530, 168, &ui_figtree_400_18, UI_FARBE_TEXT_LEISE, "");
    for (int y = 0; y < 5; y++) {
        for (int x = 0; x < 5; x++) {
            const char *z = tasten[y][x];
            if (!z) continue;
            const bool gleich = *z == '=', ziffer = (*z >= '0' && *z <= '9') || *z == ',';
            const int px = 430 + x * 113, py = 202 + y * 75;
            lv_obj_t *k = ui_knopf(r, px, py, 110, *z == '<' ? 218 : 68, gleich ? UI_AKZENT_SYSTEM : 0, &ui_sora_600_24, *z == '<' ? "" : !strcmp(z, "²") ? "x²" : z, NULL, NULL);
            lv_obj_set_style_radius(k, 20, 0);
            lv_obj_set_style_border_width(k, 0, 0);
            if (!gleich) lv_obj_set_style_bg_opa(k, ziffer ? 26 : 56, 0);
            if (!gleich) lv_obj_set_style_bg_opa(k, 110, LV_STATE_PRESSED);
            if (*z == '<') ui_icon(k, px + 55, py + 109, &ui_icon_links, UI_FARBE_TEXT);
            lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(k, taste, LV_EVENT_PRESSED, (void *)z);
            if (*z == '<') lv_obj_add_event_cb(k, taste, LV_EVENT_LONG_PRESSED_REPEAT, (void *)z);
        }
    }
    ui_seite_fertig(s);
    ui_liste_anzahl(s_liste, s_verlauf_anzahl);
    zeigen();
    return s;
}
