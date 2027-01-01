#include "sys_web.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#include "board.h"
#include "driver/jpeg_encode.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sys_info.h"
#include "sys_protokoll.h"
#include "sys_speicher.h"
#include "sys_update.h"
#include "sys_werte.h"
#include "sys_wlan.h"

#define PFAD 360
#define GAESTE 4
#define STUECK (16 * 1024)
#define RUHE_MIN 30

static const char *TAG = "web";
extern const char index_html_start[] asm("_binary_index_html_start");

static volatile bool s_an;
static httpd_handle_t s_server;
static char s_code[7], s_schluessel[GAESTE][33]; /* leer: Platz ist frei */
static int s_naechster, s_falsch;
static int64_t s_gesperrt_bis, s_zuletzt;
static sys_web_bedienung_t s_b;
static uint8_t *s_puffer; /* STUECK Byte, nur vom Server-Task benutzt */

static int64_t sekunden(void) { return esp_timer_get_time() / 1000000; }

/* ---- Anmeldung ---- */

static void neuer_code(void)
{
    snprintf(s_code, sizeof s_code, "%06lu", (unsigned long)(esp_random() % 1000000));
    memset(s_schluessel, 0, sizeof s_schluessel);
    s_falsch = 0;
    s_gesperrt_bis = 0;
}

static bool erlaubt(httpd_req_t *r)
{
    char k[33];
    size_t n = sizeof k;
    bool ja = false;
    if (httpd_req_get_cookie_val(r, "satinos", k, &n) == ESP_OK && strlen(k) == 32) {
        for (int i = 0; i < GAESTE; i++) ja |= !strcmp(k, s_schluessel[i]);
    }
    if (ja) s_zuletzt = sekunden();
    else httpd_resp_send_custom_err(r, "401 Unauthorized", "Bitte anmelden");
    return ja;
}

static esp_err_t ok(httpd_req_t *r, bool gut, const char *fehler)
{
    if (gut) return httpd_resp_sendstr(r, "ok");
    return httpd_resp_send_custom_err(r, "409 Conflict", fehler);
}

static int koerper(httpd_req_t *r, char *z, size_t platz)
{
    size_t n = 0;
    while (n < r->content_len && n < platz - 1) {
        const int k = httpd_req_recv(r, z + n, MIN(platz - 1 - n, r->content_len - n));
        if (k <= 0) break;
        n += k;
    }
    z[n] = 0;
    return n;
}

static esp_err_t anmelden(httpd_req_t *r)
{
    char t[16], z[120];
    if (sekunden() < s_gesperrt_bis) return httpd_resp_send_custom_err(r, "429 Too Many Requests", "Zu viele Versuche, kurz warten");
    koerper(r, t, sizeof t);
    if (strcmp(t, s_code)) {
        if (++s_falsch % 5 == 0) s_gesperrt_bis = sekunden() + 60;
        return httpd_resp_send_custom_err(r, "403 Forbidden", "Der Code stimmt nicht");
    }
    s_falsch = 0;
    char *k = s_schluessel[s_naechster];
    s_naechster = (s_naechster + 1) % GAESTE;
    for (int i = 0; i < 4; i++) snprintf(k + i * 8, 9, "%08lx", (unsigned long)esp_random());
    snprintf(z, sizeof z, "satinos=%s; Path=/; HttpOnly; SameSite=Strict", k);
    httpd_resp_set_hdr(r, "Set-Cookie", z);
    s_zuletzt = sekunden();
    ESP_LOGI(TAG, "Browser angemeldet");
    return httpd_resp_sendstr(r, "ok");
}

/* ---- Pfade ---- */

static void entschluesseln(char *t)
{
    char *z = t;
    for (; *t; t++) {
        if (*t == '%' && isxdigit((unsigned char)t[1]) && isxdigit((unsigned char)t[2])) {
            const char h[3] = { t[1], t[2], 0 };
            *z++ = strtol(h, NULL, 16);
            t += 2;
        } else {
            *z++ = *t == '+' ? ' ' : *t;
        }
    }
    *z = 0;
}

static bool wert(httpd_req_t *r, const char *name, char *ziel, size_t platz)
{
    char frage[3 * PFAD];
    ziel[0] = 0;
    if (httpd_req_get_url_query_str(r, frage, sizeof frage) != ESP_OK || httpd_query_key_value(frage, name, ziel, platz) != ESP_OK) return false;
    entschluesseln(ziel);
    return true;
}

/* Nur unterhalb der beiden Speicher, und nie mit .. wieder heraus */
static bool pfad_gut(const char *p, bool wurzel_auch)
{
    const char *const w[] = { sys_pfad_daten(), sys_pfad_sd() };
    for (const char *c = p; *c; c++) if ((unsigned char)*c < 32 || strchr("\\:*?\"<>|", *c)) return false;
    for (const char *c = p; (c = strstr(c, "..")); c++) if ((c == p || c[-1] == '/') && (!c[2] || c[2] == '/')) return false;
    for (int i = 0; i < 2; i++) {
        const size_t n = strlen(w[i]);
        if (strncmp(p, w[i], n)) continue;
        if (!p[n]) return wurzel_auch;
        if (p[n] == '/') return p[n + 1] || wurzel_auch;
    }
    return false;
}

static bool pfad(httpd_req_t *r, char *p, bool wurzel_auch)
{
    char roh[3 * PFAD];
    if (wert(r, "p", roh, sizeof roh) && strlen(roh) < PFAD && pfad_gut(roh, wurzel_auch)) {
        strcpy(p, roh);
        return true;
    }
    httpd_resp_send_custom_err(r, "400 Bad Request", "Ungültiger Pfad");
    return false;
}

static void gemeldet(const char *p) { if (s_b.geaendert) s_b.geaendert(p); }

/* ---- Antworten ---- */

static esp_err_t seite(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(r, "Content-Security-Policy", "default-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; img-src 'self' blob: data:");
    return httpd_resp_sendstr(r, index_html_start);
}

/* Text als JSON-Zeichenkette anhängen */
static int json_text(char *z, size_t platz, const char *t)
{
    size_t n = 0;
    z[n++] = '"';
    for (; *t && n + 8 < platz; t++) {
        const unsigned char c = *t;
        if (c == '"' || c == '\\') z[n++] = '\\', z[n++] = c;
        else if (c < 32) n += snprintf(z + n, platz - n, "\\u%04x", c);
        else z[n++] = c;
    }
    z[n++] = '"';
    z[n] = 0;
    return n;
}

static esp_err_t stand(httpd_req_t *r)
{
    if (!erlaubt(r)) return ESP_OK;
    char z[600], name[40], t[80];
    int n = 0;
    sys_wert_text("name", name, 33);
    json_text(t, sizeof t, name[0] ? name : "satinos");
    n += snprintf(z + n, sizeof z - n, "{\"name\":%s,\"version\":", t);
    json_text(t, sizeof t, sys_update_version());
    n += snprintf(z + n, sizeof z - n, "%s,\"laufzeit\":%lld,\"daten\":\"%s\",\"sd\":\"%s\",\"speicher\":[", t, (long long)sekunden(), sys_pfad_daten(), sys_pfad_sd());
    for (int i = 0; i < 2; i++) {
        uint64_t belegt = 0, gesamt = 0;
        const bool da = sys_speicher_platz(i, &belegt, &gesamt);
        n += snprintf(z + n, sizeof z - n, "%s{\"da\":%s,\"belegt\":%llu,\"gesamt\":%llu}", i ? "," : "", da ? "true" : "false",
                      (unsigned long long)belegt, (unsigned long long)gesamt);
    }
    snprintf(z + n, sizeof z - n, "]}");
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, z);
}

static esp_err_t liste(httpd_req_t *r)
{
    char p[PFAD], voll[PFAD + 260];
    if (!erlaubt(r) || !pfad(r, p, true)) return ESP_OK;
    DIR *d = opendir(p);
    if (!d) return httpd_resp_send_custom_err(r, "404 Not Found", "Ordner nicht gefunden");
    httpd_resp_set_type(r, "application/json");
    char *z = (char *)s_puffer;
    int n = snprintf(z, STUECK, "[");
    bool erster = true;
    esp_err_t err = ESP_OK;
    for (struct dirent *e; err == ESP_OK && (e = readdir(d));) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "System Volume Information")) continue;
        struct stat st;
        snprintf(voll, sizeof voll, "%s/%s", p, e->d_name);
        if (stat(voll, &st)) continue;
        if (!erster) z[n++] = ',';
        erster = false;
        n += snprintf(z + n, STUECK - n, "{\"n\":");
        n += json_text(z + n, STUECK - n, e->d_name);
        n += snprintf(z + n, STUECK - n, ",\"o\":%d,\"g\":%lld,\"t\":%lld}", S_ISDIR(st.st_mode) ? 1 : 0, (long long)st.st_size, (long long)st.st_mtime);
        if (n > STUECK - 2200) {
            err = httpd_resp_send_chunk(r, z, n);
            n = 0;
        }
    }
    closedir(d);
    z[n++] = ']';
    if (err == ESP_OK) err = httpd_resp_send_chunk(r, z, n);
    return err == ESP_OK ? httpd_resp_send_chunk(r, NULL, 0) : err;
}

static const char *sorte(const char *p)
{
    static const char *const t[][2] = { { ".txt", "text/plain; charset=utf-8" }, { ".csv", "text/plain; charset=utf-8" }, { ".log", "text/plain; charset=utf-8" },
                                        { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".png", "image/png" }, { ".mp3", "audio/mpeg" }, { ".wav", "audio/wav" } };
    const char *e = strrchr(p, '.');
    for (size_t i = 0; e && i < sizeof t / sizeof *t; i++) if (!strcasecmp(e, t[i][0])) return t[i][1];
    return "application/octet-stream"; /* HTML und Ähnliches nie anzeigen, sondern nur laden lassen */
}

static esp_err_t laden(httpd_req_t *r)
{
    char p[PFAD], kopf[PFAD * 3 + 40];
    if (!erlaubt(r) || !pfad(r, p, false)) return ESP_OK;
    struct stat st;
    FILE *f = !stat(p, &st) && !S_ISDIR(st.st_mode) ? fopen(p, "rb") : NULL;
    if (!f) return httpd_resp_send_custom_err(r, "404 Not Found", "Datei nicht gefunden");
    httpd_resp_set_type(r, sorte(p));
    httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
    int n = snprintf(kopf, sizeof kopf, "attachment; filename*=UTF-8''");
    for (const char *c = strrchr(p, '/') + 1; *c && n < (int)sizeof kopf - 4; c++) {
        n += snprintf(kopf + n, sizeof kopf - n, isalnum((unsigned char)*c) || strchr("-_.", *c) ? "%c" : "%%%02X", (unsigned char)*c);
    }
    char ansehen[4];
    if (!wert(r, "ansehen", ansehen, sizeof ansehen)) httpd_resp_set_hdr(r, "Content-Disposition", kopf);
    setvbuf(f, NULL, _IONBF, 0);
    esp_err_t err = ESP_OK;
    for (size_t k; err == ESP_OK && (k = fread(s_puffer, 1, STUECK, f)) > 0;) {
        err = httpd_resp_send_chunk(r, (const char *)s_puffer, k);
        s_zuletzt = sekunden();
    }
    fclose(f);
    return err == ESP_OK ? httpd_resp_send_chunk(r, NULL, 0) : err;
}

static esp_err_t ablegen(httpd_req_t *r)
{
    char p[PFAD], neu[PFAD + 2];
    if (!erlaubt(r) || !pfad(r, p, false)) return ESP_OK;
    uint64_t belegt, gesamt;
    const bool sd = !strncmp(p, sys_pfad_sd(), strlen(sys_pfad_sd()));
    const uint64_t rest = sd ? 1024 * 1024 : 256 * 1024; /* intern brauchen auch die Apps noch Platz */
    if (!sys_speicher_platz(sd, &belegt, &gesamt) || gesamt - belegt < r->content_len + rest) return ok(r, false, "Dafür ist nicht genug Platz");
    snprintf(neu, sizeof neu, "%s~", p);
    FILE *f = fopen(neu, "wb");
    if (!f) return ok(r, false, "Lässt sich hier nicht anlegen");
    setvbuf(f, NULL, _IONBF, 0);
    size_t offen = r->content_len;
    bool gut = true;
    int leer = 0;
    while (gut && offen) {
        /* Volle Stücke schreiben, sonst wird die SD-Karte langsam */
        size_t voll = 0;
        while (voll < STUECK && offen) {
            const int k = httpd_req_recv(r, (char *)s_puffer + voll, MIN(STUECK - voll, offen));
            if (k == HTTPD_SOCK_ERR_TIMEOUT && ++leer < 4) continue;
            if (k <= 0) {
                gut = false;
                break;
            }
            leer = 0;
            voll += k;
            offen -= k;
        }
        gut = gut && fwrite(s_puffer, 1, voll, f) == voll;
        s_zuletzt = sekunden();
    }
    gut = !fclose(f) && gut;
    if (gut && rename(neu, p)) gut = !unlink(p) && !rename(neu, p);
    if (!gut) unlink(neu);
    else gemeldet(p);
    if (offen) return ESP_FAIL; /* Verbindung ist weg oder der Rest ungelesen: schließen */
    return ok(r, gut, "Schreiben hat nicht geklappt");
}

static esp_err_t loeschen(httpd_req_t *r)
{
    char p[PFAD];
    if (!erlaubt(r) || !pfad(r, p, false)) return ESP_OK;
    const bool gut = sys_datei_loeschen(p);
    gemeldet(p);
    return ok(r, gut, "Löschen hat nicht geklappt");
}

static esp_err_t ordner(httpd_req_t *r)
{
    char p[PFAD];
    if (!erlaubt(r) || !pfad(r, p, false)) return ESP_OK;
    const bool gut = !mkdir(p, 0775);
    gemeldet(p);
    return ok(r, gut, "Ordner lässt sich nicht anlegen");
}

static esp_err_t umbenennen(httpd_req_t *r)
{
    char p[PFAD], n[3 * 128], ziel[PFAD + 128];
    struct stat st;
    if (!erlaubt(r) || !pfad(r, p, false)) return ESP_OK;
    if (!wert(r, "n", n, sizeof n) || !n[0] || strlen(n) > 120 || strchr(n, '/')) return ok(r, false, "Ungültiger Name");
    snprintf(ziel, sizeof ziel, "%.*s/%s", (int)(strrchr(p, '/') - p), p, n);
    if (strlen(ziel) >= PFAD || !pfad_gut(ziel, false)) return ok(r, false, "Ungültiger Name");
    if (!stat(ziel, &st) && strcasecmp(p, ziel)) return ok(r, false, "Den Namen gibt es schon");
    const bool gut = !rename(p, ziel);
    gemeldet(ziel);
    return ok(r, gut, "Umbenennen hat nicht geklappt");
}

static esp_err_t bericht(httpd_req_t *r)
{
    if (!erlaubt(r)) return ESP_OK;
    size_t n;
    char *t = sys_bericht(&n);
    if (!t) return httpd_resp_send_500(r);
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Content-Disposition", "attachment; filename=\"SatinOS-Bericht.txt\"");
    const esp_err_t err = httpd_resp_send(r, t, n);
    free(t);
    return err;
}

/* ---- Bildschirm ---- */

static struct { uint8_t *ein, *aus; size_t aus_platz; jpeg_encoder_handle_t enc; } s_j;

static void bild_frei(void)
{
    if (s_j.enc) jpeg_del_encoder_engine(s_j.enc);
    free(s_j.ein);
    free(s_j.aus);
    memset(&s_j, 0, sizeof s_j);
}

static esp_err_t bild(httpd_req_t *r)
{
    if (!erlaubt(r)) return ESP_OK;
    const size_t roh = BOARD_LCD_WIDTH * 608 * 2; /* der Encoder arbeitet in Blöcken von 16 Zeilen */
    if (!s_j.enc) {
        size_t egal;
        const jpeg_encode_memory_alloc_cfg_t ein = { .buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER }, aus = { .buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER };
        const jpeg_encode_engine_cfg_t engine = { .timeout_ms = 500 };
        s_j.ein = jpeg_alloc_encoder_mem(roh, &ein, &egal);
        s_j.aus = jpeg_alloc_encoder_mem(512 * 1024, &aus, &s_j.aus_platz);
        if (!s_j.ein || !s_j.aus || jpeg_new_encoder_engine(&engine, &s_j.enc) != ESP_OK) {
            bild_frei();
            return httpd_resp_send_500(r);
        }
        memset(s_j.ein, 0, roh);
    }
    if (!board_lvgl_lock(1000)) return httpd_resp_send_500(r);
    memcpy(s_j.ein, board_framebuffer(), BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * 2);
    board_lvgl_unlock();
    uint32_t n = 0;
    const jpeg_encode_cfg_t cfg = { .src_type = JPEG_ENCODE_IN_FORMAT_RGB565, .sub_sample = JPEG_DOWN_SAMPLING_YUV420, .image_quality = 80,
                                    .width = BOARD_LCD_WIDTH, .height = 608 };
    if (jpeg_encoder_process(s_j.enc, &cfg, s_j.ein, roh, s_j.aus, s_j.aus_platz, &n) != ESP_OK) return httpd_resp_send_500(r);
    httpd_resp_set_type(r, "image/jpeg");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, (const char *)s_j.aus, n);
}

static esp_err_t finger(httpd_req_t *r)
{
    char x[8], y[8], d[4];
    if (!erlaubt(r)) return ESP_OK;
    if (s_b.finger && wert(r, "x", x, sizeof x) && wert(r, "y", y, sizeof y) && wert(r, "d", d, sizeof d)) s_b.finger(atoi(x), atoi(y), d[0] == '1');
    return httpd_resp_sendstr(r, "ok");
}

static esp_err_t text(httpd_req_t *r)
{
    char t[1024];
    if (!erlaubt(r)) return ESP_OK;
    koerper(r, t, sizeof t);
    if (s_b.text) s_b.text(t);
    return httpd_resp_sendstr(r, "ok");
}

/* ---- Server ---- */

static bool starten(void)
{
    static const httpd_uri_t WEGE[] = {
        { .uri = "/", .method = HTTP_GET, .handler = seite },               { .uri = "/anmelden", .method = HTTP_POST, .handler = anmelden },
        { .uri = "/stand", .method = HTTP_GET, .handler = stand },          { .uri = "/liste", .method = HTTP_GET, .handler = liste },
        { .uri = "/datei", .method = HTTP_GET, .handler = laden },          { .uri = "/datei", .method = HTTP_POST, .handler = ablegen },
        { .uri = "/loeschen", .method = HTTP_POST, .handler = loeschen },   { .uri = "/ordner", .method = HTTP_POST, .handler = ordner },
        { .uri = "/umbenennen", .method = HTTP_POST, .handler = umbenennen }, { .uri = "/bericht", .method = HTTP_GET, .handler = bericht },
        { .uri = "/bild", .method = HTTP_GET, .handler = bild },            { .uri = "/finger", .method = HTTP_POST, .handler = finger },
        { .uri = "/text", .method = HTTP_POST, .handler = text },
    };
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.task_priority = 3; /* unter Ton, WLAN und Oberfläche */
    cfg.core_id = 0;
    cfg.stack_size = 12 * 1024;
    cfg.max_open_sockets = 5;
    cfg.max_uri_handlers = sizeof WEGE / sizeof *WEGE;
    cfg.max_resp_headers = 8;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = cfg.send_wait_timeout = 8;
    if (!s_puffer) s_puffer = heap_caps_malloc(STUECK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!s_puffer) s_puffer = heap_caps_malloc(STUECK, MALLOC_CAP_SPIRAM);
    if (!s_puffer || httpd_start(&s_server, &cfg) != ESP_OK) {
        s_server = NULL;
        return false;
    }
    for (size_t i = 0; i < sizeof WEGE / sizeof *WEGE; i++) httpd_register_uri_handler(s_server, &WEGE[i]);
    ESP_LOGI(TAG, "läuft");
    return true;
}

static void anhalten(void)
{
    if (s_server) httpd_stop(s_server);
    s_server = NULL;
    bild_frei();
    free(s_puffer);
    s_puffer = NULL;
}

static void aufgabe(void *arg)
{
    for (;;) {
        sys_wlan_stand_t w;
        sys_wlan_stand(&w);
        const bool netz = w.zustand == SYS_WLAN_VERBUNDEN;
        if (s_an && !sys_wert("web_immer", 0) && sekunden() - s_zuletzt > RUHE_MIN * 60) s_an = false;
        if (s_an && netz && !s_server) starten();
        if (!s_an && s_server) anhalten(); /* bei kurzem WLAN-Ausfall läuft er weiter */
        if (!s_an && !s_server) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        else ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
    }
}

static TaskHandle_t s_aufgabe;

void sys_web_start(void)
{
    neuer_code();
    if (sys_wert("web_immer", 0)) s_an = true;
    xTaskCreatePinnedToCore(aufgabe, "web", 4096, NULL, 2, &s_aufgabe, 0);
}

void sys_web_schalten(bool an)
{
    if (an && !s_an) neuer_code();
    s_zuletzt = sekunden();
    s_an = an;
    if (s_aufgabe) xTaskNotifyGive(s_aufgabe);
}

void sys_web_abmelden(void) { neuer_code(); }
void sys_web_bedienung(const sys_web_bedienung_t *b) { s_b = *b; }

void sys_web_stand(sys_web_stand_t *z)
{
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    *z = (sys_web_stand_t){ .an = s_an, .laeuft = s_server && w.zustand == SYS_WLAN_VERBUNDEN };
    if (z->laeuft) snprintf(z->adresse, sizeof z->adresse, "http://%s", w.ip);
    strlcpy(z->code, s_code, sizeof z->code);
    for (int i = 0; i < GAESTE; i++) z->angemeldet += s_schluessel[i][0] != 0;
    if (s_an && !sys_wert("web_immer", 0)) z->rest_min = MAX(1, RUHE_MIN - (int)((sekunden() - s_zuletzt) / 60));
}
