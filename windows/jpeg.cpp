#include "jpeg.h"

#include <cstring>
#include <emmintrin.h>

static const uint8_t ZICKZACK[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};
// Übliche Tabellen aus dem Anhang der JPEG-Norm
static const uint8_t GRUND[2][64] = {
    { 16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
      18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99 },
    { 17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
      99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99 },
};
static const uint8_t DC_ZAHL[2][16] = { { 0, 1, 5, 1, 1, 1, 1, 1, 1 }, { 0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1 } };
static const uint8_t AC_ZAHL[2][16] = { { 0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d }, { 0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77 } };
static const uint8_t AC_WERT[2][162] = {
    { 0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08,
      0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28,
      0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
      0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
      0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6,
      0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
      0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa },
    { 0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91,
      0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26,
      0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
      0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
      0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4,
      0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
      0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa },
};

struct Codes { uint32_t dc[2][16], ac[2][256]; }; // unten die Länge in 5 Bit, darüber der Code
static Codes codes_bauen()
{
    Codes c = {};
    for (int t = 0; t < 2; t++) {
        uint32_t code = 0;
        for (int n = 1, k = 0; n <= 16; n++, code <<= 1) for (int i = 0; i < DC_ZAHL[t][n - 1]; i++) c.dc[t][k++] = code++ << 5 | n;
        code = 0;
        for (int n = 1, k = 0; n <= 16; n++, code <<= 1) for (int i = 0; i < AC_ZAHL[t][n - 1]; i++) c.ac[t][AC_WERT[t][k++]] = code++ << 5 | n;
    }
    return c;
}
static const Codes CODES = codes_bauen();

struct Stift {
    uint8_t *p;
    uint64_t bits = 0;
    int anzahl = 0;
    void gib(uint32_t v, int n)
    {
        bits = bits << n | v;
        anzahl += n;
        while (anzahl >= 8) {
            const uint8_t b = uint8_t(bits >> (anzahl -= 8));
            *p++ = b;
            if (b == 255) *p++ = 0;
        }
    }
};

// Acht Zeilen zu vier Spalten auf einmal, Verfahren nach Arai, Agui und Nakajima
static inline void dct(__m128 *d)
{
    const __m128 k7 = _mm_set1_ps(0.707106781f), k3 = _mm_set1_ps(0.382683433f), k5 = _mm_set1_ps(0.541196100f), k13 = _mm_set1_ps(1.306562965f);
#define P _mm_add_ps
#define M _mm_sub_ps
#define X _mm_mul_ps
    const __m128 t0 = P(d[0], d[7]), t7 = M(d[0], d[7]), t1 = P(d[1], d[6]), t6 = M(d[1], d[6]), t2 = P(d[2], d[5]), t5 = M(d[2], d[5]), t3 = P(d[3], d[4]), t4 = M(d[3], d[4]);
    const __m128 g0 = P(t0, t3), g3 = M(t0, t3), g1 = P(t1, t2), g2 = M(t1, t2), z1 = X(P(g2, g3), k7);
    d[0] = P(g0, g1), d[4] = M(g0, g1), d[2] = P(g3, z1), d[6] = M(g3, z1);
    const __m128 u0 = P(t4, t5), u1 = P(t5, t6), u2 = P(t6, t7), z5 = X(M(u0, u2), k3);
    const __m128 z2 = P(X(u0, k5), z5), z4 = P(X(u2, k13), z5), z3 = X(u1, k7), z11 = P(t7, z3), z13 = M(t7, z3);
    d[5] = P(z13, z2), d[3] = M(z13, z2), d[1] = P(z11, z4), d[7] = M(z11, z4);
#undef P
#undef M
#undef X
}

// b: acht Zeilen zu zwei Hälften. Danach stehen die Werte gespiegelt (Zeilen und Spalten vertauscht), die Tabellen berücksichtigen das.
static void block(Stift &s, __m128 b[2][8], const float *teiler, int t, int &dc)
{
    __m128 v[2][8];
    dct(b[0]);
    dct(b[1]);
    for (int h = 0; h < 2; h++) for (int k = 0; k < 2; k++) {
        __m128 *q = &b[h][k * 4];
        _MM_TRANSPOSE4_PS(q[0], q[1], q[2], q[3]);
        for (int i = 0; i < 4; i++) v[k][h * 4 + i] = q[i];
    }
    dct(v[0]);
    dct(v[1]);
    alignas(16) int16_t w[64];
    uint64_t belegt = 0;
    for (int z = 0; z < 8; z++) {
        const __m128i l = _mm_cvtps_epi32(_mm_mul_ps(v[0][z], _mm_load_ps(teiler + z * 8))), r = _mm_cvtps_epi32(_mm_mul_ps(v[1][z], _mm_load_ps(teiler + z * 8 + 4)));
        const __m128i a = _mm_packs_epi32(l, r);
        _mm_store_si128(reinterpret_cast<__m128i *>(w + z * 8), a);
        const __m128i null = _mm_cmpeq_epi16(a, _mm_setzero_si128());
        belegt |= uint64_t(uint8_t(~_mm_movemask_epi8(_mm_packs_epi16(null, null)))) << z * 8;
    }
    auto laenge = [](int x) { return x ? 32 - __builtin_clz(x < 0 ? -x : x) : 0; };
    auto rest = [](int x, int n) { return uint32_t(x < 0 ? x - 1 : x) & ((1u << n) - 1); };
    const int d = w[0] - dc, n = laenge(d);
    dc = w[0];
    const uint32_t c = CODES.dc[t][n];
    s.gib(c >> 5 << n | rest(d, n), (c & 31) + n);
    int null = 0;
    if (belegt & ~uint64_t(1)) {
        for (int i = 1; i < 64; i++) {
            const int stelle = (ZICKZACK[i] & 7) << 3 | ZICKZACK[i] >> 3, x = w[stelle];
            if (!x) {
                null++;
                continue;
            }
            for (; null > 15; null -= 16) s.gib(CODES.ac[t][0xF0] >> 5, CODES.ac[t][0xF0] & 31);
            const int m = laenge(x);
            const uint32_t a = CODES.ac[t][null << 4 | m];
            s.gib(a >> 5 << m | rest(x, m), (a & 31) + m);
            null = 0;
            if (!(belegt &= ~(uint64_t(1) << stelle)) || belegt == 1) { // danach kommt nichts mehr
                null = i < 63;
                break;
            }
        }
    } else {
        null = 1;
    }
    if (null) s.gib(CODES.ac[t][0] >> 5, CODES.ac[t][0] & 31);
}

// Vier Punkte nach Helligkeit und zwei Farbwerten, jeweils um 0
static inline void farbe(const uint8_t *p, __m128 &y, __m128 &cb, __m128 &cr)
{
    const __m128i q = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p)), acht = _mm_set1_epi32(255);
    const __m128 b = _mm_cvtepi32_ps(_mm_and_si128(q, acht)), g = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(q, 8), acht)), r = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(q, 16), acht));
    constexpr float H = 219 / 255.0f, C = 224 / 255.0f;
#define S(a, x, c, d) _mm_add_ps(_mm_add_ps(_mm_mul_ps(r, _mm_set1_ps(a)), _mm_mul_ps(g, _mm_set1_ps(x))), _mm_add_ps(_mm_mul_ps(b, _mm_set1_ps(c)), _mm_set1_ps(d)))
    y = S(0.299f * H, 0.587f * H, 0.114f * H, 16 - 128.0f);
    cb = S(-0.168736f * C, -0.331264f * C, 0.5f * C, 0);
    cr = S(0.5f * C, -0.418688f * C, -0.081312f * C, 0);
#undef S
}

void jpeg_schreiben(const uint8_t *bild, int breit, int hoch, int zeile, int guete, bool volle_farbe, std::vector<uint8_t> &ziel)
{
    const int seite = volle_farbe ? 8 : 16, bw = (breit + seite - 1) / seite * seite, bh = (hoch + seite - 1) / seite * seite;
    guete = guete < 1 ? 1 : guete > 100 ? 100 : guete;
    const int mass = guete < 50 ? 5000 / guete : 200 - 2 * guete;
    uint8_t q[2][64];
    alignas(16) float teiler[2][64];
    static const float AAN[8] = { 1, 1.387039845f, 1.306562965f, 1.175875602f, 1, 0.785694958f, 0.541196100f, 0.275899379f };
    for (int t = 0; t < 2; t++) for (int i = 0; i < 64; i++) {
        const int w = (GRUND[t][i] * mass + 50) / 100;
        q[t][i] = uint8_t(w < 1 ? 1 : w > 255 ? 255 : w);
        teiler[t][(i & 7) << 3 | i >> 3] = 1 / (q[t][i] * AAN[i >> 3] * AAN[i & 7] * 8);
    }
    // Schlimmster Fall je Block: 64 Werte zu 26 Bit, und jedes Byte könnte FF sein. In der Praxis ein Zwanzigstel davon.
    ziel.resize(1024 + size_t(bw) * bh / 64 * (volle_farbe ? 3 : 2) * 420);
    uint8_t *p = ziel.data();
    auto b1 = [&](int v) { *p++ = uint8_t(v); };
    auto b2 = [&](int v) { b1(v >> 8), b1(v); };
    b2(0xFFD8);
    for (int t = 0; t < 2; t++) {
        b2(0xFFDB), b2(67), b1(t);
        for (int i = 0; i < 64; i++) b1(q[t][ZICKZACK[i]]);
    }
    b2(0xFFC0), b2(17), b1(8), b2(hoch), b2(breit), b1(3);
    b1(1), b1(volle_farbe ? 0x11 : 0x22), b1(0), b1(2), b1(0x11), b1(1), b1(3), b1(0x11), b1(1);
    for (int t = 0; t < 2; t++) {
        b2(0xFFC4), b2(31), b1(t);
        for (int i = 0; i < 16; i++) b1(DC_ZAHL[t][i]);
        for (int i = 0; i < 12; i++) b1(i);
        b2(0xFFC4), b2(181), b1(0x10 | t);
        for (int i = 0; i < 16; i++) b1(AC_ZAHL[t][i]);
        for (int i = 0; i < 162; i++) b1(AC_WERT[t][i]);
    }
    b2(0xFFDA), b2(12), b1(3), b1(1), b1(0), b1(2), b1(0x11), b1(3), b1(0x11), b1(0), b1(63), b1(0);

    Stift s;
    s.p = p;
    int dc[3] = { 0, 0, 0 };
    std::vector<uint8_t> rand(size_t(seite) * bw * 4); // letzte Reihe und Spalte, wenn sie nicht voll sind
    for (int y = 0; y < bh; y += seite) {
        const uint8_t *q0 = bild + size_t(y) * zeile;
        int schritt = zeile;
        if (y + seite > hoch || bw != breit) {
            for (int i = 0; i < seite; i++) {
                uint8_t *z = &rand[size_t(i) * bw * 4];
                memcpy(z, bild + size_t(y + i < hoch ? y + i : hoch - 1) * zeile, size_t(breit) * 4);
                for (int x = breit; x < bw; x++) memcpy(z + x * 4, z + (breit - 1) * 4, 4);
            }
            q0 = rand.data();
            schritt = bw * 4;
        }
        for (int x = 0; x < bw; x += seite) {
            __m128 h[2][8], cb[2][8], cr[2][8];
            const uint8_t *e = q0 + x * 4;
            if (volle_farbe) {
                for (int i = 0; i < 8; i++) for (int k = 0; k < 2; k++) farbe(e + i * schritt + k * 16, h[k][i], cb[k][i], cr[k][i]);
                block(s, h, teiler[0], 0, dc[0]);
            } else {
                __m128 b_[4], r_[4];
                const __m128 viertel = _mm_set1_ps(0.25f);
                for (int i = 0; i < 16; i += 8) for (int j = 0; j < 2; j++) {
                    for (int z = 0; z < 8; z++) {
                        for (int k = 0; k < 2; k++) farbe(e + (i + z) * schritt + j * 32 + k * 16, h[k][z], b_[(z & 1) * 2 + k], r_[(z & 1) * 2 + k]);
                        if (!(z & 1)) continue;
                        auto mitteln = [&](const __m128 *c) {
                            const __m128 l = _mm_add_ps(c[0], c[2]), r = _mm_add_ps(c[1], c[3]);
                            return _mm_mul_ps(_mm_add_ps(_mm_shuffle_ps(l, r, _MM_SHUFFLE(2, 0, 2, 0)), _mm_shuffle_ps(l, r, _MM_SHUFFLE(3, 1, 3, 1))), viertel);
                        };
                        cb[j][(i + z) / 2] = mitteln(b_);
                        cr[j][(i + z) / 2] = mitteln(r_);
                    }
                    block(s, h, teiler[0], 0, dc[0]);
                }
            }
            block(s, cb, teiler[1], 1, dc[1]);
            block(s, cr, teiler[1], 1, dc[2]);
        }
    }
    s.gib(127, 7);
    *s.p++ = 0xFF;
    *s.p++ = 0xD9;
    ziel.resize(size_t(s.p - ziel.data()));
}
