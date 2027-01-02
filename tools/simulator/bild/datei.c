/* Kopieren und Verschieben ganzer Ordner aus sys_datei.c. Jeder Lauf legt sich frische Ordner auf zwei Dateisystemen an. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "sys_speicher.h"

const char *sys_pfad_daten(void) { return "/gibtsnicht"; }
const char *sys_pfad_sd(void) { return "/gibtsnicht"; }
bool sys_daten_da(void) { return false; }
bool sys_sd_da(void) { return false; }

static int s_fehler;
static char A[200] = "bau/datei.XXXXXX", B[200] = "/dev/shm/satinos.XXXXXX";
static void pruefe(const char *was, bool ok) { printf("%s %s\n", ok ? "ok     " : "FEHLER ", was); s_fehler += !ok; }
static bool gleich(const char *a, const char *b) { return a == b || (a && b && !strcmp(a, b)); }
static const char *tu(sys_arbeit_t was, const char *ziel, uint64_t platz, sys_arbeit_stand_t *s, int n, ...)
{
    char l[2000] = { 0 }, *p = l;
    va_list v;
    va_start(v, n);
    while (n--) p += sprintf(p, "%s/%s", A, va_arg(v, char *)) + 1;
    va_end(v);
    *p = 0;
    *s = (sys_arbeit_stand_t){ .halt = s->halt };
    return sys_dateien_arbeit(was, l, ziel, platz, s);
}
static bool da(const char *w, const char *n) { char p[600]; struct stat s; snprintf(p, sizeof p, "%s/%s", w, n); return !stat(p, &s); }
static void leg(const char *n, int k) { char p[600]; snprintf(p, sizeof p, "%s/%s", A, n); char *t = malloc(k); memset(t, 'x', k); sys_datei_schreiben(p, t, k); free(t); }
static void ordner(const char *n) { char p[600]; snprintf(p, sizeof p, "%s/%s", A, n); mkdir(p, 0775); }

int main(void)
{
    sys_arbeit_stand_t s = { 0 };
    if (!mkdtemp(A) || !mkdtemp(B)) return 2;
    ordner("bilder"), ordner("bilder/tief"), ordner("bilder/tief/er"), leg("bilder/eins.jpg", 9000), leg("bilder/tief/er/zwei.jpg", 70), leg("liste.txt", 50), leg(".punkt", 5);
    pruefe("Ordner und Datei kopiert", !tu(SYS_KOPIEREN, B, 1 << 30, &s, 2, "bilder", "liste.txt") && da(B, "bilder/tief/er/zwei.jpg") && da(B, "liste.txt") && da(A, "liste.txt"));
    pruefe("Fortschritt stimmt", s.fertig == s.alle && s.alle == 9120 && s.nr == 2 && s.stueck == 2);
    pruefe("vorhandene Namen bekommen eine Nummer", !tu(SYS_KOPIEREN, B, 1 << 30, &s, 2, "bilder", "liste.txt") && da(B, "bilder (2)/eins.jpg") && da(B, "liste (2).txt"));
    pruefe("Datei ohne Endung", !tu(SYS_KOPIEREN, A, 1 << 30, &s, 1, ".punkt") && da(A, ".punkt (2)"));
    pruefe("zu wenig Platz", gleich(tu(SYS_KOPIEREN, B, 1000, &s, 1, "bilder"), "Am Ziel ist nicht genug Platz"));
    char in[600];
    snprintf(in, sizeof in, "%s/bilder/tief", A);
    pruefe("nicht in sich selbst", tu(SYS_KOPIEREN, in, 1 << 30, &s, 1, "bilder") && tu(SYS_VERSCHIEBEN, in, UINT64_MAX, &s, 1, "bilder") && da(A, "bilder/eins.jpg"));
    s.halt = true;
    pruefe("abgebrochen, nichts bleibt liegen", gleich(tu(SYS_KOPIEREN, B, 1 << 30, &s, 1, "bilder"), "Abgebrochen") && !da(B, "bilder (3)"));
    s.halt = false;
    pruefe("im selben Speicher verschoben", !tu(SYS_VERSCHIEBEN, in, UINT64_MAX, &s, 1, "liste.txt") && !da(A, "liste.txt") && da(A, "bilder/tief/liste.txt"));
    pruefe("liegt schon dort", !tu(SYS_VERSCHIEBEN, A, UINT64_MAX, &s, 1, "bilder") && da(A, "bilder") && !da(A, "bilder (2)"));
    pruefe("auf anderen Speicher verschoben", !tu(SYS_VERSCHIEBEN, B, 1 << 30, &s, 1, "bilder") && !da(A, "bilder") && da(B, "bilder (3)/tief/liste.txt"));
    pruefe("fehlende Datei", tu(SYS_KOPIEREN, B, 1 << 30, &s, 1, "weg.txt") != NULL);
    return s_fehler > 0;
}
