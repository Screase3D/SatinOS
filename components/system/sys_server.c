#include "sys_server.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/base64.h"
#include "mbedtls/ecp.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"

#define BEREICH "ssh"

static sys_server_t s_server[SYS_SERVER_MAX];
static int s_anzahl = -1;

/* Nur der LVGL-Task ruft das auf, deshalb ohne Sperre. Der SSH-Task bekommt eine Kopie. */
static void laden(void)
{
    if (s_anzahl >= 0) return;
    s_anzahl = 0;
    nvs_handle_t h;
    if (nvs_open(BEREICH, NVS_READONLY, &h) != ESP_OK) return;
    size_t n = sizeof s_server;
    if (nvs_get_blob(h, "server", s_server, &n) == ESP_OK && n % sizeof *s_server == 0) s_anzahl = n / sizeof *s_server;
    nvs_close(h);
}

static bool sichern(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(BEREICH, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = s_anzahl ? nvs_set_blob(h, "server", s_server, s_anzahl * sizeof *s_server) : nvs_erase_key(h, "server");
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) ESP_LOGE("server", "nicht gespeichert: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

int sys_server_anzahl(void)
{
    laden();
    return s_anzahl;
}

bool sys_server(int nr, sys_server_t *z)
{
    laden();
    if (nr < 0 || nr >= s_anzahl) return false;
    *z = s_server[nr];
    return true;
}

bool sys_server_setzen(int nr, const sys_server_t *s)
{
    laden();
    if (nr < 0 || nr > s_anzahl || nr >= SYS_SERVER_MAX) return false;
    s_server[nr] = *s;
    if (s->anmeldung != SYS_ANMELDUNG_PASSWORT) mbedtls_platform_zeroize(s_server[nr].passwort, sizeof s->passwort);
    if (nr == s_anzahl) s_anzahl++;
    return sichern();
}

void sys_server_loeschen(int nr)
{
    laden();
    if (nr < 0 || nr >= s_anzahl) return;
    memmove(&s_server[nr], &s_server[nr + 1], (s_anzahl - nr - 1) * sizeof *s_server);
    mbedtls_platform_zeroize(&s_server[--s_anzahl], sizeof *s_server);
    sichern();
}

/* ---- Eigener Schlüssel: ECDSA mit P-256, das versteht jeder heutige Server ---- */

static int zufall(void *egal, unsigned char *z, size_t n)
{
    esp_fill_random(z, n);
    return 0;
}

size_t sys_schluessel_pem(char *z, size_t platz)
{
    nvs_handle_t h;
    z[0] = 0;
    if (nvs_open(BEREICH, NVS_READONLY, &h) != ESP_OK) return 0;
    size_t n = platz;
    if (nvs_get_str(h, "schluessel", z, &n) != ESP_OK) z[0] = 0;
    nvs_close(h);
    return strlen(z);
}

static int feld(uint8_t *z, const void *daten, int n)
{
    z[0] = z[1] = 0;
    z[2] = n >> 8;
    z[3] = n;
    memcpy(z + 4, daten, n);
    return n + 4;
}

void sys_schluessel_zeile(char *z, size_t platz)
{
    char pem[SYS_SCHLUESSEL_PEM];
    uint8_t der[120], b[120];
    z[0] = 0;
    const size_t l = sys_schluessel_pem(pem, sizeof pem);
    if (!l) return;
    mbedtls_pk_context k;
    mbedtls_pk_init(&k);
    if (!mbedtls_pk_parse_key(&k, (uint8_t *)pem, l + 1, NULL, 0, zufall, NULL)) {
        /* Der Punkt steht am Ende der DER-Fassung, und die steht am Ende des Puffers */
        if (mbedtls_pk_write_pubkey_der(&k, der, sizeof der) > 65) {
            size_t o;
            int n = feld(b, "ecdsa-sha2-nistp256", 19);
            n += feld(b + n, "nistp256", 8);
            n += feld(b + n, der + sizeof der - 65, 65);
            const int v = snprintf(z, platz, "ecdsa-sha2-nistp256 ");
            if (mbedtls_base64_encode((uint8_t *)z + v, platz - v, &o, b, n)) z[0] = 0;
            else snprintf(z + v + o, platz - v - o, " satinos");
        }
    }
    mbedtls_pk_free(&k);
    mbedtls_platform_zeroize(pem, sizeof pem);
}

bool sys_schluessel_neu(void)
{
    char pem[SYS_SCHLUESSEL_PEM];
    mbedtls_pk_context k;
    mbedtls_pk_init(&k);
    int r = mbedtls_pk_setup(&k, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (!r) r = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(k), zufall, NULL);
    if (!r) r = mbedtls_pk_write_key_pem(&k, (uint8_t *)pem, sizeof pem);
    mbedtls_pk_free(&k);
    nvs_handle_t h;
    esp_err_t err = r ? ESP_FAIL : nvs_open(BEREICH, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_str(h, "schluessel", pem);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    mbedtls_platform_zeroize(pem, sizeof pem);
    if (err != ESP_OK) ESP_LOGE("server", "kein Schlüssel: %d, %s", r, esp_err_to_name(err));
    return err == ESP_OK;
}

void sys_abdruck_text(const uint8_t a[32], char z[52])
{
    size_t o;
    memcpy(z, "SHA256:", 7);
    mbedtls_base64_encode((uint8_t *)z + 7, 45, &o, a, 32);
    while (o && z[6 + o] == '=') o--;
    z[7 + o] = 0;
}
