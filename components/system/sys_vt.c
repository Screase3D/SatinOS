#include "sys_vt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WERTE 16

typedef struct { int x, y; uint8_t vorn, hinten, art, satz; bool ursprung, umbruch; bool grafik[2]; } marke_t;

struct vt {
    int spalten, zeilen;
    vt_zelle_t *speicher;
    vt_zelle_t *haupt[VT_ZEILEN], *zweit[VT_ZEILEN], **schirm; /* Zeiger auf Zeilen, damit Rollen nichts kopiert */
    vt_zelle_t **verlauf;
    int platz, anzahl, kopf; /* kopf: nächster Platz im Verlauf */

    marke_t m, gemerkt[2];   /* gemerkt je Schirm */
    bool warten;             /* letzte Spalte beschrieben, das nächste Zeichen beginnt eine neue Zeile */
    int oben, unten;         /* Rollbereich */
    bool sichtbar, app_pfeile, einfuegen, umbrechen, lf_cr;
    int maus;
    bool maus_sgr;
    uint8_t tab[VT_SPALTEN];
    uint16_t letztes;

    enum { Z_TEXT, Z_ESC, Z_CSI, Z_OSC, Z_OSC_ESC, Z_STUMM, Z_STUMM_ESC, Z_SATZ, Z_RAUTE } zustand;
    int w[WERTE], wn;
    bool unter[WERTE];       /* nach einem Doppelpunkt */
    bool ziffer;
    char vor, zwischen;
    int satz_ziel;
    char osc[80];
    int osc_n;
    uint32_t u;
    int u_rest, u_min;

    uint32_t klingel;
    char titel[64];
    vt_antwort_t antwort;
    void *daten;
};

static void sagen(vt_t *v, const char *t) { if (v->antwort) v->antwort(v->daten, t, strlen(t)); }
static int grenzen(int w, int von, int bis) { return w < von ? von : w > bis ? bis : w; }

/* ---- Zeilen ---- */

static void leeren(vt_t *v, vt_zelle_t *z, int von, int bis)
{
    /* Gelöschtes bekommt die aktuelle Hintergrundfarbe */
    const vt_zelle_t leer = { .hinten = v->m.hinten, .art = v->m.art & VT_HINTEN };
    for (int i = von; i < bis; i++) z[i] = leer;
}

static void hochrollen(vt_t *v, int oben, int unten, int n)
{
    n = grenzen(n, 0, unten - oben + 1);
    while (n--) {
        vt_zelle_t *weg = v->schirm[oben];
        if (v->schirm == v->haupt && oben == 0 && v->platz) {
            vt_zelle_t *alt = v->verlauf[v->kopf];
            v->verlauf[v->kopf] = weg;
            v->kopf = (v->kopf + 1) % v->platz;
            if (v->anzahl < v->platz) v->anzahl++;
            weg = alt;
        }
        memmove(&v->schirm[oben], &v->schirm[oben + 1], (unten - oben) * sizeof *v->schirm);
        v->schirm[unten] = weg;
        leeren(v, weg, 0, VT_SPALTEN);
    }
}

static void runterrollen(vt_t *v, int oben, int unten, int n)
{
    n = grenzen(n, 0, unten - oben + 1);
    while (n--) {
        vt_zelle_t *weg = v->schirm[unten];
        memmove(&v->schirm[oben + 1], &v->schirm[oben], (unten - oben) * sizeof *v->schirm);
        v->schirm[oben] = weg;
        leeren(v, weg, 0, VT_SPALTEN);
    }
}

static void zeile_weiter(vt_t *v)
{
    if (v->m.y == v->unten) hochrollen(v, v->oben, v->unten, 1);
    else if (v->m.y < v->zeilen - 1) v->m.y++;
}

static void hin(vt_t *v, int x, int y)
{
    const int von = v->m.ursprung ? v->oben : 0, bis = v->m.ursprung ? v->unten : v->zeilen - 1;
    v->m.x = grenzen(x, 0, v->spalten - 1);
    v->m.y = grenzen(y + von, von, bis);
    v->warten = false;
}

/* Halbe breite Zeichen vermeiden, wenn bei x geschrieben oder gelöscht wird */
static void trennen(vt_t *v, int x)
{
    vt_zelle_t *z = v->schirm[v->m.y];
    if (x > 0 && x < v->spalten && (z[x - 1].art & VT_BREIT)) {
        z[x - 1].z = 0;
        z[x - 1].art &= ~VT_BREIT;
    }
}

/* ---- Zeichen ---- */

static int breite(uint32_t c)
{
    if (c < 0x300) return 1;
    if (c < 0x370 || (c >= 0x200B && c <= 0x200F) || (c >= 0x20D0 && c <= 0x20F0) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF ||
        (c >= 0x1F3FB && c <= 0x1F3FF) || c >= 0xE0000) return 0;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF && c != 0x303F) || (c >= 0xAC00 && c <= 0xD7A3) ||
        (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) ||
        (c >= 0x1F300 && c <= 0x1F64F) || (c >= 0x1F680 && c <= 0x1F6FF) || (c >= 0x1F900 && c <= 0x1FAFF) || (c >= 0x20000 && c <= 0x3FFFD)) return 2;
    return 1;
}

static void setzen(vt_t *v, uint32_t c)
{
    static const uint16_t GRAFIK[31] = { 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0xB0, 0xB1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C,
                                         0x2514, 0x253C, 0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, 0x252C, 0x2502,
                                         0x2264, 0x2265, 0x3C0, 0x2260, 0xA3, 0xB7 };
    if (v->m.grafik[v->m.satz] && c >= 0x60 && c <= 0x7E) c = GRAFIK[c - 0x60];
    const int b = breite(c);
    if (!b) return;
    if (v->warten || v->m.x + b > v->spalten) {
        if (v->umbrechen) {
            v->m.x = 0;
            zeile_weiter(v);
        } else {
            v->m.x = v->spalten - b;
        }
        v->warten = false;
    }
    vt_zelle_t *z = v->schirm[v->m.y];
    if (v->einfuegen) memmove(&z[v->m.x + b], &z[v->m.x], (v->spalten - v->m.x - b) * sizeof *z);
    trennen(v, v->m.x);
    trennen(v, v->m.x + b);
    const vt_zelle_t n = { .z = c > 0xFFFF ? 0xFFFD : c, .vorn = v->m.vorn, .hinten = v->m.hinten, .art = v->m.art | (b == 2 ? VT_BREIT : 0) };
    z[v->m.x] = n;
    if (b == 2) z[v->m.x + 1] = (vt_zelle_t){ .hinten = n.hinten, .art = n.art & VT_HINTEN };
    v->letztes = n.z;
    v->m.x += b;
    if (v->m.x >= v->spalten) {
        v->m.x = v->spalten - 1;
        v->warten = true;
    }
}

/* ---- Farben ---- */

static uint8_t farbe(int r, int g, int b)
{
    const int hell = (r + g + b) / 3;
    if (abs(r - g) < 12 && abs(g - b) < 12 && abs(r - b) < 12 && hell > 8 && hell < 238) return 232 + grenzen((hell - 8 + 5) / 10, 0, 23);
#define STUFE(w) ((w) < 48 ? 0 : (w) < 115 ? 1 : ((w) - 35) / 40)
    return 16 + 36 * STUFE(r) + 6 * STUFE(g) + STUFE(b);
}

static void sgr(vt_t *v)
{
    for (int i = 0; i < v->wn; i++) {
        const int p = v->w[i] < 0 ? 0 : v->w[i];
        if (v->unter[i]) continue;
        switch (p) {
        case 0: v->m.art = 0; break;
        case 1: v->m.art |= VT_FETT; break;
        case 2: v->m.art |= VT_BLASS; break;
        case 4: if (i + 1 < v->wn && v->unter[i + 1] && v->w[i + 1] == 0) v->m.art &= ~VT_UNTER; else v->m.art |= VT_UNTER; break;
        case 7: v->m.art |= VT_UMGEKEHRT; break;
        case 9: v->m.art |= VT_DURCH; break;
        case 21: v->m.art |= VT_UNTER; break;
        case 22: v->m.art &= ~(VT_FETT | VT_BLASS); break;
        case 24: v->m.art &= ~VT_UNTER; break;
        case 27: v->m.art &= ~VT_UMGEKEHRT; break;
        case 29: v->m.art &= ~VT_DURCH; break;
        case 39: v->m.art &= ~VT_VORN; break;
        case 49: v->m.art &= ~VT_HINTEN; break;
        case 38: case 48: case 58: {
            if (i + 1 >= v->wn) break;
            int f = -1, art = v->w[i + 1], n = 0;
            const bool doppelpunkt = v->unter[i + 1];
            if (doppelpunkt) while (i + 1 + n < v->wn && v->unter[i + 1 + n]) n++;
            if (art == 5) {
                if (i + 2 < v->wn) f = grenzen(v->w[i + 2], 0, 255);
                n = 2;
            } else if (art == 2) {
                const int a = i + 2 + (doppelpunkt && n >= 5); /* 38:2:Farbraum:r:g:b */
                if (a + 2 < v->wn) f = farbe(grenzen(v->w[a], 0, 255), grenzen(v->w[a + 1], 0, 255), grenzen(v->w[a + 2], 0, 255));
                if (!doppelpunkt) n = 4;
            }
            i += n;
            if (f >= 0 && p == 38) v->m.vorn = f, v->m.art |= VT_VORN;
            if (f >= 0 && p == 48) v->m.hinten = f, v->m.art |= VT_HINTEN;
            break;
        }
        default:
            if ((p >= 30 && p <= 37) || (p >= 90 && p <= 97)) v->m.vorn = p >= 90 ? p - 82 : p - 30, v->m.art |= VT_VORN;
            if ((p >= 40 && p <= 47) || (p >= 100 && p <= 107)) v->m.hinten = p >= 100 ? p - 92 : p - 40, v->m.art |= VT_HINTEN;
        }
    }
}

/* ---- Steuerfolgen ---- */

static void merken(vt_t *v) { v->gemerkt[v->schirm == v->zweit] = v->m; }
static void holen(vt_t *v)
{
    v->m = v->gemerkt[v->schirm == v->zweit];
    v->m.x = grenzen(v->m.x, 0, v->spalten - 1);
    v->m.y = grenzen(v->m.y, 0, v->zeilen - 1);
    v->warten = false;
}

static void schirm_wechseln(vt_t *v, bool zweit, bool loeschen)
{
    if (zweit == (v->schirm == v->zweit)) return;
    v->schirm = zweit ? v->zweit : v->haupt;
    v->warten = false;
    if (zweit && loeschen) for (int i = 0; i < VT_ZEILEN; i++) leeren(v, v->schirm[i], 0, VT_SPALTEN);
}

static void zuruecksetzen(vt_t *v)
{
    v->schirm = v->haupt;
    memset(&v->m, 0, sizeof v->m);
    memset(v->gemerkt, 0, sizeof v->gemerkt);
    v->oben = 0;
    v->unten = v->zeilen - 1;
    v->sichtbar = v->umbrechen = true;
    v->warten = v->app_pfeile = v->einfuegen = v->lf_cr = v->maus_sgr = false;
    v->maus = 0;
    for (int i = 0; i < VT_SPALTEN; i++) v->tab[i] = i % 8 == 0;
    for (int i = 0; i < VT_ZEILEN; i++) {
        leeren(v, v->haupt[i], 0, VT_SPALTEN);
        leeren(v, v->zweit[i], 0, VT_SPALTEN);
    }
}

static void modus(vt_t *v, int p, bool an)
{
    if (v->vor != '?') {
        if (p == 4) v->einfuegen = an;
        if (p == 20) v->lf_cr = an;
        return;
    }
    switch (p) {
    case 1: v->app_pfeile = an; break;
    case 6: v->m.ursprung = an; hin(v, 0, 0); break;
    case 7: v->umbrechen = an; break;
    case 25: v->sichtbar = an; break;
    case 9: case 1000: case 1002: case 1003: v->maus = an ? p : 0; break;
    case 1006: v->maus_sgr = an; break;
    case 47: case 1047: schirm_wechseln(v, an, true); break;
    case 1048: if (an) merken(v); else holen(v); break;
    case 1049:
        if (an) {
            if (v->schirm == v->haupt) merken(v);
            schirm_wechseln(v, true, true);
        } else if (v->schirm == v->zweit) {
            schirm_wechseln(v, false, false);
            holen(v);
        }
        break;
    }
}

static void csi(vt_t *v, char c)
{
    const int roh = v->wn && v->w[0] > 0 ? v->w[0] : 0, n = roh ? roh : 1;
    const int p2 = v->wn > 1 && v->w[1] > 0 ? v->w[1] : 0;
    marke_t *m = &v->m;
    vt_zelle_t *z = v->schirm[m->y];
    char t[40];
    if (v->zwischen) {
        if (v->zwischen == '!' && c == 'p') { /* sanftes Zurücksetzen */
            v->sichtbar = v->umbrechen = true;
            v->einfuegen = v->app_pfeile = m->ursprung = false;
            m->art = 0;
            v->oben = 0;
            v->unten = v->zeilen - 1;
        }
        if (v->zwischen == '$' && c == 'p' && v->vor == '?') {
            int an = 0;
            if (roh == 1) an = v->app_pfeile ? 1 : 2;
            if (roh == 7) an = v->umbrechen ? 1 : 2;
            if (roh == 25) an = v->sichtbar ? 1 : 2;
            if (roh == 1049) an = v->schirm == v->zweit ? 1 : 2;
            snprintf(t, sizeof t, "\033[?%d;%d$y", roh, an);
            sagen(v, t);
        }
        return;
    }
    if (v->vor && !(v->vor == '?' && strchr("hlnJK", c)) && !(v->vor == '>' && c == 'c')) return;
    switch (c) {
    case '@':
        trennen(v, m->x);
        for (int i = v->spalten - 1; i >= m->x + n; i--) z[i] = z[i - n];
        leeren(v, z, m->x, grenzen(m->x + n, 0, v->spalten));
        v->warten = false;
        break;
    case 'A': m->y = grenzen(m->y - n, m->y >= v->oben ? v->oben : 0, v->zeilen - 1); v->warten = false; break;
    case 'B': case 'e': m->y = grenzen(m->y + n, 0, m->y <= v->unten ? v->unten : v->zeilen - 1); v->warten = false; break;
    case 'C': case 'a': m->x = grenzen(m->x + n, 0, v->spalten - 1); v->warten = false; break;
    case 'D': m->x = grenzen(m->x - n, 0, v->spalten - 1); v->warten = false; break;
    case 'E': m->y = grenzen(m->y + n, 0, m->y <= v->unten ? v->unten : v->zeilen - 1); m->x = 0; v->warten = false; break;
    case 'F': m->y = grenzen(m->y - n, m->y >= v->oben ? v->oben : 0, v->zeilen - 1); m->x = 0; v->warten = false; break;
    case 'G': case '`': m->x = grenzen(n - 1, 0, v->spalten - 1); v->warten = false; break;
    case 'H': case 'f': hin(v, (p2 ? p2 : 1) - 1, n - 1); break;
    case 'd': hin(v, m->x, n - 1); break;
    case 'I': case 'Z':
        for (int k = 0; k < n; k++) {
            if (c == 'I') do m->x++; while (m->x < v->spalten - 1 && !v->tab[m->x]);
            else do m->x--; while (m->x > 0 && !v->tab[m->x]);
            m->x = grenzen(m->x, 0, v->spalten - 1);
        }
        v->warten = false;
        break;
    case 'J':
        if (roh == 0) leeren(v, z, m->x, VT_SPALTEN);
        if (roh == 1) leeren(v, z, 0, m->x + 1);
        for (int i = roh == 0 ? m->y + 1 : 0; i < (roh == 1 ? m->y : v->zeilen); i++) if (roh <= 2) leeren(v, v->schirm[i], 0, VT_SPALTEN);
        if (roh == 3) v->anzahl = 0;
        v->warten = false;
        break;
    case 'K':
        if (roh > 2) break;
        trennen(v, m->x);
        leeren(v, z, roh ? 0 : m->x, roh == 1 ? m->x + 1 : VT_SPALTEN);
        v->warten = false;
        break;
    case 'L': case 'M':
        if (m->y < v->oben || m->y > v->unten) break;
        if (c == 'L') {
            runterrollen(v, m->y, v->unten, n);
        } else { /* gelöschte Zeilen gehören nicht in den Verlauf */
            const int platz = v->platz;
            v->platz = 0;
            hochrollen(v, m->y, v->unten, n);
            v->platz = platz;
        }
        m->x = 0;
        v->warten = false;
        break;
    case 'P':
        trennen(v, m->x);
        for (int i = m->x; i < v->spalten; i++) {
            if (i + n < v->spalten) z[i] = z[i + n];
            else leeren(v, z, i, i + 1);
        }
        v->warten = false;
        break;
    case 'X':
        trennen(v, m->x);
        leeren(v, z, m->x, grenzen(m->x + n, 0, v->spalten));
        v->warten = false;
        break;
    case 'S': hochrollen(v, v->oben, v->unten, n); break;
    case 'T': if (v->wn <= 1) runterrollen(v, v->oben, v->unten, n); break;
    case 'b': for (int i = 0; v->letztes && i < n && i < VT_SPALTEN * VT_ZEILEN; i++) setzen(v, v->letztes); break;
    case 'c':
        if (!roh) sagen(v, v->vor == '>' ? "\033[>0;10;1c" : "\033[?62;22c");
        break;
    case 'g':
        if (roh == 0) v->tab[m->x] = 0;
        if (roh == 3) memset(v->tab, 0, sizeof v->tab);
        break;
    case 'h': case 'l': for (int i = 0; i < v->wn; i++) modus(v, v->w[i], c == 'h'); break;
    case 'm': sgr(v); break;
    case 'n':
        if (roh == 5) sagen(v, "\033[0n");
        if (roh == 6) {
            snprintf(t, sizeof t, "\033[%s%d;%dR", v->vor ? "?" : "", m->y + 1 - (m->ursprung ? v->oben : 0), m->x + 1);
            sagen(v, t);
        }
        break;
    case 'r': {
        const int o = n - 1, u = p2 && p2 <= v->zeilen ? p2 - 1 : v->zeilen - 1;
        if (o >= u) break;
        v->oben = o;
        v->unten = u;
        hin(v, 0, 0);
        break;
    }
    case 's': merken(v); break;
    case 'u': holen(v); break;
    case 't':
        if (roh == 18) {
            snprintf(t, sizeof t, "\033[8;%d;%dt", v->zeilen, v->spalten);
            sagen(v, t);
        }
        break;
    }
}

static void esc(vt_t *v, char c)
{
    v->zustand = Z_TEXT;
    switch (c) {
    case '[':
        v->zustand = Z_CSI;
        v->wn = 0;
        v->ziffer = false;
        v->vor = v->zwischen = 0;
        break;
    case ']': v->zustand = Z_OSC; v->osc_n = 0; break;
    case 'P': case 'X': case '^': case '_': v->zustand = Z_STUMM; break;
    case '(': case ')': v->zustand = Z_SATZ; v->satz_ziel = c == ')'; break;
    case '*': case '+': case '-': case '.': case '/': case '%': case ' ': v->zustand = Z_SATZ; v->satz_ziel = -1; break;
    case '#': v->zustand = Z_RAUTE; break;
    case '7': merken(v); break;
    case '8': holen(v); break;
    case 'D': zeile_weiter(v); v->warten = false; break;
    case 'E': v->m.x = 0; zeile_weiter(v); v->warten = false; break;
    case 'M':
        if (v->m.y == v->oben) runterrollen(v, v->oben, v->unten, 1);
        else if (v->m.y > 0) v->m.y--;
        v->warten = false;
        break;
    case 'H': v->tab[v->m.x] = 1; break;
    case 'Z': sagen(v, "\033[?62;22c"); break;
    case 'c': zuruecksetzen(v); break;
    }
}

static void steuerzeichen(vt_t *v, uint8_t c)
{
    switch (c) {
    case 7: v->klingel++; break;
    case 8: if (v->m.x) v->m.x--; v->warten = false; break;
    case 9:
        if (v->m.x < v->spalten - 1) do v->m.x++; while (v->m.x < v->spalten - 1 && !v->tab[v->m.x]);
        break;
    case 10: case 11: case 12:
        zeile_weiter(v);
        if (v->lf_cr) v->m.x = 0;
        v->warten = false;
        break;
    case 13: v->m.x = 0; v->warten = false; break;
    case 14: v->m.satz = 1; break;
    case 15: v->m.satz = 0; break;
    case 24: case 26: v->zustand = Z_TEXT; break;
    case 27: v->zustand = Z_ESC; break;
    }
}

static void csi_zeichen(vt_t *v, uint8_t c)
{
    if (c >= '0' && c <= '9') {
        if (!v->ziffer) {
            if (!v->wn) v->unter[v->wn] = false, v->wn++, v->w[0] = -1;
            v->ziffer = true;
        }
        if (v->wn <= WERTE) {
            int *w = &v->w[v->wn - 1];
            *w = grenzen((*w < 0 ? 0 : *w) * 10 + c - '0', 0, 99999);
        }
    } else if (c == ';' || c == ':') {
        if (!v->wn) v->unter[0] = false, v->w[0] = -1, v->wn = 1;
        if (v->wn < WERTE) {
            v->w[v->wn] = -1;
            v->unter[v->wn++] = c == ':';
        } /* was nicht mehr passt, läuft in den letzten Wert, das gibt höchstens eine falsche Farbe */
        v->ziffer = true;
    } else if (c >= '<' && c <= '?') {
        v->vor = c;
    } else if (c >= 0x20 && c <= 0x2F) {
        v->zwischen = c;
    } else if (c >= 0x40 && c <= 0x7E) {
        v->zustand = Z_TEXT;
        if (!v->wn) v->w[0] = -1, v->unter[0] = false, v->wn = 1;
        csi(v, c);
    }
}

static void osc_fertig(vt_t *v)
{
    v->osc[v->osc_n] = 0;
    if ((v->osc[0] == '0' || v->osc[0] == '2') && v->osc[1] == ';') {
        snprintf(v->titel, sizeof v->titel, "%.63s", v->osc + 2);
        /* nicht mitten in einem Zeichen enden */
        int n = strlen(v->titel), a = n;
        while (a && ((uint8_t)v->titel[a - 1] & 0xC0) == 0x80) a--;
        if (a && (uint8_t)v->titel[a - 1] >= 0xC0) {
            const uint8_t e = v->titel[a - 1];
            if (n - a + 1 < (e >= 0xF0 ? 4 : e >= 0xE0 ? 3 : 2)) v->titel[a - 1] = 0;
        }
    }
    v->zustand = Z_TEXT;
}

static void text(vt_t *v, uint8_t c)
{
    if (v->u_rest) {
        if ((c & 0xC0) == 0x80) {
            v->u = v->u << 6 | (c & 0x3F);
            if (--v->u_rest) return;
            setzen(v, v->u < (uint32_t)v->u_min || v->u > 0x10FFFF || (v->u >= 0xD800 && v->u < 0xE000) ? 0xFFFD : v->u);
            return;
        }
        v->u_rest = 0;
        setzen(v, 0xFFFD);
    }
    if (c < 0x80) {
        if (c != 0x7F) setzen(v, c);
    } else if (c >= 0xC2 && c < 0xE0) {
        v->u = c & 0x1F, v->u_rest = 1, v->u_min = 0x80;
    } else if (c >= 0xE0 && c < 0xF0) {
        v->u = c & 0x0F, v->u_rest = 2, v->u_min = 0x800;
    } else if (c >= 0xF0 && c < 0xF5) {
        v->u = c & 0x07, v->u_rest = 3, v->u_min = 0x10000;
    } else {
        setzen(v, 0xFFFD);
    }
}

void vt_schreiben(vt_t *v, const void *daten, size_t n)
{
    for (const uint8_t *p = daten, *ende = p + n; p < ende; p++) {
        const uint8_t c = *p;
        switch (v->zustand) {
        case Z_OSC:
            if (c == 7) osc_fertig(v);
            else if (c == 27) v->zustand = Z_OSC_ESC;
            else if (c == 24 || c == 26) v->zustand = Z_TEXT;
            else if (v->osc_n < (int)sizeof v->osc - 1) v->osc[v->osc_n++] = c;
            continue;
        case Z_OSC_ESC:
            osc_fertig(v);
            if (c != '\\') esc(v, c);
            continue;
        case Z_STUMM:
            if (c == 27) v->zustand = Z_STUMM_ESC;
            else if (c == 24 || c == 26 || c == 7) v->zustand = Z_TEXT;
            continue;
        case Z_STUMM_ESC:
            v->zustand = c == '\\' ? Z_TEXT : Z_STUMM;
            continue;
        default: break;
        }
        if (c < 0x20) {
            if (v->u_rest) v->u_rest = 0, setzen(v, 0xFFFD);
            steuerzeichen(v, c);
            continue;
        }
        switch (v->zustand) {
        case Z_ESC: esc(v, c); break;
        case Z_CSI: csi_zeichen(v, c); break;
        case Z_SATZ:
            if (v->satz_ziel >= 0) v->m.grafik[v->satz_ziel] = c == '0';
            v->zustand = Z_TEXT;
            break;
        case Z_RAUTE:
            if (c == '8') for (int y = 0; y < v->zeilen; y++) for (int x = 0; x < v->spalten; x++) v->schirm[y][x] = (vt_zelle_t){ .z = 'E' };
            v->zustand = Z_TEXT;
            break;
        default: text(v, c);
        }
    }
}

/* ---- Verwaltung ---- */

vt_t *vt_neu(int spalten, int zeilen, int verlauf, vt_antwort_t antwort, void *daten)
{
    vt_t *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->speicher = calloc((size_t)(verlauf + 2 * VT_ZEILEN) * VT_SPALTEN, sizeof *v->speicher);
    v->verlauf = calloc(verlauf + 1, sizeof *v->verlauf);
    if (!v->speicher || !v->verlauf) {
        vt_weg(v);
        return NULL;
    }
    for (int i = 0; i < VT_ZEILEN; i++) {
        v->haupt[i] = v->speicher + i * VT_SPALTEN;
        v->zweit[i] = v->speicher + (VT_ZEILEN + i) * VT_SPALTEN;
    }
    for (int i = 0; i < verlauf; i++) v->verlauf[i] = v->speicher + (2 * VT_ZEILEN + i) * VT_SPALTEN;
    v->platz = verlauf;
    v->spalten = grenzen(spalten, 2, VT_SPALTEN);
    v->zeilen = grenzen(zeilen, 2, VT_ZEILEN);
    v->antwort = antwort;
    v->daten = daten;
    zuruecksetzen(v);
    return v;
}

void vt_weg(vt_t *v)
{
    if (!v) return;
    free(v->speicher);
    free(v->verlauf);
    free(v);
}

static void leere_zeile(vt_zelle_t *z) { memset(z, 0, VT_SPALTEN * sizeof *z); }

void vt_groesse(vt_t *v, int spalten, int zeilen)
{
    spalten = grenzen(spalten, 2, VT_SPALTEN);
    zeilen = grenzen(zeilen, 2, VT_ZEILEN);
    if (spalten == v->spalten && zeilen == v->zeilen) return;
    int *y = v->schirm == v->haupt ? &v->m.y : &v->gemerkt[0].y;
    /* Kleiner: Was über der Schreibmarke nicht mehr passt, geht in den Verlauf. Größer: von dort wieder zurück. */
    while (*y >= zeilen) {
        vt_zelle_t *weg = v->haupt[0];
        if (v->platz) {
            vt_zelle_t *alt = v->verlauf[v->kopf];
            v->verlauf[v->kopf] = weg;
            v->kopf = (v->kopf + 1) % v->platz;
            if (v->anzahl < v->platz) v->anzahl++;
            weg = alt;
        }
        memmove(&v->haupt[0], &v->haupt[1], (VT_ZEILEN - 1) * sizeof *v->haupt);
        v->haupt[VT_ZEILEN - 1] = weg;
        leere_zeile(weg);
        --*y;
    }
    for (int d = zeilen - v->zeilen; d > 0 && v->anzahl; d--) {
        v->kopf = (v->kopf + v->platz - 1) % v->platz;
        v->anzahl--;
        vt_zelle_t *unten = v->haupt[VT_ZEILEN - 1];
        memmove(&v->haupt[1], &v->haupt[0], (VT_ZEILEN - 1) * sizeof *v->haupt);
        v->haupt[0] = v->verlauf[v->kopf];
        v->verlauf[v->kopf] = unten;
        ++*y;
    }
    for (int i = zeilen; i < VT_ZEILEN; i++) {
        leere_zeile(v->haupt[i]);
        leere_zeile(v->zweit[i]);
    }
    v->spalten = spalten;
    v->zeilen = zeilen;
    v->oben = 0;
    v->unten = zeilen - 1;
    v->m.x = grenzen(v->m.x, 0, spalten - 1);
    v->m.y = grenzen(v->m.y, 0, zeilen - 1);
    v->warten = false;
}

void vt_stand(const vt_t *v, vt_stand_t *z)
{
    *z = (vt_stand_t){ .spalten = v->spalten, .zeilen = v->zeilen, .x = v->m.x, .y = v->m.y, .verlauf = v->anzahl, .marke = v->sichtbar,
                       .neben = v->schirm == v->zweit, .maus = v->maus, .klingel = v->klingel };
    memcpy(z->titel, v->titel, sizeof z->titel);
}

const vt_zelle_t *vt_zeile(const vt_t *v, int nr)
{
    if (nr >= 0) return v->schirm[nr < v->zeilen ? nr : v->zeilen - 1];
    if (-nr > v->anzahl) nr = -v->anzahl;
    return nr ? v->verlauf[(v->kopf + v->platz + nr) % v->platz] : v->schirm[0];
}

/* ---- Eingaben ---- */

int vt_taste(const vt_t *v, vt_taste_t t, bool alt, bool strg, char *z)
{
    static const char BUCHSTABE[] = "ABCDHF";
    static const uint8_t NUMMER[] = { [VT_BILD_HOCH] = 5, [VT_BILD_RUNTER] = 6, [VT_ENTF] = 3, [VT_EINFG] = 2,
                                      [VT_F1] = 11, 12, 13, 14, 15, 17, 18, 19, 20, 21, 23, 24 };
    const int dazu = 1 + (alt ? 2 : 0) + (strg ? 4 : 0);
    if (t <= VT_ENDE) {
        if (dazu > 1) return sprintf(z, "\033[1;%d%c", dazu, BUCHSTABE[t]);
        return sprintf(z, "\033%c%c", v->app_pfeile ? 'O' : '[', BUCHSTABE[t]);
    }
    if (t >= VT_F1 && t < VT_F1 + 4) {
        if (dazu > 1) return sprintf(z, "\033[1;%d%c", dazu, 'P' + t - VT_F1);
        return sprintf(z, "\033O%c", 'P' + t - VT_F1);
    }
    return dazu > 1 ? sprintf(z, "\033[%d;%d~", NUMMER[t], dazu) : sprintf(z, "\033[%d~", NUMMER[t]);
}

int vt_maus(const vt_t *v, int knopf, int x, int y, bool druck, char *z)
{
    if (!v->maus || (!druck && (v->maus == 9 || knopf >= 64))) return 0;
    x = grenzen(x, 0, v->spalten - 1) + 1;
    y = grenzen(y, 0, v->zeilen - 1) + 1;
    if (v->maus_sgr) return sprintf(z, "\033[<%d;%d;%d%c", knopf, x, y, druck ? 'M' : 'm');
    return sprintf(z, "\033[M%c%c%c", 32 + (druck ? knopf : 3), 32 + x, 32 + y);
}

char *vt_text(const vt_t *v)
{
    char *t = malloc((size_t)(v->anzahl + v->zeilen) * (v->spalten * 3 + 1) + 1), *p = t;
    if (!t) return NULL;
    for (int i = -v->anzahl; i < v->zeilen; i++) {
        const vt_zelle_t *z = vt_zeile(v, i);
        int n = v->spalten;
        while (n && (!z[n - 1].z || z[n - 1].z == ' ')) n--;
        for (int x = 0; x < n; x++) {
            const uint16_t c = z[x].z ? z[x].z : ' ';
            if (c < 0x80) {
                *p++ = c;
            } else if (c < 0x800) {
                *p++ = 0xC0 | c >> 6;
                *p++ = 0x80 | (c & 0x3F);
            } else {
                *p++ = 0xE0 | c >> 12;
                *p++ = 0x80 | (c >> 6 & 0x3F);
                *p++ = 0x80 | (c & 0x3F);
            }
            if (z[x].art & VT_BREIT) x++;
        }
        *p++ = '\n';
    }
    while (p - t > 1 && p[-1] == '\n' && p[-2] == '\n') p--;
    *p = 0;
    return t;
}
