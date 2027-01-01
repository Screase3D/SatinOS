#include "sys_speicher.h"

#include "board.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_vfs_fat.h"
#include "nvs_flash.h"

#define TEIL "assets" /* Name in partitions.csv, lässt sich per OTA nicht ändern */

static const char *TAG = "speicher";
static bool s_daten, s_sd;

const char *sys_pfad_daten(void) { return "/daten"; }
const char *sys_pfad_sd(void) { return "/sd"; }
bool sys_daten_da(void) { return s_daten; }
bool sys_sd_da(void) { return s_sd; }

void sys_speicher_start(void)
{
    const esp_vfs_littlefs_conf_t cfg = { .base_path = "/daten", .partition_label = TEIL, .format_if_mount_failed = true };
    const esp_err_t err = esp_vfs_littlefs_register(&cfg);
    s_daten = err == ESP_OK;
    if (!s_daten) ESP_LOGE(TAG, "Interner Speicher: %s", esp_err_to_name(err));
    sys_sd_suchen();
}

bool sys_sd_suchen(void)
{
    /* Eine gezogene Karte merkt man erst beim Zugriff */
    uint64_t gesamt, frei;
    if (s_sd && esp_vfs_fat_info("/sd", &gesamt, &frei) == ESP_OK) return true;
    sys_sd_auswerfen();
    s_sd = board_sd_einbinden("/sd") == ESP_OK;
    return s_sd;
}

void sys_sd_auswerfen(void)
{
    if (s_sd) board_sd_aushaengen();
    s_sd = false;
}

bool sys_speicher_platz(bool sd, uint64_t *belegt, uint64_t *gesamt)
{
    if (sd) {
        uint64_t frei;
        if (!s_sd || esp_vfs_fat_info("/sd", gesamt, &frei) != ESP_OK) return false;
        *belegt = *gesamt - frei;
        return true;
    }
    size_t g, b;
    if (!s_daten || esp_littlefs_info(TEIL, &g, &b) != ESP_OK) return false;
    *gesamt = g;
    *belegt = b;
    return true;
}

void sys_werkszustand(void)
{
    esp_vfs_littlefs_unregister(TEIL);
    esp_littlefs_format(TEIL);
    nvs_flash_deinit();
    nvs_flash_erase();
    esp_restart();
}
