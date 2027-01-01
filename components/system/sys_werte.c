#include "sys_werte.h"

#include "esp_log.h"
#include "nvs.h"

#define BEREICH "satinos"

int sys_wert(const char *schluessel, int standard)
{
    nvs_handle_t h;
    int32_t w = standard;
    if (nvs_open(BEREICH, NVS_READONLY, &h) != ESP_OK) return standard;
    if (nvs_get_i32(h, schluessel, &w) != ESP_OK) w = standard;
    nvs_close(h);
    return w;
}

void sys_wert_text(const char *schluessel, char *ziel, size_t platz)
{
    nvs_handle_t h;
    ziel[0] = 0;
    if (nvs_open(BEREICH, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_str(h, schluessel, ziel, &platz) != ESP_OK) ziel[0] = 0;
    nvs_close(h);
}

static void schreiben(const char *schluessel, int wert, const char *text)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(BEREICH, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = text ? nvs_set_str(h, schluessel, text) : nvs_set_i32(h, schluessel, wert);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) ESP_LOGE("werte", "%s nicht gespeichert: %s", schluessel, esp_err_to_name(err));
}

void sys_wert_setzen(const char *schluessel, int wert) { schreiben(schluessel, wert, NULL); }
void sys_wert_text_setzen(const char *schluessel, const char *text) { schreiben(schluessel, 0, text); }
