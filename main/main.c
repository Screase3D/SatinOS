#include <stdio.h>
#include <stdlib.h>

#include "board.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "sys_entwicklung.h"
#include "sys_info.h"
#include "sys_meldung.h"
#include "sys_pc.h"
#include "sys_protokoll.h"
#include "sys_speicher.h"
#include "sys_ton.h"
#include "sys_update.h"
#include "sys_web.h"
#include "sys_werte.h"
#include "sys_wlan.h"
#include "sys_zeit.h"
#include "ui.h"

static const char *TAG = "satinos";

static void einstellungen_oeffnen(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Einstellungen unlesbar (%s), werden neu angelegt", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) err = nvs_flash_init();
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "Einstellungen: %s", esp_err_to_name(err));
}

void app_main(void)
{
    sys_ausschalten_pruefen();
    sys_protokoll_start();
#if CONFIG_SATINOS_TEST_ABSTURZ
    ESP_LOGE(TAG, "Absichtlich kaputte Testversion");
    abort();
#endif
    einstellungen_oeffnen();
    sys_meldung_start();
    if (esp_reset_reason() == ESP_RST_BROWNOUT) {
        sys_melden(SYS_MELDUNG_SYSTEM, "Spannung zu niedrig", "Die Versorgung ist eingebrochen. Netzteil, Kabel oder Akku prüfen.");
    }
    sys_zeit_start();
    esp_err_t err = board_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Start ohne Bild: %s", esp_err_to_name(err));
        sys_update_start_gescheitert();
        return;
    }
    sys_entwicklung_start();
    sys_speicher_start();
    sys_absturz_sichern();
    if (sys_absturz_kurz()[0]) {
        char z[200];
        snprintf(z, sizeof z, "%s. Der Bericht liegt unter Tools, Protokoll.", sys_absturz_kurz());
        sys_melden(SYS_MELDUNG_SYSTEM, "Nach einem Fehler neu gestartet", z);
    }
    sys_ton_start();
    sys_wlan_start();
    sys_web_start();
    sys_pc_start();
    sys_update_start(board_touch_ok());
    err = ui_starten();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Oberfläche: %s", esp_err_to_name(err));
        sys_update_start_gescheitert();
        return;
    }
    board_backlight_set(sys_wert("helligkeit", 60));
    ESP_LOGI(TAG, "bereit");
}
