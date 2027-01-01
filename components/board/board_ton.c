#include "board.h"
#include "board_pins.h"

#include "driver/gpio.h"
#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "esp_check.h"

static const char *TAG = "ton";

static i2s_chan_handle_t s_aus, s_ein;
static int s_hz;
static bool s_laeuft;

static esp_err_t anlegen(int hz)
{
    const gpio_config_t aus = { .pin_bit_mask = 1ULL << PIN_TON_AUS, .mode = GPIO_MODE_OUTPUT };
    gpio_set_level(PIN_TON_AUS, 1);
    ESP_RETURN_ON_ERROR(gpio_config(&aus), TAG, "GPIO Verstärker");
    i2s_chan_config_t kanal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    kanal.auto_clear_after_cb = true; /* kommt nichts nach, ist Stille statt des letzten Stücks zu hören */
    ESP_RETURN_ON_ERROR(i2s_new_channel(&kanal, &s_aus, NULL), TAG, "I2S");
    const i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = PIN_TON_BCLK, .ws = PIN_TON_LRCK, .dout = PIN_TON_DATA,
                      .din = I2S_GPIO_UNUSED },
    };
    const esp_err_t err = i2s_channel_init_std_mode(s_aus, &cfg);
    if (err != ESP_OK) {
        i2s_del_channel(s_aus);
        s_aus = NULL;
    }
    s_hz = hz;
    return err;
}

esp_err_t board_ton_start(int hz)
{
    if (!s_aus) ESP_RETURN_ON_ERROR(anlegen(hz), TAG, "Lautsprecher");
    if (s_hz != hz) {
        if (s_laeuft) i2s_channel_disable(s_aus);
        s_laeuft = false;
        const i2s_std_clk_config_t takt = I2S_STD_CLK_DEFAULT_CONFIG(hz);
        ESP_RETURN_ON_ERROR(i2s_channel_reconfig_std_clock(s_aus, &takt), TAG, "Abtastrate %d", hz);
        s_hz = hz;
    }
    if (!s_laeuft) {
        ESP_RETURN_ON_ERROR(i2s_channel_enable(s_aus), TAG, "I2S an");
        gpio_set_level(PIN_TON_AUS, 0);
        s_laeuft = true;
    }
    return ESP_OK;
}

esp_err_t board_ton_schreiben(const int16_t *stereo, int anzahl)
{
    size_t n;
    return i2s_channel_write(s_aus, stereo, anzahl * 4, &n, 1000);
}

void board_ton_stopp(void)
{
    if (!s_laeuft) return;
    gpio_set_level(PIN_TON_AUS, 1);
    i2s_channel_disable(s_aus);
    s_laeuft = false;
}

esp_err_t board_mikro_start(void)
{
    if (s_ein) return ESP_OK;
    const gpio_config_t lr = { .pin_bit_mask = 1ULL << PIN_MIKRO_LR, .mode = GPIO_MODE_OUTPUT };
    ESP_RETURN_ON_ERROR(gpio_config(&lr), TAG, "GPIO Mikrofon");
    gpio_set_level(PIN_MIKRO_LR, 0);
    const i2s_chan_config_t kanal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER); /* PDM kann nur I2S0 */
    ESP_RETURN_ON_ERROR(i2s_new_channel(&kanal, NULL, &s_ein), TAG, "I2S Mikrofon");
    i2s_pdm_rx_config_t cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(BOARD_MIKRO_HZ),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .clk = PIN_MIKRO_CLK, .din = PIN_MIKRO_DATA },
    };
    cfg.slot_cfg.slot_mask = I2S_PDM_SLOT_LEFT;
    esp_err_t err = i2s_channel_init_pdm_rx_mode(s_ein, &cfg);
    if (err == ESP_OK) err = i2s_channel_enable(s_ein);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Mikrofon: %s", esp_err_to_name(err));
        i2s_del_channel(s_ein);
        s_ein = NULL;
    }
    return err;
}

int board_mikro_lesen(int16_t *ziel, int anzahl)
{
    size_t n = 0;
    if (!s_ein || i2s_channel_read(s_ein, ziel, anzahl * 2, &n, 1000) != ESP_OK) return 0;
    return n / 2;
}

void board_mikro_stopp(void)
{
    if (!s_ein) return;
    i2s_channel_disable(s_ein);
    i2s_del_channel(s_ein);
    s_ein = NULL;
}
