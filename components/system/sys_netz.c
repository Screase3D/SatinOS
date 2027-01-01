#include "sys_netz.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/etharp.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "ping/ping_sock.h"

const sys_port_t SYS_PORT_LISTE[SYS_PORTE] = {
    { 21, "FTP" }, { 22, "SSH" }, { 23, "Telnet" }, { 53, "DNS" }, { 80, "HTTP" }, { 139, "NetBIOS" }, { 443, "HTTPS" },
    { 445, "SMB" }, { 1883, "MQTT" }, { 3000, "Web 3000" }, { 3389, "RDP" }, { 5000, "Web 5000" }, { 5900, "VNC" },
    { 8006, "Proxmox" }, { 8080, "Web 8080" }, { 9100, "Drucker" },
};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* ---- Ping ---- */

static sys_ping_t s_ping;
static esp_ping_handle_t s_sitzung;
static volatile bool s_ping_stopp;

static void ping_wert(int ms)
{
    taskENTER_CRITICAL(&s_mux);
    if (s_ping.anzahl < 32) {
        s_ping.ms[s_ping.anzahl++] = ms;
    } else { /* läuft durch */
        memmove(&s_ping.ms[0], &s_ping.ms[1], 31 * sizeof(int));
        s_ping.ms[31] = ms;
    }
    taskEXIT_CRITICAL(&s_mux);
}

static void ping_da(esp_ping_handle_t h, void *arg)
{
    uint32_t ms = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &ms, sizeof ms);
    ping_wert(ms);
}

static void ping_weg(esp_ping_handle_t h, void *arg) { ping_wert(-1); }

static void ping_ende(esp_ping_handle_t h, void *arg) { xTaskNotifyGive((TaskHandle_t)arg); }

static void ping_task(void *arg)
{
    const struct addrinfo wunsch = { .ai_family = AF_INET, .ai_socktype = SOCK_RAW };
    struct addrinfo *r = NULL;
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.count = (uint32_t)(uintptr_t)arg;
    if (getaddrinfo(s_ping.ziel, NULL, &wunsch, &r) || !r) {
        strlcpy(s_ping.fehler, "Name nicht gefunden", sizeof s_ping.fehler);
    } else {
        const struct in_addr a = ((struct sockaddr_in *)r->ai_addr)->sin_addr;
        inet_ntoa_r(a, s_ping.ip, sizeof s_ping.ip);
        inet_addr_to_ip4addr(ip_2_ip4(&cfg.target_addr), &a);
        IP_SET_TYPE(&cfg.target_addr, IPADDR_TYPE_V4);
        const esp_ping_callbacks_t cb = { .cb_args = xTaskGetCurrentTaskHandle(), .on_ping_success = ping_da,
                                          .on_ping_timeout = ping_weg, .on_ping_end = ping_ende };
        cfg.task_stack_size = 4096;
        if (esp_ping_new_session(&cfg, &cb, &s_sitzung) == ESP_OK && esp_ping_start(s_sitzung) == ESP_OK) {
            while (!ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100))) {
                if (s_ping_stopp) esp_ping_stop(s_sitzung);
            }
            esp_ping_delete_session(s_sitzung);
        } else {
            strlcpy(s_ping.fehler, "Ping startet nicht", sizeof s_ping.fehler);
        }
    }
    if (r) freeaddrinfo(r);
    s_ping.laeuft = false;
    vTaskDelete(NULL);
}

void sys_ping_start(const char *ziel, int versuche)
{
    if (s_ping.laeuft) return;
    memset(&s_ping, 0, sizeof s_ping);
    strlcpy(s_ping.ziel, ziel, sizeof s_ping.ziel);
    s_ping_stopp = false;
    s_ping.laeuft = true;
    if (xTaskCreate(ping_task, "ping", 4096, (void *)(uintptr_t)versuche, 3, NULL) != pdPASS) s_ping.laeuft = false;
}

void sys_ping_stopp(void) { s_ping_stopp = true; }

void sys_ping_stand(sys_ping_t *ziel)
{
    taskENTER_CRITICAL(&s_mux);
    *ziel = s_ping;
    taskEXIT_CRITICAL(&s_mux);
}

/* ---- Geräte im Netz suchen: ARP-Anfragen in kleinen Gruppen, weil die Tabelle von lwIP nur zehn Plätze hat ---- */

#define GRUPPE 8
static sys_scan_t *s_scan;
static uint32_t s_gruppe[GRUPPE]; /* in Netzreihenfolge */
static struct eth_addr s_gefunden[GRUPPE];
static bool s_da[GRUPPE];

static struct netif *netz(void)
{
    esp_netif_t *n = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    return n ? esp_netif_get_netif_impl(n) : NULL;
}

static esp_err_t arp_fragen(void *arg)
{
    struct netif *n = netz();
    for (int i = 0; n && i < GRUPPE; i++) {
        const ip4_addr_t ip = { .addr = s_gruppe[i] };
        if (ip.addr && !s_da[i]) etharp_request(n, &ip);
    }
    return ESP_OK;
}

static esp_err_t arp_lesen(void *arg)
{
    struct netif *n = netz();
    for (int i = 0; n && i < GRUPPE; i++) {
        const ip4_addr_t ip = { .addr = s_gruppe[i] };
        const ip4_addr_t *egal;
        struct eth_addr *mac;
        if (ip.addr && !s_da[i] && etharp_find_addr(n, &ip, &mac, &egal) >= 0) {
            s_gefunden[i] = *mac;
            s_da[i] = true;
        }
    }
    return ESP_OK;
}

static void scan_task(void *arg)
{
    esp_netif_ip_info_t info;
    esp_netif_t *n = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (n && esp_netif_get_ip_info(n, &info) == ESP_OK && info.ip.addr) {
        const uint32_t ich = ntohl(info.ip.addr), basis = ich & 0xFFFFFF00; /* auch in großen Netzen nur das eigene /24 */
        for (int h = 1; h < 255; h += GRUPPE) {
            memset(s_da, 0, sizeof s_da);
            for (int i = 0; i < GRUPPE; i++) s_gruppe[i] = h + i < 255 && basis + h + i != ich ? htonl(basis + h + i) : 0;
            for (int runde = 0; runde < 2; runde++) {
                esp_netif_tcpip_exec(arp_fragen, NULL);
                vTaskDelay(pdMS_TO_TICKS(120));
                esp_netif_tcpip_exec(arp_lesen, NULL);
            }
            taskENTER_CRITICAL(&s_mux);
            for (int i = 0; i < GRUPPE; i++) {
                if (!s_da[i] || s_scan->anzahl == 254) continue;
                sys_geraet_t *g = &s_scan->geraete[s_scan->anzahl++];
                memcpy(g->ip, &s_gruppe[i], 4);
                memcpy(g->mac, s_gefunden[i].addr, 6);
            }
            s_scan->prozent = h * 100 / 254;
            taskEXIT_CRITICAL(&s_mux);
        }
    }
    s_scan->laeuft = false;
    vTaskDelete(NULL);
}

void sys_scan_start(void)
{
    if (!s_scan) s_scan = calloc(1, sizeof *s_scan);
    if (!s_scan || s_scan->laeuft) return;
    memset(s_scan, 0, sizeof *s_scan);
    s_scan->laeuft = true;
    if (xTaskCreate(scan_task, "scan", 3584, NULL, 3, NULL) != pdPASS) s_scan->laeuft = false;
}

void sys_scan_stand(sys_scan_t *ziel)
{
    if (!s_scan) {
        memset(ziel, 0, sizeof *ziel);
        return;
    }
    taskENTER_CRITICAL(&s_mux);
    *ziel = *s_scan;
    taskEXIT_CRITICAL(&s_mux);
}

/* ---- Ports: alle Verbindungen gleichzeitig öffnen und eine gute Sekunde warten ---- */

static volatile bool s_porte_laeuft;
static volatile uint32_t s_porte;
static struct in_addr s_porte_ziel;

static void porte_task(void *arg)
{
    /* lwIP hat nur wenige Sockets, deshalb in Gruppen */
    for (int a = 0; a < SYS_PORTE; a += 4) {
        int s[4], hoechster = -1;
        fd_set schreiben;
        FD_ZERO(&schreiben);
        for (int i = 0; i < 4; i++) {
            s[i] = socket(AF_INET, SOCK_STREAM, 0);
            if (s[i] < 0) continue;
            fcntl(s[i], F_SETFL, fcntl(s[i], F_GETFL, 0) | O_NONBLOCK);
            const struct sockaddr_in z = { .sin_family = AF_INET, .sin_port = htons(SYS_PORT_LISTE[a + i].port), .sin_addr = s_porte_ziel };
            if (connect(s[i], (const struct sockaddr *)&z, sizeof z) < 0 && errno != EINPROGRESS) {
                close(s[i]);
                s[i] = -1;
                continue;
            }
            FD_SET(s[i], &schreiben);
            if (s[i] > hoechster) hoechster = s[i];
        }
        vTaskDelay(pdMS_TO_TICKS(700));
        struct timeval kurz = { .tv_usec = 10000 };
        if (hoechster >= 0 && select(hoechster + 1, NULL, &schreiben, NULL, &kurz) > 0) {
            for (int i = 0; i < 4; i++) {
                int fehler = 1;
                socklen_t l = sizeof fehler;
                if (s[i] >= 0 && FD_ISSET(s[i], &schreiben) && !getsockopt(s[i], SOL_SOCKET, SO_ERROR, &fehler, &l) && !fehler) {
                    s_porte |= 1u << (a + i);
                }
            }
        }
        for (int i = 0; i < 4; i++) if (s[i] >= 0) close(s[i]);
    }
    s_porte_laeuft = false;
    vTaskDelete(NULL);
}

void sys_porte_start(const uint8_t ip[4])
{
    if (s_porte_laeuft) return;
    memcpy(&s_porte_ziel.s_addr, ip, 4);
    s_porte = 0;
    s_porte_laeuft = true;
    if (xTaskCreate(porte_task, "ports", 4096, NULL, 3, NULL) != pdPASS) s_porte_laeuft = false;
}

bool sys_porte_stand(uint32_t *offen)
{
    *offen = s_porte;
    return s_porte_laeuft;
}

bool sys_wecken(const uint8_t mac[6])
{
    uint8_t p[102];
    memset(p, 0xFF, 6);
    for (int i = 0; i < 16; i++) memcpy(p + 6 + i * 6, mac, 6);
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return false;
    const int an = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &an, sizeof an);
    const struct sockaddr_in z = { .sin_family = AF_INET, .sin_port = htons(9), .sin_addr.s_addr = htonl(INADDR_BROADCAST) };
    const bool ok = sendto(s, p, sizeof p, 0, (const struct sockaddr *)&z, sizeof z) == sizeof p;
    close(s);
    return ok;
}
