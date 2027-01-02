#include "board.h"
#include "board_pins.h"

#include <string.h>

#include "diskio_impl.h"
#include "diskio_sdmmc.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#define SCHNELL_KHZ 20000
#define SICHER_KHZ  10000
#define BLOECKE 64 /* gehen auf einmal durch den Zwischenpuffer */

static const char *TAG = "sd";
static sdmmc_card_t *s_karte;
static char s_pfad[16];
static uint8_t *s_puffer; /* schützt das Dateisystem mit: FatFs ruft je Laufwerk immer nur einmal zugleich */

/* ---- Zugriff für FatFs ----
 *
 * Der Treiber von ESP-IDF kann nur in Puffer lesen, die an der Cachezeile (64 oder 128 Byte) beginnen und enden. Trifft das
 * nicht zu, holt er jeden 512-Byte-Block mit einem eigenen Kommando. Anwendungen lesen praktisch nie ausgerichtet, ein Foto
 * mit 4 MB wären 8000 einzelne Kommandos. Hier geht so etwas in großen Stücken durch einen ausgerichteten Puffer. */

static void langsamer(esp_err_t err)
{
    if (s_karte->max_freq_khz <= SICHER_KHZ) return;
    ESP_LOGW(TAG, "%s bei %d kHz, weiter mit %d kHz", esp_err_to_name(err), (int)s_karte->max_freq_khz, SICHER_KHZ);
    s_karte->max_freq_khz = SICHER_KHZ;
    sdmmc_host_set_card_clk(SDMMC_HOST_SLOT_0, SICHER_KHZ);
}

static esp_err_t uebertragen(uint8_t *lesen, const uint8_t *schreiben, uint32_t block, unsigned n)
{
    for (int versuch = 0;; versuch++) {
        const esp_err_t err = lesen ? sdmmc_read_sectors(s_karte, lesen, block, n) : sdmmc_write_sectors(s_karte, schreiben, block, n);
        if (err == ESP_OK || versuch || sdmmc_get_status(s_karte) != ESP_OK) return err; /* ohne Antwort ist die Karte weg */
        langsamer(err);
    }
}

static DRESULT lesen(unsigned char nr, unsigned char *z, uint32_t block, unsigned n)
{
    const size_t g = s_karte->csd.sector_size;
    if (s_karte->host.check_buffer_alignment(s_karte->host.slot, z, n * g)) return uebertragen(z, NULL, block, n) == ESP_OK ? RES_OK : RES_ERROR;
    for (unsigned k; n; n -= k, block += k, z += k * g) {
        k = n < BLOECKE ? n : BLOECKE;
        if (uebertragen(s_puffer, NULL, block, k) != ESP_OK) return RES_ERROR;
        memcpy(z, s_puffer, k * g);
    }
    return RES_OK;
}

static DRESULT schreiben(unsigned char nr, const unsigned char *q, uint32_t block, unsigned n)
{
    const size_t g = s_karte->csd.sector_size;
    if (s_karte->host.check_buffer_alignment(s_karte->host.slot, q, n * g)) return uebertragen(NULL, q, block, n) == ESP_OK ? RES_OK : RES_ERROR;
    for (unsigned k; n; n -= k, block += k, q += k * g) {
        k = n < BLOECKE ? n : BLOECKE;
        memcpy(s_puffer, q, k * g);
        if (uebertragen(NULL, s_puffer, block, k) != ESP_OK) return RES_ERROR;
    }
    return RES_OK;
}

static DSTATUS zustand(unsigned char nr) { return 0; } /* eine gezogene Karte fällt beim nächsten Zugriff auf */

static DRESULT auskunft(unsigned char nr, unsigned char was, void *z)
{
    switch (was) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(DWORD *)z = s_karte->csd.capacity; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)z = s_karte->csd.sector_size; return RES_OK;
    default: return RES_ERROR;
    }
}

/* ---- */

/* Der SDMMC-Controller hat zwei Steckplätze. Slot 1 gehört dem Funkchip, die Karte hängt an Slot 0. */
static esp_err_t einbinden(const char *pfad, int khz)
{
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = khz;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = PIN_SD_CLK;
    slot.cmd = PIN_SD_CMD;
    slot.d0 = PIN_SD_D0;
    slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    const esp_vfs_fat_sdmmc_mount_config_t cfg = { .max_files = 6, .allocation_unit_size = 16 * 1024 };
    const esp_err_t err = esp_vfs_fat_sdmmc_mount(pfad, &host, &slot, &cfg, &s_karte);
    if (err != ESP_OK) s_karte = NULL;
    return err;
}

esp_err_t board_sd_einbinden(const char *pfad)
{
    if (s_karte) return ESP_OK;
    esp_err_t err = einbinden(pfad, SCHNELL_KHZ);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) err = einbinden(pfad, SICHER_KHZ); /* Zeitablauf heißt: keine Karte */
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "keine Karte: %s", esp_err_to_name(err));
        return err;
    }
    strlcpy(s_pfad, pfad, sizeof s_pfad);
    if (!s_puffer) s_puffer = heap_caps_aligned_alloc(128, BLOECKE * 512, MALLOC_CAP_SPIRAM);
    if (s_puffer && s_karte->csd.sector_size == 512) {
        static const ff_diskio_impl_t zugriff = { .init = zustand, .status = zustand, .read = lesen, .write = schreiben, .ioctl = auskunft };
        ff_diskio_register(ff_diskio_get_pdrv_card(s_karte), &zugriff);
    }
    return ESP_OK;
}

void board_sd_aushaengen(void)
{
    if (!s_karte) return;
    esp_vfs_fat_sdcard_unmount(s_pfad, s_karte);
    s_karte = NULL;
}

bool board_sd_antwortet(void) { return s_karte && sdmmc_get_status(s_karte) == ESP_OK; }
