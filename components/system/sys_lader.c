#include "sys_lader.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static sys_auftrag_t s_a;
static sys_bild_t s_bild;
static sys_bild_fehler_t s_fehler;
static volatile bool s_laeuft, s_da, s_halt;

static bool weiter(void *daten)
{
    /* Auf Kern 0 wacht der Watchdog über den Leerlauf, und WLAN und Ton sollen auch drankommen */
    static int64_t zuletzt;
    const int64_t t = esp_timer_get_time();
    if (t - zuletzt > 30000) {
        vTaskDelay(1);
        zuletzt = esp_timer_get_time();
    }
    return !s_halt;
}

static void lader(void *arg)
{
    s_fehler = sys_lader_arbeit(&s_a, &s_bild);
    s_da = true; /* zuerst, sonst könnte der andere Kern dazwischen schon den nächsten Auftrag starten */
    sys_lader_nacharbeit(&s_a);
    s_laeuft = false;
    vTaskDelete(NULL);
}

bool sys_lader_start(const sys_auftrag_t *a)
{
    if (s_laeuft || s_da) return false;
    s_a = *a;
    s_a.wunsch.weiter = weiter;
    s_halt = false;
    s_laeuft = true;
    if (xTaskCreatePinnedToCore(lader, "bilder", 6144, NULL, 1, NULL, 0) != pdPASS) s_laeuft = false;
    return s_laeuft;
}

bool sys_lader_holen(sys_bild_fehler_t *fehler, sys_bild_t *bild)
{
    if (!s_da) return false;
    *fehler = s_fehler;
    *bild = s_bild;
    s_da = false;
    return true;
}

void sys_lader_abbrechen(bool warten)
{
    s_halt = true;
    for (int i = 0; warten && s_laeuft && i < 300; i++) vTaskDelay(pdMS_TO_TICKS(10));
}
