#include "sys_entwicklung.h"

#include "sdkconfig.h"
#if CONFIG_SATINOS_ENTWICKLUNG
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "board.h"
#include "driver/jpeg_encode.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "entwicklung";
static uint32_t s_bilder, s_render_ms, s_render_max, s_start;

static void zeichnen(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) {
        s_start = lv_tick_get();
    } else {
        const uint32_t d = lv_tick_elaps(s_start);
        s_bilder++;
        s_render_ms += d;
        if (d > s_render_max) s_render_max = d;
    }
}

static void beruehrt(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_event_get_target(e), &p);
    ESP_LOGI(TAG, "berührt bei %d,%d", (int)p.x, (int)p.y);
}

static void messwerte(void)
{
    ESP_LOGI(TAG, "%u Bilder, Zeichnen im Mittel %.1f ms, längstens %u ms, intern frei %u KB (kleinster Stand %u KB), "
             "PSRAM frei %u KB", (unsigned)s_bilder, s_bilder ? (double)s_render_ms / s_bilder : 0.0,
             (unsigned)s_render_max, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    s_bilder = s_render_ms = s_render_max = 0;
}

static void foto(void)
{
    const size_t roh = BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * 2;
    size_t ein_platz = 0, aus_platz = 0;
    const jpeg_encode_memory_alloc_cfg_t ein_cfg = { .buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER };
    const jpeg_encode_memory_alloc_cfg_t aus_cfg = { .buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER };
    uint8_t *ein = jpeg_alloc_encoder_mem(roh, &ein_cfg, &ein_platz);
    uint8_t *aus = jpeg_alloc_encoder_mem(roh / 2, &aus_cfg, &aus_platz);
    jpeg_encoder_handle_t enc = NULL;
    const jpeg_encode_engine_cfg_t engine = { .timeout_ms = 500 };
    uint32_t n = 0;
    esp_err_t err = ein && aus ? jpeg_new_encoder_engine(&engine, &enc) : ESP_ERR_NO_MEM;
    if (err == ESP_OK && board_lvgl_lock(1000)) {
        memcpy(ein, board_framebuffer(), roh);
        board_lvgl_unlock();
        const jpeg_encode_cfg_t cfg = { .src_type = JPEG_ENCODE_IN_FORMAT_RGB565, .sub_sample = JPEG_DOWN_SAMPLING_YUV444,
                                        .image_quality = 95, .width = BOARD_LCD_WIDTH, .height = BOARD_LCD_HEIGHT };
        err = jpeg_encoder_process(enc, &cfg, ein, roh, aus, aus_platz, &n);
    }
    if (err == ESP_OK) {
        char kopf[32];
        const int k = snprintf(kopf, sizeof kopf, "\n#FOTO %u\n", (unsigned)n);
        esp_log_level_set("*", ESP_LOG_NONE); /* kein Log zwischen den Bilddaten */
        uart_write_bytes(UART_NUM_0, kopf, k);
        uart_write_bytes(UART_NUM_0, aus, n);
        uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(60000));
        esp_log_level_set("*", ESP_LOG_INFO);
    } else {
        ESP_LOGE(TAG, "Foto: %s", esp_err_to_name(err));
    }
    if (enc) jpeg_del_encoder_engine(enc);
    free(ein);
    free(aus);
}

static void vollbild(void)
{
    s_bilder = s_render_ms = s_render_max = 0;
    for (int i = 0; i < 10; i++) {
        if (board_lvgl_lock(1000)) {
            lv_obj_invalidate(lv_screen_active());
            board_lvgl_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(400));
    }
    messwerte();
}

static void uhr(void)
{
    char z[11] = { 0 };
    if (uart_read_bytes(UART_NUM_0, z, 10, pdMS_TO_TICKS(500)) != 10) return;
    const struct timeval t = { .tv_sec = strtoll(z, NULL, 10) };
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    settimeofday(&t, NULL);
}

static void aufgabe(void *arg)
{
    for (uint8_t b;;) {
        if (uart_read_bytes(UART_NUM_0, &b, 1, portMAX_DELAY) != 1) continue;
        if (b == 'F') foto();
        if (b == 'M') messwerte();
        if (b == 'T') uhr();
        if (b == 'V') vollbild();
    }
}

void sys_entwicklung_start(void)
{
    if (uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0) != ESP_OK) return;
    if (board_lvgl_lock(1000)) {
        lv_display_add_event_cb(lv_display_get_default(), zeichnen, LV_EVENT_RENDER_START, NULL);
        lv_display_add_event_cb(lv_display_get_default(), zeichnen, LV_EVENT_RENDER_READY, NULL);
        for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) {
            lv_indev_add_event_cb(i, beruehrt, LV_EVENT_PRESSED, NULL);
        }
        board_lvgl_unlock();
    }
    xTaskCreate(aufgabe, "entwicklung", 6144, NULL, 2, NULL);
}
#else
void sys_entwicklung_start(void) {}
#endif
