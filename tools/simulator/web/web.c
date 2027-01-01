/* Der Browserzugriff am PC: dieselbe Datei wie in der Firmware hinter einem kleinen HTTP-Ersatz.
 * Aufruf: bau/web <Port>. Der Ordner fs/ steht für das Gerät, der Code ist immer 123456. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "esp_err.h"
#include "esp_http_server.h"
#include "../../../components/system/sys_web.c"

static httpd_uri_t s_wege[32];
static int s_weg_anzahl, s_port = 8088;
static void alles(int fd, const char *t, size_t n) { while (n) { ssize_t k = send(fd, t, n, MSG_NOSIGNAL); if (k <= 0) return; t += k; n -= k; } }
static void kopf(httpd_req_t *r, ssize_t n)
{
    char z[8192];
    int k = snprintf(z, sizeof z, "HTTP/1.1 %s\r\nContent-Type: %s\r\n%sConnection: close\r\n", r->status, r->typ, r->felder);
    k += n >= 0 ? snprintf(z + k, sizeof z - k, "Content-Length: %zd\r\n\r\n", n) : snprintf(z + k, sizeof z - k, "Transfer-Encoding: chunked\r\n\r\n");
    alles(r->fd, z, k);
    r->gesendet = true;
}
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u) { s_wege[s_weg_anzahl++] = *u; return 0; }
int httpd_req_recv(httpd_req_t *r, char *z, size_t n) { if (r->rest_n) { n = MIN(n, (size_t)r->rest_n); memcpy(z, r->rest, n); r->rest += n; r->rest_n -= n; return n; } return recv(r->fd, z, n, 0); }
esp_err_t httpd_req_get_cookie_val(httpd_req_t *r, const char *name, char *z, size_t *n)
{
    char such[40]; snprintf(such, sizeof such, "%s=", name);
    const char *c = strcasestr(r->kopf, "\r\nCookie:"); c = c ? strstr(c, such) : NULL;
    if (!c) return ESP_FAIL;
    c += strlen(such); size_t k = strcspn(c, ";\r\n"); if (k >= *n) return ESP_FAIL; memcpy(z, c, k); z[k] = 0; return 0;
}
esp_err_t httpd_req_get_url_query_str(httpd_req_t *r, char *z, size_t n) { const char *q = strchr(r->uri, '?'); if (!q || strlen(q) > n) return ESP_FAIL; strcpy(z, q + 1); return 0; }
esp_err_t httpd_query_key_value(const char *q, const char *k, char *z, size_t n)
{
    for (size_t l = strlen(k); q && *q; q = strchr(q, '&'), q = q ? q + 1 : NULL) if (!strncmp(q, k, l) && q[l] == '=') { size_t w = strcspn(q + l + 1, "&"); if (w >= n) return ESP_FAIL; memcpy(z, q + l + 1, w); z[w] = 0; return 0; }
    return ESP_FAIL;
}
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *t) { strcpy(r->typ, t); return 0; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *f, const char *w) { snprintf(r->felder + strlen(r->felder), sizeof r->felder - strlen(r->felder), "%s: %s\r\n", f, w); return 0; }
esp_err_t httpd_resp_send(httpd_req_t *r, const char *t, ssize_t n) { kopf(r, n); alles(r->fd, t, n); return 0; }
esp_err_t httpd_resp_sendstr(httpd_req_t *r, const char *t) { return httpd_resp_send(r, t, strlen(t)); }
esp_err_t httpd_resp_send_custom_err(httpd_req_t *r, const char *s, const char *t) { strcpy(r->status, s); strcpy(r->typ, "text/plain; charset=utf-8"); return httpd_resp_sendstr(r, t); }
esp_err_t httpd_resp_send_500(httpd_req_t *r) { return httpd_resp_send_custom_err(r, "500 Internal Server Error", "Fehler"); }
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *t, ssize_t n)
{
    if (!r->stueckweise) kopf(r, -1);
    r->stueckweise = true;
    char z[20]; alles(r->fd, z, sprintf(z, "%zx\r\n", n)); if (n) alles(r->fd, t, n); alles(r->fd, "\r\n", 2); return 0;
}
static void bedienen(int fd)
{
    static httpd_req_t r; memset(&r, 0, sizeof r); r.fd = fd; strcpy(r.status, "200 OK"); strcpy(r.typ, "text/html");
    int n = 0; char *ende = NULL;
    while (!ende && n < (int)sizeof r.kopf - 1) { int k = recv(fd, r.kopf + n, sizeof r.kopf - 1 - n, 0); if (k <= 0) return; n += k; r.kopf[n] = 0; ende = strstr(r.kopf, "\r\n\r\n"); }
    char m[8]; if (!ende || sscanf(r.kopf, "%7s %4095s", m, r.uri) != 2) return;
    r.method = !strcmp(m, "POST"); r.rest = ende + 4; r.rest_n = n - (r.rest - r.kopf);
    const char *l = strcasestr(r.kopf, "\r\nContent-Length:"); if (l && l < ende) r.content_len = atoll(l + 17);
    const size_t wl = strcspn(r.uri, "?");
    for (int i = 0; i < s_weg_anzahl; i++) if (strlen(s_wege[i].uri) == wl && !strncmp(s_wege[i].uri, r.uri, wl) && s_wege[i].method == r.method) { s_wege[i].handler(&r); return; }
    httpd_resp_send_custom_err(&r, "404 Not Found", "fehlt");
}
static void *horchen(void *arg)
{
    int s = socket(AF_INET, SOCK_STREAM, 0), an = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &an, sizeof an);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(s_port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 20)) { perror("bind"); exit(1); }
    printf("bereit\n"); fflush(stdout);
    for (;;) { int c = accept(s, NULL, NULL); if (c >= 0) { bedienen(c); shutdown(c, SHUT_WR); close(c); } }
}
esp_err_t httpd_start(httpd_handle_t *h, const httpd_config_t *c) { static pthread_t t; *h = &t; return pthread_create(&t, NULL, horchen, NULL); }
esp_err_t httpd_stop(httpd_handle_t h) { return 0; }

/* Was sonst noch gebraucht wird */
int64_t esp_timer_get_time(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
bool board_lvgl_lock(int t) { return true; } void board_lvgl_unlock(void) {}
const void *board_framebuffer(void) { static uint16_t b[1024 * 608]; return b; }
esp_err_t jpeg_encoder_process(jpeg_encoder_handle_t h, const jpeg_encode_cfg_t *c, const uint8_t *e, size_t en, uint8_t *a, size_t an, uint32_t *n) { FILE *f = fopen("web/bild.jpg", "rb"); *n = f ? fread(a, 1, an, f) : 0; if (f) fclose(f); return *n ? 0 : 1; }
void sys_wlan_stand(sys_wlan_stand_t *z) { *z = (sys_wlan_stand_t){ .zustand = SYS_WLAN_VERBUNDEN, .ip = "127.0.0.1" }; }
int sys_wert(const char *k, int s) { return s; } void sys_wert_text(const char *k, char *z, size_t n) { strlcpy(z, "schreibtisch", n); }
const char *sys_update_version(void) { return "0.3.0-test"; }
const char *sys_pfad_daten(void) { return "fs/daten"; } const char *sys_pfad_sd(void) { return "fs/sd"; }
bool sys_speicher_platz(bool sd, uint64_t *b, uint64_t *g) { *g = sd ? 31900000000 : 3932160; *b = sd ? 9100000000 : 524288; return true; }
bool sys_sd_da(void) { return true; } bool sys_daten_da(void) { return true; }
char *sys_bericht(size_t *n) { char *t = strdup("Bericht\n"); *n = strlen(t); return t; }
static void finger_(int x, int y, bool d) { printf("finger %d %d %d\n", x, y, d); fflush(stdout); } static void text_(const char *t) { printf("text [%s]\n", t); fflush(stdout); } static void geaendert_(const char *p) { printf("geaendert %s\n", p); fflush(stdout); }
int main(int c, char **v)
{
    if (c > 1) s_port = atoi(v[1]);
    neuer_code(); strcpy(s_code, "123456"); s_zuletzt = sekunden(); s_an = true;
    sys_web_bedienung(&(sys_web_bedienung_t){ finger_, text_, geaendert_ });
    if (!starten()) return 1;
    pause();
}
