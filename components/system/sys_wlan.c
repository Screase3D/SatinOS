#include "sys_wlan.h"

#include <stdlib.h>
#include <string.h>
#include <sys/param.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sys_werte.h"
#include "sys_zeit.h"

#define MAX_NETZE   24
#define MAX_BEKANNT 8
#define MAX_PUNKTE  40
#define FUNK_FRIST_MS 15000

static const char *TAG = "wlan";

typedef struct {
    char name[33];
    char passwort[65];
} bekannt_t;

typedef enum { A_SUCHEN, A_VERBINDEN, A_VERGESSEN, A_SCHALTEN, A_GETRENNT, A_IP, A_SUCHE_FERTIG } art_t;
typedef struct {
    art_t art;
    int wert;
    bool mit_passwort;
    bekannt_t netz;
} auftrag_t;

static QueueHandle_t s_auftraege;
static SemaphoreHandle_t s_sperre; /* schützt alles, was andere Tasks lesen */
static sys_wlan_stand_t s_stand;
static sys_wlan_netz_t s_netze[MAX_NETZE];
static int s_anzahl;
static sys_wlan_punkt_t s_punkte[MAX_PUNKTE];
static int s_punkt_anzahl;
static bekannt_t s_bekannt[MAX_BEKANNT]; /* zuletzt benutztes zuerst */

/* Nur vom WLAN-Task benutzt */
static esp_netif_t *s_netif;
static bekannt_t s_ziel;
static int s_versuche, s_wartezeit_s;
static enum { P_NICHTS, P_ZIEL, P_AUTOMATIK } s_plan;
static int64_t s_faellig; /* ms */
static bool s_auswahl;    /* laufende Suche dient der automatischen Verbindung */

static int64_t jetzt_ms(void) { return esp_timer_get_time() / 1000; }
static void sperren(void) { xSemaphoreTake(s_sperre, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_sperre); }

static void planen(int was, int in_ms)
{
    s_plan = was;
    s_faellig = jetzt_ms() + in_ms;
}

static void zustand(sys_wlan_zustand_t z, sys_wlan_fehler_t f)
{
    sperren();
    s_stand.zustand = z;
    s_stand.fehler = f;
    if (z != SYS_WLAN_VERBUNDEN) s_stand.ip[0] = 0;
    freigeben();
}

/* ---- Bekannte Netze ---- */

static int bekannt_finden(const char *name)
{
    for (int i = 0; i < MAX_BEKANNT; i++) {
        if (s_bekannt[i].name[0] && !strcmp(s_bekannt[i].name, name)) return i;
    }
    return -1;
}

static void bekannt_laden(void)
{
    nvs_handle_t h;
    if (nvs_open("wlan", NVS_READONLY, &h) != ESP_OK) return;
    size_t n = sizeof s_bekannt;
    if (nvs_get_blob(h, "netze", s_bekannt, &n) != ESP_OK || n != sizeof s_bekannt) memset(s_bekannt, 0, sizeof s_bekannt);
    uint8_t aus = 0;
    if (nvs_get_u8(h, "aus", &aus) == ESP_OK && aus) s_stand.zustand = SYS_WLAN_AUS;
    nvs_close(h);
}

static void bekannt_sichern(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open("wlan", NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, "netze", s_bekannt, sizeof s_bekannt);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "Netze nicht gespeichert: %s", esp_err_to_name(err));
}

static void bekannt_nach_vorn(const bekannt_t *netz)
{
    const bekannt_t neu = *netz;
    sperren();
    int i = bekannt_finden(neu.name);
    const bool gleich = i == 0 && !strcmp(s_bekannt[0].passwort, neu.passwort);
    if (i < 0) i = MAX_BEKANNT - 1;
    memmove(&s_bekannt[1], &s_bekannt[0], i * sizeof *s_bekannt);
    s_bekannt[0] = neu;
    freigeben();
    if (!gleich) bekannt_sichern();
}

/* ---- Ablauf ---- */

static void verbinden_jetzt(void)
{
    s_plan = P_NICHTS;
    if (s_auswahl) esp_wifi_scan_stop();
    s_auswahl = false;
    wifi_config_t c = { 0 };
    memcpy(c.sta.ssid, s_ziel.name, strnlen(s_ziel.name, 32));
    memcpy(c.sta.password, s_ziel.passwort, strnlen(s_ziel.passwort, 64));
    c.sta.threshold.authmode = s_ziel.passwort[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    c.sta.pmf_cfg.capable = true;
    c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN; /* stärksten Zugangspunkt nehmen */
    sperren();
    strlcpy(s_stand.name, s_ziel.name, sizeof s_stand.name);
    freigeben();
    zustand(SYS_WLAN_VERBINDET, SYS_WLAN_OK);
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (err == ESP_OK) err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Verbinden: %s", esp_err_to_name(err));
        zustand(SYS_WLAN_GETRENNT, SYS_WLAN_FEHLGESCHLAGEN);
        planen(P_AUTOMATIK, 15000);
    }
}

static bool suche_starten(void)
{
    const esp_err_t err = esp_wifi_scan_start(NULL, false);
    if (err != ESP_OK) ESP_LOGW(TAG, "Suche: %s", esp_err_to_name(err));
    sperren();
    s_stand.sucht = err == ESP_OK;
    if (err != ESP_OK) s_stand.suche_nr++;
    freigeben();
    return err == ESP_OK;
}

static int nach_staerke(const void *a, const void *b)
{
    return ((const sys_wlan_netz_t *)b)->rssi - ((const sys_wlan_netz_t *)a)->rssi;
}

static const char *schutz(wifi_auth_mode_t m)
{
    switch (m) {
    case WIFI_AUTH_OPEN: return "offen";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: case WIFI_AUTH_WPA_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3";
    default: return "andere";
    }
}

static void suche_auswerten(void)
{
    uint16_t n = MAX_PUNKTE;
    wifi_ap_record_t *r = calloc(n, sizeof *r);
    if (!r || esp_wifi_scan_get_ap_records(&n, r) != ESP_OK) n = 0;
    sperren();
    s_anzahl = 0;
    s_punkt_anzahl = n; /* der Treiber liefert schon nach Stärke sortiert */
    for (int i = 0; i < n; i++) {
        s_punkte[i] = (sys_wlan_punkt_t){ .rssi = r[i].rssi, .kanal = r[i].primary, .breit = r[i].second != WIFI_SECOND_CHAN_NONE,
                                          .schutz = schutz(r[i].authmode) };
        strlcpy(s_punkte[i].name, (const char *)r[i].ssid, sizeof s_punkte[i].name);
    }
    for (int i = 0; i < n; i++) {
        const char *name = (const char *)r[i].ssid;
        if (!name[0]) continue;
        int k = 0;
        while (k < s_anzahl && strcmp(s_netze[k].name, name)) k++;
        if (k == MAX_NETZE) continue;
        if (k == s_anzahl) {
            s_netze[s_anzahl++] = (sys_wlan_netz_t){ .rssi = r[i].rssi, .offen = r[i].authmode == WIFI_AUTH_OPEN };
            strlcpy(s_netze[k].name, name, sizeof s_netze[k].name);
        } else if (r[i].rssi > s_netze[k].rssi) {
            s_netze[k].rssi = r[i].rssi;
        }
    }
    qsort(s_netze, s_anzahl, sizeof *s_netze, nach_staerke);
    s_stand.sucht = false;
    s_stand.suche_nr++;
    int bestes = -1;
    for (int i = 0; i < s_anzahl && bestes < 0; i++) bestes = bekannt_finden(s_netze[i].name);
    if (bestes < 0 && s_auswahl) {
        /* Verborgene Netze zeigt keine Suche. Deshalb reihum ein bekanntes Netz auf Verdacht versuchen. */
        static unsigned reihum;
        int alle = 0;
        while (alle < MAX_BEKANNT && s_bekannt[alle].name[0]) alle++;
        if (alle) bestes = reihum++ % alle;
    }
    if (bestes >= 0) s_ziel = s_auswahl ? s_bekannt[bestes] : s_ziel;
    const int gefunden = s_anzahl;
    freigeben();
    free(r);
    ESP_LOGI(TAG, "Suche fertig, %d Netze", gefunden);
    if (!s_auswahl) return;
    s_auswahl = false;
    if (bestes >= 0) {
        s_versuche = 0;
        verbinden_jetzt();
    } else {
        planen(P_AUTOMATIK, 60000);
    }
}

static void getrennt(int grund)
{
    const sys_wlan_zustand_t vorher = s_stand.zustand;
    if (vorher == SYS_WLAN_AUS) return;
    if (s_plan == P_ZIEL) { /* gewollt, weil ein anderes Netz gewählt wurde */
        s_faellig = jetzt_ms();
        return;
    }
    if (vorher == SYS_WLAN_VERBUNDEN) {
        ESP_LOGW(TAG, "Verbindung verloren, Grund %d", grund);
        zustand(SYS_WLAN_GETRENNT, SYS_WLAN_OK);
        planen(P_AUTOMATIK, 1000);
        return;
    }
    if (vorher != SYS_WLAN_VERBINDET) return;
    /* Der erste Versuch scheitert manchmal ohne erkennbaren Anlass */
    if (++s_versuche < 2) {
        planen(P_ZIEL, 500);
        return;
    }
    sys_wlan_fehler_t f = SYS_WLAN_FEHLGESCHLAGEN;
    if (grund == WIFI_REASON_NO_AP_FOUND) f = SYS_WLAN_NICHT_GEFUNDEN;
    if (grund == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || grund == WIFI_REASON_HANDSHAKE_TIMEOUT ||
        grund == WIFI_REASON_AUTH_FAIL || grund == WIFI_REASON_MIC_FAILURE) f = SYS_WLAN_PASSWORT_FALSCH;
    ESP_LOGW(TAG, "Verbindung gescheitert, Grund %d", grund);
    zustand(SYS_WLAN_GETRENNT, f);
    s_wartezeit_s = s_wartezeit_s ? MIN(s_wartezeit_s * 2, 120) : 15;
    planen(P_AUTOMATIK, s_wartezeit_s * 1000);
}

static void schalten(bool an)
{
    nvs_handle_t h;
    if (nvs_open("wlan", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "aus", !an);
        nvs_commit(h);
        nvs_close(h);
    }
    if (an) {
        zustand(SYS_WLAN_GETRENNT, SYS_WLAN_OK);
        esp_wifi_start();
        planen(P_AUTOMATIK, 300);
    } else {
        zustand(SYS_WLAN_AUS, SYS_WLAN_OK);
        s_plan = P_NICHTS;
        s_auswahl = false;
        esp_wifi_stop();
        sperren();
        s_stand.sucht = false;
        s_anzahl = 0;
        freigeben();
    }
}

static void ausfuehren(const auftrag_t *a)
{
    const sys_wlan_zustand_t z = s_stand.zustand;
    switch (a->art) {
    case A_SUCHEN:
        if (z == SYS_WLAN_AUS || z == SYS_WLAN_VERBINDET || s_stand.sucht) break;
        suche_starten();
        break;
    case A_VERBINDEN:
        if (z == SYS_WLAN_AUS) break;
        s_ziel = a->netz;
        if (!a->mit_passwort) {
            const int i = bekannt_finden(a->netz.name);
            if (i >= 0) s_ziel = s_bekannt[i];
        }
        s_versuche = 0;
        s_wartezeit_s = 0;
        if (z == SYS_WLAN_VERBUNDEN || z == SYS_WLAN_VERBINDET) {
            sperren();
            strlcpy(s_stand.name, s_ziel.name, sizeof s_stand.name);
            freigeben();
            zustand(SYS_WLAN_VERBINDET, SYS_WLAN_OK);
            planen(P_ZIEL, 1500); /* kommt die Trennung früher an, geht es gleich weiter */
            esp_wifi_disconnect();
        } else {
            verbinden_jetzt();
        }
        break;
    case A_VERGESSEN: {
        sperren();
        const int i = bekannt_finden(a->netz.name);
        if (i >= 0) {
            memmove(&s_bekannt[i], &s_bekannt[i + 1], (MAX_BEKANNT - 1 - i) * sizeof *s_bekannt);
            memset(&s_bekannt[MAX_BEKANNT - 1], 0, sizeof *s_bekannt);
        }
        freigeben();
        if (i >= 0) bekannt_sichern();
        if (!strcmp(s_stand.name, a->netz.name) && (z == SYS_WLAN_VERBUNDEN || z == SYS_WLAN_VERBINDET)) {
            zustand(SYS_WLAN_GETRENNT, SYS_WLAN_OK);
            esp_wifi_disconnect();
            planen(P_AUTOMATIK, 1500);
        }
        break;
    }
    case A_SCHALTEN:
        if ((z != SYS_WLAN_AUS) != (bool)a->wert) schalten(a->wert);
        break;
    case A_GETRENNT:
        getrennt(a->wert);
        break;
    case A_IP:
        if (z != SYS_WLAN_VERBINDET) break;
        sperren();
        esp_ip4addr_ntoa(&(esp_ip4_addr_t){ .addr = (uint32_t)a->wert }, s_stand.ip, sizeof s_stand.ip);
        s_stand.zustand = SYS_WLAN_VERBUNDEN;
        s_stand.fehler = SYS_WLAN_OK;
        freigeben();
        s_plan = P_NICHTS;
        s_wartezeit_s = 0;
        bekannt_nach_vorn(&s_ziel);
        ESP_LOGI(TAG, "verbunden"); /* Name und Adresse gehören nicht ins Log */
        sys_zeit_holen();
        break;
    case A_SUCHE_FERTIG:
        suche_auswerten();
        break;
    }
}

static void faellig(void)
{
    const int was = s_plan;
    s_plan = P_NICHTS;
    if (was == P_ZIEL) verbinden_jetzt();
    if (was == P_AUTOMATIK && s_stand.zustand == SYS_WLAN_GETRENNT && sys_wlan_hat_bekannte()) {
        s_auswahl = true;
        if (!s_stand.sucht && !suche_starten()) {
            s_auswahl = false;
            planen(P_AUTOMATIK, 5000);
        }
    }
}

/* Ereignisse kommen aus dem Ereignis-Task und werden nur weitergereicht */
static void ereignis(void *arg, esp_event_base_t quelle, int32_t id, void *daten)
{
    auftrag_t a = { 0 };
    if (quelle == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        a.art = A_GETRENNT;
        a.wert = ((wifi_event_sta_disconnected_t *)daten)->reason;
    } else if (quelle == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        a.art = A_SUCHE_FERTIG;
    } else if (quelle == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        a.art = A_IP;
        a.wert = (int)((ip_event_got_ip_t *)daten)->ip_info.ip.addr;
    } else {
        return;
    }
    xQueueSend(s_auftraege, &a, pdMS_TO_TICKS(1000));
}

static esp_err_t funk_starten(void)
{
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    s_netif = esp_netif_create_default_wifi_sta();
    if (!s_netif) return ESP_ERR_NO_MEM;
    char name[33];
    sys_wert_text("name", name, sizeof name);
    esp_netif_set_hostname(s_netif, name[0] ? name : "satinos");
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, ereignis, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ereignis, NULL);
    const wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    /* Zugangsdaten verwaltet SatinOS selbst, der C6 soll nichts speichern */
    if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    return err;
}

static void aufgabe(void *arg)
{
    const bool aus = s_stand.zustand == SYS_WLAN_AUS;
    esp_err_t err = funk_starten();
    if (err == ESP_OK && !aus) err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Funkchip: %s", esp_err_to_name(err));
        zustand(SYS_WLAN_KEIN_FUNK, SYS_WLAN_OK);
        vTaskDelete(NULL);
        return;
    }
    if (!aus) {
        zustand(SYS_WLAN_GETRENNT, SYS_WLAN_OK);
        planen(P_AUTOMATIK, 0);
    }
    ESP_LOGI(TAG, "Funkchip bereit");
    for (;;) {
        auftrag_t a;
        int64_t warten = 5000;
        if (s_plan != P_NICHTS) warten = MAX(0, MIN(warten, s_faellig - jetzt_ms()));
        if (xQueueReceive(s_auftraege, &a, pdMS_TO_TICKS(warten))) {
            ausfuehren(&a);
            memset(&a, 0, sizeof a);
        } else if (s_plan == P_NICHTS && s_stand.zustand == SYS_WLAN_VERBUNDEN) {
            int rssi;
            if (esp_wifi_sta_get_rssi(&rssi) == ESP_OK) {
                sperren();
                s_stand.rssi = rssi;
                freigeben();
            }
        }
        if (s_plan != P_NICHTS && jetzt_ms() >= s_faellig) faellig();
    }
}

/* ---- Aufrufe aus anderen Tasks ---- */

void sys_wlan_start(void)
{
    s_sperre = xSemaphoreCreateMutex();
    s_auftraege = xQueueCreate(8, sizeof(auftrag_t));
    if (!s_sperre || !s_auftraege) abort();
    bekannt_laden();
    xTaskCreate(aufgabe, "wlan", 6144, NULL, 4, NULL);
}

static void senden(auftrag_t a, const char *name, const char *passwort)
{
    if (name) strlcpy(a.netz.name, name, sizeof a.netz.name);
    if (passwort) strlcpy(a.netz.passwort, passwort, sizeof a.netz.passwort);
    a.mit_passwort = passwort != NULL;
    if (!xQueueSend(s_auftraege, &a, 0)) ESP_LOGW(TAG, "Auftrag verworfen");
}

void sys_wlan_suchen(void) { senden((auftrag_t){ .art = A_SUCHEN }, NULL, NULL); }
void sys_wlan_verbinden(const char *name, const char *passwort) { senden((auftrag_t){ .art = A_VERBINDEN }, name, passwort); }
void sys_wlan_vergessen(const char *name) { senden((auftrag_t){ .art = A_VERGESSEN }, name, NULL); }
void sys_wlan_schalten(bool an) { senden((auftrag_t){ .art = A_SCHALTEN, .wert = an }, NULL, NULL); }

bool sys_wlan_passwort(const char *name, char ziel[65])
{
    sperren();
    const int i = bekannt_finden(name);
    strlcpy(ziel, i < 0 ? "" : s_bekannt[i].passwort, 65);
    freigeben();
    return i >= 0;
}

void sys_wlan_stand(sys_wlan_stand_t *ziel)
{
    sperren();
    *ziel = s_stand;
    freigeben();
    /* Ein toter Funkchip meldet sich nicht ab, er antwortet nur nie */
    if (ziel->zustand == SYS_WLAN_STARTET && jetzt_ms() > FUNK_FRIST_MS) ziel->zustand = SYS_WLAN_KEIN_FUNK;
}

int sys_wlan_netze(sys_wlan_netz_t *ziel, int platz)
{
    sperren();
    const int n = s_anzahl < platz ? s_anzahl : platz;
    memcpy(ziel, s_netze, n * sizeof *ziel);
    for (int i = 0; i < n; i++) ziel[i].bekannt = bekannt_finden(ziel[i].name) >= 0;
    freigeben();
    return n;
}

int sys_wlan_punkte(sys_wlan_punkt_t *ziel, int platz)
{
    sperren();
    const int n = s_punkt_anzahl < platz ? s_punkt_anzahl : platz;
    memcpy(ziel, s_punkte, n * sizeof *ziel);
    freigeben();
    return n;
}

bool sys_wlan_hat_bekannte(void)
{
    sperren();
    const bool ja = s_bekannt[0].name[0];
    freigeben();
    return ja;
}

int sys_wlan_bekannte(char ziel[SYS_WLAN_BEKANNTE][33])
{
    int n = 0;
    sperren();
    for (int i = 0; i < MAX_BEKANNT && n < SYS_WLAN_BEKANNTE; i++) {
        if (s_bekannt[i].name[0]) strlcpy(ziel[n++], s_bekannt[i].name, 33);
    }
    freigeben();
    return n;
}
