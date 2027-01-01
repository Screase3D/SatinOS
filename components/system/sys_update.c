#include "sys_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sys_meldung.h"
#include "sys_werte.h"
#include "sys_wlan.h"

#define ADRESSE     "https://api.github.com/repos/Screase3D/SatinOS/releases"
#define DATEI       "satinos-crowpanel9-p4rev1.bin"
#define MAX_ANTWORT (256 * 1024)
#define PROBEZEIT_S 180

#define WECKEN_SUCHEN       1
#define WECKEN_INSTALLIEREN 2

static const char *TAG = "update";
static SemaphoreHandle_t s_sperre;
static TaskHandle_t s_aufgabe;
static sys_update_stand_t s_stand;
static char s_url[256]; /* nur vom Update-Task benutzt */
static bool s_touch_ok;

static void sperren(void) { xSemaphoreTake(s_sperre, portMAX_DELAY); }
static void freigeben(void) { xSemaphoreGive(s_sperre); }

static void zustand(sys_update_zustand_t z)
{
    sperren();
    s_stand.zustand = z;
    freigeben();
}

static void fehler(const char *text)
{
    ESP_LOGW(TAG, "%s", text);
    sperren();
    s_stand.zustand = SYS_UPDATE_FEHLER;
    strlcpy(s_stand.fehler, text, sizeof s_stand.fehler);
    freigeben();
}

/* ---- Versionen ---- */

static const char *ohne_v(const char *v) { return v[0] == 'v' ? v + 1 : v; }

const char *sys_update_version(void) { return ohne_v(esp_app_get_description()->version); }

/* "1.2.3" oder "1.2.3-beta.4". Alles andere (Testbauten) gilt als älter als jede Version. */
static void zerlegen(const char *v, int z[5])
{
    int n = 0;
    memset(z, 0, 5 * sizeof *z);
    if (sscanf(ohne_v(v), "%d.%d.%d%n", &z[0], &z[1], &z[2], &n) != 3) {
        z[0] = -1;
        return;
    }
    const char *rest = ohne_v(v) + n;
    z[3] = rest[0] != '-'; /* eine fertige Version steht über ihren Vorabversionen */
    while (*rest && (*rest < '0' || *rest > '9')) rest++;
    z[4] = atoi(rest);
}

int sys_update_vergleichen(const char *a, const char *b)
{
    int x[5], y[5];
    zerlegen(a, x);
    zerlegen(b, y);
    for (int i = 0; i < 5; i++) {
        if (x[i] != y[i]) return x[i] - y[i];
    }
    return 0;
}

/* ---- Suchen ---- */

static char *holen(const char *adresse, const char **warum)
{
    const esp_http_client_config_t cfg = { .url = adresse, .user_agent = "SatinOS", .timeout_ms = 15000,
                                           .crt_bundle_attach = esp_crt_bundle_attach,
                                           .buffer_size = 4096, .buffer_size_tx = 2048 };
    *warum = "GitHub ist nicht erreichbar";
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return NULL;
    esp_http_client_set_header(c, "Accept", "application/vnd.github+json");
    char *text = NULL;
    if (esp_http_client_open(c, 0) == ESP_OK) {
        esp_http_client_fetch_headers(c);
        const int code = esp_http_client_get_status_code(c);
        if (code == 200) {
            text = heap_caps_malloc(MAX_ANTWORT + 1, MALLOC_CAP_SPIRAM);
            int n = text ? esp_http_client_read_response(c, text, MAX_ANTWORT) : -1;
            if (n <= 0 || !esp_http_client_is_complete_data_received(c)) {
                free(text);
                text = NULL;
                *warum = "Antwort von GitHub ist unvollständig";
            } else {
                text[n] = 0;
            }
        } else if (code == 404) {
            *warum = "Noch keine Version veröffentlicht";
        } else if (code == 403 || code == 429) {
            *warum = "GitHub bremst, bitte später noch einmal";
        } else {
            ESP_LOGW(TAG, "GitHub antwortet mit %d", code);
        }
        esp_http_client_close(c);
    }
    esp_http_client_cleanup(c);
    return text;
}

static const char *text_von(const cJSON *o, const char *name)
{
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, name);
    return cJSON_IsString(t) ? t->valuestring : "";
}

/* Die ersten Aufzählungspunkte aus dem Release-Text */
static void notizen_lesen(const char *t, char ziel[4][120])
{
    memset(ziel, 0, 4 * 120);
    for (int i = 0; i < 4 && *t;) {
        const size_t n = strcspn(t, "\r\n");
        if (n > 2 && (t[0] == '-' || t[0] == '*') && t[1] == ' ') {
            size_t k = 0;
            for (size_t j = 2; j < n && k < 116; j++) {
                if (t[j] != '*' && t[j] != '`') ziel[i][k++] = t[j];
            }
            if (k == 116) { /* nicht mitten in einem Umlaut abschneiden */
                while (k && ((uint8_t)ziel[i][k - 1] & 0xC0) == 0x80) k--;
                if (k && (uint8_t)ziel[i][k - 1] >= 0xC0) k--;
                strcpy(&ziel[i][k], "…");
            }
            i++;
        }
        t += n;
        while (*t == '\r' || *t == '\n') t++;
    }
}

static bool release_lesen(const cJSON *r)
{
    if (!cJSON_IsObject(r) || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "draft"))) return false;
    const cJSON *d;
    cJSON_ArrayForEach(d, cJSON_GetObjectItemCaseSensitive(r, "assets")) {
        if (strcmp(text_von(d, "name"), DATEI)) continue;
        const char *url = text_von(d, "browser_download_url");
        if (strncmp(url, "https://github.com/", 19) || strlen(url) >= sizeof s_url) return false;
        strcpy(s_url, url);
        sperren();
        strlcpy(s_stand.version, ohne_v(text_von(r, "tag_name")), sizeof s_stand.version);
        s_stand.vorab = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "prerelease"));
        s_stand.groesse = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(d, "size"));
        notizen_lesen(text_von(r, "body"), s_stand.notizen);
        freigeben();
        return true;
    }
    return false;
}

static void suchen(void)
{
    sys_wlan_stand_t w;
    sys_wlan_stand(&w);
    if (w.zustand != SYS_WLAN_VERBUNDEN) {
        fehler("Kein WLAN");
        return;
    }
    zustand(SYS_UPDATE_SUCHT);
    /* /latest liefert nur fertige Versionen, die Liste auch Vorabversionen */
    const bool beta = sys_wert("beta", 0);
    const char *warum;
    char *text = holen(beta ? ADRESSE "?per_page=10" : ADRESSE "/latest", &warum);
    if (!text) {
        fehler(warum);
        return;
    }
    cJSON *j = cJSON_Parse(text);
    free(text);
    bool da = false;
    if (cJSON_IsArray(j)) {
        const cJSON *r, *neuestes = NULL;
        cJSON_ArrayForEach(r, j) {
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "draft"))) continue;
            if (!neuestes || sys_update_vergleichen(text_von(r, "tag_name"), text_von(neuestes, "tag_name")) > 0) neuestes = r;
        }
        da = neuestes && release_lesen(neuestes);
    } else {
        da = release_lesen(j);
    }
    cJSON_Delete(j);
    if (!da) {
        fehler("Keine passende Datei im Release");
        return;
    }
    const bool neuer = sys_update_vergleichen(s_stand.version, sys_update_version()) > 0;
    zustand(neuer ? SYS_UPDATE_VERFUEGBAR : SYS_UPDATE_AKTUELL);
    static char gemeldet[32];
    if (neuer && strcmp(gemeldet, s_stand.version)) {
        char z[120];
        snprintf(z, sizeof z, "Version %s lässt sich unter Updates installieren.", s_stand.version);
        sys_melden(SYS_MELDUNG_UPDATE, "Update verfügbar", z);
        strlcpy(gemeldet, s_stand.version, sizeof gemeldet);
    }
    ESP_LOGI(TAG, "gefunden %s, installiert %s", s_stand.version, sys_update_version());
}

/* ---- Installieren ---- */

static void installieren(void)
{
    if (s_stand.zustand != SYS_UPDATE_VERFUEGBAR) return;
    sperren();
    s_stand.zustand = SYS_UPDATE_LAEDT;
    s_stand.prozent = 0;
    freigeben();
    /* GitHub leitet auf eine sehr lange Adresse um, deshalb die großen Puffer */
    const esp_http_client_config_t http = { .url = s_url, .user_agent = "SatinOS", .timeout_ms = 20000,
                                            .crt_bundle_attach = esp_crt_bundle_attach, .keep_alive_enable = true,
                                            .buffer_size = 4096, .buffer_size_tx = 4096 };
    const esp_https_ota_config_t cfg = { .http_config = &http };
    esp_https_ota_handle_t h = NULL;
    const int64_t t0 = esp_timer_get_time();
    esp_err_t err = esp_https_ota_begin(&cfg, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Start: %s", esp_err_to_name(err));
        fehler("Download startet nicht");
        return;
    }
    esp_app_desc_t neu;
    if (esp_https_ota_get_img_desc(h, &neu) != ESP_OK || strcmp(neu.project_name, "satinos") ||
        strcmp(ohne_v(neu.version), s_stand.version)) {
        esp_https_ota_abort(h);
        fehler("Die Datei gehört nicht zu dieser Version");
        return;
    }
    const int gesamt = esp_https_ota_get_image_size(h);
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        const int p = gesamt > 0 ? (int)((int64_t)esp_https_ota_get_image_len_read(h) * 100 / gesamt) : 0;
        if (p != s_stand.prozent) {
            sperren();
            s_stand.prozent = p;
            freigeben();
        }
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        ESP_LOGW(TAG, "Laden: %s", esp_err_to_name(err));
        esp_https_ota_abort(h);
        fehler("Download abgebrochen");
        return;
    }
    zustand(SYS_UPDATE_PRUEFT);
    sys_wert_text_setzen("versucht", s_stand.version);
    err = esp_https_ota_finish(h); /* prüft Prüfsumme und Signatur */
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Prüfen: %s", esp_err_to_name(err));
        fehler(err == ESP_ERR_OTA_VALIDATE_FAILED ? "Signatur oder Inhalt stimmt nicht" : "Installation fehlgeschlagen");
        return;
    }
    ESP_LOGI(TAG, "%s installiert in %d s", s_stand.version, (int)((esp_timer_get_time() - t0) / 1000000));
    zustand(SYS_UPDATE_BEREIT);
}

/* ---- Zurück ---- */

bool sys_update_vorherige(char *ziel, int platz)
{
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    esp_ota_img_states_t z;
    esp_app_desc_t d;
    if (!p || esp_ota_get_partition_description(p, &d) != ESP_OK || strcmp(d.project_name, "satinos")) return false;
    if (esp_ota_get_state_partition(p, &z) == ESP_OK && (z == ESP_OTA_IMG_INVALID || z == ESP_OTA_IMG_ABORTED)) return false;
    strlcpy(ziel, ohne_v(d.version), platz);
    return true;
}

void sys_update_zurueck(void)
{
    char v[32];
    if (s_stand.zustand == SYS_UPDATE_LAEDT || s_stand.zustand == SYS_UPDATE_PRUEFT || !sys_update_vorherige(v, sizeof v)) return;
    /* Nicht in der nächsten Nacht von selbst wieder einspielen */
    sys_wert_text_setzen("versucht", sys_update_version());
    const esp_err_t err = esp_ota_set_boot_partition(esp_ota_get_next_update_partition(NULL));
    if (err == ESP_OK) esp_restart();
    ESP_LOGW(TAG, "Zurück: %s", esp_err_to_name(err));
    fehler("Die vorherige Version ist nicht startfähig");
}

bool sys_update_gescheitert(char *ziel, int platz)
{
    const esp_partition_t *p = esp_ota_get_last_invalid_partition();
    esp_app_desc_t d;
    if (!p || esp_ota_get_partition_description(p, &d) != ESP_OK) return false;
    strlcpy(ziel, ohne_v(d.version), platz);
    return true;
}

/* ---- Probezeit nach einem Update ---- */

static bool in_probezeit(void)
{
    esp_ota_img_states_t z;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &z) == ESP_OK && z == ESP_OTA_IMG_PENDING_VERIFY;
}

static void zur_vorherigen(const char *warum)
{
    ESP_LOGE(TAG, "Selbsttest nicht bestanden (%s), zurück zur vorherigen Version", warum);
    esp_ota_mark_app_invalid_rollback_and_reboot();
    /* Nur ohne startfähige vorherige Version geht es hier weiter */
}

void sys_update_start_gescheitert(void)
{
    if (in_probezeit()) zur_vorherigen("Anzeige");
}

static void probezeit(void)
{
    if (!in_probezeit()) return;
    ESP_LOGI(TAG, "Neue Version %s, Selbsttest läuft", sys_update_version());
    if (!s_touch_ok) {
        zur_vorherigen("Touch");
        return;
    }
    /* Ohne WLAN käme kein weiteres Update mehr an. Wer es ausgeschaltet oder nie eingerichtet hat, braucht es nicht. */
    for (int s = 0;; s++) {
        sys_wlan_stand_t w;
        sys_wlan_stand(&w);
        if (w.zustand == SYS_WLAN_VERBUNDEN || w.zustand == SYS_WLAN_AUS) break;
        if (w.zustand == SYS_WLAN_GETRENNT && !sys_wlan_hat_bekannte()) break;
        if (w.zustand == SYS_WLAN_KEIN_FUNK || s >= PROBEZEIT_S) {
            zur_vorherigen("WLAN");
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "Selbsttest bestanden: %s", esp_err_to_name(err));
}

/* ---- Dienst ---- */

static void aufgabe(void *arg)
{
    probezeit();
    char v[32], z[120];
    sys_wert_text("lief", v, sizeof v);
    if (strcmp(v, sys_update_version())) {
        sys_wert_text_setzen("lief", sys_update_version());
        snprintf(z, sizeof z, "Jetzt läuft Version %s.", sys_update_version());
        if (v[0]) sys_melden(SYS_MELDUNG_UPDATE, "SatinOS aktualisiert", z);
    }
    if (sys_update_gescheitert(v, sizeof v) && sys_wert("gescheitert", 0) != (int)esp_rom_crc32_le(0, (const uint8_t *)v, strlen(v))) {
        sys_wert_setzen("gescheitert", esp_rom_crc32_le(0, (const uint8_t *)v, strlen(v)));
        snprintf(z, sizeof z, "Version %s ist nicht gestartet, deshalb läuft wieder %s.", v, sys_update_version());
        sys_melden(SYS_MELDUNG_UPDATE, "Update zurückgenommen", z);
    }
    int gesucht_am = -1;
    for (;;) {
        uint32_t was = 0;
        xTaskNotifyWait(0, UINT32_MAX, &was, pdMS_TO_TICKS(60000));
        if (was & WECKEN_SUCHEN) suchen();
        if (was & WECKEN_INSTALLIEREN) installieren();
        if (was || !sys_wert("taeglich", 1)) continue;

        const time_t t = time(NULL);
        struct tm z;
        sys_wlan_stand_t w;
        localtime_r(&t, &z);
        sys_wlan_stand(&w);
        if (z.tm_year < 125 || w.zustand != SYS_WLAN_VERBUNDEN) continue;
        if (gesucht_am != z.tm_yday && s_stand.zustand != SYS_UPDATE_BEREIT) {
            gesucht_am = z.tm_yday;
            suchen();
        }
        if (z.tm_hour == 3 && sys_wert("nachts", 0) && s_stand.zustand == SYS_UPDATE_VERFUEGBAR) {
            char versucht[32];
            sys_wert_text("versucht", versucht, sizeof versucht);
            if (!strcmp(versucht, s_stand.version)) continue; /* schon einmal gescheitert oder zurückgenommen */
            installieren();
            if (s_stand.zustand == SYS_UPDATE_BEREIT) esp_restart();
        }
    }
}

void sys_update_start(bool touch_ok)
{
    s_touch_ok = touch_ok;
    s_sperre = xSemaphoreCreateMutex();
    if (!s_sperre || !xTaskCreate(aufgabe, "update", 10240, NULL, 3, &s_aufgabe)) abort();
}

void sys_update_stand(sys_update_stand_t *ziel)
{
    sperren();
    *ziel = s_stand;
    freigeben();
}

void sys_update_suchen(void) { xTaskNotify(s_aufgabe, WECKEN_SUCHEN, eSetBits); }
void sys_update_installieren(void) { xTaskNotify(s_aufgabe, WECKEN_INSTALLIEREN, eSetBits); }
