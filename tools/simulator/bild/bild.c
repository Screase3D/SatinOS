/* Prüft components/system/sys_bild.c am PC: bild vorrat WURZEL FOTO ZIEL | bild laden DATEI W H FUELLEN RGB888 VORSCHAU ZIEL | bild schreiben ROH W H GUETE ZIEL | bild kaputt DATEIEN */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sys_lader.h"

static uint8_t *s_roh;
static int s_w;
static void zeile(int y, uint8_t *z, void *d) { memcpy(z, s_roh + (size_t)y * s_w * 3, s_w * 3); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static char *lesen(const char *p, long *n) { FILE *f = fopen(p, "rb"); fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); char *b = malloc(*n); if (fread(b, 1, *n, f) != (size_t)*n) exit(2); fclose(f); return b; }
static int s_bis;
static bool weiter(void *d) { return s_bis-- > 0; }

int main(int n, char **a)
{
    if (!strcmp(a[1], "laden")) { /* viele auf einmal, je Zeile von der Eingabe eines */
        char pfad[300], ziel[300]; int w, h, f, r, v;
        while (scanf("%299s %d %d %d %d %d %299s", pfad, &w, &h, &f, &r, &v, ziel) == 7) {
            sys_bild_t b; const double t = ms();
            const sys_bild_fehler_t e = sys_bild_laden(pfad, &(sys_bild_wunsch_t){ .w = w, .h = h, .fuellen = f, .rgb888 = r, .vorschau = v }, &b);
            printf("%d %d %d %d %d %.1f\n", e, b.w, b.h, b.echt_w, b.echt_h, ms() - t);
            if (!e) { FILE *o = fopen(ziel, "wb"); fwrite(b.punkte, r ? 3 : 2, b.w * b.h, o); fclose(o); free(b.punkte); }
        }
    } else if (!strcmp(a[1], "schreiben")) {
        long g; s_roh = (uint8_t *)lesen(a[2], &g); s_w = atoi(a[3]);
        return !sys_bild_schreiben(a[6], s_w, atoi(a[4]), atoi(a[5]), zeile, NULL);
    } else if (!strcmp(a[1], "vorrat")) { /* zweimal laden, das zweite Mal ohne das Foto zu lesen. Danach ein geändertes und ein abgebrochenes. */
        sys_auftrag_t t = { .art = SYS_BILD_LADEN, .wunsch = { .w = 1024, .h = 600 } };
        sys_bild_t b[4];
        double ms_[4];
        char z[400], befehl[900];
        snprintf(t.pfad, sizeof t.pfad, "%s", a[3]);
        sys_lader_vorrat(a[2]);
        for (int i = 0; i < 4; i++) {
            if (i == 2) { snprintf(befehl, sizeof befehl, "for f in '%s'/SatinOS/.vorschau/*; do head -c -30 $f > $f~ && mv $f~ $f; done", a[2]); if (system(befehl)) return 3; }
            if (i == 3) { snprintf(befehl, sizeof befehl, "touch -d '2020-01-01' '%s'", a[3]); if (system(befehl)) return 3; }
            const double v = ms();
            if (sys_lader_arbeit(&t, &b[i])) return 4;
            ms_[i] = ms() - v;
            sys_lader_nacharbeit(&t);
            snprintf(z, sizeof z, "%s%d", a[4], i); FILE *o = fopen(z, "wb"); fwrite(b[i].punkte, 2, b[i].w * b[i].h, o); fclose(o); free(b[i].punkte);
            printf("%d %d %d %d %.1f\n", b[i].w, b[i].h, b[i].echt_w, b[i].echt_h, ms_[i]);
        }
    } else { /* beschädigte und abgebrochene Dateien dürfen nur einen Fehler geben */
        srand(1); int gut = 0, alle = 0;
        for (int i = 2; i < n; i++) {
            long g; char *d = lesen(a[i], &g);
            for (int k = 0; k < 120; k++) {
                char *e = malloc(g); memcpy(e, d, g); long l = g;
                if (k % 3 == 0) l = rand() % g; else for (int m = 0; m < 1 + k % 9; m++) e[k % 3 == 1 ? rand() % (g < 700 ? g : 700) : rand() % g] = rand();
                FILE *o = fopen("../bau/kaputt.bin", "wb"); fwrite(e, 1, l, o); fclose(o); free(e);
                sys_bild_t b; s_bis = k % 10 == 9 ? 3 : 1 << 30;
                const sys_bild_fehler_t r = sys_bild_laden("../bau/kaputt.bin", &(sys_bild_wunsch_t){ .w = 200, .h = 120, .fuellen = k & 1, .rgb888 = k & 2, .vorschau = k & 4, .weiter = weiter }, &b);
                alle++; gut += !r; if (!r) free(b.punkte); else if (b.punkte) return 1;
            }
            free(d);
        }
        printf("%d beschädigte Dateien, %d davon noch zeigbar, kein Absturz\n", alle, gut);
    }
    free(s_roh);
    return 0;
}
