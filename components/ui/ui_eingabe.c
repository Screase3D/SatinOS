/* Bildschirmtastatur und einzeilige Eingabe */
#include <math.h>
#include <string.h>

#include "sys_werte.h"
#include "ui_intern.h"

#define TASTEN 41
#define MAX_TEXT 128

enum { T_GROSS, T_LOESCHEN, T_EBENE, T_LEER, T_FERTIG, T_ZEICHEN };

/* Ebene 0 wie im Entwurf, 1 seine Zahlenebene, 2 ergänzt Zeichen, die in Passwörtern vorkommen */
static const char *const ZEICHEN[3][4] = {
    { "qwertzuiopü", "asdfghjklöä", "yxcvbnm,", "-." },
    { "1234567890ß", "@#€&_-+()/=", "*\":;!?%,", "-." },
    { "1234567890ß", "[]{}<>|\\^~$", "'`§°²³€,", "-." },
};

static struct {
    int ebene, anzahl;
    bool gross, qwerty, von_selbst;
    int hoehe;
    lv_obj_t *tafel;
    ui_taste_cb_t taste;
    struct { lv_obj_t *o; uint8_t art, reihe, stelle; } tasten[TASTEN];
} s_t;

static struct {
    char text[MAX_TEXT * 2 + 1];
    int laenge, mindestens, hoechstens; /* in Zeichen */
    bool sichtbar;
    void (*fertig)(const char *);
    lv_obj_t *feld, *strich, *knopf, *zeigen;
} s_e;

static int zeichen_bytes(uint8_t erstes) { return erstes < 0x80 ? 1 : erstes < 0xE0 ? 2 : erstes < 0xF0 ? 3 : 4; }

/* n-tes Zeichen einer UTF-8-Kette */
static void zeichen(const char *kette, int n, char ziel[5])
{
    while (n--) kette += zeichen_bytes(*kette);
    const int b = zeichen_bytes(*kette);
    memcpy(ziel, kette, b);
    ziel[b] = 0;
}

static void taste_text(int reihe, int stelle, char ziel[5])
{
    zeichen(ZEICHEN[s_t.ebene][reihe], stelle, ziel);
    if (s_t.qwerty && !s_t.ebene && (ziel[0] == 'y' || ziel[0] == 'z')) ziel[0] ^= 'y' ^ 'z';
    if (!s_t.gross || s_t.ebene) return;
    if (ziel[0] >= 'a' && ziel[0] <= 'z') ziel[0] -= 32;
    if ((uint8_t)ziel[0] == 0xC3 && (uint8_t)ziel[1] >= 0xA0) ziel[1] -= 32; /* ä ö ü */
}

static void tasten_beschriften(void)
{
    for (int i = 0; i < s_t.anzahl; i++) {
        lv_obj_t *o = s_t.tasten[i].o;
        char z[5];
        switch (s_t.tasten[i].art) {
        case T_ZEICHEN:
            taste_text(s_t.tasten[i].reihe, s_t.tasten[i].stelle, z);
            ui_knopf_text(o, z);
            break;
        case T_GROSS: {
            const bool an = s_t.ebene ? s_t.ebene == 2 : s_t.gross;
            ui_knopf_text(o, s_t.ebene ? "Mehr" : "Groß");
            lv_obj_set_style_bg_color(o, an ? lv_color_hex(UI_AKZENT_SYSTEM) : lv_color_white(), 0);
            lv_obj_set_style_bg_opa(o, an ? LV_OPA_COVER : 61, 0);
            lv_obj_set_style_text_color(lv_obj_get_child(o, 0), lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT), 0);
            break;
        }
        case T_EBENE:
            ui_knopf_text(o, s_t.ebene ? "abc" : "123");
            break;
        }
    }
}

void ui_tastatur_gross(bool an)
{
    if (s_t.ebene || s_t.gross == an || (an && !s_t.von_selbst)) return;
    s_t.gross = an;
    tasten_beschriften();
}

static void taste(lv_event_t *e)
{
    const int i = (intptr_t)lv_event_get_user_data(e);
    const int art = s_t.tasten[i].art;
    /* Beim Halten wiederholt sich nur das Löschen */
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED_REPEAT && art != T_LOESCHEN) return;
    char z[5];
    switch (art) {
    case T_GROSS:
        if (s_t.ebene) s_t.ebene = 3 - s_t.ebene;
        else s_t.gross = !s_t.gross;
        tasten_beschriften();
        break;
    case T_EBENE:
        s_t.ebene = s_t.ebene ? 0 : 1;
        s_t.gross = false;
        tasten_beschriften();
        break;
    case T_LOESCHEN: s_t.taste("\b"); break;
    case T_LEER: s_t.taste(" "); break;
    case T_FERTIG: s_t.taste("\n"); break;
    case T_ZEICHEN:
        taste_text(s_t.tasten[i].reihe, s_t.tasten[i].stelle, z);
        ui_tastatur_gross(false);
        s_t.taste(z);
        break;
    }
}

static void taste_anlegen(lv_obj_t *p, float *x, int y, float w, int art, int reihe, int stelle, const char *text)
{
    const int i = s_t.anzahl++, links = lroundf(*x), rechts = lroundf(*x + w);
    lv_obj_t *o = ui_knopf(p, links, y, rechts - links, s_t.hoehe, art == T_FERTIG ? UI_AKZENT_SYSTEM : 0,
                           art == T_ZEICHEN ? &ui_figtree_600_22 : &ui_figtree_600_18, text, NULL, NULL);
    lv_obj_set_style_radius(o, 17, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    if (art != T_FERTIG) {
        lv_obj_set_style_bg_opa(o, art == T_ZEICHEN ? 33 : 61, 0);
        lv_obj_set_style_bg_opa(o, 120, LV_STATE_PRESSED);
    }
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 4); /* keine toten Spalten zwischen den Tasten */
    if (art == T_FERTIG) {
        lv_obj_add_event_cb(o, taste, LV_EVENT_CLICKED, (void *)(intptr_t)i); /* beim Loslassen, sonst trifft der Finger die nächste Seite */
    } else {
        lv_obj_add_event_cb(o, taste, LV_EVENT_PRESSED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(o, taste, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)i);
    }
    s_t.tasten[i].o = o;
    s_t.tasten[i].art = art;
    s_t.tasten[i].reihe = reihe;
    s_t.tasten[i].stelle = stelle;
    *x += w + 8;
}

static void tastatur_weg(lv_event_t *e)
{
    if (s_t.tafel == lv_event_get_target(e)) s_t.tafel = NULL;
}

void ui_tastatur_text(const char *t)
{
    while (*t && s_t.tafel) {
        char z[5] = { *t++ };
        for (int n = 1; n < 4 && ((uint8_t)*t & 0xC0) == 0x80; n++) z[n] = *t++;
        s_t.taste(z);
    }
}

static void anlegen(lv_obj_t *p, const char *letzte, ui_taste_cb_t cb, const int y[4], int hoehe);

void ui_tastatur(lv_obj_t *s, const char *letzte, ui_taste_cb_t cb)
{
    anlegen(ui_glas(s, 112, 292, 896, 292, 30), letzte, cb, (const int[]){ 305, 374, 443, 511 }, 60);
}

lv_obj_t *ui_tastatur_terminal(lv_obj_t *s, ui_taste_cb_t cb)
{
    lv_obj_t *p = ui_glas(s, 112, 292, 896, 292, 30);
    anlegen(p, "Enter", cb, (const int[]){ 352, 410, 468, 526 }, 52);
    s_t.von_selbst = false;
    return p;
}

static void anlegen(lv_obj_t *p, const char *letzte, ui_taste_cb_t cb, const int y[4], int hoehe)
{
    memset(&s_t, 0, sizeof s_t);
    s_t.taste = cb;
    s_t.qwerty = sys_wert("qwerty", 0);
    s_t.von_selbst = sys_wert("auto_gross", 1);
    s_t.hoehe = hoehe;
    s_t.tafel = p;
    lv_obj_add_event_cb(p, tastatur_weg, LV_EVENT_DELETE, NULL);
    const float eins = (870 - 80) / 11.0f, drei = (870 - 72) / 11.1f, vier = (870 - 32) / 10.1f;
    for (int r = 0; r < 2; r++) {
        float x = 125;
        for (int i = 0; i < 11; i++) taste_anlegen(p, &x, y[r], eins, T_ZEICHEN, r, i, "");
    }
    float x = 125;
    taste_anlegen(p, &x, y[2], drei * 1.55f, T_GROSS, 0, 0, "Groß");
    for (int i = 0; i < 8; i++) taste_anlegen(p, &x, y[2], drei, T_ZEICHEN, 2, i, "");
    taste_anlegen(p, &x, y[2], drei * 1.55f, T_LOESCHEN, 0, 0, "Löschen");
    x = 125;
    taste_anlegen(p, &x, y[3], vier * 1.55f, T_EBENE, 0, 0, "123");
    taste_anlegen(p, &x, y[3], vier, T_ZEICHEN, 3, 0, "");
    taste_anlegen(p, &x, y[3], vier * 5, T_LEER, 0, 0, "Leerzeichen");
    taste_anlegen(p, &x, y[3], vier, T_ZEICHEN, 3, 1, "");
    taste_anlegen(p, &x, y[3], vier * 1.55f, T_FERTIG, 0, 0, letzte);
    tasten_beschriften();
}

static void feld_zeigen(void)
{
    if (s_e.sichtbar) {
        lv_label_set_text(s_e.feld, s_e.text);
    } else {
        char punkte[MAX_TEXT * 3 + 1];
        for (int i = 0; i < s_e.laenge; i++) memcpy(punkte + i * 3, "•", 3);
        punkte[s_e.laenge * 3] = 0;
        lv_label_set_text(s_e.feld, punkte);
    }
    /* Langer Text schiebt sich nach links, der Strich bleibt sichtbar */
    lv_obj_update_layout(s_e.feld);
    const int b = lv_obj_get_width(s_e.feld), platz = lv_obj_get_width(lv_obj_get_parent(s_e.feld)) - 8;
    const int x = LV_MIN(0, platz - b);
    lv_obj_set_x(s_e.feld, x);
    lv_obj_set_x(s_e.strich, x + b + 2);
    lv_obj_set_state(s_e.knopf, LV_STATE_DISABLED, s_e.laenge < s_e.mindestens);
}

static void schliessen(const char *text)
{
    void (*f)(const char *) = s_e.fertig;
    s_e.fertig = NULL;
    if (f) f(text);
}

static void geloescht(lv_event_t *e) { memset(s_e.text, 0, sizeof s_e.text); } /* Passwörter nicht liegen lassen */
static void abbrechen(lv_event_t *e) { schliessen(NULL); }
static void absenden(lv_event_t *e) { if (s_e.laenge >= s_e.mindestens) schliessen(s_e.text); }

static void zeigen_getippt(lv_event_t *e)
{
    s_e.sichtbar = !s_e.sichtbar;
    ui_knopf_text(s_e.zeigen, s_e.sichtbar ? "Verbergen" : "Anzeigen");
    feld_zeigen();
}

static void anhaengen(const char *z)
{
    if (s_e.laenge >= s_e.hoechstens || strlen(s_e.text) + strlen(z) >= sizeof s_e.text) return;
    strcat(s_e.text, z);
    s_e.laenge++;
}

static void letztes_weg(void)
{
    int n = strlen(s_e.text);
    if (!n) return;
    do n--; while (n && ((uint8_t)s_e.text[n] & 0xC0) == 0x80);
    s_e.text[n] = 0;
    s_e.laenge--;
}

static void getippt(const char *z)
{
    if (*z == '\n') {
        absenden(NULL);
        return;
    }
    if (*z == '\b') letztes_weg();
    else anhaengen(z);
    feld_zeigen();
}

lv_obj_t *ui_eingabe(const ui_eingabe_t *v)
{
    memset(&s_e, 0, sizeof s_e);
    s_e.mindestens = v->mindestens;
    s_e.hoechstens = LV_MIN(v->hoechstens, MAX_TEXT);
    s_e.fertig = v->fertig;
    s_e.sichtbar = !v->geheim;
    for (const char *p = v->vorgabe ? v->vorgabe : ""; *p;) {
        char z[5];
        zeichen(p, 0, z);
        p += strlen(z);
        anhaengen(z);
    }

    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, v->leiste);
    lv_obj_t *k = ui_glas(s, 112, 16, 896, 260, 30);
    ui_text_breite(k, 139, 840, 52, &ui_sora_600_24, UI_FARBE_TEXT, v->titel, LV_TEXT_ALIGN_LEFT);
    ui_text(k, 139, 84, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE, v->hinweis ? v->hinweis : "");

    lv_obj_t *rahmen = ui_flaeche(k, 138, 108, 844, 64, 0xFFFFFF, 18, 20);
    lv_obj_t *fenster = ui_flaeche(rahmen, 158, 120, v->geheim ? 664 : 804, 40, 0, LV_OPA_TRANSP, 0);
    s_e.feld = ui_text(fenster, 158, 140, &ui_figtree_400_20, UI_FARBE_TEXT, "");
    s_e.strich = ui_flaeche(fenster, 158, 128, 3, 23, UI_AKZENT_SYSTEM, LV_OPA_COVER, 2);
    if (v->geheim) s_e.zeigen = ui_knopf(rahmen, 842, 117, 130, 46, 0, &ui_figtree_600_17, "Anzeigen", zeigen_getippt, NULL);

    ui_knopf(k, 138, 196, 274, 62, 0, &ui_figtree_600_19, "Zurück", abbrechen, NULL);
    s_e.knopf = ui_knopf(k, 424, 196, 558, 62, UI_AKZENT_SYSTEM, &ui_figtree_700_20, v->knopf, absenden, NULL);
    ui_tastatur(s, "Fertig", getippt);
    ui_seite_fertig(s);
    if (!v->geheim && !s_e.laenge) ui_tastatur_gross(true);
    feld_zeigen();
    lv_obj_add_event_cb(s, geloescht, LV_EVENT_DELETE, NULL);
    return s;
}
