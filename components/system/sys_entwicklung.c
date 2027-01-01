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
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "soc/dw_gdma_struct.h"
#include "soc/mipi_dsi_bridge_struct.h"
#include "soc/mipi_dsi_host_struct.h"
#include "sys_wlan.h"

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

/* Beobachtet drei Sekunden lang, wie das Bild zum Display fließt: Abstand der Bildanfänge beim Lesen aus dem PSRAM
 * und die Fehlerbits der Displayverbindung */
static void displayverbindung(void)
{
    int kanal = -1;
    uint32_t vorher[4], st0 = 0, st1 = 0, fehler = 0;
    for (int i = 0; i < 4; i++) vorher[i] = DW_GDMA.ch[i].sar0.sar0;
    esp_rom_delay_us(3000);
    for (int i = 0; i < 4; i++) if (DW_GDMA.ch[i].sar0.sar0 != vorher[i]) kanal = i;
    if (kanal < 0) {
        ESP_LOGW(TAG, "Displayverbindung: kein Datenfluss gefunden");
        return;
    }
    (void)MIPI_DSI_HOST.int_st0.val;
    (void)MIPI_DSI_HOST.int_st1.val;
    int n = 0, kurz = 1 << 30, lang = 0, ausreisser = 0, pause_max = 0;
    int64_t summe = 0, letzter = 0, t0 = esp_timer_get_time(), bewegt = t0;
    uint32_t alt = DW_GDMA.ch[kanal].sar0.sar0;
    while (esp_timer_get_time() - t0 < 3000000) {
        const uint32_t a = DW_GDMA.ch[kanal].sar0.sar0;
        const int64_t t = esp_timer_get_time();
        if (a != alt) {
            if (t - bewegt > pause_max) pause_max = t - bewegt;
            bewegt = t;
        }
        if (a + 600000 < alt || a > alt + 600000) { /* Bildanfang, auch beim Wechsel des Puffers */
            if (letzter) {
                const int d = t - letzter;
                n++;
                summe += d;
                if (d < kurz) kurz = d;
                if (d > lang) lang = d;
                if (n > 1 && abs(d - (int)(summe / n)) > 500) ausreisser++;
            }
            letzter = t;
        }
        alt = a;
        const uint32_t f0 = MIPI_DSI_HOST.int_st0.val, f1 = MIPI_DSI_HOST.int_st1.val;
        if (f0 | f1) fehler++;
        st0 |= f0;
        st1 |= f1;
    }
    ESP_LOGI(TAG, "Displayverbindung: %d Bilder, Abstand %d bis %d us, Mittel %d us, %d Ausreißer, längste Lesepause %d us, "
             "Fehlerbits %08x %08x (%u mal), Brücke %08x", n, kurz, lang, n ? (int)(summe / n) : 0, ausreisser, pause_max,
             (unsigned)st0, (unsigned)st1, (unsigned)fehler, (unsigned)MIPI_DSI_BRIDGE.int_raw.val);
}

static void licht(void)
{
    char z[4] = { 0 };
    if (uart_read_bytes(UART_NUM_0, z, 3, pdMS_TO_TICKS(500)) == 3) board_backlight_set(atoi(z));
}

/* Nur Zahlen, Netznamen gehören nicht ins Log */
static void wlan(void)
{
    sys_wlan_stand_t s;
    sys_wlan_stand(&s);
    const uint32_t vorher = s.suche_nr;
    const int64_t t0 = esp_timer_get_time();
    sys_wlan_suchen();
    for (int i = 0; i < 100 && s.suche_nr == vorher; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        sys_wlan_stand(&s);
    }
    sys_wlan_netz_t *n = calloc(24, sizeof *n);
    const int anzahl = n ? sys_wlan_netze(n, 24) : 0;
    ESP_LOGI(TAG, "WLAN Zustand %d, Fehler %d, Suche %s nach %d ms, %d Netze, stärkstes %d dBm, schwächstes %d dBm",
             s.zustand, s.fehler, s.suche_nr == vorher ? "ohne Ergebnis" : "fertig",
             (int)((esp_timer_get_time() - t0) / 1000), anzahl, anzahl ? n[0].rssi : 0, anzahl ? n[anzahl - 1].rssi : 0);
    free(n);
}

/* Zweites Eingabegerät, das nur auf Befehl tippt */
static lv_point_t s_punkt;
static int s_gedrueckt;

static void tippen_lesen(lv_indev_t *i, lv_indev_data_t *d)
{
    d->point = s_punkt;
    d->state = s_gedrueckt > 0 ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (s_gedrueckt > 0) s_gedrueckt--;
}

static void tippen(void)
{
    char z[9] = { 0 };
    if (uart_read_bytes(UART_NUM_0, z, 8, pdMS_TO_TICKS(500)) != 8) return;
    const int w = atoi(z);
    if (!board_lvgl_lock(1000)) return;
    s_punkt = (lv_point_t){ w / 10000, w % 10000 };
    s_gedrueckt = 3;
    board_lvgl_unlock();
}

static void uhr(void)
{
    char z[11] = { 0 };
    if (uart_read_bytes(UART_NUM_0, z, 10, pdMS_TO_TICKS(500)) != 10) return;
    const struct timeval t = { .tv_sec = strtoll(z, NULL, 10) };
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
        if (b == 'W') wlan();
        if (b == 'D') displayverbindung();
        if (b == 'L') licht();
        if (b == 'P') tippen();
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
        lv_indev_t *i = lv_indev_create();
        lv_indev_set_type(i, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(i, tippen_lesen);
        board_lvgl_unlock();
    }
    xTaskCreate(aufgabe, "entwicklung", 6144, NULL, 2, NULL);
}
#else
void sys_entwicklung_start(void) {}
#endif
