#include "sys_speicher.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sys_meldung.h"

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

static struct { volatile bool laeuft; sys_arbeit_t was; char von[360], nach[360]; } s_arbeit;

static void arbeiten(void *arg)
{
    char text[120];
    const char *name = strrchr(s_arbeit.nach, '/');
    bool ok;
    if (s_arbeit.was == SYS_KOPIEREN) {
        ok = sys_datei_kopieren(s_arbeit.von, s_arbeit.nach);
        snprintf(text, sizeof text, "%.100s", name ? name + 1 : "");
        sys_melden(SYS_MELDUNG_SPEICHER, ok ? "Kopiert" : "Kopieren fehlgeschlagen", text);
    } else if (s_arbeit.was == SYS_SICHERN) {
        ok = sys_sichern();
        sys_melden(SYS_MELDUNG_SPEICHER, ok ? "Sicherung erstellt" : "Sicherung fehlgeschlagen",
                   ok ? "Liegt auf der SD-Karte unter SatinOS/Sicherung." : "Ist auf der SD-Karte genug Platz?");
    } else {
        ok = sys_wiederherstellen();
        if (ok) esp_restart(); /* damit alle Apps die alten Daten lesen */
        sys_melden(SYS_MELDUNG_SPEICHER, "Wiederherstellen fehlgeschlagen", "Die Sicherung ließ sich nicht vollständig lesen.");
    }
    s_arbeit.laeuft = false;
    vTaskDelete(NULL);
}

bool sys_speicher_arbeit(sys_arbeit_t was, const char *von, const char *nach)
{
    if (s_arbeit.laeuft) return false;
    s_arbeit.laeuft = true;
    s_arbeit.was = was;
    strlcpy(s_arbeit.von, von ? von : "", sizeof s_arbeit.von);
    strlcpy(s_arbeit.nach, nach ? nach : "", sizeof s_arbeit.nach);
    if (xTaskCreate(arbeiten, "dateien", 6144, NULL, 2, NULL) != pdPASS) s_arbeit.laeuft = false;
    return s_arbeit.laeuft;
}
