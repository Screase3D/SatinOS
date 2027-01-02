#include "sys_info.h"

#include "board.h"
#include "esp_clk_tree.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *grund(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "eingeschaltet";
    case ESP_RST_SW: return "neu gestartet";
    case ESP_RST_DEEPSLEEP: return "aufgewacht";
    case ESP_RST_PANIC: return "Absturz";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "hing fest";
    case ESP_RST_BROWNOUT: return "Spannung zu niedrig";
    default: return "anderer Grund";
    }
}

void sys_info(sys_info_t *z)
{
    static int64_t vorher;
    static uint32_t leer[2];
    const int64_t jetzt = esp_timer_get_time();
    for (int k = 0; k < 2; k++) {
        /* Die Zähler laufen in Mikrosekunden mit 32 Bit, die Differenz stimmt auch über den Überlauf */
        const uint32_t l = ulTaskGetIdleRunTimeCounterForCore(k);
        const int64_t frei = (uint32_t)(l - leer[k]), d = jetzt - vorher;
        z->last[k] = d > 0 && vorher ? (int)(100 - frei * 100 / d) : 0;
        if (z->last[k] < 0) z->last[k] = 0;
        if (z->last[k] > 100) z->last[k] = 100;
        leer[k] = l;
    }
    vorher = jetzt;
    z->intern_frei = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    z->intern_gesamt = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    z->psram_frei = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    z->psram_gesamt = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    z->grad = board_temperatur();
    z->laufzeit_s = jetzt / 1000000;
    uint32_t hz = 0;
    esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &hz);
    z->takt_mhz = hz / 1000000;
    z->neustart = grund();
}

/* Der Umweg über den Neustart spart das Abschalten von Display, WLAN und USB von Hand: Danach ist alles aus, auch das Licht. */
#define AUS 0x53617441u
static RTC_NOINIT_ATTR struct { uint32_t kennung, sekunden, probe; } s_aus;

void sys_ausschalten(int sekunden)
{
    s_aus.sekunden = sekunden;
    s_aus.probe = ~(uint32_t)sekunden;
    s_aus.kennung = AUS;
    esp_restart();
}

void sys_ausschalten_pruefen(void)
{
    const bool aus = esp_reset_reason() == ESP_RST_SW && s_aus.kennung == AUS && s_aus.probe == ~s_aus.sekunden;
    s_aus.kennung = 0; /* gilt nur einmal, sonst käme das Gerät nie wieder hoch */
    if (!aus) return;
    board_funk_ruhe();
    if (s_aus.sekunden) esp_sleep_enable_timer_wakeup(s_aus.sekunden * 1000000ULL);
    esp_deep_sleep_start();
}
