/* Dateihilfen ohne ESP-Abhängigkeit, laufen auch am PC */
#include "sys_speicher.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PFAD 320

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

bool sys_datei_kopieren(const char *von, const char *nach)
{
    FILE *a = fopen(von, "rb"), *b = a ? fopen(nach, "wb") : NULL;
    const size_t platz = 32 * 1024;
    char *p = b ? malloc(platz) : NULL;
    bool ok = p != NULL;
    for (size_t n; ok && (n = fread(p, 1, platz, a)) > 0;) ok = fwrite(p, 1, n, b) == n;
    if (ok && ferror(a)) ok = false;
    free(p);
    if (a) fclose(a);
    if (b && fclose(b)) ok = false;
    if (b && !ok) unlink(nach);
    return ok;
}

bool sys_datei_loeschen(const char *pfad)
{
    struct stat st;
    if (stat(pfad, &st)) return false;
    if (!S_ISDIR(st.st_mode)) return !unlink(pfad);
    char *kind = malloc(PFAD);
    if (!kind) return false;
    /* Nach jedem Löschen von vorn lesen, sonst überspringt FAT Einträge */
    for (bool weiter = true; weiter;) {
        weiter = false;
        DIR *d = opendir(pfad);
        if (!d) break;
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            snprintf(kind, PFAD, "%s/%s", pfad, e->d_name);
            break;
        }
        closedir(d);
        if (e) weiter = sys_datei_loeschen(kind);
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
