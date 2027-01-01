#include "board.h"
#include "esp_log.h"
#include "sys_entwicklung.h"
#include "ui.h"

static const char *TAG = "satinos";

void app_main(void)
{
    esp_err_t err = board_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Start ohne Bild: %s", esp_err_to_name(err));
        return;
    }
    sys_entwicklung_start();
    err = ui_starten();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Oberfläche: %s", esp_err_to_name(err));
        return;
    }
    board_backlight_set(60);
    ESP_LOGI(TAG, "bereit");
}
