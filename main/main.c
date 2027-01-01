#include "board.h"
#include "esp_log.h"
#include "ui_testbild.h"

static const char *TAG = "satinos";

void app_main(void)
{
    esp_err_t err = board_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Start ohne Bild: %s", esp_err_to_name(err));
        return;
    }
    ui_testbild_start();
    board_backlight_set(60);
}
