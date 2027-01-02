/* Dateihilfen ohne ESP-Abhängigkeit, laufen auch am PC */
#include "sys_speicher.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PFAD SYS_PFAD

char *sys_datei_lesen(const char *pfad, size_t hoechstens, size_t *laenge)
{
    struct stat st;
    FILE *f = stat(pfad, &st) ? NULL : fopen(pfad, "rb");
    if (!f) return NULL;
    const size_t n = (size_t)st.st_size < hoechstens ? (size_t)st.st_size : hoechstens;
    char *t = malloc(n + 1);
    const size_t da = t ? fread(t, 1, n, f) : 0;
    fclose(f);
    if (t) t[da] = 0;
    if (laenge) *laenge = da;
    return t;
}

bool sys_datei_schreiben(const char *pfad, const char *text, size_t laenge)
{
    char neu[PFAD];
    snprintf(neu, sizeof neu, "%s~", pfad);
    FILE *f = fopen(neu, "wb");
    if (!f) return false;
    bool ok = fwrite(text, 1, laenge, f) == laenge;
    ok = !fclose(f) && ok;
    /* FAT überschreibt beim Umbenennen nicht, LittleFS schon */
    if (ok && rename(neu, pfad)) ok = !unlink(pfad) && !rename(neu, pfad);
    if (!ok) unlink(neu);
    return ok;
}

static bool kopieren(const char *von, const char *nach, sys_arbeit_stand_t *stand)
{
    FILE *a = fopen(von, "rb"), *b = a ? fopen(nach, "wb") : NULL;
    const size_t platz = 32 * 1024;
    char *p = b ? malloc(platz) : NULL;
    bool ok = p != NULL;
    for (size_t n; ok && (n = fread(p, 1, platz, a)) > 0;) {
        ok = fwrite(p, 1, n, b) == n;
        if (stand) stand->fertig += n;
        if (stand && stand->halt) ok = false;
    }
    if (ok && ferror(a)) ok = false;
    free(p);
    if (a) fclose(a);
    if (b && fclose(b)) ok = false;
    if (b && !ok) unlink(nach);
    return ok;
}
bool sys_datei_kopieren(const char *von, const char *nach) { return kopieren(von, nach, NULL); }

/* ---- Ganze Ordner. Zwei lange Pfade wachsen und schrumpfen mit der Tiefe, so bleibt der Stack klein. ---- */

typedef struct { char von[SYS_PFAD], nach[SYS_PFAD]; sys_arbeit_stand_t *stand; } weg_t;

static bool anhaengen(char *pfad, const char *name)
{
    const size_t n = strlen(pfad);
    return snprintf(pfad + n, SYS_PFAD - n, "/%s", name) < (int)(SYS_PFAD - n);
}

/* Ruft je Eintrag in w->von tu auf. w->von und w->nach zeigen dabei auf ihn. */
static bool alle(weg_t *w, bool (*tu)(weg_t *))
{
    const size_t a = strlen(w->von), b = strlen(w->nach);
    DIR *d = opendir(w->von);
    if (!d) return false;
    bool ok = true;
    for (struct dirent *e; ok && (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        ok = anhaengen(w->von, e->d_name) && anhaengen(w->nach, e->d_name) && tu(w);
        w->von[a] = w->nach[b] = 0;
    }
    closedir(d);
    return ok;
}

static bool zaehlen(weg_t *w)
{
    struct stat st;
    if (stat(w->von, &st)) return false;
    if (S_ISDIR(st.st_mode)) return alle(w, zaehlen);
    w->stand->alle += st.st_size;
    return !w->stand->halt;
}

static bool baum_kopieren(weg_t *w)
{
    struct stat st;
    if (w->stand->halt || stat(w->von, &st)) return false;
    if (!S_ISDIR(st.st_mode)) return kopieren(w->von, w->nach, w->stand);
    return !mkdir(w->nach, 0775) && alle(w, baum_kopieren);
}

/* Freier Name am Ziel: aus Bild.jpg wird Bild (2).jpg */
static bool freier_name(char *pfad)
{
    struct stat st;
    if (stat(pfad, &st)) return true;
    char name[SYS_PFAD];
    strcpy(name, pfad);
    char *punkt = strrchr(name, '.'), *strich = strrchr(name, '/'), endung[16] = "";
    if (punkt && punkt > strich + 1 && strlen(punkt) < sizeof endung) {
        strcpy(endung, punkt);
        *punkt = 0;
    }
    for (int i = 2; i < 100; i++) {
        if (snprintf(pfad, SYS_PFAD, "%s (%d)%s", name, i, endung) >= SYS_PFAD) return false;
        if (stat(pfad, &st)) return true;
    }
    return false;
}

static const char *bearbeiten(sys_arbeit_t was, const char *liste, const char *ziel, uint64_t platz, sys_arbeit_stand_t *stand, weg_t *w)
{
    const size_t zl = ziel ? strlen(ziel) : 0;
    w->stand = stand;
    w->nach[0] = 0;
    for (const char *p = liste; *p; p += strlen(p) + 1) {
        stand->stueck++;
        if (was == SYS_LOESCHEN) continue;
        const size_t n = strlen(p);
        if (!strncmp(ziel, p, n) && (ziel[n] == '/' || !ziel[n])) return "Ein Ordner passt nicht in sich selbst";
        if (n >= SYS_PFAD) return "Der Pfad wird zu lang";
        strcpy(w->von, p);
        if (platz != UINT64_MAX && !zaehlen(w)) return stand->halt ? "Abgebrochen" : "Lässt sich nicht lesen";
    }
    if (was != SYS_LOESCHEN && platz != UINT64_MAX && stand->alle + 65536 > platz) return "Am Ziel ist nicht genug Platz";
    for (const char *p = liste; *p; p += strlen(p) + 1) {
        const char *name = strrchr(p, '/') + 1;
        snprintf(stand->name, sizeof stand->name, "%s", name);
        stand->nr++;
        if (stand->halt) return "Abgebrochen";
        if (was == SYS_LOESCHEN) {
            if (!sys_datei_loeschen(p)) return "Löschen hat nicht geklappt";
            continue;
        }
        strcpy(w->von, p);
        strcpy(w->nach, ziel);
        if (was == SYS_VERSCHIEBEN && (size_t)(name - 1 - p) == zl && !strncmp(p, ziel, zl)) continue; /* liegt schon dort */
        if (!anhaengen(w->nach, name) || !freier_name(w->nach)) return "Der Pfad wird zu lang";
        if (was == SYS_VERSCHIEBEN) {
            if (!rename(w->von, w->nach)) continue;
            if (errno != EXDEV) return "Verschieben hat nicht geklappt";
        }
        if (!baum_kopieren(w)) {
            sys_datei_loeschen(w->nach); /* halbe Ordner nicht stehen lassen */
            return stand->halt ? "Abgebrochen" : "Kopieren hat nicht geklappt";
        }
        if (was == SYS_VERSCHIEBEN && !sys_datei_loeschen(p)) return "Kopiert, aber das Original ließ sich nicht löschen";
    }
    return NULL;
}

const char *sys_dateien_arbeit(sys_arbeit_t was, const char *liste, const char *ziel, uint64_t platz, sys_arbeit_stand_t *stand)
{
    weg_t *w = malloc(sizeof *w);
    const char *fehler = w ? bearbeiten(was, liste, ziel, platz, stand, w) : "Zu wenig Speicher";
    free(w);
    return fehler;
}

bool sys_datei_loeschen(const char *pfad)
{
    struct stat st;
    if (stat(pfad, &st)) return false;
    if (!S_ISDIR(st.st_mode)) return !unlink(pfad);
    char *kind = malloc(SYS_PFAD);
    if (!kind) return false;
    /* Nach jedem Löschen von vorn lesen, sonst überspringt FAT Einträge */
    for (bool weiter = true; weiter;) {
        weiter = false;
        DIR *d = opendir(pfad);
        if (!d) break;
        struct dirent *e;
        bool passt = false;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            passt = snprintf(kind, SYS_PFAD, "%s/%s", pfad, e->d_name) < SYS_PFAD;
            break;
        }
        closedir(d);
        if (e) weiter = passt && sys_datei_loeschen(kind);
    }
    free(kind);
    return !rmdir(pfad);
}

/* Kopiert einen Ordner mit einer Ebene Unterordnern, mehr legt SatinOS intern nicht an */
static bool ordner_kopieren(const char *von, const char *nach, int tiefe)
{
    mkdir(nach, 0775);
    DIR *d = opendir(von);
    if (!d) return false;
    char *a = malloc(PFAD), *b = malloc(PFAD);
    bool ok = a && b;
    for (struct dirent *e; ok && (e = readdir(d));) {
        if (e->d_name[0] == '.' || e->d_name[strlen(e->d_name) - 1] == '~') continue;
        snprintf(a, PFAD, "%s/%s", von, e->d_name);
        snprintf(b, PFAD, "%s/%s", nach, e->d_name);
        struct stat st;
        if (stat(a, &st)) continue;
        if (!S_ISDIR(st.st_mode)) ok = sys_datei_kopieren(a, b);
        else if (tiefe) ok = ordner_kopieren(a, b, tiefe - 1);
    }
    free(a);
    free(b);
    closedir(d);
    return ok;
}

static void sicherungsordner(char *z, size_t n) { snprintf(z, n, "%s/SatinOS/Sicherung", sys_pfad_sd()); }

bool sys_sichern(void)
{
    if (!sys_sd_da() || !sys_daten_da()) return false;
    char z[64];
    snprintf(z, sizeof z, "%s/SatinOS", sys_pfad_sd());
    mkdir(z, 0775);
    sicherungsordner(z, sizeof z);
    return ordner_kopieren(sys_pfad_daten(), z, 1);
}

bool sys_sicherung_da(void)
{
    char z[64];
    struct stat st;
    sicherungsordner(z, sizeof z);
    return sys_sd_da() && !stat(z, &st);
}

bool sys_wiederherstellen(void)
{
    char z[64];
    sicherungsordner(z, sizeof z);
    return sys_sicherung_da() && sys_daten_da() && ordner_kopieren(z, sys_pfad_daten(), 1);
}
