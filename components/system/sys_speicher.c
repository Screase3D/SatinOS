#include "sys_speicher.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sys_lader.h"
#include "sys_meldung.h"

#define TEIL "assets" /* Name in partitions.csv, lässt sich per OTA nicht ändern */

static const char *TAG = "speicher";
static bool s_daten, s_sd;
static sys_arbeit_stand_t s_stand; /* schreibt der Task, liest die Oberfläche. Ein halb gelesener Name stört nicht. */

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
    if (s_sd && board_sd_antwortet()) return true;
    sys_sd_auswerfen();
    s_sd = board_sd_einbinden("/sd") == ESP_OK;
    sys_lader_vorrat(s_sd ? "/sd" : NULL);
    return s_sd;
}

void sys_sd_auswerfen(void)
{
    if (s_sd) {
        /* Erst aushängen, wenn niemand mehr eine Datei offen hat */
        sys_lader_vorrat(NULL);
        sys_lader_abbrechen(true);
        if (s_stand.was < SYS_SICHERN) s_stand.halt = true;
        for (int i = 0; s_stand.laeuft && s_stand.was < SYS_SICHERN && i < 300; i++) vTaskDelay(pdMS_TO_TICKS(10));
        board_sd_aushaengen();
    }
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

static char *s_liste, s_ziel[SYS_PFAD];

static void arbeiten(void *arg)
{
    const sys_arbeit_t was = s_stand.was;
    if (was < SYS_SICHERN) {
        static const char *const getan[] = { "Kopiert", "Verschoben", "Gelöscht" };
        uint64_t belegt = 0, gesamt = UINT64_MAX;
        const bool sd = !strncmp(s_ziel, "/sd", 3);
        if (was == SYS_KOPIEREN || sd != !strncmp(s_liste, "/sd", 3)) sys_speicher_platz(sd, &belegt, &gesamt);
        const char *fehler = sys_dateien_arbeit(was, s_liste, s_ziel, gesamt - belegt, &s_stand);
        char text[120];
        if (fehler) snprintf(text, sizeof text, "%s", fehler);
        else if (s_stand.stueck == 1) snprintf(text, sizeof text, "%s", s_stand.name);
        else snprintf(text, sizeof text, "%d Dateien oder Ordner", s_stand.stueck);
        sys_melden(SYS_MELDUNG_SPEICHER, fehler ? "Nicht fertig geworden" : getan[was], text);
    } else if (was == SYS_SICHERN) {
        const bool ok = sys_sichern();
        sys_melden(SYS_MELDUNG_SPEICHER, ok ? "Sicherung erstellt" : "Sicherung fehlgeschlagen",
                   ok ? "Liegt auf der SD-Karte unter SatinOS/Sicherung." : "Ist auf der SD-Karte genug Platz?");
    } else {
        if (sys_wiederherstellen()) esp_restart(); /* damit alle Apps die alten Daten lesen */
        sys_melden(SYS_MELDUNG_SPEICHER, "Wiederherstellen fehlgeschlagen", "Die Sicherung ließ sich nicht vollständig lesen.");
    }
    free(s_liste);
    s_liste = NULL;
    s_stand.laeuft = false;
    vTaskDelete(NULL);
}

bool sys_speicher_arbeit(sys_arbeit_t was, char *liste, const char *ziel)
{
    if (s_stand.laeuft || (was < SYS_SICHERN && !liste)) {
        free(liste);
        return false;
    }
    s_stand = (sys_arbeit_stand_t){ .laeuft = true, .was = was };
    s_liste = liste;
    strlcpy(s_ziel, ziel ? ziel : "", sizeof s_ziel);
    if (xTaskCreate(arbeiten, "dateien", 6144, NULL, 2, NULL) == pdPASS) return true;
    free(s_liste);
    s_liste = NULL;
    return s_stand.laeuft = false;
}

void sys_speicher_stand(sys_arbeit_stand_t *z) { *z = s_stand; }
void sys_speicher_abbrechen(void) { s_stand.halt = true; }
