/* Terminal: zeichnet den Bildschirm der laufenden Sitzung und nimmt Eingaben an */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sys_speicher.h"
#include "sys_terminal.h"
#include "sys_ton.h"
#include "ui_intern.h"

#define SPALTEN 80
#define ZB 10 /* Zelle */
#define ZH 20
#define LINKS 126
#define OBEN 26

static lv_obj_t *s_schirm, *s_streifen, *s_strg, *s_alt;
static vt_zelle_t (*s_sicht)[VT_SPALTEN]; /* was gerade zu sehen ist */
static vt_stand_t s_v;
static sys_term_zustand_t s_zustand;
static int s_zeilen, s_rolle;     /* s_rolle: so viele Zeilen zurückgeblättert */
static bool s_tastatur = true, s_strg_an, s_alt_an, s_wird_zu;
static uint32_t s_klingel;

/* ---- Zeichnen ---- */

static uint32_t palette(int n)
{
    static const uint32_t GRUND[16] = { 0x1B2630, 0xF2675F, 0x54D98C, 0xF2C14E, 0x5EA8FF, 0xC58CFF, 0x4FD0D6, 0xC8D3DA,
                                        0x62727E, 0xFF8F87, 0x86F0B0, 0xFFDA80, 0x93C6FF, 0xDDB6FF, 0x8BEBEF, 0xFFFFFF };
    static const uint8_t STUFE[6] = { 0, 95, 135, 175, 215, 255 };
    if (n < 16) return GRUND[n];
    if (n >= 232) return (8 + (n - 232) * 10) * 0x010101;
    n -= 16;
    return STUFE[n / 36] << 16 | STUFE[n / 6 % 6] << 8 | STUFE[n % 6];
}

typedef struct { uint32_t vorn, hinten; bool flaeche; uint8_t strich; } farben_t;

static farben_t farben(const vt_zelle_t *z, bool marke)
{
    const bool fett = z->art & VT_FETT;
    /* Fett heißt bei den acht Grundfarben heller. Schwarz auf farbigem Grund bleibt schwarz, sonst liest es niemand. */
    const bool hell = fett && z->vorn < 8 && (z->vorn || !(z->art & VT_HINTEN));
    farben_t f = { .vorn = z->art & VT_VORN ? palette(hell ? z->vorn + 8 : z->vorn) : fett ? 0xFFFFFF : 0xD5DEE4,
                   .hinten = z->art & VT_HINTEN ? palette(z->hinten) : UI_FARBE_GRUND, .flaeche = z->art & VT_HINTEN,
                   .strich = z->art & (VT_UNTER | VT_DURCH) };
    if (z->art & VT_BLASS) f.vorn = lv_color_to_u32(lv_color_mix(lv_color_hex(f.vorn), lv_color_hex(f.hinten), 150)) & 0xFFFFFF;
    if (z->art & VT_UMGEKEHRT) {
        const uint32_t t = f.vorn;
        f.vorn = f.hinten;
        f.hinten = t;
        f.flaeche = true;
    }
    if (marke) {
        f.vorn = UI_SCHRIFT_AUF_AKZENT;
        f.hinten = UI_AKZENT_SYSTEM;
        f.flaeche = true;
    }
    return f;
}

static int utf8(uint16_t c, char *z)
{
    if (c < 0x80) {
        z[0] = c;
        return 1;
    }
    if (c < 0x800) {
        z[0] = 0xC0 | c >> 6;
        z[1] = 0x80 | (c & 0x3F);
        return 2;
    }
    z[0] = 0xE0 | c >> 12;
    z[1] = 0x80 | (c >> 6 & 0x3F);
    z[2] = 0x80 | (c & 0x3F);
    return 3;
}

static void rechteck(lv_layer_t *l, int x, int y, int w, int h, uint32_t farbe)
{
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = lv_color_hex(farbe);
    lv_draw_rect(l, &r, &(lv_area_t){ x, y, x + w - 1, y + h - 1 });
}

static bool gleich(const farben_t *a, const farben_t *b)
{
    return a->vorn == b->vorn && a->hinten == b->hinten && a->flaeche == b->flaeche && a->strich == b->strich;
}

static void zeile_zeichnen(lv_layer_t *l, int x0, int y0, int nr)
{
    const vt_zelle_t *z = s_sicht[nr];
    const int marke = s_v.marke && !s_rolle && nr == s_v.y && s_zustand == SYS_TERM_LAEUFT ? s_v.x : -1;
    for (int x = 0; x < SPALTEN;) {
        /* Zellen mit denselben Farben gehen in einem Stück an LVGL */
        const farben_t f = farben(&z[x], x == marke);
        char text[SPALTEN * 3 + 1];
        int n = 0, ende = x, letztes = x;
        bool breit = false;
        for (; ende < SPALTEN && !breit; ende++) {
            const farben_t g = farben(&z[ende], ende == marke);
            if (ende > x && !gleich(&f, &g)) break;
            const uint16_t c = z[ende].z ? z[ende].z : ' ';
            n += utf8(c, text + n);
            if (c != ' ') letztes = ende + 1;
            if (z[ende].art & VT_BREIT) { /* das Zeichen dahinter beginnt erst zwei Zellen weiter */
                ende++;
                breit = true;
            }
        }
        const int px = x0 + x * ZB, w = (ende - x) * ZB;
        if (f.flaeche) rechteck(l, px, y0, w, ZH, f.hinten);
        if (letztes > x) {
            lv_draw_label_dsc_t d;
            lv_draw_label_dsc_init(&d);
            text[n] = 0;
            d.text = text;
            d.text_local = 1;
            d.font = &ui_mono_16;
            d.color = lv_color_hex(f.vorn);
            d.flag = LV_TEXT_FLAG_EXPAND;
            lv_draw_label(l, &d, &(lv_area_t){ px, y0, px + w - 1, y0 + ui_mono_16.line_height - 1 });
        }
        if (f.strich & VT_UNTER) rechteck(l, px, y0 + ZH - 2, w, 1, f.vorn);
        if (f.strich & VT_DURCH) rechteck(l, px, y0 + ZH / 2, w, 1, f.vorn);
        x = ende;
    }
}

static void zeichnen(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target(e), &a);
    if (!s_sicht) return;
    for (int i = 0; i < s_zeilen; i++) {
        const int y = a.y1 + i * ZH;
        if (y > l->_clip_area.y2 || y + ui_mono_16.line_height <= l->_clip_area.y1) continue;
        zeile_zeichnen(l, a.x1, y, i);
    }
}

/* ---- Auffrischen ---- */

/* Was die Schrift nicht hat, wird ein ähnliches Zeichen oder ein Kästchen. Sonst verrutscht der Rest der Zeile. */
static void nachschlagen(vt_zelle_t *z)
{
    lv_font_glyph_dsc_t d;
    for (int x = 0; x < SPALTEN; x++) {
        const uint16_t c = z[x].z;
        if (c <= 0x7E) continue;
        if (c == 0x2713 || c == 0x2714) z[x].z = 0x221A;      /* Haken */
        else if (c == 0x2717 || c == 0x2718) z[x].z = 0xD7;   /* Kreuz */
        else if (c > 0x2800 && c < 0x2900) z[x].z = 0x2022;   /* Braille, meist drehende Anzeigen */
        else if (!lv_font_get_glyph_dsc(&ui_mono_16, &d, c, 0)) z[x].z = 0x25A1;
    }
}

static void zeile_neu(int nr)
{
    lv_area_t a;
    lv_obj_get_coords(s_schirm, &a);
    a.y1 += nr * ZH;
    a.y2 = a.y1 + ui_mono_16.line_height - 1;
    lv_obj_invalidate_area(s_schirm, &a);
}

static void streifen_zeigen(void);

static void auffrischen(lv_timer_t *t)
{
    static vt_zelle_t z[VT_SPALTEN];
    sys_term_stand_t st;
    sys_term_stand(&st);
    if (s_wird_zu && st.zustand == SYS_TERM_ENDE) { /* selbst getrennt, da gibt es nichts mehr zu lesen */
        sys_term_schliessen();
        sys_term_stand(&st);
    }
    if (st.zustand != s_zustand) {
        s_zustand = st.zustand;
        if (s_zustand == SYS_TERM_AUS) {
            ui_neu_zeichnen();
            return;
        }
        streifen_zeigen();
        zeile_neu(LV_MIN(s_v.y, s_zeilen - 1));
    }
    const vt_t *v = sys_term_sperren();
    if (!v) return;
    vt_stand_t n;
    vt_stand(v, &n);
    /* Zurückgeblättert bleibt dieselbe Stelle stehen, auch wenn unten Neues kommt */
    if (s_rolle && n.verlauf > s_v.verlauf) s_rolle += n.verlauf - s_v.verlauf;
    s_rolle = LV_MIN(s_rolle, n.verlauf);
    if (n.neben) s_rolle = 0;
    for (int i = 0; i < s_zeilen; i++) {
        memset(z, 0, sizeof z);
        if (i - s_rolle < n.zeilen) memcpy(z, vt_zeile(v, i - s_rolle), sizeof z);
        nachschlagen(z);
        if (!memcmp(z, s_sicht[i], sizeof z)) continue;
        memcpy(s_sicht[i], z, sizeof z);
        zeile_neu(i);
    }
    sys_term_freigeben();
    if (n.x != s_v.x || n.y != s_v.y || n.marke != s_v.marke) {
        if (s_v.y < s_zeilen) zeile_neu(s_v.y);
        if (n.y < s_zeilen) zeile_neu(n.y);
    }
    if (n.klingel != s_klingel) sys_ton(SYS_TON_KLICK);
    s_klingel = n.klingel;
    s_v = n;
}

/* ---- Eingaben ---- */

static void knopf_an(lv_obj_t *k, bool an)
{
    if (!k) return;
    lv_obj_set_style_bg_color(k, an ? lv_color_hex(UI_AKZENT_SYSTEM) : lv_color_white(), 0);
    lv_obj_set_style_bg_opa(k, an ? LV_OPA_COVER : 61, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(k, 0), lv_color_hex(an ? UI_SCHRIFT_AUF_AKZENT : UI_FARBE_TEXT), 0);
}

static void zusatz_aus(void)
{
    if (s_strg_an) knopf_an(s_strg, s_strg_an = false);
    if (s_alt_an) knopf_an(s_alt, s_alt_an = false);
}

static void nach_unten(void)
{
    if (!s_rolle) return;
    s_rolle = 0;
    zeile_neu(LV_MIN(s_v.y, s_zeilen - 1));
    auffrischen(NULL);
}

static void getippt(const char *t)
{
    char z[8] = "";
    int n = 0;
    nach_unten();
    if (s_alt_an) z[n++] = 27;
    if (*t == '\b') z[n++] = 127;
    else if (*t == '\n') z[n++] = '\r';
    else if (s_strg_an && !t[1] && *t >= '@') z[n++] = *t & 0x1F;
    else if (s_strg_an && *t == ' ') z[n++] = 0;
    else if (s_strg_an && *t == '/') z[n++] = 0x1F;
    else while (*t) z[n++] = *t++;
    sys_term_senden(z, n);
    zusatz_aus();
}

/* Reihe über der Tastatur */
static const struct { const char *text; const lv_image_dsc_t *icon; int art; } SONDER[] = {
    { "Esc", NULL, 27 }, { "Tab", NULL, 9 }, { "Strg", NULL, -1 }, { "Alt", NULL, -2 }, { "/", NULL, '/' }, { "-", NULL, '-' }, { "|", NULL, '|' },
    { "~", NULL, '~' }, { "", &ui_icon_links, 0x100 + VT_LINKS }, { "", &ui_icon_runter, 0x100 + VT_RUNTER },
    { "", &ui_icon_hoch, 0x100 + VT_HOCH }, { "", &ui_icon_rechts, 0x100 + VT_RECHTS },
};
#define SONDER_ANZAHL (int)(sizeof SONDER / sizeof *SONDER)

static void sonder(lv_event_t *e)
{
    const int art = SONDER[(intptr_t)lv_event_get_user_data(e)].art;
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED_REPEAT && art < 0x100) return;
    if (art == -1) {
        knopf_an(s_strg, s_strg_an = !s_strg_an);
    } else if (art == -2) {
        knopf_an(s_alt, s_alt_an = !s_alt_an);
    } else if (art >= 0x100) {
        nach_unten();
        sys_term_taste(art - 0x100, s_alt_an, s_strg_an);
        zusatz_aus();
    } else {
        getippt((const char[]){ art, 0 });
    }
}

static void tastatur_schalten(lv_event_t *e)
{
    s_tastatur = !s_tastatur;
    ui_neu_zeichnen();
}

static void finger(lv_event_t *e)
{
    static int summe;
    static bool bewegt;
    lv_indev_t *i = lv_indev_active();
    lv_point_t p, v;
    lv_area_t a;
    lv_indev_get_point(i, &p);
    lv_indev_get_vect(i, &v);
    lv_obj_get_coords(s_schirm, &a);
    const int x = (p.x - a.x1) / ZB, y = (p.y - a.y1) / ZH;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        summe = 0;
        bewegt = false;
        break;
    case LV_EVENT_PRESSING:
        summe += v.y;
        for (; LV_ABS(summe) >= ZH; summe += summe > 0 ? -ZH : ZH) {
            const bool hoch = summe > 0; /* Finger nach unten zeigt Älteres */
            bewegt = true;
            if (s_v.neben) {
                if (!sys_term_maus(hoch ? 64 : 65, x, y, true)) sys_term_taste(hoch ? VT_HOCH : VT_RUNTER, false, false);
            } else {
                s_rolle = LV_CLAMP(0, s_rolle + (hoch ? 1 : -1), s_v.verlauf);
                zeile_neu(LV_MIN(s_v.y, s_zeilen - 1)); /* die Schreibmarke verschwindet beim Blättern */
            }
        }
        if (bewegt) auffrischen(NULL);
        break;
    case LV_EVENT_CLICKED:
        if (bewegt) break;
        if (s_v.maus && sys_term_maus(0, x, y, true)) sys_term_maus(0, x, y, false);
        else if (!s_tastatur) tastatur_schalten(NULL);
        break;
    default: break;
    }
}

/* ---- Knöpfe am Rand ---- */

static void zu(void)
{
    s_wird_zu = true; /* den Rest macht auffrischen() */
    sys_term_trennen();
}
static void schliessen(lv_event_t *e)
{
    if (s_zustand != SYS_TERM_LAEUFT) {
        zu();
        return;
    }
    ui_frage("Verbindung trennen?", "Programme, die auf der Gegenseite im Vordergrund laufen, werden dabei beendet. Ohne Trennen läuft die Sitzung "
             "weiter, auch wenn du die App verlässt.", "Trennen", zu);
}
static void befehle(lv_event_t *e) { ui_befehle(); }

static void sichern(lv_event_t *e)
{
    const vt_t *v = sys_term_sperren();
    if (!v) return;
    char *t = vt_text(v);
    sys_term_freigeben();
    char p[80], h[120];
    const char *wo = sys_sd_da() ? sys_pfad_sd() : sys_pfad_daten();
    snprintf(p, sizeof p, "%s/SatinOS", wo);
    mkdir(p, 0777);
    int nr = 1;
    do snprintf(p, sizeof p, "%s/SatinOS/Terminal %d.txt", wo, nr++); while (!access(p, F_OK));
    if (t && sys_datei_schreiben(p, t, strlen(t))) snprintf(h, sizeof h, "Gespeichert als Terminal %d.txt", nr - 1);
    else snprintf(h, sizeof h, "Nicht gespeichert, Speicher voll?");
    free(t);
    ui_hinweis(h);
}

/* ---- Streifen mit Zustand und Fragen, liegt unten über dem Bildschirm ---- */

static void vertrauen(lv_event_t *e) { sys_term_vertrauen(lv_event_get_user_data(e)); }
static void noch_einmal(lv_event_t *e) { ui_server_verbinden(); }
static void zur_auswahl(lv_event_t *e)
{
    sys_term_schliessen();
    ui_neu_zeichnen();
}

static void streifen_zeigen(void)
{
    sys_term_stand_t t;
    sys_term_stand(&t);
    lv_obj_clean(s_streifen);
    const bool da = t.zustand != SYS_TERM_LAEUFT, fragt = t.zustand == SYS_TERM_FRAGT;
    lv_obj_set_flag(s_streifen, LV_OBJ_FLAG_HIDDEN, !da);
    if (!da) return;
    const int unten = OBEN + s_zeilen * ZH, h = fragt ? 228 : 72, y = unten - h;
    lv_obj_set_size(s_streifen, SPALTEN * ZB, h);
    ui_setzen(s_streifen, LINKS, y);
    char z[160];
    if (t.zustand == SYS_TERM_VERBINDET) {
        snprintf(z, sizeof z, "Verbindet mit %s", t.name);
        ui_text_breite(s_streifen, LINKS + 20, 760, y + 36, &ui_figtree_600_19, UI_FARBE_TEXT, z, LV_TEXT_ALIGN_LEFT);
    } else if (t.zustand == SYS_TERM_ENDE) {
        ui_text_breite(s_streifen, LINKS + 20, 440, y + 36, &ui_figtree_600_18, UI_FARBE_TEXT, t.meldung, LV_TEXT_ALIGN_LEFT);
        ui_knopf(s_streifen, LINKS + 472, y + 9, 140, 54, 0, &ui_figtree_600_18, "Schließen", zur_auswahl, NULL);
        ui_knopf(s_streifen, LINKS + 620, y + 9, 168, 54, UI_AKZENT_SYSTEM, &ui_figtree_600_18, "Neu verbinden", noch_einmal, NULL);
    } else if (fragt) {
        char a[52];
        sys_abdruck_text(t.abdruck, a);
        ui_text_breite(s_streifen, LINKS + 20, 760, y + 26, &ui_sora_600_24, t.geaendert ? UI_AKZENT_GAMING : UI_FARBE_TEXT,
                       t.geaendert ? "Vorsicht: Der Schlüssel des Servers ist ein anderer" : "Diesen Server kennt das Display noch nicht", LV_TEXT_ALIGN_LEFT);
        lv_obj_t *l = ui_text(s_streifen, LINKS + 20, y + 62, &ui_figtree_400_17, UI_FARBE_TEXT_LEISE,
                              t.geaendert ? "Wurde er neu aufgesetzt, ist das normal. Sonst könnte sich jemand dazwischen geschaltet haben."
                                          : "Zum Vergleichen dort eingeben: ssh-keygen -lf /etc/ssh/ssh_host_ecdsa_key.pub");
        lv_obj_set_width(l, 760);
        ui_text(s_streifen, LINKS + 20, y + 122, &ui_mono_16, UI_FARBE_TEXT, a);
        ui_knopf(s_streifen, LINKS + 20, y + 158, 250, 56, 0, &ui_figtree_600_19, "Abbrechen", vertrauen, NULL);
        ui_knopf(s_streifen, LINKS + 282, y + 158, 498, 56, t.geaendert ? 0 : UI_AKZENT_SYSTEM, &ui_figtree_600_19,
                 t.geaendert ? "Neuem Schlüssel vertrauen" : "Vertrauen und verbinden", vertrauen, (void *)1);
    }
}

/* ---- Seite ---- */

static void weg(lv_event_t *e)
{
    if (s_schirm != lv_event_get_user_data(e)) return; /* gehört schon der nächsten Seite */
    free(s_sicht);
    s_sicht = NULL;
    s_schirm = s_strg = s_alt = NULL;
}

lv_obj_t *ui_terminal(void)
{
    sys_term_stand_t t;
    sys_term_stand(&t);
    lv_obj_t *s = ui_seite_beginnen();
    ui_leiste(s, UI_TERMINAL);
    if (t.zustand == SYS_TERM_AUS) {
        ui_server_seite(s);
        return s;
    }
    const int h = s_tastatur ? 260 : 568;
    s_zeilen = (h - 20) / ZH;
    vt_zelle_t (*neu)[VT_SPALTEN] = calloc(VT_ZEILEN, sizeof *neu);
    if (!neu) return s;
    sys_term_groesse(SPALTEN, s_zeilen);
    lv_obj_t *k = ui_glas(s, 112, 16, 896, h, 30);
    /* Deckend: schneller gezeichnet und besser zu lesen */
    ui_flaeche(k, 113, 17, 894, h - 2, UI_FARBE_GRUND, LV_OPA_COVER, 29);
    lv_obj_t *o = s_schirm = ui_flaeche(k, LINKS, OBEN, SPALTEN * ZB, s_zeilen * ZH + 2, 0, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, zeichnen, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, finger, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(o, finger, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(o, finger, LV_EVENT_CLICKED, NULL);

    static const struct { const lv_image_dsc_t *icon; lv_event_cb_t tipp; } RAND[] = {
        { &ui_icon_x, schliessen }, { &ui_icon_keys, tastatur_schalten }, { &ui_icon_play, befehle }, { &ui_icon_sd, sichern },
    };
    for (int i = 0; i < 4; i++) ui_iconknopf(k, 966, 50 + i * 64, 54, i == 1 && s_tastatur ? UI_AKZENT_SYSTEM : 0, RAND[i].icon, RAND[i].tipp, NULL);

    if (s_tastatur) {
        lv_obj_t *p = ui_tastatur_terminal(s, getippt);
        const int w = (870 - 8 * (SONDER_ANZAHL - 1)) / SONDER_ANZAHL;
        for (int i = 0; i < SONDER_ANZAHL; i++) {
            const int x = 125 + i * (w + 8);
            lv_obj_t *b = ui_knopf(p, x, 300, w, 46, 0, &ui_figtree_600_18, SONDER[i].text, NULL, NULL);
            lv_obj_set_style_radius(b, 15, 0);
            lv_obj_set_style_border_width(b, 0, 0);
            lv_obj_set_style_bg_opa(b, 61, 0);
            lv_obj_set_style_bg_opa(b, 120, LV_STATE_PRESSED);
            lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_ext_click_area(b, 3);
            if (SONDER[i].icon) ui_icon(b, x + w / 2, 323, SONDER[i].icon, UI_FARBE_TEXT);
            lv_obj_add_event_cb(b, sonder, LV_EVENT_PRESSED, (void *)(intptr_t)i);
            lv_obj_add_event_cb(b, sonder, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)i);
            if (SONDER[i].art == -1) s_strg = b;
            if (SONDER[i].art == -2) s_alt = b;
        }
    }
    s_streifen = ui_flaeche(k, LINKS, OBEN, SPALTEN * ZB, 72, 0x1C2933, LV_OPA_COVER, 22);
    ui_seite_fertig(s);
    /* Beim Neuzeichnen verschwindet die alte Seite erst nach dem Aufbau der neuen */
    free(s_sicht);
    s_sicht = neu;
    lv_obj_add_event_cb(s, weg, LV_EVENT_DELETE, s_schirm);
    s_strg_an = s_alt_an = s_wird_zu = false;
    s_rolle = 0;
    s_zustand = t.zustand;
    memset(&s_v, 0, sizeof s_v);
    const vt_t *v = sys_term_sperren();
    if (v) {
        vt_stand(v, &s_v);
        s_klingel = s_v.klingel;
        sys_term_freigeben();
    }
    streifen_zeigen();
    auffrischen(NULL);
    ui_seite_takt(s, auffrischen, 33);
    return s;
}
