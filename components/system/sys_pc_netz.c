/* Der Weg über WLAN: TCP mit eigener Verschlüsselung.
 *
 * Kopplung: Beide Seiten erzeugen ein Schlüsselpaar (P-256) und zeigen eine sechsstellige Zahl, die aus beiden Schlüsseln
 * entsteht. Stimmt sie überein, sitzt niemand dazwischen. Der PC legt sich vorher mit einer Prüfsumme auf seinen Schlüssel
 * fest, sonst könnte ein Angreifer so lange Schlüssel probieren, bis die Zahl passt. Danach reicht der gemerkte Schlüssel:
 * Jede Verbindung leitet daraus frische ab, und AES-GCM lässt nur durch, was von der Gegenseite stammt.
 * Der genaue Ablauf steht in docs/PC-PROTOKOLL.md. */
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/gcm.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include "sys_pc_intern.h"

#define PORT 5810
#define SATZ 16384 /* so viel Inhalt höchstens in einem Paket */
#define FRAGE_S 60

static const char *TAG = "pc_netz";
static SemaphoreHandle_t s_m;
static _Atomic bool s_an, s_laeuft;
static int s_fd = -1;
static char s_zahl[8], s_zahl_name[33];
static _Atomic int s_antwort; /* 1 ja, 2 nein */
static int64_t s_ruhe_bis;     /* nach einem Nein fragt eine Weile niemand mehr */

/* ---- Gekoppelte PCs ---- */

typedef struct { uint8_t id[8], schluessel[32]; char name[33]; uint8_t frei[7]; } partner_t;

static int partner_laden(partner_t p[SYS_PC_GEKOPPELTE])
{
    nvs_handle_t h;
    size_t n = SYS_PC_GEKOPPELTE * sizeof *p;
    if (nvs_open("satinos", NVS_READONLY, &h) != ESP_OK) return 0;
    if (nvs_get_blob(h, "pc_partner", p, &n) != ESP_OK) n = 0;
    nvs_close(h);
    return n / sizeof *p;
}

static void partner_speichern(const partner_t *p, int n)
{
    nvs_handle_t h;
    if (nvs_open("satinos", NVS_READWRITE, &h) != ESP_OK) return;
    if (n) nvs_set_blob(h, "pc_partner", p, n * sizeof *p);
    else nvs_erase_key(h, "pc_partner");
    nvs_commit(h);
    nvs_close(h);
}

static void partner_merken(const partner_t *neu)
{
    partner_t p[SYS_PC_GEKOPPELTE + 1];
    p[0] = *neu; /* der neueste vorn, der älteste fällt heraus */
    int n = partner_laden(p + 1) + 1;
    for (int i = 1; i < n; i++) {
        if (strcmp(p[i].name, neu->name)) continue; /* derselbe PC noch einmal gekoppelt */
        memmove(&p[i], &p[i + 1], (--n - i) * sizeof *p);
        break;
    }
    partner_speichern(p, n > SYS_PC_GEKOPPELTE ? SYS_PC_GEKOPPELTE : n);
    mbedtls_platform_zeroize(p, sizeof p);
}

int sys_pc_gekoppelte(char namen[SYS_PC_GEKOPPELTE][33])
{
    partner_t p[SYS_PC_GEKOPPELTE];
    const int n = partner_laden(p);
    for (int i = 0; i < n; i++) memcpy(namen[i], p[i].name, 33);
    mbedtls_platform_zeroize(p, sizeof p);
    return n;
}

void sys_pc_vergessen(void)
{
    partner_speichern(NULL, 0);
    if (s_m) {
        xSemaphoreTake(s_m, portMAX_DELAY);
        if (s_fd >= 0) shutdown(s_fd, SHUT_RDWR); /* wer gerade verbunden ist, fliegt raus */
        xSemaphoreGive(s_m);
    }
}

/* ---- Verbindung ---- */

static mbedtls_gcm_context s_hin, s_her; /* zum PC, vom PC */
static uint64_t s_hin_nr, s_her_nr;
static uint8_t *s_satz; /* ein empfangenes Paket mit Prüfwert */

static int zufall(void *arg, unsigned char *z, size_t n)
{
    esp_fill_random(z, n);
    return 0;
}

static bool raus(int fd, const void *d, size_t n)
{
    for (const uint8_t *p = d; n;) {
        const int k = send(fd, p, n, 0);
        if (k <= 0) return false;
        p += k;
        n -= k;
    }
    return true;
}

static bool rein(int fd, void *z, size_t n)
{
    for (uint8_t *p = z; n;) {
        const int k = recv(fd, p, n, 0);
        if (k <= 0) return false;
        p += k;
        n -= k;
    }
    return true;
}

static void zaehler(uint64_t nr, uint8_t iv[12])
{
    memset(iv, 0, 12);
    for (int i = 0; i < 8; i++) iv[i] = nr >> i * 8;
}

/* sys_pc.c ruft das nie doppelt auf */
static bool senden(const uint8_t *d, size_t n)
{
    uint8_t b[2 + 512 + 16], iv[12];
    if (n > 512 || s_fd < 0) return false;
    b[0] = n;
    b[1] = n >> 8;
    zaehler(s_hin_nr++, iv);
    if (mbedtls_gcm_crypt_and_tag(&s_hin, MBEDTLS_GCM_ENCRYPT, n, iv, 12, b, 2, d, b + 2, 16, b + 2 + n)) return false;
    return raus(s_fd, b, n + 18);
}

static void hmac(const uint8_t k[32], const char *was, const uint8_t *a, size_t an, uint8_t z[32])
{
    mbedtls_md_context_t c;
    mbedtls_md_init(&c);
    mbedtls_md_setup(&c, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    mbedtls_md_hmac_starts(&c, k, 32);
    mbedtls_md_hmac_update(&c, (const uint8_t *)was, strlen(was));
    mbedtls_md_hmac_update(&c, a, an);
    mbedtls_md_hmac_finish(&c, z);
    mbedtls_md_free(&c);
}

typedef struct { uint8_t festlegung[32], ich[65], pc[65], wir[32]; mbedtls_ecp_group g; mbedtls_mpi d, z; mbedtls_ecp_point q, p; } koppeln_t;

static bool koppeln(int fd, koppeln_t *k, const uint8_t nonce[32], const char *name, partner_t *neu)
{
    size_t n;
    uint8_t s[32], spur[65 + 65 + 32];
    /* Erst legt sich der PC fest, dann zeigt jeder seinen Schlüssel */
    if (!rein(fd, k->festlegung, 32)) return false;
    if (mbedtls_ecp_group_load(&k->g, MBEDTLS_ECP_DP_SECP256R1) || mbedtls_ecp_gen_keypair(&k->g, &k->d, &k->q, zufall, NULL) ||
        mbedtls_ecp_point_write_binary(&k->g, &k->q, MBEDTLS_ECP_PF_UNCOMPRESSED, &n, k->ich, 65) || n != 65) return false;
    if (!raus(fd, k->ich, 65) || !rein(fd, k->pc, 65)) return false;
    memcpy(spur, k->pc, 65);
    memcpy(spur + 65, nonce + 16, 16); /* die Zufallszahl des PCs */
    mbedtls_sha256(spur, 81, s, 0);
    if (mbedtls_ct_memcmp(s, k->festlegung, 32)) return false;
    if (mbedtls_ecp_point_read_binary(&k->g, &k->p, k->pc, 65) || mbedtls_ecp_check_pubkey(&k->g, &k->p) ||
        mbedtls_ecdh_compute_shared(&k->g, &k->z, &k->p, &k->d, zufall, NULL) || mbedtls_mpi_write_binary(&k->z, k->wir, 32) ||
        mbedtls_sha256(k->wir, 32, k->wir, 0)) return false;
    memcpy(spur + 65, k->ich, 65);
    memcpy(spur + 130, nonce, 32);
    mbedtls_sha256(spur, sizeof spur, s, 0);

    xSemaphoreTake(s_m, portMAX_DELAY);
    snprintf(s_zahl, sizeof s_zahl, "%06lu", (unsigned long)((s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24) % 1000000));
    strlcpy(s_zahl_name, name, sizeof s_zahl_name);
    s_antwort = 0;
    xSemaphoreGive(s_m);
    bool weg = false;
    for (int i = 0; i < FRAGE_S * 10 && !s_antwort && !weg && s_an; i++) {
        uint8_t x;
        vTaskDelay(pdMS_TO_TICKS(100));
        weg = recv(fd, &x, 1, MSG_DONTWAIT | MSG_PEEK) == 0; /* am PC abgebrochen */
    }
    const bool ja = s_antwort == 1 && !weg;
    if (s_antwort == 2) s_ruhe_bis = esp_timer_get_time() + 15000000;
    xSemaphoreTake(s_m, portMAX_DELAY);
    s_zahl[0] = 0;
    xSemaphoreGive(s_m);
    const uint8_t b = ja;
    if (!raus(fd, &b, 1) || !ja) return false;
    hmac(k->wir, "satinos koppeln", s, 32, neu->schluessel);
    memcpy(neu->id, s + 8, 8);
    strlcpy(neu->name, name, sizeof neu->name);
    /* Auch am PC muss jemand die Zahl bestätigen, erst dann merken beide Seiten den Schlüssel */
    uint8_t x;
    const struct timeval lang = { .tv_sec = FRAGE_S };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &lang, sizeof lang);
    return rein(fd, &x, 1) && x == 1;
}

/* Liefert den gemeinsamen Schlüssel. nonce: erst 16 Byte von hier, dann 16 vom PC */
static bool anmelden(int fd, uint8_t nonce[32], uint8_t schluessel[32])
{
    struct { char marke[4]; uint8_t art, id[8], nonce[16]; char name[33]; } __attribute__((packed)) pc;
    uint8_t ich[20] = "SPG1";
    esp_fill_random(nonce, 16);
    memcpy(ich + 4, nonce, 16);
    if (!raus(fd, ich, 20) || !rein(fd, &pc, sizeof pc) || memcmp(pc.marke, "SPC1", 4)) return false;
    pc.name[32] = 0;
    memcpy(nonce + 16, pc.nonce, 16);
    if (pc.art == 1) { /* schon gekoppelt? */
        partner_t p[SYS_PC_GEKOPPELTE];
        uint8_t ja = 0;
        for (int i = partner_laden(p) - 1; i >= 0; i--) {
            if (memcmp(p[i].id, pc.id, 8)) continue;
            memcpy(schluessel, p[i].schluessel, 32);
            ja = 1;
        }
        mbedtls_platform_zeroize(p, sizeof p);
        return raus(fd, &ja, 1) && ja;
    }
    if (pc.art != 2 || esp_timer_get_time() < s_ruhe_bis) return false;
    koppeln_t *k = calloc(1, sizeof *k);
    partner_t neu = { 0 };
    if (!k) return false;
    mbedtls_ecp_group_init(&k->g);
    mbedtls_mpi_init(&k->d);
    mbedtls_mpi_init(&k->z);
    mbedtls_ecp_point_init(&k->q);
    mbedtls_ecp_point_init(&k->p);
    const bool ok = koppeln(fd, k, nonce, pc.name, &neu);
    if (ok) {
        partner_merken(&neu);
        memcpy(schluessel, neu.schluessel, 32);
        ESP_LOGI(TAG, "neuer PC gekoppelt");
    }
    mbedtls_ecp_group_free(&k->g);
    mbedtls_mpi_free(&k->d);
    mbedtls_mpi_free(&k->z);
    mbedtls_ecp_point_free(&k->q);
    mbedtls_ecp_point_free(&k->p);
    mbedtls_platform_zeroize(k, sizeof *k);
    mbedtls_platform_zeroize(&neu, sizeof neu);
    free(k);
    return ok;
}

static void bedienen(int fd)
{
    uint8_t nonce[32], schluessel[32] = { 0 }, a[32], b[32], iv[12];
    const int eins = 1;
    const struct timeval zeit = { .tv_sec = 5 };
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &eins, sizeof eins);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &zeit, sizeof zeit);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &zeit, sizeof zeit);
    if (!anmelden(fd, nonce, schluessel)) return;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &zeit, sizeof zeit);
    hmac(schluessel, "satinos display", nonce, 32, a);
    hmac(schluessel, "satinos pc", nonce, 32, b);
    mbedtls_gcm_init(&s_hin);
    mbedtls_gcm_init(&s_her);
    mbedtls_gcm_setkey(&s_hin, MBEDTLS_CIPHER_ID_AES, a, 256);
    mbedtls_gcm_setkey(&s_her, MBEDTLS_CIPHER_ID_AES, b, 256);
    mbedtls_platform_zeroize(schluessel, 32);
    mbedtls_platform_zeroize(a, 32);
    mbedtls_platform_zeroize(b, 32);
    s_hin_nr = s_her_nr = 0;
    /* Gepuffert lesen, sonst kostet jedes Paket einen eigenen Aufruf für seine Länge */
    if (!s_satz) s_satz = malloc(2 * (SATZ + 18));
    uint8_t *klar = s_satz ? s_satz + SATZ + 18 : NULL;
    size_t da = 0;
    if (klar && pc_beginnt(PC_NETZ, senden)) {
        while (s_an) {
            const int n = recv(fd, s_satz + da, SATZ + 18 - da, 0);
            if (n <= 0) break;
            da += n;
            size_t weg = 0;
            bool gut = true;
            while (gut && da - weg >= 2) {
                const uint8_t *p = s_satz + weg;
                const size_t l = p[0] | p[1] << 8;
                if (l > SATZ) gut = false;
                if (!gut || da - weg < l + 18) break;
                zaehler(s_her_nr++, iv);
                gut = !mbedtls_gcm_auth_decrypt(&s_her, l, iv, 12, p, 2, p + 2 + l, 16, p + 2, klar) && pc_daten(PC_NETZ, klar, l);
                weg += l + 18;
            }
            if (!gut) break;
            memmove(s_satz, s_satz + weg, da -= weg);
        }
        pc_endet(PC_NETZ);
    }
    mbedtls_gcm_free(&s_hin);
    mbedtls_gcm_free(&s_her);
    free(s_satz);
    s_satz = NULL;
}

/* ---- Warten auf PCs ---- */

static int horchen(int art)
{
    const struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_ANY) };
    const int fd = socket(AF_INET, art, 0), eins = 1;
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &eins, sizeof eins);
    if (bind(fd, (const struct sockaddr *)&a, sizeof a) || (art == SOCK_STREAM && listen(fd, 1))) {
        close(fd);
        return -1;
    }
    return fd;
}

/* Der PC ruft in die Runde "SatinOS?", hier kommt die Antwort */
static void suche_beantworten(int fd)
{
    char b[32];
    struct sockaddr_in von;
    socklen_t l = sizeof von;
    const int n = recvfrom(fd, b, sizeof b, MSG_DONTWAIT, (struct sockaddr *)&von, &l);
    if (n == 8 && !memcmp(b, "SatinOS?", 8)) sendto(fd, "SatinOS!", 8, 0, (struct sockaddr *)&von, l);
}

static void aufgabe(void *arg)
{
    int tcp = -1, udp = -1;
    while (s_an) {
        if (tcp < 0) tcp = horchen(SOCK_STREAM);
        if (udp < 0) udp = horchen(SOCK_DGRAM);
        if (tcp < 0 || udp < 0) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        fd_set f;
        struct timeval t = { .tv_usec = 300000 };
        FD_ZERO(&f);
        FD_SET(tcp, &f);
        FD_SET(udp, &f);
        if (select((tcp > udp ? tcp : udp) + 1, &f, NULL, NULL, &t) <= 0) continue;
        if (FD_ISSET(udp, &f)) suche_beantworten(udp);
        if (!FD_ISSET(tcp, &f)) continue;
        const int fd = accept(tcp, NULL, NULL);
        if (fd < 0) continue;
        xSemaphoreTake(s_m, portMAX_DELAY);
        s_fd = fd;
        xSemaphoreGive(s_m);
        bedienen(fd);
        xSemaphoreTake(s_m, portMAX_DELAY);
        s_fd = -1;
        close(fd);
        xSemaphoreGive(s_m);
    }
    if (tcp >= 0) close(tcp);
    if (udp >= 0) close(udp);
    s_laeuft = false;
    if (s_an) pc_netz_schalten(true); /* wurde gerade eben wieder eingeschaltet */
    vTaskDelete(NULL);
}

void pc_netz_schalten(bool an)
{
    if (!s_m) s_m = xSemaphoreCreateMutex();
    s_an = an;
    if (!an) {
        xSemaphoreTake(s_m, portMAX_DELAY);
        if (s_fd >= 0) shutdown(s_fd, SHUT_RDWR);
        xSemaphoreGive(s_m);
        return;
    }
    if (atomic_exchange(&s_laeuft, true)) return;
    if (xTaskCreatePinnedToCore(aufgabe, "pc_netz", 7168, NULL, 4, NULL, 0) != pdPASS) s_laeuft = false;
}

void pc_netz_frage(char zahl[8], char name[33])
{
    zahl[0] = name[0] = 0;
    if (!s_m) return;
    xSemaphoreTake(s_m, portMAX_DELAY);
    memcpy(zahl, s_zahl, 8);
    memcpy(name, s_zahl_name, 33);
    xSemaphoreGive(s_m);
}

void pc_netz_antwort(bool ja) { s_antwort = ja ? 1 : 2; }
