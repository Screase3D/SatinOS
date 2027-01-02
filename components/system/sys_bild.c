/* Bilder lesen und schreiben. Erklärung in sys_bild.h.
 *
 * Aufbau: Ein Leser je Format liefert Zeilen in RGB888 an die Senke. Die verkleinert sie auf die Zielgröße (Flächenmittel),
 * dreht sie nach den Angaben der Kamera und legt sie ab. Bei JPEG rechnet schon die DCT nur so viele Punkte aus, wie
 * gebraucht werden (1/2, 1/4 oder 1/8). */
#include "sys_bild.h"
#include "sys_lader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "miniz.h" /* auf dem P4 im ROM */

#define KLEIN(a, b) ((a) < (b) ? (a) : (b))
#define GROSS(a, b) ((a) > (b) ? (a) : (b))
#define SEITE_MAX 20000

/* ---- Datei ---- */

#define PUFFER (32 * 1024)
typedef struct { FILE *f; uint8_t *p; int pos, voll; long rest; } leser_t;

static bool nachladen(leser_t *l)
{
    l->pos = 0;
    l->voll = l->rest > 0 ? fread(l->p, 1, KLEIN(PUFFER, l->rest), l->f) : 0;
    l->rest -= l->voll;
    return l->voll > 0;
}
static inline int lies(leser_t *l) { return l->pos < l->voll || nachladen(l) ? l->p[l->pos++] : -1; }
static int lies2(leser_t *l)
{
    const int a = lies(l), b = lies(l);
    return b < 0 ? -1 : a << 8 | b;
}
static uint32_t lies4(leser_t *l)
{
    const uint32_t a = lies2(l);
    return a << 16 | (uint16_t)lies2(l);
}
static bool lies_n(leser_t *l, void *ziel, int n)
{
    uint8_t *z = ziel;
    if (n < 0) return false;
    while (n) {
        if (l->pos == l->voll && !nachladen(l)) return false;
        const int s = KLEIN(n, l->voll - l->pos);
        if (z) {
            memcpy(z, l->p + l->pos, s);
            z += s;
        }
        l->pos += s;
        n -= s;
    }
    return true;
}
static bool springen(leser_t *l, long stelle, long laenge)
{
    l->pos = l->voll = 0;
    l->rest = laenge;
    return !fseek(l->f, stelle, SEEK_SET);
}

/* ---- Senke ---- */

typedef struct {
    const sys_bild_wunsch_t *wunsch;
    sys_bild_t *ziel;
    int qw, qh, zw, zh;     /* Zeilen vom Leser, fertig verkleinert */
    int lage;               /* 1 bis 8 wie in EXIF */
    int links, oben;        /* Zuschnitt */
    int y, zy, gewicht;     /* nächste Zeile vom Leser, Zeile im Aufbau, wie viel davon schon da ist (von 65536) */
    uint32_t *summe;        /* eine Zeile, die gerade entsteht */
    uint16_t *waage;        /* je Punkt vom Leser: Zielpunkt */
    uint32_t *anteil;       /* und sein Anteil darin (von 256), ab Bit 9 der Anteil im nächsten */
    uint8_t *fertig;
} senke_t;

static void senke_frei(senke_t *s)
{
    free(s->summe);
    free(s->waage);
    free(s->anteil);
    free(s->fertig);
    s->summe = NULL;
    s->waage = NULL;
    s->anteil = NULL;
    s->fertig = NULL;
}

/* Zielgröße in der Lage der Datei, echt_w und echt_h stehen ebenfalls so */
static void zielgroesse(const sys_bild_wunsch_t *u, int lage, int w, int h, int *zw, int *zh)
{
    const int kw = lage > 4 ? u->h : u->w, kh = lage > 4 ? u->w : u->h; /* Rahmen */
    const bool breit = (int64_t)w * kh > (int64_t)h * kw;               /* Bild breiter als der Rahmen */
    if (breit != u->fuellen) {
        *zw = KLEIN(kw, w);
        *zh = GROSS(1, ((int64_t)h * *zw + w / 2) / w);
    } else {
        *zh = KLEIN(kh, h);
        *zw = GROSS(1, ((int64_t)w * *zh + h / 2) / h);
    }
}

static sys_bild_fehler_t senke_start(senke_t *s, int qw, int qh)
{
    const bool quer = s->lage > 4;
    sys_bild_t *z = s->ziel;
    s->qw = qw;
    s->qh = qh;
    s->zw = KLEIN(s->zw, qw);
    s->zh = KLEIN(s->zh, qh);
    const int w = quer ? s->zh : s->zw, h = quer ? s->zw : s->zh;
    z->w = s->wunsch->fuellen ? KLEIN(w, s->wunsch->w) : w;
    z->h = s->wunsch->fuellen ? KLEIN(h, s->wunsch->h) : h;
    s->links = (w - z->w) / 2;
    s->oben = (h - z->h) / 2;
    z->punkte = malloc((size_t)z->w * z->h * (s->wunsch->rgb888 ? 3 : 2));
    s->summe = calloc(s->zw * 3 + 3, sizeof *s->summe);
    s->waage = malloc(qw * sizeof *s->waage);
    s->anteil = malloc(qw * sizeof *s->anteil);
    s->fertig = malloc(s->zw * 3);
    if (!z->punkte || !s->summe || !s->waage || !s->anteil || !s->fertig) return SYS_BILD_SPEICHER;
    for (int x = 0; x < qw; x++) {
        const int a = (int64_t)x * s->zw * 256 / qw, b = (int64_t)(x + 1) * s->zw * 256 / qw, i = a >> 8, grenze = (i + 1) << 8;
        const int erster = KLEIN(b, grenze) - a;
        s->waage[x] = i;
        s->anteil[x] = s->zw == qw ? 0 : erster | (b - a - erster) << 9;
    }
    return SYS_BILD_OK;
}

static inline uint16_t punkt565(int x, int y, const uint8_t *p)
{
    static const uint8_t bayer[8][8] = {
        { 0, 32, 8, 40, 2, 34, 10, 42 },   { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 },
        { 60, 28, 52, 20, 62, 30, 54, 22 }, { 3, 35, 11, 43, 1, 33, 9, 41 },    { 51, 19, 59, 27, 49, 17, 57, 25 },
        { 15, 47, 7, 39, 13, 45, 5, 37 },  { 63, 31, 55, 23, 61, 29, 53, 21 },
    };
    const int d = bayer[y & 7][x & 7], r = KLEIN(255, p[0] + (d >> 3)), g = KLEIN(255, p[1] + (d >> 4)), b = KLEIN(255, p[2] + (d >> 3));
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

static void ablegen(senke_t *s, int j, const uint8_t *p)
{
    const sys_bild_t *z = s->ziel;
    const int letzte_x = s->zw - 1, letzte_y = s->zh - 1;
    /* Stelle von Punkt 0 dieser Zeile und der Schritt zum nächsten */
    int x, y, dx = 0, dy = 0;
    switch (s->lage) {
    case 2: x = letzte_x, y = j, dx = -1; break;
    case 3: x = letzte_x, y = letzte_y - j, dx = -1; break;
    case 4: x = 0, y = letzte_y - j, dx = 1; break;
    case 5: x = j, y = 0, dy = 1; break;
    case 6: x = letzte_y - j, y = 0, dy = 1; break;
    case 7: x = letzte_y - j, y = letzte_x, dy = -1; break;
    case 8: x = j, y = letzte_x, dy = -1; break;
    default: x = 0, y = j, dx = 1;
    }
    x -= s->links;
    y -= s->oben;
    if ((!dx && (x < 0 || x >= z->w)) || (!dy && (y < 0 || y >= z->h))) return;
    for (int i = 0; i < s->zw; i++, p += 3, x += dx, y += dy) {
        if (x < 0 || y < 0 || x >= z->w || y >= z->h) continue;
        const size_t n = (size_t)y * z->w + x;
        if (s->wunsch->rgb888) memcpy((uint8_t *)z->punkte + n * 3, p, 3);
        else ((uint16_t *)z->punkte)[n] = punkt565(x, y, p);
    }
}

/* false heißt abbrechen */
static bool senke_zeile(senke_t *s, const uint8_t *q)
{
    if (s->y >= s->qh) return true;
    if (!(s->y & 15) && s->wunsch->weiter && !s->wunsch->weiter(s->wunsch->daten)) return false;
    if (s->zw == s->qw && s->zh == s->qh) {
        ablegen(s, s->y++, q);
        return true;
    }
    /* Wie viel dieser Zeile in die aktuelle Zielzeile fällt, der Rest gehört in die nächste */
    const int a = (int64_t)s->y * s->zh * 256 / s->qh, b = (int64_t)(s->y + 1) * s->zh * 256 / s->qh;
    const int grenze = (s->zy + 1) << 8;
    int g1 = KLEIN(b, grenze) - a;
    const int g2 = b - a - g1;
    s->y++;
    for (int teil = 0; teil < 2; teil++) {
        const uint32_t g = teil ? g2 : g1;
        if (g) {
            if (s->zw == s->qw) {
                for (int i = 0; i < s->zw * 3; i++) s->summe[i] += q[i] * g << 8;
            } else {
                const uint8_t *p = q;
                for (int x = 0; x < s->qw; x++, p += 3) {
                    uint32_t *z = s->summe + s->waage[x] * 3;
                    const uint32_t v = (s->anteil[x] & 511) * g, n = (s->anteil[x] >> 9) * g;
                    z[0] += p[0] * v;
                    z[1] += p[1] * v;
                    z[2] += p[2] * v;
                    if (!n) continue;
                    z[3] += p[0] * n;
                    z[4] += p[1] * n;
                    z[5] += p[2] * n;
                }
            }
        }
        if (teil || b < grenze) break;
        for (int i = 0; i < s->zw * 3; i++) s->fertig[i] = KLEIN(255, (s->summe[i] + 32768) >> 16);
        memset(s->summe, 0, (s->zw * 3 + 3) * sizeof *s->summe);
        ablegen(s, s->zy++, s->fertig);
        if (s->zy >= s->zh) break;
    }
    return true;
}

/* ---- JPEG ---- */

static const uint8_t ZICKZACK[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

#define SCHNELL 9
typedef struct { uint16_t schnell[1 << SCHNELL]; uint32_t ende[18]; int versatz[17]; uint8_t wert[256]; } huff_t;
typedef struct {
    int id, h, v, tq, td, ta, dc;
    int n;                  /* Punkte je Block und Richtung nach dem Verkleinern: 8, 4, 2, 1 */
    int sx, sy;             /* so oft wird jeder Punkt wiederholt, als Zweierpotenz */
    int bw, bh;             /* Blöcke, auf ganze MCU aufgefüllt */
    int ew, eh;             /* Blöcke ohne Auffüllen, zählen in Durchgängen mit nur diesem Kanal */
    uint8_t *zeilen;        /* eine Reihe MCU */
    int breite;             /* Byte je Zeile darin */
    int16_t *k;             /* alle Koeffizienten, nur wenn sie über mehrere Durchgänge kommen */
    uint64_t *belegt;       /* je Block: welche Koeffizienten nicht null sind */
} kanal_t;
typedef struct {
    leser_t *l;
    senke_t *s;
    int w, h, kanaele, hmax, vmax, mw, mh; /* mw, mh: MCU */
    bool progressiv, adobe, alles; /* alles: Koeffizienten sammeln */
    int farbe;              /* Angabe von Adobe */
    int ri;
    uint16_t q[4][64];
    huff_t *dc[4], *ac[4];
    kanal_t c[4];
    uint32_t bits;
    int anz, marke;
    int eob, ss, se, ah, al;
    uint8_t *rgb;
} jpeg_t;

static inline void fuellen(jpeg_t *j)
{
    while (j->anz <= 24) {
        int b = 0;
        if (!j->marke) {
            b = lies(j->l);
            if (b < 0) {
                j->marke = 0xD9;
                b = 0;
            } else if (b == 0xFF) {
                int n = lies(j->l);
                while (n == 0xFF) n = lies(j->l);
                if (n) {
                    j->marke = n < 0 ? 0xD9 : n;
                    b = 0;
                }
            }
        }
        j->bits |= (uint32_t)b << (24 - j->anz);
        j->anz += 8;
    }
}
static inline uint32_t hole(jpeg_t *j, int n)
{
    if (!n) return 0;
    if (j->anz < n) fuellen(j);
    const uint32_t v = j->bits >> (32 - n);
    j->bits <<= n;
    j->anz -= n;
    return v;
}
static inline int erweitern(uint32_t v, int n) { return n && v < 1u << (n - 1) ? (int)v - (1 << n) + 1 : (int)v; }

static bool huff_bauen(huff_t *h, const uint8_t *zahl, int werte)
{
    uint32_t code = 0;
    int k = 0;
    memset(h->schnell, 0, sizeof h->schnell);
    for (int n = 1; n <= 16; n++) {
        h->versatz[n] = k - (int)code;
        for (int i = 0; i < zahl[n - 1]; i++, k++, code++) {
            if (k >= werte || code >= 1u << n) return false;
            if (n > SCHNELL) continue;
            for (int f = 0; f < 1 << (SCHNELL - n); f++) h->schnell[(code << (SCHNELL - n)) + f] = n << 8 | h->wert[k];
        }
        h->ende[n] = code << (16 - n);
        code <<= 1;
    }
    h->ende[17] = UINT32_MAX;
    return true;
}
static inline int zeichen(jpeg_t *j, const huff_t *h)
{
    if (j->anz < 16) fuellen(j);
    const int s = h->schnell[j->bits >> (32 - SCHNELL)];
    if (s) {
        j->bits <<= s >> 8;
        j->anz -= s >> 8;
        return s & 255;
    }
    const uint32_t v = j->bits >> 16;
    int n = SCHNELL + 1;
    while (v >= h->ende[n]) n++;
    if (n > 16) { /* kaputte Daten */
        j->marke = 0xD9;
        j->bits = 0;
        j->anz = 32;
        return 0;
    }
    j->bits <<= n;
    j->anz -= n;
    return h->wert[((v >> (16 - n)) + h->versatz[n]) & 255];
}

static inline uint8_t klemme(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

#define F(x) ((int)((x) * 4096 + 0.5))
#define DCT8(s0, s1, s2, s3, s4, s5, s6, s7)                                                                                    \
    int t0, t1, t2, t3, p1, p2, p3, p4, p5, x0, x1, x2, x3;                                                                     \
    p1 = (s2 + s6) * F(0.5411961);                                                                                              \
    t2 = p1 - s6 * F(1.847759065);                                                                                              \
    t3 = p1 + s2 * F(0.765366865);                                                                                              \
    t0 = (s0 + s4) * 4096;                                                                                                      \
    t1 = (s0 - s4) * 4096;                                                                                                      \
    x0 = t0 + t3, x3 = t0 - t3, x1 = t1 + t2, x2 = t1 - t2;                                                                     \
    t0 = s7, t1 = s5, t2 = s3, t3 = s1;                                                                                         \
    p3 = t0 + t2, p4 = t1 + t3, p1 = t0 + t3, p2 = t1 + t2;                                                                     \
    p5 = (p3 + p4) * F(1.175875602);                                                                                            \
    t0 *= F(0.298631336), t1 *= F(2.053119869), t2 *= F(3.072711026), t3 *= F(1.501321110);                                     \
    p1 = p5 - p1 * F(0.899976223), p2 = p5 - p2 * F(2.562915447), p3 *= -F(1.961570560), p4 *= -F(0.390180644);                 \
    t3 += p1 + p4, t2 += p2 + p3, t1 += p2 + p4, t0 += p1 + p3;

/* k liegt als n x n Koeffizienten vor, q als 8 x 8 */
static void dct(const int16_t *k, const uint16_t *q, int n, bool nur_dc, uint8_t *z, int breite)
{
    if (nur_dc || n == 1) {
        const uint8_t v = klemme(((k[0] * q[0] + 4) >> 3) + 128);
        for (int y = 0; y < n; y++) memset(z + y * breite, v, n);
        return;
    }
    if (n == 2) {
        const int a = k[0] * q[0] + 1028, b = k[1] * q[1], c = k[2] * q[8], d = k[3] * q[9];
        z[0] = klemme((a + b + c + d) >> 3);
        z[1] = klemme((a - b + c - d) >> 3);
        z[breite] = klemme((a + b - c - d) >> 3);
        z[breite + 1] = klemme((a - b - c + d) >> 3);
        return;
    }
    int v[64];
    if (n == 4) {
        for (int x = 0; x < 4; x++) {
            const int s0 = k[x] * q[x], s1 = k[4 + x] * q[8 + x], s2 = k[8 + x] * q[16 + x], s3 = k[12 + x] * q[24 + x];
            const int e0 = (s0 + s2) * 1448 + 256, e1 = (s0 - s2) * 1448 + 256, o0 = s1 * 1892 + s3 * 784, o1 = s1 * 784 - s3 * 1892;
            v[x] = (e0 + o0) >> 9, v[4 + x] = (e1 + o1) >> 9, v[8 + x] = (e1 - o1) >> 9, v[12 + x] = (e0 - o0) >> 9;
        }
        for (int y = 0; y < 4; y++, z += breite) {
            const int *s = v + y * 4, rund = 16384 + (128 << 15);
            const int e0 = (s[0] + s[2]) * 1448 + rund, e1 = (s[0] - s[2]) * 1448 + rund, o0 = s[1] * 1892 + s[3] * 784, o1 = s[1] * 784 - s[3] * 1892;
            z[0] = klemme((e0 + o0) >> 15), z[1] = klemme((e1 + o1) >> 15), z[2] = klemme((e1 - o1) >> 15), z[3] = klemme((e0 - o0) >> 15);
        }
        return;
    }
    for (int x = 0; x < 8; x++) {
        const int16_t *d = k + x;
        const uint16_t *e = q + x;
        if (!(d[8] | d[16] | d[24] | d[32] | d[40] | d[48] | d[56])) {
            const int g = d[0] * e[0] * 4;
            for (int y = 0; y < 8; y++) v[y * 8 + x] = g;
            continue;
        }
        const int a0 = d[0] * e[0], a1 = d[8] * e[8], a2 = d[16] * e[16], a3 = d[24] * e[24], a4 = d[32] * e[32], a5 = d[40] * e[40],
                  a6 = d[48] * e[48], a7 = d[56] * e[56];
        DCT8(a0, a1, a2, a3, a4, a5, a6, a7)
        x0 += 512, x1 += 512, x2 += 512, x3 += 512;
        v[x] = (x0 + t3) >> 10, v[56 + x] = (x0 - t3) >> 10, v[8 + x] = (x1 + t2) >> 10, v[48 + x] = (x1 - t2) >> 10;
        v[16 + x] = (x2 + t1) >> 10, v[40 + x] = (x2 - t1) >> 10, v[24 + x] = (x3 + t0) >> 10, v[32 + x] = (x3 - t0) >> 10;
    }
    for (int y = 0; y < 8; y++, z += breite) {
        const int *s = v + y * 8;
        DCT8(s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7])
        const int rund = 65536 + (128 << 17);
        x0 += rund, x1 += rund, x2 += rund, x3 += rund;
        z[0] = klemme((x0 + t3) >> 17), z[7] = klemme((x0 - t3) >> 17), z[1] = klemme((x1 + t2) >> 17), z[6] = klemme((x1 - t2) >> 17);
        z[2] = klemme((x2 + t1) >> 17), z[5] = klemme((x2 - t1) >> 17), z[3] = klemme((x3 + t0) >> 17), z[4] = klemme((x3 - t0) >> 17);
    }
}

/* Stelle eines Koeffizienten im verkleinerten Block, -1 wenn er nicht gebraucht wird */
static inline int stelle(int zz, int n)
{
    const int i = ZICKZACK[zz], y = i >> 3, x = i & 7;
    return x < n && y < n ? y * n + x : -1;
}

/* Ein Block der normalen Spielart. belegt: Bit je Koeffizient */
static void block_normal(jpeg_t *j, kanal_t *c, int16_t *k, uint64_t *belegt)
{
    const int t = zeichen(j, j->dc[c->td]) & 15;
    c->dc += erweitern(hole(j, t), t);
    k[0] = c->dc;
    const huff_t *h = j->ac[c->ta];
    for (int i = 1; i < 64; i++) {
        const int rs = zeichen(j, h), s = rs & 15;
        if (!s) {
            if (rs != 0xF0) break;
            i += 15;
            continue;
        }
        i += rs >> 4;
        const int v = erweitern(hole(j, s), s);
        if (i > 63) break;
        const int p = stelle(i, c->n);
        if (p < 0) continue;
        k[p] = v;
        *belegt |= 1ull << i;
    }
}

static void block_progressiv(jpeg_t *j, kanal_t *c, int16_t *k, uint64_t *belegt)
{
    if (!j->ss) {
        if (j->ah) {
            if (hole(j, 1)) k[0] |= 1 << j->al;
        } else {
            const int t = zeichen(j, j->dc[c->td]) & 15;
            c->dc += erweitern(hole(j, t), t);
            k[0] = c->dc * (1 << j->al);
        }
        return;
    }
    const huff_t *h = j->ac[c->ta];
    if (!j->ah) {
        if (j->eob) {
            j->eob--;
            return;
        }
        for (int i = j->ss; i <= j->se; i++) {
            const int rs = zeichen(j, h), r = rs >> 4, s = rs & 15;
            if (!s) {
                if (r < 15) {
                    j->eob = (1 << r) - 1 + hole(j, r);
                    break;
                }
                i += 15;
                continue;
            }
            i += r;
            const int v = erweitern(hole(j, s), s) * (1 << j->al);
            if (i > 63) break;
            const int p = stelle(i, c->n);
            if (p >= 0) k[p] = v;
            *belegt |= 1ull << i;
        }
        return;
    }
    /* Ein Bit genauer. Auch für Koeffizienten, die nicht gebraucht werden, steht eins im Datenstrom. */
    int i = j->ss;
    const int eins = 1 << j->al;
    while (i <= j->se) {
        int r = 64, v = 0;
        if (!j->eob) {
            const int rs = zeichen(j, h);
            r = rs >> 4;
            if (rs & 15) {
                v = hole(j, 1) ? eins : -eins;
            } else if (r < 15) {
                j->eob = (1 << r) + hole(j, r);
                r = 64;
            }
        }
        for (; i <= j->se; i++) {
            const int p = stelle(i, c->n);
            if (*belegt >> i & 1) {
                if (hole(j, 1) && p >= 0 && !(k[p] & eins)) k[p] += k[p] > 0 ? eins : -eins;
            } else if (!r--) {
                if (v) {
                    if (p >= 0) k[p] = v;
                    *belegt |= 1ull << i;
                }
                i++;
                break;
            }
        }
    }
    if (j->eob) j->eob--;
}

/* Die nächste Reihe MCU liegt in c->zeilen, daraus werden fertige Zeilen */
static bool reihe_ausgeben(jpeg_t *j, int reihe, int n)
{
    const int qw = j->s->qw, hoch = KLEIN(j->vmax * n, j->s->qh - reihe * j->vmax * n);
    const bool farbig = j->kanaele >= 3 && !(j->adobe && !j->farbe);
    for (int y = 0; y < hoch; y++) {
        const uint8_t *p[4] = { 0 };
        for (int i = 0; i < j->kanaele; i++) p[i] = j->c[i].zeilen + (y >> j->c[i].sy) * j->c[i].breite;
        uint8_t *z = j->rgb;
        if (j->kanaele < 3) {
            for (int x = 0; x < qw; x++, z += 3) z[0] = z[1] = z[2] = p[0][x >> j->c[0].sx];
        } else {
            const int s0 = j->c[0].sx, s1 = j->c[1].sx, s2 = j->c[2].sx;
            for (int x = 0; x < qw; x++, z += 3) {
                const int a = p[0][x >> s0], b = p[1][x >> s1], c = p[2][x >> s2];
                if (farbig) {
                    const int cb = b - 128, cr = c - 128, g = (a << 16) + 32768;
                    z[0] = klemme((g + 91881 * cr) >> 16);
                    z[1] = klemme((g - 22554 * cb - 46802 * cr) >> 16);
                    z[2] = klemme((g + 116130 * cb) >> 16);
                } else {
                    z[0] = a, z[1] = b, z[2] = c;
                }
            }
            if (j->kanaele == 4) { /* CMYK, bei Adobe umgekehrt abgelegt */
                z = j->rgb;
                for (int x = 0; x < qw; x++, z += 3) {
                    const int k = p[3][x >> j->c[3].sx];
                    for (int i = 0; i < 3; i++) z[i] = (farbig && j->farbe == 2 ? 255 - z[i] : z[i]) * k / 255;
                }
            }
        }
        if (!senke_zeile(j->s, j->rgb)) return false;
    }
    return true;
}

static void neustart(jpeg_t *j)
{
    j->bits = j->anz = j->eob = 0;
    for (int i = 0; i < 4; i++) j->c[i].dc = 0;
    /* Bei einem Fehler im Datenstrom kann die Marke noch weiter hinten stehen */
    while (!j->marke) {
        int b = lies(j->l);
        if (b < 0) j->marke = 0xD9;
        if (b != 0xFF) continue;
        while (b == 0xFF) b = lies(j->l);
        if (b) j->marke = b < 0 ? 0xD9 : b;
    }
    if (j->marke >= 0xD0 && j->marke <= 0xD7) j->marke = 0;
}

static void block(jpeg_t *j, kanal_t *c, int x, int y, int reihe)
{
    const int nn = c->n * c->n;
    if (j->alles) {
        if (x >= c->bw || y >= c->bh) return;
        int16_t *k = c->k + ((size_t)y * c->bw + x) * nn;
        uint64_t *b = c->belegt + (size_t)y * c->bw + x;
        if (j->progressiv) block_progressiv(j, c, k, b);
        else block_normal(j, c, k, b);
        return;
    }
    int16_t k[64];
    uint64_t b = 0;
    memset(k, 0, nn * sizeof *k);
    block_normal(j, c, k, &b);
    dct(k, j->q[c->tq], c->n, !b, c->zeilen + (y - reihe * c->v) * c->n * c->breite + x * c->n, c->breite);
}

static sys_bild_fehler_t durchgang(jpeg_t *j, int n)
{
    leser_t *l = j->l;
    lies2(l);
    const int zahl = lies(l);
    kanal_t *c[4];
    if (zahl < 1 || zahl > j->kanaele) return SYS_BILD_LESEFEHLER;
    for (int i = 0; i < zahl; i++) {
        const int id = lies(l), t = lies(l);
        c[i] = NULL;
        for (int k = 0; k < j->kanaele; k++) if (j->c[k].id == id) c[i] = &j->c[k];
        if (!c[i] || t < 0) return SYS_BILD_LESEFEHLER;
        c[i]->td = t >> 4 & 3;
        c[i]->ta = t & 3;
    }
    j->ss = lies(l);
    j->se = lies(l);
    const int a = lies(l);
    if (a < 0 || (j->progressiv && (j->ss > j->se || j->se > 63 || (j->ss && zahl > 1)))) return SYS_BILD_LESEFEHLER;
    j->ah = a >> 4;
    j->al = a & 15;
    const bool dc = !j->progressiv || (!j->ss && !j->ah), ac = !j->progressiv || j->ss;
    for (int i = 0; i < zahl; i++) if ((dc && !j->dc[c[i]->td]) || (ac && !j->ac[c[i]->ta])) return SYS_BILD_LESEFEHLER;
    j->marke = 0;
    j->bits = j->anz = j->eob = 0;
    for (int i = 0; i < 4; i++) j->c[i].dc = 0;

    const bool einzeln = zahl == 1 && j->alles;
    const int breit = einzeln ? c[0]->ew : j->mw, hoch = einzeln ? c[0]->eh : j->mh;
    int bis = j->ri;
    for (int y = 0; y < hoch; y++) {
        for (int x = 0; x < breit; x++) {
            if (j->ri && !bis--) {
                neustart(j);
                bis = j->ri - 1;
            }
            if (einzeln) {
                block(j, c[0], x, y, 0);
                continue;
            }
            for (int i = 0; i < zahl; i++) {
                for (int v = 0; v < c[i]->v; v++) for (int h = 0; h < c[i]->h; h++) block(j, c[i], x * c[i]->h + h, y * c[i]->v + v, y);
            }
        }
        if (j->alles) {
            if (!(y & 7) && j->s->wunsch->weiter && !j->s->wunsch->weiter(j->s->wunsch->daten)) return SYS_BILD_ABGEBROCHEN;
        } else if (!reihe_ausgeben(j, y, n)) {
            return SYS_BILD_ABGEBROCHEN;
        }
    }
    return SYS_BILD_OK;
}

static sys_bild_fehler_t gesammeltes(jpeg_t *j, int n)
{
    for (int y = 0; y < j->mh; y++) {
        for (int i = 0; i < j->kanaele; i++) {
            kanal_t *c = &j->c[i];
            for (int v = 0; v < c->v; v++) {
                for (int x = 0; x < c->bw; x++) {
                    const size_t b = (size_t)(y * c->v + v) * c->bw + x;
                    dct(c->k + b * c->n * c->n, j->q[c->tq], c->n, !c->belegt[b], c->zeilen + v * c->n * c->breite + x * c->n, c->breite);
                }
            }
        }
        if (!reihe_ausgeben(j, y, n)) return SYS_BILD_ABGEBROCHEN;
    }
    return SYS_BILD_OK;
}

static void jpeg_frei(jpeg_t *j)
{
    for (int i = 0; i < 4; i++) {
        free(j->dc[i]);
        free(j->ac[i]);
        free(j->c[i].zeilen);
        free(j->c[i].k);
        free(j->c[i].belegt);
    }
    free(j->rgb);
    free(j);
}

/* Kopf des Bildes: Größe, Kanäle. Wählt, wie stark schon die DCT verkleinert. */
static sys_bild_fehler_t rahmen(jpeg_t *j, int *n_)
{
    leser_t *l = j->l;
    lies2(l);
    const int tiefe = lies(l);
    j->h = lies2(l);
    j->w = lies2(l);
    j->kanaele = lies(l);
    if (tiefe != 8) return SYS_BILD_UNBEKANNT;
    if (j->w < 1 || j->h < 1 || j->w > SEITE_MAX || j->h > SEITE_MAX) return SYS_BILD_LESEFEHLER;
    if (j->kanaele != 1 && j->kanaele != 3 && j->kanaele != 4) return SYS_BILD_UNBEKANNT;
    for (int i = 0; i < j->kanaele; i++) {
        kanal_t *c = &j->c[i];
        c->id = lies(l);
        const int hv = lies(l);
        c->tq = lies(l);
        if (hv < 0 || c->tq < 0 || c->tq > 3) return SYS_BILD_LESEFEHLER;
        c->h = hv >> 4;
        c->v = hv & 15;
        if (c->h < 1 || c->v < 1 || c->h > 4 || c->v > 4) return SYS_BILD_LESEFEHLER;
        if (j->kanaele == 1) c->h = c->v = 1;
        j->hmax = GROSS(j->hmax, c->h);
        j->vmax = GROSS(j->vmax, c->v);
    }
    senke_t *s = j->s;
    s->ziel->echt_w = s->lage > 4 ? j->h : j->w;
    s->ziel->echt_h = s->lage > 4 ? j->w : j->h;
    zielgroesse(s->wunsch, s->lage, j->w, j->h, &s->zw, &s->zh);
    int n = 8;
    while (n > 1 && (j->w * (n / 2) + 7) / 8 >= s->zw && (j->h * (n / 2) + 7) / 8 >= s->zh) n /= 2;
    j->mw = (j->w + 8 * j->hmax - 1) / (8 * j->hmax);
    j->mh = (j->h + 8 * j->vmax - 1) / (8 * j->vmax);
    for (int i = 0; i < j->kanaele; i++) {
        kanal_t *c = &j->c[i];
        int fx = j->hmax / c->h, fy = j->vmax / c->v;
        if (fx * c->h != j->hmax || fy * c->v != j->vmax || fx == 3 || fy == 3) return SYS_BILD_UNBEKANNT;
        /* Grob aufgelöste Farbe muss weniger verkleinert werden */
        for (c->n = n; c->n < 8 && fx > 1 && fy > 1; fx /= 2, fy /= 2) c->n *= 2;
        c->sx = fx == 4 ? 2 : fx - 1;
        c->sy = fy == 4 ? 2 : fy - 1;
        c->bw = j->mw * c->h;
        c->bh = j->mh * c->v;
        c->ew = ((j->w * c->h + j->hmax - 1) / j->hmax + 7) / 8;
        c->eh = ((j->h * c->v + j->vmax - 1) / j->vmax + 7) / 8;
        c->breite = c->bw * c->n;
        c->zeilen = malloc((size_t)c->breite * c->v * c->n);
        if (!c->zeilen) return SYS_BILD_SPEICHER;
    }
    *n_ = n;
    const int qw = (j->w * n + 7) / 8, qh = (j->h * n + 7) / 8;
    j->rgb = malloc(qw * 3);
    return j->rgb ? senke_start(s, qw, qh) : SYS_BILD_SPEICHER;
}

static sys_bild_fehler_t sammeln(jpeg_t *j)
{
    j->alles = true;
    for (int i = 0; i < j->kanaele; i++) {
        kanal_t *c = &j->c[i];
        const size_t b = (size_t)c->bw * c->bh;
        c->k = calloc(b, c->n * c->n * sizeof *c->k);
        c->belegt = calloc(b, sizeof *c->belegt);
        if (!c->k || !c->belegt) return SYS_BILD_SPEICHER;
    }
    return SYS_BILD_OK;
}

/* EXIF: Lage des Bildes und wo das kleine Vorschaubild liegt */
static void exif(const uint8_t *p, int n, int *lage, int *stelle_, int *laenge)
{
    if (n < 14 || memcmp(p, "Exif\0\0", 6)) return;
    p += 6;
    n -= 6;
    const bool klein = p[0] == 'I';
#define E2(o) (klein ? p[o] | p[(o) + 1] << 8 : p[o] << 8 | p[(o) + 1])
#define E4(o) (klein ? E2(o) | (uint32_t)E2((o) + 2) << 16 : (uint32_t)E2(o) << 16 | E2((o) + 2))
    uint32_t o = E4(4);
    for (int ifd = 0; ifd < 2 && o && o + 2 <= (uint32_t)n; ifd++) {
        const int zahl = E2(o);
        if (o + 2 + zahl * 12 + 4 > (uint32_t)n) return;
        for (int i = 0; i < zahl; i++) {
            const uint32_t e = o + 2 + i * 12;
            const int art = E2(e);
            if (!ifd && art == 0x0112 && E2(e + 8) >= 1 && E2(e + 8) <= 8) *lage = E2(e + 8);
            if (ifd && art == 0x0201) *stelle_ = E4(e + 8) + 6;
            if (ifd && art == 0x0202) *laenge = E4(e + 8);
        }
        o = E4(o + 2 + zahl * 12);
    }
#undef E2
#undef E4
    if (*stelle_ < 0 || *laenge < 100 || *stelle_ > n + 6 - *laenge) *laenge = 0;
}

static sys_bild_fehler_t jpeg(leser_t *l, senke_t *s, bool innen)
{
    jpeg_t *j = calloc(1, sizeof *j);
    if (!j) return SYS_BILD_SPEICHER;
    j->l = l;
    j->s = s;
    int n = 0;
    bool fertig = false;
    sys_bild_fehler_t f = SYS_BILD_OK;
    lies2(l);
    while (f == SYS_BILD_OK && !fertig) {
        int m = j->marke;
        j->marke = 0;
        while (!m) {
            int b = lies(l);
            while (b >= 0 && b != 0xFF) b = lies(l);
            while (b == 0xFF) b = lies(l);
            m = b < 0 ? 0xD9 : b;
        }
        if (m == 0xD9) {
            /* Zu kurze Dateien zeigen, so weit es geht */
            if (j->alles) f = gesammeltes(j, n);
            else f = SYS_BILD_LESEFEHLER;
            break;
        }
        if ((m >= 0xD0 && m <= 0xD8) || m == 1) continue;
        if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
            if (n) {
                f = SYS_BILD_LESEFEHLER;
                break;
            }
            j->progressiv = m == 0xC2;
            f = rahmen(j, &n);
            continue;
        }
        if (m >= 0xC3 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            f = SYS_BILD_UNBEKANNT;
            break;
        }
        if (m == 0xDA) {
            if (!n) {
                f = SYS_BILD_LESEFEHLER;
                break;
            }
            if (!j->alles) {
                /* Zahl der Kanäle dieses Durchgangs steht gleich am Anfang */
                if (l->voll - l->pos < 3) {
                    memmove(l->p, l->p + l->pos, l->voll - l->pos);
                    l->voll -= l->pos;
                    l->pos = 0;
                    const int d = fread(l->p + l->voll, 1, KLEIN(64, l->rest), l->f);
                    l->voll += d;
                    l->rest -= d;
                }
                if (l->voll - l->pos < 3) f = SYS_BILD_LESEFEHLER;
                else if (j->progressiv || l->p[l->pos + 2] != j->kanaele) f = sammeln(j);
            }
            if (f == SYS_BILD_OK) f = durchgang(j, n);
            fertig = f == SYS_BILD_OK && !j->alles;
            continue;
        }
        int laenge = lies2(l) - 2;
        if (laenge < 0) {
            f = SYS_BILD_LESEFEHLER;
        } else if (m == 0xDB) {
            while (laenge > 0 && f == SYS_BILD_OK) {
                const int pq = lies(l);
                if (pq < 0 || (pq & 15) > 3) f = SYS_BILD_LESEFEHLER;
                else for (int i = 0; i < 64; i++) j->q[pq & 15][ZICKZACK[i]] = pq >> 4 ? lies2(l) : lies(l);
                laenge -= pq >> 4 ? 129 : 65;
            }
        } else if (m == 0xC4) {
            while (laenge > 0 && f == SYS_BILD_OK) {
                uint8_t zahl[16];
                const int t = lies(l);
                int werte = 0;
                if (t < 0 || (t & 15) > 3 || t >> 4 > 1 || !lies_n(l, zahl, 16)) {
                    f = SYS_BILD_LESEFEHLER;
                    break;
                }
                for (int i = 0; i < 16; i++) werte += zahl[i];
                huff_t **h = t >> 4 ? &j->ac[t & 15] : &j->dc[t & 15];
                if (!*h) *h = malloc(sizeof **h);
                if (!*h) f = SYS_BILD_SPEICHER;
                else if (werte > 256 || !lies_n(l, (*h)->wert, werte) || !huff_bauen(*h, zahl, werte)) f = SYS_BILD_LESEFEHLER;
                laenge -= 17 + werte;
            }
        } else if (m == 0xDD) {
            j->ri = lies2(l);
            lies_n(l, NULL, laenge - 2);
        } else if (m == 0xEE && laenge >= 12) {
            uint8_t a[12];
            lies_n(l, a, 12);
            if (!memcmp(a, "Adobe", 5)) j->adobe = true, j->farbe = a[11];
            lies_n(l, NULL, laenge - 12);
        } else if (m == 0xE1 && !innen && laenge >= 14) {
            const long hier = ftell(l->f) - (l->voll - l->pos);
            uint8_t *p = malloc(laenge);
            int stelle_ = 0, klein = 0;
            if (p && lies_n(l, p, laenge)) exif(p, laenge, &s->lage, &stelle_, &klein);
            free(p);
            if (!p) lies_n(l, NULL, laenge);
            if (klein && s->wunsch->vorschau) {
                const long weiter = hier + laenge, ende = ftell(l->f) + l->rest;
                if (springen(l, hier + stelle_, klein) && jpeg(l, s, true) == SYS_BILD_OK) {
                    fertig = s->ziel->klein = true;
                    break;
                }
                free(s->ziel->punkte);
                s->ziel->punkte = NULL;
                senke_frei(s);
                s->y = s->zy = 0;
                if (!springen(l, weiter, ende - weiter)) f = SYS_BILD_LESEFEHLER;
            }
        } else {
            lies_n(l, NULL, laenge);
        }
    }
    jpeg_frei(j);
    return f;
}

/* ---- PNG ---- */

static inline int paeth(int a, int b, int c)
{
    const int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

typedef struct { int w, h, tiefe, art, farben, schritt; uint8_t farbe[256][4]; uint8_t *rgb; } png_t;

static void png_zeile(const png_t *p, const uint8_t *q)
{
    /* Durchsichtiges liegt auf einem dunklen Grund */
    static const uint8_t grund[3] = { 20, 24, 29 };
    const int je = p->tiefe == 16 ? 2 : 1;
    uint8_t *z = p->rgb;
    for (int x = 0; x < p->w; x++, z += 3) {
        int r, g, b, a = 255;
        if (p->tiefe < 8) {
            const int v = q[x * p->tiefe >> 3] >> (8 - p->tiefe - (x * p->tiefe & 7)) & ((1 << p->tiefe) - 1);
            r = g = b = p->art == 3 ? v : v * 255 / ((1 << p->tiefe) - 1);
        } else {
            const uint8_t *e = q + x * p->schritt;
            r = g = b = e[0];
            if (p->art & 2 && p->art != 3) g = e[je], b = e[2 * je];
            if (p->art & 4) a = e[p->schritt - je];
        }
        if (p->art == 3) {
            const uint8_t *f = p->farbe[r];
            r = f[0], g = f[1], b = f[2], a = f[3];
        }
        if (a < 255) {
            r = (r * a + grund[0] * (255 - a)) / 255;
            g = (g * a + grund[1] * (255 - a)) / 255;
            b = (b * a + grund[2] * (255 - a)) / 255;
        }
        z[0] = r, z[1] = g, z[2] = b;
    }
}

static sys_bild_fehler_t png(leser_t *l, senke_t *s)
{
    sys_bild_fehler_t f = SYS_BILD_LESEFEHLER;
    png_t *p = calloc(1, sizeof *p);
    tinfl_decompressor *d = malloc(sizeof *d);
    uint8_t *fenster = malloc(TINFL_LZ_DICT_SIZE), *zeilen = NULL, *neu = NULL, *alt = NULL;
    int laenge = 0, voll = 0, y = 0; /* voll: Byte in der aktuellen Zeile */
    size_t wo = 0;
    if (!p || !d || !fenster) {
        f = SYS_BILD_SPEICHER;
        goto ende;
    }
    for (int i = 0; i < 256; i++) p->farbe[i][3] = 255;
    tinfl_init(d);
    lies_n(l, NULL, 8);
    while (y < p->h || !p->h) {
        uint32_t n = lies4(l), art = lies4(l);
        if (l->voll <= 0 || n > 0x7FFFFFFF) break;
        if (art == 0x49484452) { /* IHDR */
            p->w = lies4(l);
            p->h = lies4(l);
            p->tiefe = lies(l);
            p->art = lies(l);
            lies2(l);
            const int verschachtelt = lies(l);
            static const uint8_t kanaele[] = { 1, 0, 3, 1, 2, 0, 4 };
            if (p->w < 1 || p->h < 1 || p->w > SEITE_MAX || p->h > SEITE_MAX || p->art < 0 || p->art > 6 || !kanaele[p->art]) goto ende;
            if (p->tiefe != 8 && p->tiefe != 16 && !(kanaele[p->art] == 1 && (p->tiefe == 1 || p->tiefe == 2 || p->tiefe == 4))) goto ende;
            if (verschachtelt) {
                f = SYS_BILD_UNBEKANNT;
                goto ende;
            }
            p->schritt = GROSS(1, kanaele[p->art] * p->tiefe / 8);
            laenge = (p->w * kanaele[p->art] * p->tiefe + 7) / 8 + 1;
            zeilen = calloc(2, laenge + 16);
            p->rgb = malloc(p->w * 3);
            if (!zeilen || !p->rgb) {
                f = SYS_BILD_SPEICHER;
                goto ende;
            }
            neu = zeilen;
            alt = zeilen + laenge + 16;
            s->ziel->echt_w = p->w;
            s->ziel->echt_h = p->h;
            zielgroesse(s->wunsch, s->lage, p->w, p->h, &s->zw, &s->zh);
            f = senke_start(s, p->w, p->h);
            if (f != SYS_BILD_OK) goto ende;
            f = SYS_BILD_LESEFEHLER;
            n -= 13;
        } else if (art == 0x504C5445) { /* PLTE */
            for (int i = 0; i < 256 && n >= 3; i++, n -= 3) lies_n(l, p->farbe[i], 3);
        } else if (art == 0x74524E53 && p->art == 3) { /* tRNS */
            for (int i = 0; i < 256 && n; i++, n--) p->farbe[i][3] = lies(l);
        } else if (art == 0x49444154) { /* IDAT */
            if (!zeilen) goto ende;
            bool mehr = false; /* im Entpacker wartet noch etwas */
            while ((n || mehr) && y < p->h) {
                if (l->pos == l->voll && n && !nachladen(l)) goto ende;
                size_t rein = KLEIN(n, (uint32_t)(l->voll - l->pos)), raus = TINFL_LZ_DICT_SIZE - wo;
                const tinfl_status st = tinfl_decompress(d, l->p + l->pos, &rein, fenster, fenster + wo, &raus,
                                                         TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_HAS_MORE_INPUT);
                l->pos += rein;
                n -= rein;
                mehr = st == TINFL_STATUS_HAS_MORE_OUTPUT;
                if (st < 0 || (!rein && !raus && !mehr)) goto ende;
                const uint8_t *q = fenster + wo;
                wo = (wo + raus) & (TINFL_LZ_DICT_SIZE - 1);
                while (raus && y < p->h) {
                    const int k = KLEIN((size_t)(laenge - voll), raus);
                    memcpy(neu + voll, q, k);
                    q += k;
                    raus -= k;
                    voll += k;
                    if (voll < laenge) break;
                    voll = 0;
                    uint8_t *e = neu + 1;
                    const uint8_t *o = alt + 1;
                    const int m = laenge - 1, c = p->schritt;
                    switch (neu[0]) {
                    case 1: for (int i = c; i < m; i++) e[i] += e[i - c]; break;
                    case 2: for (int i = 0; i < m; i++) e[i] += o[i]; break;
                    case 3: for (int i = 0; i < m; i++) e[i] += ((i < c ? 0 : e[i - c]) + o[i]) >> 1; break;
                    case 4: for (int i = 0; i < m; i++) e[i] += i < c ? o[i] : paeth(e[i - c], o[i], o[i - c]); break;
                    }
                    png_zeile(p, e);
                    y++;
                    if (!senke_zeile(s, p->rgb)) {
                        f = SYS_BILD_ABGEBROCHEN;
                        goto ende;
                    }
                    uint8_t *t = neu;
                    neu = alt;
                    alt = t;
                }
                if (st == TINFL_STATUS_DONE) break;
            }
            if (y >= p->h) break;
        } else if (art == 0x49454E44) {
            break;
        }
        if (!lies_n(l, NULL, n + 4)) break;
    }
    if (p->h && y >= p->h) f = SYS_BILD_OK;
ende:
    if (p) free(p->rgb);
    free(p);
    free(d);
    free(fenster);
    free(zeilen);
    return f;
}

/* ---- BMP ---- */

static sys_bild_fehler_t bmp(leser_t *l, senke_t *s, long gross)
{
    uint8_t k[54], farbe[256][4];
#define B2(o) (k[o] | k[(o) + 1] << 8)
#define B4(o) ((int32_t)((uint32_t)B2(o) | (uint32_t)B2((o) + 2) << 16))
    if (!lies_n(l, k, 54)) return SYS_BILD_LESEFEHLER;
    const int w = B4(18), hoch = B4(22), h = abs(hoch), bit = B2(28), packung = B4(30), kopf = B4(14);
    if (w < 1 || h < 1 || w > SEITE_MAX || h > SEITE_MAX || kopf < 40 || kopf > 200) return SYS_BILD_LESEFEHLER;
    if ((bit != 8 && bit != 24 && bit != 32) || (packung && !(packung == 3 && bit == 32))) return SYS_BILD_UNBEKANNT;
    if (bit == 8) {
        memset(farbe, 0, sizeof farbe);
        if (!springen(l, 14 + kopf, gross) || !lies_n(l, farbe, KLEIN((int)sizeof farbe, B4(10) - 14 - kopf))) return SYS_BILD_LESEFEHLER;
    }
    if (B4(10) < 54 || !springen(l, B4(10), gross - B4(10))) return SYS_BILD_LESEFEHLER;
    if (hoch > 0) s->lage = 4; /* unterste Zeile zuerst */
    s->ziel->echt_w = w;
    s->ziel->echt_h = h;
    zielgroesse(s->wunsch, s->lage, w, h, &s->zw, &s->zh);
    sys_bild_fehler_t f = senke_start(s, w, h);
    const int n = (w * bit + 31) / 32 * 4;
    uint8_t *z = malloc(n), *rgb = malloc(w * 3);
    if (!z || !rgb) f = SYS_BILD_SPEICHER;
    for (int y = 0; y < h && f == SYS_BILD_OK; y++) {
        if (!lies_n(l, z, n)) f = SYS_BILD_LESEFEHLER;
        for (int x = 0; x < w; x++) {
            const uint8_t *q = bit == 8 ? farbe[z[x]] : z + x * (bit / 8);
            rgb[x * 3] = q[2], rgb[x * 3 + 1] = q[1], rgb[x * 3 + 2] = q[0];
        }
        if (f == SYS_BILD_OK && !senke_zeile(s, rgb)) f = SYS_BILD_ABGEBROCHEN;
    }
    free(z);
    free(rgb);
    return f;
}

/* ---- Von außen ---- */

bool sys_bild_name(const char *name)
{
    static const char *const arten[] = { ".jpg", ".jpeg", ".png", ".bmp" };
    const char *p = strrchr(name, '.');
    if (!p || name[0] == '.') return false;
    for (int i = 0; i < 4; i++) {
        int n = 0;
        while (arten[i][n] && (p[n] | 32) == (arten[i][n] | 32)) n++;
        if (!arten[i][n] && !p[n]) return true;
    }
    return false;
}

const char *sys_bild_fehlertext(sys_bild_fehler_t f)
{
    static const char *const t[] = { "", "Datei ist beschädigt", "Dieses Bildformat geht nicht", "Zu wenig Speicher für dieses Bild", "", "Lässt sich nicht speichern. Ist noch Platz?" };
    return t[f];
}

sys_bild_fehler_t sys_bild_laden(const char *pfad, const sys_bild_wunsch_t *wunsch, sys_bild_t *ziel)
{
    *ziel = (sys_bild_t){ 0 };
    leser_t l = { .f = fopen(pfad, "rb"), .p = malloc(PUFFER) };
    senke_t s = { .wunsch = wunsch, .ziel = ziel, .lage = 1 };
    sys_bild_fehler_t f = SYS_BILD_LESEFEHLER;
    uint8_t k[8];
    if (!l.p) f = SYS_BILD_SPEICHER;
    if (l.f && l.p && !fseek(l.f, 0, SEEK_END)) {
        setvbuf(l.f, NULL, _IONBF, 0); /* gelesen wird ohnehin in großen Stücken */
        const long gross = ftell(l.f);
        if (springen(&l, 0, gross) && lies_n(&l, k, 8) && springen(&l, 0, gross)) {
            if (k[0] == 0xFF && k[1] == 0xD8) f = jpeg(&l, &s, false);
            else if (!memcmp(k, "\x89PNG\r\n\x1a\n", 8)) f = png(&l, &s);
            else if (k[0] == 'B' && k[1] == 'M') f = bmp(&l, &s, gross);
            else f = SYS_BILD_UNBEKANNT;
        }
    }
    if (l.f) fclose(l.f);
    free(l.p);
    senke_frei(&s);
    if (f != SYS_BILD_OK) {
        free(ziel->punkte);
        ziel->punkte = NULL;
    }
    return f;
}

/* ---- JPEG schreiben: normal, ohne verkleinerte Farbe, alle Kanäle mit den üblichen Tabellen für Helligkeit ---- */

typedef struct { FILE *f; uint32_t bits; int anz, n; uint8_t *p; bool ok; } stift_t;

static void spuelen(stift_t *s)
{
    if (s->n && fwrite(s->p, 1, s->n, s->f) != (size_t)s->n) s->ok = false;
    s->n = 0;
}
static inline void schreibe(stift_t *s, int b)
{
    if (s->n == PUFFER) spuelen(s);
    s->p[s->n++] = b;
}
static inline void gib(stift_t *s, uint32_t v, int n)
{
    s->bits = s->bits << n | v;
    s->anz += n;
    while (s->anz >= 8) {
        const int b = s->bits >> (s->anz - 8) & 255;
        schreibe(s, b);
        if (b == 255) schreibe(s, 0);
        s->anz -= 8;
    }
}
static int laenge_von(int v)
{
    int n = 0;
    for (v = abs(v); v; v >>= 1) n++;
    return n;
}

static void fdct(float *d, int a)
{
    const float t0 = d[0] + d[7 * a], t7 = d[0] - d[7 * a], t1 = d[a] + d[6 * a], t6 = d[a] - d[6 * a];
    const float t2 = d[2 * a] + d[5 * a], t5 = d[2 * a] - d[5 * a], t3 = d[3 * a] + d[4 * a], t4 = d[3 * a] - d[4 * a];
    const float g0 = t0 + t3, g3 = t0 - t3, g1 = t1 + t2, g2 = t1 - t2, z1 = (g2 + g3) * 0.707106781f;
    d[0] = g0 + g1, d[4 * a] = g0 - g1, d[2 * a] = g3 + z1, d[6 * a] = g3 - z1;
    const float u0 = t4 + t5, u1 = t5 + t6, u2 = t6 + t7, z5 = (u0 - u2) * 0.382683433f;
    const float z2 = u0 * 0.541196100f + z5, z4 = u2 * 1.306562965f + z5, z3 = u1 * 0.707106781f, z11 = t7 + z3, z13 = t7 - z3;
    d[5 * a] = z13 + z2, d[3 * a] = z13 - z2, d[a] = z11 + z4, d[7 * a] = z11 - z4;
}

bool sys_bild_schreiben(const char *pfad, int w, int h, int guete, void (*zeile)(int y, uint8_t *rgb, void *daten), void *daten)
{
    static const uint8_t grund[64] = { /* Helligkeit, aus der Norm, Anhang K */
        16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
        18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99,
    };
    static const uint8_t dc_zahl[16] = { 0, 1, 5, 1, 1, 1, 1, 1, 1 }, ac_zahl[16] = { 0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 125 };
    static const uint8_t ac_wert[162] = {
        1, 2, 3, 0, 4, 17, 5, 18, 33, 49, 65, 6, 19, 81, 97, 7, 34, 113, 20, 50, 129, 145, 161, 8, 35, 66, 177, 193, 21, 82, 209, 240, 36, 51, 98,
        114, 130, 9, 10, 22, 23, 24, 25, 26, 37, 38, 39, 40, 41, 42, 52, 53, 54, 55, 56, 57, 58, 67, 68, 69, 70, 71, 72, 73, 74, 83, 84, 85, 86, 87,
        88, 89, 90, 99, 100, 101, 102, 103, 104, 105, 106, 115, 116, 117, 118, 119, 120, 121, 122, 131, 132, 133, 134, 135, 136, 137, 138, 146, 147,
        148, 149, 150, 151, 152, 153, 154, 162, 163, 164, 165, 166, 167, 168, 169, 170, 178, 179, 180, 181, 182, 183, 184, 185, 186, 194, 195, 196,
        197, 198, 199, 200, 201, 202, 210, 211, 212, 213, 214, 215, 216, 217, 218, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 241, 242, 243,
        244, 245, 246, 247, 248, 249, 250,
    };
    static const float aan[8] = { 1, 1.387039845f, 1.306562965f, 1.175875602f, 1, 0.785694958f, 0.541196100f, 0.275899379f };
    struct { uint16_t dc[12], ac[256]; uint8_t dc_n[12], ac_n[256], q[64]; float teiler[64]; } *t = calloc(1, sizeof *t);
    const int breit = (w + 7) & ~7;
    uint8_t *rgb = malloc((size_t)breit * 3 * 8), *puffer = malloc(PUFFER);
    stift_t s = { .f = fopen(pfad, "wb"), .p = puffer, .ok = t && rgb && puffer };
    if (s.f && s.ok) {
        setvbuf(s.f, NULL, _IONBF, 0);
        for (int n = 1, code = 0, k = 0; n <= 16; n++, code <<= 1) for (int i = 0; i < dc_zahl[n - 1]; i++, k++) t->dc[k] = code++, t->dc_n[k] = n;
        for (int n = 1, code = 0, k = 0; n <= 16; n++, code <<= 1) for (int i = 0; i < ac_zahl[n - 1]; i++, k++) t->ac[ac_wert[k]] = code++, t->ac_n[ac_wert[k]] = n;
        const int mass = guete < 50 ? 5000 / GROSS(1, guete) : 200 - 2 * KLEIN(100, guete);
        for (int i = 0; i < 64; i++) {
            t->q[i] = GROSS(1, KLEIN(255, (grund[i] * mass + 50) / 100));
            t->teiler[i] = 1 / (t->q[i] * aan[i >> 3] * aan[i & 7] * 8);
        }
        static const uint8_t a[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0xFF, 0xDB, 0, 67, 0 };
        for (size_t i = 0; i < sizeof a; i++) schreibe(&s, a[i]);
        for (int i = 0; i < 64; i++) schreibe(&s, t->q[ZICKZACK[i]]);
        const uint8_t b[] = { 0xFF, 0xC0, 0, 17, 8, h >> 8, h, w >> 8, w, 3, 1, 0x11, 0, 2, 0x11, 0, 3, 0x11, 0, 0xFF, 0xC4, 0, 31, 0 };
        for (size_t i = 0; i < sizeof b; i++) schreibe(&s, b[i]);
        for (int i = 0; i < 16; i++) schreibe(&s, dc_zahl[i]);
        for (int i = 0; i < 12; i++) schreibe(&s, i);
        static const uint8_t c[] = { 0xFF, 0xC4, 0, 181, 0x10 };
        for (size_t i = 0; i < sizeof c; i++) schreibe(&s, c[i]);
        for (int i = 0; i < 16; i++) schreibe(&s, ac_zahl[i]);
        for (int i = 0; i < 162; i++) schreibe(&s, ac_wert[i]);
        static const uint8_t d[] = { 0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 0, 3, 0, 0, 63, 0 };
        for (size_t i = 0; i < sizeof d; i++) schreibe(&s, d[i]);

        int dc[3] = { 0 };
        for (int y = 0; y < h; y += 8) {
            for (int i = 0; i < 8; i++) {
                uint8_t *z = rgb + (size_t)i * breit * 3;
                if (y + i < h) zeile(y + i, z, daten);
                else memcpy(z, z - breit * 3, breit * 3);
                for (int x = w; x < breit; x++) memcpy(z + x * 3, z + (w - 1) * 3, 3);
            }
            for (int x = 0; x < breit; x += 8) {
                float v[3][64];
                for (int i = 0; i < 64; i++) {
                    const uint8_t *p = rgb + ((size_t)(i >> 3) * breit + x + (i & 7)) * 3;
                    v[0][i] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2] - 128;
                    v[1][i] = -0.168736f * p[0] - 0.331264f * p[1] + 0.5f * p[2];
                    v[2][i] = 0.5f * p[0] - 0.418688f * p[1] - 0.081312f * p[2];
                }
                for (int k = 0; k < 3; k++) {
                    for (int i = 0; i < 8; i++) fdct(v[k] + i * 8, 1);
                    for (int i = 0; i < 8; i++) fdct(v[k] + i, 8);
                    int q[64], null = 0;
                    for (int i = 0; i < 64; i++) q[i] = lroundf(v[k][ZICKZACK[i]] * t->teiler[ZICKZACK[i]]);
                    const int diff = q[0] - dc[k], n = laenge_von(diff);
                    dc[k] = q[0];
                    gib(&s, t->dc[n], t->dc_n[n]);
                    if (n) gib(&s, (diff < 0 ? diff - 1 : diff) & ((1 << n) - 1), n);
                    for (int i = 1; i < 64; i++) {
                        if (!q[i]) {
                            null++;
                            continue;
                        }
                        for (; null > 15; null -= 16) gib(&s, t->ac[0xF0], t->ac_n[0xF0]);
                        const int m = laenge_von(q[i]), rs = null << 4 | m;
                        gib(&s, t->ac[rs], t->ac_n[rs]);
                        gib(&s, (q[i] < 0 ? q[i] - 1 : q[i]) & ((1 << m) - 1), m);
                        null = 0;
                    }
                    if (null) gib(&s, t->ac[0], t->ac_n[0]);
                }
            }
        }
        gib(&s, 127, 7);
        schreibe(&s, 0xFF);
        schreibe(&s, 0xD9);
        spuelen(&s);
    }
    const bool auf = s.f != NULL;
    if (s.f && fclose(s.f)) s.ok = false;
    if (auf && !s.ok) remove(pfad);
    free(t);
    free(rgb);
    free(puffer);
    return auf && s.ok;
}

/* ---- Aufträge aus sys_lader.h ---- */

/* Zeilen für den Hintergrund. Zu kleine Bilder werden weich vergrößert und mittig beschnitten. */
static void hintergrundzeile(int y, uint8_t *z, void *daten)
{
    const sys_bild_t *b = daten;
    const float k = fminf(b->w / 1024.0f, b->h / 600.0f);
    const float qy = fmaxf(0, (y + 0.5f - 300) * k + b->h * 0.5f - 0.5f);
    const int y0 = KLEIN((int)qy, b->h - 1), y1 = KLEIN(y0 + 1, b->h - 1), gy = (qy - y0) * 256;
    const uint8_t *a = (const uint8_t *)b->punkte + (size_t)y0 * b->w * 3, *c = (const uint8_t *)b->punkte + (size_t)y1 * b->w * 3;
    for (int x = 0; x < 1024; x++, z += 3) {
        const float qx = fmaxf(0, (x + 0.5f - 512) * k + b->w * 0.5f - 0.5f);
        const int x0 = KLEIN((int)qx, b->w - 1), x1 = KLEIN(x0 + 1, b->w - 1), gx = (qx - x0) * 256;
        for (int i = 0; i < 3; i++) {
            const int o = a[x0 * 3 + i] * (256 - gx) + a[x1 * 3 + i] * gx, u = c[x0 * 3 + i] * (256 - gx) + c[x1 * 3 + i] * gx;
            z[i] = (o * (256 - gy) + u * gy + 32768) >> 16;
        }
    }
}

static void fotozeile(int y, uint8_t *z, void *daten)
{
    const sys_bild_t *b = daten;
    const uint16_t *p = (const uint16_t *)b->punkte + (size_t)y * b->w;
    for (int x = 0; x < b->w; x++, z += 3) z[0] = (p[x] >> 11) * 255 / 31, z[1] = (p[x] >> 5 & 63) * 255 / 63, z[2] = (p[x] & 31) * 255 / 31;
}

typedef struct { void (*zeile)(int, uint8_t *, void *); sys_bild_t *bild; const sys_bild_wunsch_t *wunsch; } bahn_t;
static void mit_pause(int y, uint8_t *z, void *daten)
{
    const bahn_t *b = daten;
    b->zeile(y, z, b->bild);
    if (!(y & 7) && b->wunsch->weiter) b->wunsch->weiter(b->wunsch->daten);
}

/* ---- Vorrat: Was lange geladen hat, liegt danach klein auf der Karte ----
 *
 * Ein Handyfoto hat 4 MB, das Bild in Displaygröße rund 150 KB. Der Dateiname ist ein Platz aus einer festen Zahl, der
 * Ordner kann also nicht beliebig wachsen. Wozu der Inhalt gehört, steht hinter dem JPEG. Ändert sich das Foto, passt der
 * Schlüssel nicht mehr und der Platz wird neu beschrieben. */

#define VORRAT_PLAETZE 2048
#ifndef VORRAT_AB_MS
#define VORRAT_AB_MS 250
#endif
typedef struct { char marke[4]; int32_t echt_w, echt_h, frei; uint64_t schluessel; } zettel_t;
static char s_wurzel[64];
static sys_bild_t s_rest; /* als RGB888, wartet auf sys_lader_nacharbeit */
static uint64_t s_rest_schluessel;

void sys_lader_vorrat(const char *wurzel) { snprintf(s_wurzel, sizeof s_wurzel, "%s", wurzel ? wurzel : ""); }

static uint64_t schluessel(const sys_auftrag_t *a)
{
    const size_t n = strlen(s_wurzel);
    struct stat s;
    if (!n || a->wunsch.rgb888 || strncmp(a->pfad, s_wurzel, n) || stat(a->pfad, &s)) return 0;
    const int64_t z[] = { s.st_size, s.st_mtime, a->wunsch.w, a->wunsch.h, a->wunsch.fuellen };
    uint64_t h = 14695981039346656037u;
    for (const char *p = a->pfad + n; *p; p++) h = (h ^ (uint8_t)*p) * 1099511628211u;
    for (size_t i = 0; i < sizeof z; i++) h = (h ^ ((const uint8_t *)z)[i]) * 1099511628211u;
    return h ? h : 1;
}

static void vorratsdatei(uint64_t k, char *z, size_t n) { snprintf(z, n, "%s/SatinOS/.vorschau/%03x.jpg", s_wurzel, (unsigned)(k >> 20) % VORRAT_PLAETZE); }

static bool aus_vorrat(uint64_t k, const sys_bild_wunsch_t *u, sys_bild_t *z)
{
    char p[120];
    zettel_t t;
    vorratsdatei(k, p, sizeof p);
    FILE *f = fopen(p, "rb");
    const bool da = f && !fseek(f, -(long)sizeof t, SEEK_END) && fread(&t, sizeof t, 1, f) == 1 && !memcmp(t.marke, "SaV1", 4) && t.schluessel == k;
    if (f) fclose(f);
    if (!da || sys_bild_laden(p, u, z) != SYS_BILD_OK) return false;
    z->echt_w = t.echt_w;
    z->echt_h = t.echt_h;
    return true;
}

static int64_t uhr_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static sys_bild_fehler_t laden(const sys_auftrag_t *a, sys_bild_t *z)
{
    const uint64_t k = schluessel(a);
    if (!k) return sys_bild_laden(a->pfad, &a->wunsch, z);
    if (aus_vorrat(k, &a->wunsch, z)) return SYS_BILD_OK;
    const int64_t los = uhr_ms();
    sys_bild_wunsch_t u = a->wunsch;
    u.rgb888 = true;
    sys_bild_fehler_t f = sys_bild_laden(a->pfad, &u, z);
    uint16_t *aus = f == SYS_BILD_OK ? malloc((size_t)z->w * z->h * 2) : NULL;
    if (f != SYS_BILD_SPEICHER && (f != SYS_BILD_OK || aus)) {
        if (f != SYS_BILD_OK) return f;
        const uint8_t *p = z->punkte;
        for (int y = 0, i = 0; y < z->h; y++) for (int x = 0; x < z->w; x++, i++, p += 3) aus[i] = punkt565(x, y, p);
        if (!z->klein && uhr_ms() - los >= VORRAT_AB_MS) {
            s_rest = *z;
            s_rest_schluessel = k;
        } else {
            free(z->punkte);
        }
        z->punkte = aus;
        return f;
    }
    free(z->punkte); /* für beides reicht der Speicher nicht */
    return sys_bild_laden(a->pfad, &a->wunsch, z);
}

static void restzeile(int y, uint8_t *z, void *daten)
{
    const sys_bild_t *b = daten;
    memcpy(z, (const uint8_t *)b->punkte + (size_t)y * b->w * 3, b->w * 3);
}

void sys_lader_nacharbeit(const sys_auftrag_t *a)
{
    if (!s_rest.punkte) return;
    char p[120];
    bahn_t bahn = { restzeile, &s_rest, &a->wunsch };
    const zettel_t t = { .marke = "SaV1", .echt_w = s_rest.echt_w, .echt_h = s_rest.echt_h, .schluessel = s_rest_schluessel };
    if (s_wurzel[0]) {
        snprintf(p, sizeof p, "%s/SatinOS", s_wurzel);
        mkdir(p, 0775);
        snprintf(p, sizeof p, "%s/SatinOS/.vorschau", s_wurzel);
        mkdir(p, 0775);
        vorratsdatei(s_rest_schluessel, p, sizeof p);
        /* Der Zettel kommt zuletzt: Bricht das Schreiben ab, gilt die Datei nicht */
        FILE *f = sys_bild_schreiben(p, s_rest.w, s_rest.h, 88, mit_pause, &bahn) ? fopen(p, "ab") : NULL;
        if (f) {
            fwrite(&t, sizeof t, 1, f);
            fclose(f);
        }
    }
    free(s_rest.punkte);
    s_rest.punkte = NULL;
}

sys_bild_fehler_t sys_lader_arbeit(sys_auftrag_t *a, sys_bild_t *z)
{
    if (a->art == SYS_BILD_LADEN) return laden(a, z);
    sys_bild_fehler_t f = SYS_BILD_OK;
    sys_bild_t b = { .w = a->wunsch.w, .h = a->wunsch.h, .punkte = a->punkte };
    bahn_t bahn = { fotozeile, &b, &a->wunsch };
    if (a->art == SYS_BILD_HINTERGRUND) {
        a->wunsch.w = 1024;
        a->wunsch.h = 600;
        a->wunsch.fuellen = a->wunsch.rgb888 = true;
        f = sys_bild_laden(a->pfad, &a->wunsch, &b);
        bahn.zeile = hintergrundzeile;
    }
    if (f == SYS_BILD_OK && !sys_bild_schreiben(a->ziel, a->art == SYS_BILD_HINTERGRUND ? 1024 : b.w, a->art == SYS_BILD_HINTERGRUND ? 600 : b.h, 92, mit_pause, &bahn)) f = SYS_BILD_NICHT_GESCHRIEBEN;
    free(b.punkte);
    *z = (sys_bild_t){ 0 };
    return f;
}
