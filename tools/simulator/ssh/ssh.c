/* Terminal gegen einen echten SSH-Server prüfen. Aufruf über test.sh, das einen sshd nur für den Test startet. */
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "board.h"
#include "nvs.h"
#include "sys_meldung.h"
#include "sys_terminal.h"

int64_t esp_timer_get_time(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
size_t strlcpy(char *d, const char *s, size_t n) { return snprintf(d, n, "%s", s); }
void sys_melden(sys_meldung_art_t a, const char *t, const char *x) { printf("        Mitteilung: %s\n", t); }

static struct { char k[16]; char d[4096]; size_t n; } s_nvs[4];
static int nvs_platz(const char *k) { int i = 0; while (i < 3 && s_nvs[i].k[0] && strcmp(s_nvs[i].k, k)) i++; strcpy(s_nvs[i].k, k); return i; }
esp_err_t nvs_open(const char *b, int art, nvs_handle_t *h) { *h = 0; return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *z, size_t *n) { const int i = nvs_platz(k); if (!s_nvs[i].n || *n < s_nvs[i].n) return ESP_FAIL; memcpy(z, s_nvs[i].d, *n = s_nvs[i].n); return ESP_OK; }
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *d, size_t n) { const int i = nvs_platz(k); memcpy(s_nvs[i].d, d, s_nvs[i].n = n); return ESP_OK; }
esp_err_t nvs_get_str(nvs_handle_t h, const char *k, char *z, size_t *n) { return nvs_get_blob(h, k, z, n); }
esp_err_t nvs_set_str(nvs_handle_t h, const char *k, const char *t) { return nvs_set_blob(h, k, t, strlen(t) + 1); }
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k) { s_nvs[nvs_platz(k)].n = 0; return ESP_OK; }

/* Die Buchse ist ein Echo, das nur LF zurückgibt */
static char s_echo[1024]; static int s_en; static pthread_mutex_t s_em = PTHREAD_MUTEX_INITIALIZER;
esp_err_t board_seriell_start(int b, int baud) { s_en = 0; return ESP_OK; }
int board_seriell_schreiben(const void *d, int n) { pthread_mutex_lock(&s_em); for (int i = 0; i < n; i++) if (((const char *)d)[i] != '\r') s_echo[s_en++] = ((const char *)d)[i]; pthread_mutex_unlock(&s_em); return n; }
int board_seriell_lesen(void *z, int p, int ms) { pthread_mutex_lock(&s_em); int n = s_en < p ? s_en : p; memcpy(z, s_echo, n); memmove(s_echo, s_echo + n, s_en -= n); pthread_mutex_unlock(&s_em); if (!n) usleep(ms * 1000); return n; }
void board_seriell_stopp(void) {}

static int s_fehler;
#define PRUEFE(was, ok) do { const bool o_ = (ok); printf("%s  %s\n", o_ ? "ok    " : "FEHLER", was); s_fehler += !o_; } while (0)
static sys_term_stand_t s_st;
static bool bis(sys_term_zustand_t z, int ms) { for (; ms > 0; ms -= 20) { sys_term_stand(&s_st); if (s_st.zustand == z) return true; if (s_st.zustand == SYS_TERM_ENDE) break; usleep(20000); } sys_term_stand(&s_st); if (s_st.zustand != z) printf("        Zustand %d: %s\n", s_st.zustand, s_st.meldung); return s_st.zustand == z; }
static bool da(const char *t) { const vt_t *v = sys_term_sperren(); if (!v) return false; char *x = vt_text(v); sys_term_freigeben(); const bool j = strstr(x, t); free(x); return j; }
static bool zeigt(const char *t, int ms) { for (; ms > 0; ms -= 20) { if (da(t)) return true; usleep(20000); } const vt_t *v = sys_term_sperren(); if (v) { char *x = vt_text(v); sys_term_freigeben(); printf("--\n%s--\n", x); free(x); } return false; }
static void sag(const char *t) { sys_term_senden(t, strlen(t)); }
static void ende(void) { sys_term_trennen(); bis(SYS_TERM_ENDE, 4000); usleep(100000); }

int main(int c, char **a)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const int port = atoi(a[1]), zweiter = atoi(a[2]);
    sys_server_t s = { .name = "Test", .adresse = "127.0.0.1", .port = port, .anmeldung = SYS_ANMELDUNG_PASSWORT };
    strcpy(s.benutzer, a[3]); strcpy(s.passwort, a[4]);
    PRUEFE("gespeichert", sys_server_setzen(0, &s) && sys_server_anzahl() == 1);

    PRUEFE("Start", sys_term_ssh(0, NULL));
    PRUEFE("fragt nach dem Schlüssel", bis(SYS_TERM_FRAGT, 5000) && !s_st.geaendert);
    char f[52]; sys_abdruck_text(s_st.abdruck, f); printf("        %s\n", f); PRUEFE("Abdruck wie bei ssh-keygen", strstr(getenv("ABDRUECKE"), f));
    sys_term_vertrauen(true);
    PRUEFE("angemeldet", bis(SYS_TERM_LAEUFT, 8000));
    sag("echo $TERM $COLUMNS x $(stty size); echo $((6*7))\r"); PRUEFE("Befehl", zeigt("24 80", 3000) && zeigt("42", 1000));
    sys_term_groesse(80, 12); usleep(200000); sag("stty size\r"); PRUEFE("neue Größe", zeigt("12 80", 3000));
    sag("PS1='# '; printf '\\033]0;Titel\\007'; echo fertig1\r"); zeigt("fertig1\n", 2000); vt_stand_t v; vt_stand(sys_term_sperren(), &v); sys_term_freigeben(); PRUEFE("Titel", !strcmp(v.titel, "Titel"));
    { const int64_t t0 = esp_timer_get_time(); sag("seq 300000; echo ENDE$((1+1))\r"); const bool ok = zeigt("ENDE2", 30000); printf("        2 MB in %.2f s\n", (esp_timer_get_time() - t0) / 1e6); PRUEFE("viel Ausgabe", ok && da("299999")); }
    { double su = 0; for (int i = 0; i < 20; i++) { char z[2] = { 'a' + i }, e[80]; static char l[64]; sag(z); strcat(l, z); snprintf(e, sizeof e, "# %s", l); const int64_t t0 = esp_timer_get_time(); while (!da(e) && esp_timer_get_time() - t0 < 1000000) usleep(500); su += (esp_timer_get_time() - t0) / 1e3; usleep(30000); } printf("        Echo nach %.1f ms\n", su / 20); PRUEFE("Echo schnell", su / 20 < 25); }
    sag("\025top -d 1\r"); usleep(1500000); { vt_stand(sys_term_sperren(), &v); sys_term_freigeben(); } PRUEFE("top läuft", da("load average")); sag("q"); usleep(200000);
    sag("exit\r"); bis(SYS_TERM_ENDE, 4000); PRUEFE("abgemeldet", !strcmp(s_st.meldung, "Abgemeldet")); usleep(100000);

    PRUEFE("noch einmal", sys_term_ssh(0, NULL)); PRUEFE("Schlüssel bekannt", bis(SYS_TERM_LAEUFT, 8000)); ende(); PRUEFE("getrennt", !strcmp(s_st.meldung, "Getrennt"));
    s.anmeldung = SYS_ANMELDUNG_FRAGEN; sys_server_t g; sys_server(0, &g); memcpy(s.abdruck, g.abdruck, 32); s.bekannt = 1; sys_server_setzen(0, &s); sys_server(0, &g); PRUEFE("Passwort nicht gespeichert", !g.passwort[0]);
    sys_term_ssh(0, "falsch"); bis(SYS_TERM_ENDE, 9000); printf("        %s\n", s_st.meldung); PRUEFE("falsches Passwort", strstr(s_st.meldung, "Passwort stimmt nicht")); usleep(100000);
    sys_term_ssh(0, a[4]); PRUEFE("eingegebenes Passwort", bis(SYS_TERM_LAEUFT, 9000)); ende();
    s.abdruck[3] ^= 1; sys_server_setzen(0, &s); sys_term_ssh(0, a[4]); PRUEFE("geänderter Schlüssel", bis(SYS_TERM_FRAGT, 5000) && s_st.geaendert); sys_term_vertrauen(false); bis(SYS_TERM_ENDE, 3000); PRUEFE("abgelehnt", !strcmp(s_st.meldung, "Abgebrochen")); usleep(100000);

    s = g; s.anmeldung = SYS_ANMELDUNG_SCHLUESSEL; sys_server_setzen(0, &s);
    sys_term_ssh(0, NULL); bis(SYS_TERM_ENDE, 9000); PRUEFE("ohne Schlüssel", strstr(s_st.meldung, "noch keinen")); usleep(100000);
    char z[SYS_SCHLUESSEL_ZEILE]; PRUEFE("Schlüssel erzeugt", sys_schluessel_neu()); sys_schluessel_zeile(z, sizeof z); printf("        %s\n", z); PRUEFE("Zeile", !strncmp(z, "ecdsa-sha2-nistp256 AAAA", 24));
    sys_term_ssh(0, NULL); bis(SYS_TERM_ENDE, 9000); PRUEFE("Server kennt ihn nicht", strstr(s_st.meldung, "authorized_keys")); usleep(100000);
    { FILE *o = fopen(a[5], "w"); fprintf(o, "%s\n", z); fclose(o); }
    sys_term_ssh(0, NULL); PRUEFE("Anmeldung mit Schlüssel", bis(SYS_TERM_LAEUFT, 9000)); ende();

    if (zweiter) { s = g; s.port = zweiter; s.bekannt = 0; sys_server_setzen(1, &s); sys_term_ssh(1, a[4]); PRUEFE("zweiter Server", bis(SYS_TERM_FRAGT, 5000)); sys_term_vertrauen(true); PRUEFE("zweiter angemeldet", bis(SYS_TERM_LAEUFT, 9000)); sag("echo $((3*5))\r"); PRUEFE("zweiter antwortet", zeigt("15", 3000)); ende(); }
    s.port = 1; sys_server_setzen(0, &s); sys_term_ssh(0, a[4]); bis(SYS_TERM_ENDE, 9000); printf("        %s\n", s_st.meldung); PRUEFE("falscher Port", strstr(s_st.meldung, "kein SSH-Server")); usleep(100000);
    strcpy(s.adresse, "gibt.es.nicht.invalid"); sys_server_setzen(0, &s); sys_term_ssh(0, a[4]); bis(SYS_TERM_ENDE, 30000); PRUEFE("falscher Name", strstr(s_st.meldung, "nicht gefunden")); usleep(100000);

    PRUEFE("seriell", sys_term_seriell(0, 115200, SYS_ENDE_CRLF) && bis(SYS_TERM_LAEUFT, 1000)); sag("eins\rzwei"); PRUEFE("LF springt an den Rand", zeigt("\nzwei", 1000) || zeigt("eins\nzwei", 500)); ende();
    sys_term_schliessen(); sys_term_stand(&s_st); PRUEFE("zu", s_st.zustand == SYS_TERM_AUS && !sys_term_sperren());
    while (sys_server_anzahl()) sys_server_loeschen(0);
    printf("%d Fehler\n", s_fehler);
    return s_fehler;
}
