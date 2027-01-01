/* Was man außen anschließen kann: Stiftleiste J7 und die UART-Buchsen J2 und J10 */
#include "board.h"
#include "board_pins.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"

static const char *TAG = "anschluss";

/* ---- Stiftleiste ---- */

const uint8_t BOARD_PINS[BOARD_PIN_ANZAHL] = PINS_J7;
static board_pin_t s_art[BOARD_PIN_ANZAHL];
static int s_wert[BOARD_PIN_ANZAHL];
static int8_t s_kanal[BOARD_PIN_ANZAHL]; /* PWM-Kanal + 1 */
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_eichung;

static bool adc_kanal(int i, adc_channel_t *k)
{
    adc_unit_t u;
    return adc_oneshot_io_to_channel(BOARD_PINS[i], &u, k) == ESP_OK && u == ADC_UNIT_2;
}

bool board_pin_misst(int i)
{
    adc_channel_t k;
    return adc_kanal(i, &k);
}

static esp_err_t messen(int i)
{
    adc_channel_t k;
    ESP_RETURN_ON_FALSE(adc_kanal(i, &k), ESP_ERR_NOT_SUPPORTED, TAG, "GPIO %d misst nicht", BOARD_PINS[i]);
    if (!s_adc) {
        const adc_oneshot_unit_init_cfg_t cfg = { .unit_id = ADC_UNIT_2 };
        ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&cfg, &s_adc), TAG, "ADC");
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        const adc_cali_curve_fitting_config_t eichung = { .unit_id = ADC_UNIT_2, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
        if (adc_cali_create_scheme_curve_fitting(&eichung, &s_eichung) != ESP_OK) s_eichung = NULL;
#endif
    }
    const adc_oneshot_chan_cfg_t cfg = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    return adc_oneshot_config_channel(s_adc, k, &cfg);
}

static esp_err_t pwm(int i, int prozent)
{
    if (!s_kanal[i]) {
        int k = 1; /* Kanal 0 gehört dem Hintergrundlicht */
        for (int j = 0; j < BOARD_PIN_ANZAHL; j++) if (s_kanal[j] == k + 1) k++, j = -1;
        ESP_RETURN_ON_FALSE(k < 5, ESP_ERR_NOT_FOUND, TAG, "alle PWM-Kanäle belegt");
        const ledc_timer_config_t takt = { .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_1, .duty_resolution = LEDC_TIMER_10_BIT,
                                           .freq_hz = 1000, .clk_cfg = LEDC_USE_PLL_DIV_CLK };
        ESP_RETURN_ON_ERROR(ledc_timer_config(&takt), TAG, "PWM-Timer");
        const ledc_channel_config_t cfg = { .gpio_num = BOARD_PINS[i], .speed_mode = LEDC_LOW_SPEED_MODE, .channel = k, .timer_sel = LEDC_TIMER_1 };
        ESP_RETURN_ON_ERROR(ledc_channel_config(&cfg), TAG, "PWM");
        s_kanal[i] = k + 1;
    }
    ESP_RETURN_ON_ERROR(ledc_set_duty(LEDC_LOW_SPEED_MODE, s_kanal[i] - 1, prozent * 1023 / 100), TAG, "PWM");
    return ledc_update_duty(LEDC_LOW_SPEED_MODE, s_kanal[i] - 1);
}

esp_err_t board_pin_setzen(int i, board_pin_t art, int wert)
{
    const gpio_num_t g = BOARD_PINS[i];
    s_wert[i] = wert;
    if (art == s_art[i] && art == BOARD_PIN_AUSGANG) return gpio_set_level(g, wert);
    if (art == s_art[i] && art == BOARD_PIN_PWM) return pwm(i, wert);
    if (s_kanal[i]) {
        ledc_stop(LEDC_LOW_SPEED_MODE, s_kanal[i] - 1, 0);
        s_kanal[i] = 0;
    }
    gpio_reset_pin(g); /* Eingang mit Pull-up */
    esp_err_t err = ESP_OK;
    switch (art) {
    case BOARD_PIN_FREI: gpio_set_direction(g, GPIO_MODE_DISABLE); gpio_set_pull_mode(g, GPIO_FLOATING); break;
    case BOARD_PIN_EIN: case BOARD_PIN_EIN_HOCH: case BOARD_PIN_EIN_RUNTER:
        gpio_set_direction(g, GPIO_MODE_INPUT);
        gpio_set_pull_mode(g, art == BOARD_PIN_EIN ? GPIO_FLOATING : art == BOARD_PIN_EIN_HOCH ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
        break;
    case BOARD_PIN_AUSGANG:
        gpio_set_pull_mode(g, GPIO_FLOATING);
        gpio_set_level(g, wert);
        err = gpio_set_direction(g, GPIO_MODE_INPUT_OUTPUT);
        break;
    case BOARD_PIN_PWM: gpio_set_pull_mode(g, GPIO_FLOATING); err = pwm(i, wert); break;
    case BOARD_PIN_MESSEN: gpio_set_pull_mode(g, GPIO_FLOATING); err = messen(i); break;
    }
    s_art[i] = err == ESP_OK ? art : BOARD_PIN_FREI;
    return err;
}

board_pin_t board_pin_art(int i) { return s_art[i]; }

int board_pin_lesen(int i)
{
    if (s_art[i] == BOARD_PIN_FREI) return -1;
    if (s_art[i] == BOARD_PIN_PWM) return s_wert[i];
    if (s_art[i] != BOARD_PIN_MESSEN) return gpio_get_level(BOARD_PINS[i]);
    adc_channel_t k;
    int summe = 0, n = 0, mv;
    for (int v = 0, roh; adc_kanal(i, &k) && v < 16; v++) if (adc_oneshot_read(s_adc, k, &roh) == ESP_OK) summe += roh, n++;
    if (!n) return -1;
    if (s_eichung && adc_cali_raw_to_voltage(s_eichung, summe / n, &mv) == ESP_OK) return mv;
    return summe / n * 3300 / 4095; /* ohne Eichwerte im Chip nur ein grober Wert */
}

bool board_pin_geeicht(void) { return s_eichung != NULL; }

/* ---- UART ---- */

static const struct { uart_port_t port; int tx, rx; } BUCHSE[] = { { UART_NUM_1, PIN_J2_TX, PIN_J2_RX }, { UART_NUM_3, PIN_J10_TX, PIN_J10_RX } };
#define TEXT_(x) #x
#define TEXT(x) TEXT_(x)
const char *const BOARD_BUCHSEN[2] = { "J2: TX an GPIO " TEXT(PIN_J2_TX) ", RX an GPIO " TEXT(PIN_J2_RX),
                                       "J10: TX an GPIO " TEXT(PIN_J10_TX) ", RX an GPIO " TEXT(PIN_J10_RX) };
static int s_offen = -1;

esp_err_t board_seriell_start(int buchse, int baud)
{
    board_seriell_stopp();
    const uart_port_t p = BUCHSE[buchse].port;
    const uart_config_t cfg = { .baud_rate = baud, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
                                .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT };
    ESP_RETURN_ON_ERROR(uart_driver_install(p, 8192, 1024, 0, NULL, 0), TAG, "UART");
    esp_err_t err = uart_param_config(p, &cfg);
    if (err == ESP_OK) err = uart_set_pin(p, BUCHSE[buchse].tx, BUCHSE[buchse].rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) uart_driver_delete(p);
    else s_offen = buchse;
    return err;
}

int board_seriell_lesen(void *ziel, int platz, int ms)
{
    return s_offen < 0 ? -1 : uart_read_bytes(BUCHSE[s_offen].port, ziel, platz, pdMS_TO_TICKS(ms));
}

int board_seriell_schreiben(const void *daten, int n) { return s_offen < 0 ? -1 : uart_write_bytes(BUCHSE[s_offen].port, daten, n); }

void board_seriell_stopp(void)
{
    if (s_offen >= 0) uart_driver_delete(BUCHSE[s_offen].port);
    s_offen = -1;
}
