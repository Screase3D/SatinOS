#include "board.h"
#include "board_pins.h"

#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

static sdmmc_card_t *s_karte;
static char s_pfad[16];

/* Der SDMMC-Controller hat zwei Steckplätze. Slot 1 gehört dem Funkchip, die Karte hängt an Slot 0. */
esp_err_t board_sd_einbinden(const char *pfad)
{
    if (s_karte) return ESP_OK;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = 10000;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = PIN_SD_CLK;
    slot.cmd = PIN_SD_CMD;
    slot.d0 = PIN_SD_D0;
    slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    const esp_vfs_fat_sdmmc_mount_config_t cfg = { .max_files = 6, .allocation_unit_size = 16 * 1024 };
    const esp_err_t err = esp_vfs_fat_sdmmc_mount(pfad, &host, &slot, &cfg, &s_karte);
    if (err != ESP_OK) {
        s_karte = NULL;
        ESP_LOGI("sd", "keine Karte: %s", esp_err_to_name(err));
        return err;
    }
    strlcpy(s_pfad, pfad, sizeof s_pfad);
    return ESP_OK;
}

void board_sd_aushaengen(void)
{
    if (!s_karte) return;
    esp_vfs_fat_sdcard_unmount(s_pfad, s_karte);
    s_karte = NULL;
}

bool board_sd_antwortet(void) { return s_karte && sdmmc_get_status(s_karte) == ESP_OK; }
