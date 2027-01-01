#include "board.h"
#include "board_pins.h"

#include <math.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/temperature_sensor.h"
#include "esp_check.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "board";

static i2c_master_bus_handle_t s_i2c;
static esp_lcd_panel_io_handle_t s_dbi_io;
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_touch;
static lv_display_t *s_display;

static esp_err_t power_init(void)
{
    static esp_ldo_channel_handle_t mipi, io;
    const esp_ldo_channel_config_t mipi_cfg = { .chan_id = LDO_MIPI_CHANNEL, .voltage_mv = LDO_MIPI_MV };
    const esp_ldo_channel_config_t io_cfg = { .chan_id = LDO_IO_CHANNEL, .voltage_mv = LDO_IO_MV };
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&mipi_cfg, &mipi), TAG, "LDO MIPI");
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&io_cfg, &io), TAG, "LDO I2C/SD");
    return ESP_OK;
}

static esp_err_t backlight_init(void)
{
    const gpio_config_t power = { .pin_bit_mask = 1ULL << PIN_LCD_POWER, .mode = GPIO_MODE_OUTPUT };
    ESP_RETURN_ON_ERROR(gpio_config(&power), TAG, "GPIO Licht");
    gpio_set_level(PIN_LCD_POWER, 0);

    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_11_BIT,
        .freq_hz = 30000,
        .clk_cfg = LEDC_USE_PLL_DIV_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "PWM-Timer");
    const ledc_channel_config_t channel = {
        .gpio_num = PIN_LCD_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
    };
    return ledc_channel_config(&channel);
}

esp_err_t board_backlight_set(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    /* Kennlinie aus Elecrows V1.2-Beispiel: 218 bis 2000 von 2047 */
    const uint32_t duty = percent ? 200 + percent * 18 : 0;
    gpio_set_level(PIN_LCD_POWER, percent > 0);
    ESP_RETURN_ON_ERROR(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty), TAG, "PWM");
    return ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static esp_err_t display_init(void)
{
    esp_lcd_dsi_bus_handle_t dsi;
    const esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = 2,
        .phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = 900,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_cfg, &dsi), TAG, "DSI-Bus");

    const esp_lcd_dbi_io_config_t dbi_cfg = { .virtual_channel = 0, .lcd_cmd_bits = 8, .lcd_param_bits = 8 };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi, &dbi_cfg, &s_dbi_io), TAG, "DBI");

    const esp_lcd_dpi_panel_config_t dpi_cfg = {
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = 52, /* mit den Zeitwerten unten rund 60 Hz, wie Espressifs Vorgabe für den EK79007 */
        .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565,
        .num_fbs = 2, /* zwei volle Bilder im PSRAM, gewechselt wird nur zwischen zwei Bildern */
        .video_timing = {
            .h_size = BOARD_LCD_WIDTH,
            .v_size = BOARD_LCD_HEIGHT,
            .hsync_back_porch = 160,
            .hsync_pulse_width = 10,
            .hsync_front_porch = 160,
            .vsync_back_porch = 23,
            .vsync_pulse_width = 1,
            .vsync_front_porch = 12,
        },
        .flags.use_dma2d = true,
    };
    ek79007_vendor_config_t vendor_cfg = { .mipi_config = { .dsi_bus = dsi, .dpi_config = &dpi_cfg } };
    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RESET,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ek79007(s_dbi_io, &panel_cfg, &s_panel), TAG, "EK79007");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "Panel-Reset");
    return esp_lcd_panel_init(s_panel);
}

/* Im Leerlauf meldet der GT911 selten eine einzelne Berührung genau auf der äußersten Pixelreihe (gemessen: y = 0 und
 * x = 1023). Was dort beginnt, zählt erst, wenn es sich von der Kante löst. */
static void kante_filtern(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *staerke, uint8_t *anzahl,
                          uint8_t platz)
{
    static bool liegt;
    if (!*anzahl) {
        liegt = false;
    } else if (!liegt) {
        const bool kante = x[0] == 0 || y[0] == 0 || x[0] >= BOARD_LCD_WIDTH - 1 || y[0] >= BOARD_LCD_HEIGHT - 1;
        if (kante) *anzahl = 0;
        else liegt = true;
    }
}

static esp_err_t touch_init(void)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_i2c), TAG, "I2C");
    /* Nach dem Einschalten liegt SDA auf low, bis der Bus einmal getaktet wurde (am Gerät gemessen) */
    ESP_RETURN_ON_ERROR(i2c_master_bus_reset(s_i2c), TAG, "I2C-Bus freitakten");

    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_cfg.scl_speed_hz = 400000;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(s_i2c, &io_cfg, &io), TAG, "Touch-IO");

    esp_lcd_touch_io_gt911_config_t gt_cfg = { .dev_addr = io_cfg.dev_addr };
    const esp_lcd_touch_config_t touch_cfg = {
        .x_max = BOARD_LCD_WIDTH,
        .y_max = BOARD_LCD_HEIGHT,
        .rst_gpio_num = PIN_TOUCH_RESET,
        .int_gpio_num = PIN_TOUCH_INT,
        .process_coordinates = kante_filtern,
        .driver_data = &gt_cfg,
    };
    return esp_lcd_touch_new_i2c_gt911(io, &touch_cfg, &s_touch);
}

static esp_err_t lvgl_init(void)
{
    lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    port_cfg.task_stack = 16 * 1024;
    port_cfg.task_affinity = 1;
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port_cfg), TAG, "LVGL");

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = s_dbi_io,
        .panel_handle = s_panel,
        .buffer_size = BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT,
        .double_buffer = true,
        .hres = BOARD_LCD_WIDTH,
        .vres = BOARD_LCD_HEIGHT,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags.direct_mode = true,
    };
    const lvgl_port_display_dsi_cfg_t dsi_cfg = { .flags.avoid_tearing = true };
    s_display = lvgl_port_add_disp_dsi(&disp_cfg, &dsi_cfg);
    ESP_RETURN_ON_FALSE(s_display, ESP_FAIL, TAG, "LVGL-Display");
    return ESP_OK;
}

esp_err_t board_init(void)
{
    ESP_RETURN_ON_ERROR(power_init(), TAG, "Versorgung");
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "Licht");
    ESP_RETURN_ON_ERROR(display_init(), TAG, "Display");
    ESP_RETURN_ON_ERROR(lvgl_init(), TAG, "LVGL");

    esp_err_t err = touch_init();
    if (err == ESP_OK) {
        const lvgl_port_touch_cfg_t cfg = { .disp = s_display, .handle = s_touch };
        if (!lvgl_port_add_touch(&cfg)) err = ESP_FAIL;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Touch fehlt, weiter ohne: %s", esp_err_to_name(err));
        s_touch = NULL;
    }
    return ESP_OK;
}

bool board_touch_ok(void) { return s_touch != NULL; }
bool board_lvgl_lock(int timeout_ms) { return lvgl_port_lock(timeout_ms < 0 ? 0 : timeout_ms); }
void board_lvgl_unlock(void) { lvgl_port_unlock(); }

const void *board_framebuffer(void)
{
    void *a = NULL, *b = NULL;
    esp_lcd_dpi_panel_get_frame_buffer(s_panel, 2, &a, &b);
    /* LVGL zeichnet als Nächstes in den aktiven Puffer, der andere ist zu sehen */
    return lv_display_get_buf_active(s_display)->data == a ? b : a;
}

esp_err_t board_drehen(bool kopfueber)
{
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel, kopfueber, kopfueber), TAG, "Drehen");
    if (!s_touch) return ESP_OK;
    ESP_RETURN_ON_ERROR(esp_lcd_touch_set_mirror_x(s_touch, kopfueber), TAG, "Touch drehen");
    return esp_lcd_touch_set_mirror_y(s_touch, kopfueber);
}

float board_temperatur(void)
{
    static temperature_sensor_handle_t fuehler;
    static bool versucht;
    if (!versucht) {
        versucht = true;
        const temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
        if (temperature_sensor_install(&cfg, &fuehler) != ESP_OK || temperature_sensor_enable(fuehler) != ESP_OK) fuehler = NULL;
    }
    float grad;
    return fuehler && temperature_sensor_get_celsius(fuehler, &grad) == ESP_OK ? grad : NAN;
}

int board_i2c_suchen(uint8_t *adressen, int platz)
{
    int n = 0;
    for (int a = 0x08; a < 0x78 && n < platz && s_i2c; a++) {
        if (i2c_master_probe(s_i2c, a, 20) == ESP_OK) adressen[n++] = a;
    }
    return n;
}
