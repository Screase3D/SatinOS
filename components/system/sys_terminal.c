#include "sys_terminal.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "board.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "libssh2.h"
#include "mbedtls/platform_util.h"
#include "sys_meldung.h"

#define VERLAUF 1000
#define AUS 4096
#define GEDULD_MS 15000 /* für jeden Schritt der Anmeldung */

static const char *TAG = "terminal";
static SemaphoreHandle_t s_sperre;
static vt_t *s_vt;
static sys_term_stand_t s;
static sys_server_t s_server;
static int s_baud;
static sys_zeilenende_t s_zeilenende;
static volatile bool s_ende, s_task;      /* Ende gewünscht, Task läuft noch */
static volatile int s_vertraut;           /* 1 ja, -1 nein */
static char s_aus[AUS];                   /* was noch zu senden ist */
static size_t s_aus_n;
static int s_spalten = 80, s_zeilen = 24;
static volatile bool s_neue_groesse;

static void sperren(void) { xSemaphoreTake(s_sperre, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_sperre); }
static uint32_t jetzt(void) { return esp_timer_get_time() / 1000; }

static void zustand(sys_term_zustand_t z, const char *meldung)
{
    sperren();
    s.zustand = z;
    snprintf(s.meldung, sizeof s.meldung, "%s", meldung ? meldung : "");
    freigeben();
}

/* Nur mit Sperre. Die Antworten des Emulators kommen auch hier an. */
static void anhaengen(void *egal, const char *t, size_t n)
{
    if (n > AUS - s_aus_n) return; /* lieber ganz weglassen als eine halbe Steuerfolge schicken */
    memcpy(s_aus + s_aus_n, t, n);
    s_aus_n += n;
}

static size_t abholen(char *z, size_t platz)
{
    sperren();
    const size_t n = s_aus_n < platz ? s_aus_n : platz;
    memcpy(z, s_aus, n);
    memmove(s_aus, s_aus + n, s_aus_n -= n);
    freigeben();
    return n;
}

/* ---- SSH ---- */

typedef struct { LIBSSH2_SESSION *s; int fd; uint32_t seit; } verbindung_t;

/* Nach LIBSSH2_ERROR_EAGAIN: warten, bis es weitergehen kann. false bei Abbruch oder wenn es zu lange dauert. */
static bool warten(verbindung_t *v)
{
    if (s_ende || jetzt() - v->seit > GEDULD_MS) return false;
    fd_set l, r;
    FD_ZERO(&l);
    FD_ZERO(&r);
    const int d = libssh2_session_block_directions(v->s);
    if (d & LIBSSH2_SESSION_BLOCK_INBOUND) FD_SET(v->fd, &l);
    if (d & LIBSSH2_SESSION_BLOCK_OUTBOUND) FD_SET(v->fd, &r);
    struct timeval t = { .tv_usec = 100000 };
    select(v->fd + 1, &l, &r, NULL, &t);
    return true;
}
#define BIS_FERTIG(v, r, aufruf) do { (v)->seit = jetzt(); while ((r = (aufruf)) == LIBSSH2_ERROR_EAGAIN && warten(v)) {} } while (0)

static int verbinden(const char **fehler)
{
    char port[8];
    snprintf(port, sizeof port, "%d", s_server.port);
    const struct addrinfo wie = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo *a = NULL;
    *fehler = "Adresse nicht gefunden";
    if (getaddrinfo(s_server.adresse, port, &wie, &a) || !a) return -1;
    *fehler = "Server antwortet nicht";
    const int fd = socket(a->ai_family, a->ai_socktype, 0);
    bool da = false;
    if (fd >= 0) {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        da = !connect(fd, a->ai_addr, a->ai_addrlen);
        if (!da && errno == EINPROGRESS) {
            for (const uint32_t t0 = jetzt(); !da && !s_ende && jetzt() - t0 < 8000;) {
                fd_set w;
                FD_ZERO(&w);
                FD_SET(fd, &w);
                struct timeval t = { .tv_usec = 200000 };
                if (select(fd + 1, NULL, &w, NULL, &t) <= 0) continue;
                int f = 0;
                socklen_t l = sizeof f;
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &f, &l);
                if (f) {
                    if (f == ECONNREFUSED) *fehler = "Auf diesem Port antwortet kein SSH-Server";
                    break;
                }
                da = true;
            }
        }
    }
    freeaddrinfo(a);
    if (da) {
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &(int){ 1 }, sizeof(int));
        return fd;
    }
    if (fd >= 0) close(fd);
    return -1;
}

static LIBSSH2_USERAUTH_KBDINT_RESPONSE_FUNC(antworten)
{
    for (int i = 0; i < num_prompts; i++) {
        responses[i].text = strdup(s_server.passwort); /* gibt libssh2 frei */
        responses[i].length = responses[i].text ? strlen(s_server.passwort) : 0;
    }
}

/* Liefert NULL bei Erfolg, sonst den Grund */
static const char *anmelden(verbindung_t *v)
{
    const size_t n = strlen(s_server.benutzer);
    char *liste;
    int r;
    v->seit = jetzt();
    while (!(liste = libssh2_userauth_list(v->s, s_server.benutzer, n)) && libssh2_session_last_errno(v->s) == LIBSSH2_ERROR_EAGAIN && warten(v)) {}
    if (!liste) return libssh2_userauth_authenticated(v->s) ? NULL : "Anmeldung nicht möglich";
    const bool mit_passwort = strstr(liste, "password"), mit_fragen = strstr(liste, "keyboard-interactive"), mit_schluessel = strstr(liste, "publickey");
    if (s_server.anmeldung == SYS_ANMELDUNG_SCHLUESSEL) {
        char pem[SYS_SCHLUESSEL_PEM], zeile[SYS_SCHLUESSEL_ZEILE];
        const size_t l = sys_schluessel_pem(pem, sizeof pem);
        if (!l) return "Es gibt noch keinen eigenen Schlüssel";
        if (!mit_schluessel) return "Der Server erlaubt keine Anmeldung mit Schlüssel";
        sys_schluessel_zeile(zeile, sizeof zeile);
        BIS_FERTIG(v, r, libssh2_userauth_publickey_frommemory(v->s, s_server.benutzer, n, zeile, strlen(zeile), pem, l, NULL));
        mbedtls_platform_zeroize(pem, sizeof pem);
        return r ? "Der Server kennt den Schlüssel nicht. Er muss dort in ~/.ssh/authorized_keys stehen." : NULL;
    }
    if (!mit_passwort && !mit_fragen) return "Der Server erlaubt keine Anmeldung mit Passwort";
    r = -1;
    if (mit_passwort) BIS_FERTIG(v, r, libssh2_userauth_password_ex(v->s, s_server.benutzer, n, s_server.passwort, strlen(s_server.passwort), NULL));
    if (r && mit_fragen && !s_ende) BIS_FERTIG(v, r, libssh2_userauth_keyboard_interactive_ex(v->s, s_server.benutzer, n, antworten));
    return r ? "Benutzer oder Passwort stimmt nicht" : NULL;
}

static const char *schluessel_pruefen(verbindung_t *v)
{
    const char *h = libssh2_hostkey_hash(v->s, LIBSSH2_HOSTKEY_HASH_SHA256);
    if (!h) return "Der Server hat keinen lesbaren Schlüssel";
    if (s_server.bekannt && !memcmp(h, s_server.abdruck, 32)) return NULL;
    s_vertraut = 0;
    sperren();
    memcpy(s.abdruck, h, 32);
    s.geaendert = s_server.bekannt;
    s.zustand = SYS_TERM_FRAGT;
    freigeben();
    while (!s_vertraut && !s_ende) vTaskDelay(pdMS_TO_TICKS(50));
    if (s_vertraut != 1) return "Abgebrochen";
    zustand(SYS_TERM_VERBINDET, NULL);
    return NULL;
}

/* Alles nach dem Anmelden. Liefert den Grund für das Ende, NULL wenn die Gegenseite normal beendet hat. */
static const char *reden(verbindung_t *v, LIBSSH2_CHANNEL *k)
{
    char *puffer = malloc(4096), raus[512];
    size_t raus_n = 0;
    const char *grund = "Zu wenig Speicher";
    uint32_t zuletzt = 0, pause = jetzt();
    while (puffer) {
        if (s_ende) { grund = "Getrennt"; break; }
        bool was = false;
        ssize_t n;
        if (s_neue_groesse) {
            s_neue_groesse = false;
            if (libssh2_channel_request_pty_size(k, s_spalten, s_zeilen) == LIBSSH2_ERROR_EAGAIN) s_neue_groesse = true;
        }
        /* Ein angefangener Aufruf muss mit denselben Daten wiederholt werden */
        if (!raus_n) raus_n = abholen(raus, sizeof raus);
        if (raus_n) {
            n = libssh2_channel_write(k, raus, raus_n);
            if (n > 0) {
                memmove(raus, raus + n, raus_n -= n);
                was = true;
            } else if (n < 0 && n != LIBSSH2_ERROR_EAGAIN) { grund = "Verbindung verloren"; break; }
        }
        n = libssh2_channel_read(k, puffer, 4096);
        if (n > 0) {
            sperren();
            vt_schreiben(s_vt, puffer, n);
            freigeben();
            was = true;
        } else if (n < 0 && n != LIBSSH2_ERROR_EAGAIN) { grund = "Verbindung verloren"; break; }
        else if (libssh2_channel_eof(k)) { grund = NULL; break; }
        int naechste;
        if (libssh2_keepalive_send(v->s, &naechste) == LIBSSH2_ERROR_SOCKET_SEND) { grund = "Verbindung verloren"; break; }
        if (was) {
            zuletzt = jetzt();
            /* Bei Dauerausgabe trotzdem Luft lassen: für die Oberfläche am Puffer und für den Watchdog */
            if (zuletzt - pause > 30) {
                vTaskDelay(1);
                pause = jetzt();
            }
            continue;
        }
        pause = jetzt();
        /* Kurz nach einer Eingabe öfter nachsehen, dann kommt das Echo ohne spürbare Pause */
        fd_set l;
        FD_ZERO(&l);
        FD_SET(v->fd, &l);
        struct timeval t = { .tv_usec = jetzt() - zuletzt < 3000 ? 10000 : 40000 };
        select(v->fd + 1, &l, NULL, NULL, &t);
    }
    free(puffer);
    return grund;
}

static const char *ssh(void)
{
    const char *fehler = NULL;
    verbindung_t v = { .fd = verbinden(&fehler) };
    if (v.fd < 0) return s_ende ? "Abgebrochen" : fehler;
    static bool bereit;
    if (!bereit) bereit = !libssh2_init(0);
    LIBSSH2_CHANNEL *k = NULL;
    int r;
    v.s = libssh2_session_init();
    if (!v.s) {
        close(v.fd);
        return "Zu wenig Speicher";
    }
    libssh2_session_set_blocking(v.s, 0);
    libssh2_session_banner_set(v.s, "SSH-2.0-SatinOS");
    BIS_FERTIG(&v, r, libssh2_session_handshake(v.s, v.fd));
    if (r) {
        char *text = "";
        libssh2_session_last_error(v.s, &text, NULL, 0);
        ESP_LOGW(TAG, "Aushandeln: %d %s", r, text);
        fehler = r == LIBSSH2_ERROR_KEX_FAILURE || r == LIBSSH2_ERROR_METHOD_NONE ? "Kein gemeinsames Verfahren mit dem Server" : "Der Server hat abgelehnt";
    }
    if (!r) fehler = schluessel_pruefen(&v);
    if (!r && !fehler) fehler = anmelden(&v);
    mbedtls_platform_zeroize(s_server.passwort, sizeof s_server.passwort);
    if (!r && !fehler) {
        fehler = "Der Server öffnet kein Terminal";
        v.seit = jetzt();
        while (!(k = libssh2_channel_open_session(v.s)) && libssh2_session_last_errno(v.s) == LIBSSH2_ERROR_EAGAIN && warten(&v)) {}
        if (k) {
            BIS_FERTIG(&v, r, libssh2_channel_setenv(k, "LANG", "C.UTF-8")); /* darf abgelehnt werden */
            s_neue_groesse = false;
            BIS_FERTIG(&v, r, libssh2_channel_request_pty_ex(k, "xterm-256color", 14, NULL, 0, s_spalten, s_zeilen, 0, 0));
            if (!r) BIS_FERTIG(&v, r, libssh2_channel_shell(k));
            if (!r) BIS_FERTIG(&v, r, libssh2_channel_handle_extended_data2(k, LIBSSH2_CHANNEL_EXTENDED_DATA_MERGE));
            if (!r) {
                libssh2_keepalive_config(v.s, 1, 30);
                zustand(SYS_TERM_LAEUFT, NULL);
                fehler = reden(&v, k);
            }
        }
    }
    const bool abbruch = s_ende;
    s_ende = false; /* sonst käme die Verabschiedung nicht mehr durch */
    if (k) {
        v.seit = jetzt() - GEDULD_MS + 500;
        while (libssh2_channel_free(k) == LIBSSH2_ERROR_EAGAIN && warten(&v)) {}
    }
    v.seit = jetzt() - GEDULD_MS + 500;
    while (libssh2_session_disconnect(v.s, "Ende") == LIBSSH2_ERROR_EAGAIN && warten(&v)) {}
    close(v.fd);
    while (libssh2_session_free(v.s) == LIBSSH2_ERROR_EAGAIN) vTaskDelay(1); /* ohne Leitung geht das sofort */
    return abbruch && fehler ? "Getrennt" : fehler;
}

/* ---- Seriell ---- */

static const char *seriell(void)
{
    if (board_seriell_start(s.nr, s_baud) != ESP_OK) return "Die Buchse lässt sich nicht öffnen";
    static const char *const ENDE[] = { "\r", "\n", "\r\n" };
    sperren();
    vt_schreiben(s_vt, "\033[20h", 5); /* viele Geräte schicken nur LF */
    freigeben();
    zustand(SYS_TERM_LAEUFT, NULL);
    char p[512];
    while (!s_ende) {
        const int n = board_seriell_lesen(p, 1, 10);
        if (n < 0) break;
        if (n) {
            const int mehr = board_seriell_lesen(p + 1, sizeof p - 1, 2);
            sperren();
            vt_schreiben(s_vt, p, 1 + (mehr > 0 ? mehr : 0));
            freigeben();
        }
        const size_t m = abholen(p, sizeof p);
        for (size_t i = 0; i < m; i++) {
            if (p[i] == '\r') board_seriell_schreiben(ENDE[s_zeilenende], strlen(ENDE[s_zeilenende]));
            else board_seriell_schreiben(&p[i], 1);
        }
    }
    board_seriell_stopp();
    return s_ende ? "Getrennt" : "Die Buchse antwortet nicht mehr";
}

/* ---- Verwaltung ---- */

static void aufgabe(void *egal)
{
    const char *grund = s.seriell ? seriell() : ssh();
    ESP_LOGI(TAG, "Ende: %s", grund ? grund : "normal");
    zustand(SYS_TERM_ENDE, grund ? grund : "Abgemeldet");
    if (grund && !strcmp(grund, "Verbindung verloren")) sys_melden(SYS_MELDUNG_SYSTEM, "Terminal getrennt", "Die Verbindung zum Server ist abgerissen.");
    mbedtls_platform_zeroize(&s_server, sizeof s_server);
    s_task = false;
    vTaskDelete(NULL);
}

static bool beginnen(bool ist_seriell, int nr, const char *name)
{
    if (!s_sperre) s_sperre = xSemaphoreCreateMutex();
    if (s_task || !s_sperre) return false;
    sperren();
    vt_weg(s_vt);
    s_vt = vt_neu(s_spalten, s_zeilen, VERLAUF, anhaengen, NULL);
    s = (sys_term_stand_t){ .zustand = SYS_TERM_VERBINDET, .seriell = ist_seriell, .nr = nr };
    snprintf(s.name, sizeof s.name, "%s", name);
    s_aus_n = 0;
    freigeben();
    s_ende = false;
    s_task = true;
    /* Der Stack muss ins interne RAM, die Krypto-Einheiten arbeiten direkt darauf */
    if (s_vt && xTaskCreatePinnedToCore(aufgabe, "terminal", 16384, NULL, 4, NULL, 0) == pdPASS) return true;
    s_task = false;
    zustand(SYS_TERM_ENDE, "Zu wenig Speicher");
    return false;
}

bool sys_term_ssh(int nr, const char *passwort)
{
    if (s_task || !sys_server(nr, &s_server)) return false;
    if (passwort) snprintf(s_server.passwort, sizeof s_server.passwort, "%s", passwort);
    return beginnen(false, nr, s_server.name);
}

bool sys_term_seriell(int buchse, int baud, sys_zeilenende_t ende)
{
    if (s_task) return false;
    s_baud = baud;
    s_zeilenende = ende;
    char n[40];
    snprintf(n, sizeof n, "Buchse %s, %d Baud", buchse ? "J10" : "J2", baud);
    return beginnen(true, buchse, n);
}

void sys_term_vertrauen(bool ja)
{
    sys_term_stand_t t;
    sys_term_stand(&t);
    if (t.zustand != SYS_TERM_FRAGT) return;
    sys_server_t v;
    if (ja && sys_server(t.nr, &v)) {
        v.bekannt = true;
        memcpy(v.abdruck, t.abdruck, 32);
        sys_server_setzen(t.nr, &v);
        mbedtls_platform_zeroize(&v, sizeof v);
    }
    s_vertraut = ja ? 1 : -1;
}

void sys_term_trennen(void) { if (s_task) s_ende = true; }

void sys_term_schliessen(void)
{
    if (s_task || !s_sperre) return;
    sperren();
    vt_weg(s_vt);
    s_vt = NULL;
    s.zustand = SYS_TERM_AUS;
    freigeben();
}

void sys_term_stand(sys_term_stand_t *z)
{
    if (!s_sperre) {
        memset(z, 0, sizeof *z);
        return;
    }
    sperren();
    *z = s;
    freigeben();
}

const vt_t *sys_term_sperren(void)
{
    if (!s_sperre) return NULL;
    sperren();
    if (!s_vt) freigeben();
    return s_vt;
}
void sys_term_freigeben(void) { freigeben(); }

static bool offen(void) { return s_sperre && s_vt && s.zustand == SYS_TERM_LAEUFT; }

void sys_term_senden(const char *t, size_t n)
{
    if (!offen()) return;
    sperren();
    anhaengen(NULL, t, n);
    freigeben();
}

void sys_term_taste(vt_taste_t t, bool alt, bool strg)
{
    char z[16];
    if (!offen()) return;
    sperren();
    anhaengen(NULL, z, vt_taste(s_vt, t, alt, strg, z));
    freigeben();
}

bool sys_term_maus(int knopf, int x, int y, bool druck)
{
    char z[32];
    if (!offen()) return false;
    sperren();
    const int n = vt_maus(s_vt, knopf, x, y, druck, z);
    anhaengen(NULL, z, n);
    freigeben();
    return n;
}

void sys_term_groesse(int spalten, int zeilen)
{
    s_spalten = spalten;
    s_zeilen = zeilen;
    if (!s_sperre) return;
    sperren();
    if (s_vt) vt_groesse(s_vt, spalten, zeilen);
    freigeben();
    s_neue_groesse = true;
}
