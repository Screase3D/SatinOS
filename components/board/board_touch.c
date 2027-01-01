/* Touch abfragen. Der GT911 meldet sich etwa 100-mal je Sekunde über INT, solange ein Finger liegt. Ein eigener Task holt
 * jede Meldung sofort ab. Würde erst der LVGL-Task lesen, gingen Tipper verloren, die in das Zeichnen einer Seite fallen. */
#include "board_touch.h"

#include "board.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define STATUS 0x814E
#define PUNKTE 5
#define ABHEBEN_MS 25   /* so lange darf der Kontakt aussetzen, ohne dass es als Loslassen zählt */
#define STILL_MS 500    /* kommt so lange gar nichts mehr, ist das Loslassen verloren gegangen */
#define LEERLAUF_MS 200 /* auch ohne Meldung nachsehen, falls eine verloren ging */
#define SCHLANGE 32

static const char *TAG = "touch";
static esp_lcd_panel_io_handle_t s_io;
static TaskHandle_t s_task;
static portMUX_TYPE s_sperre = portMUX_INITIALIZER_UNLOCKED;
static board_finger_t s_q[SCHLANGE];
static int s_von, s_anzahl;
static board_eichung_t s_e = BOARD_EICHUNG_WERK;
static volatile bool s_kopf;

static uint32_t jetzt(void) { return esp_timer_get_time() / 1000; }

/* ---- Schlange zwischen Task und LVGL ---- */

static void anhaengen(board_finger_t f)
{
    portENTER_CRITICAL(&s_sperre);
    board_finger_t *l = s_anzahl ? &s_q[(s_von + s_anzahl - 1) % SCHLANGE] : NULL;
    board_finger_t *v = s_anzahl > 1 ? &s_q[(s_von + s_anzahl - 2) % SCHLANGE] : NULL;
    /* Bewegungen zusammenfassen, aber Auflegen und Loslassen nie schlucken */
    if (f.liegt && l && l->liegt && v && v->liegt) {
        *l = f;
    } else if (s_anzahl < SCHLANGE) {
        s_q[(s_von + s_anzahl++) % SCHLANGE] = f;
    } else if (!f.liegt) {
        *l = f; /* voll: wenigstens das Ende muss ankommen */
    }
    portEXIT_CRITICAL(&s_sperre);
    board_touch_wecken();
}

bool board_touch_holen(board_finger_t *ziel)
{
    portENTER_CRITICAL(&s_sperre);
    const bool da = s_anzahl > 0;
    if (da) {
        *ziel = s_q[s_von];
        s_von = (s_von + 1) % SCHLANGE;
        s_anzahl--;
    }
    portEXIT_CRITICAL(&s_sperre);
    return da;
}

void board_touch_wecken(void) { lvgl_port_task_wake(LVGL_PORT_EVENT_TOUCH, NULL); }

void board_touch_melden(int x, int y, bool liegt)
{
    anhaengen((board_finger_t){ LV_CLAMP(0, x, BOARD_LCD_WIDTH - 1), LV_CLAMP(0, y, BOARD_LCD_HEIGHT - 1), liegt, jetzt() });
}

/* ---- Messen ---- */

void board_touch_eichen(const board_eichung_t *e)
{
    portENTER_CRITICAL(&s_sperre);
    s_e = *e;
    portEXIT_CRITICAL(&s_sperre);
}

void board_touch_drehen(bool kopfueber) { s_kopf = kopfueber; }

static void melden(int x, int y, bool liegt)
{
    portENTER_CRITICAL(&s_sperre);
    const board_eichung_t e = s_e;
    portEXIT_CRITICAL(&s_sperre);
    x = (x * e.mx + e.vx * 100 + 500) / 1000;
    y = (y * e.my + e.vy * 100 + 500) / 1000;
    if (s_kopf) {
        x = BOARD_LCD_WIDTH - 1 - x;
        y = BOARD_LCD_HEIGHT - 1 - y;
    }
    board_touch_melden(x, y, liegt);
}

static void IRAM_ATTR gemeldet(esp_lcd_touch_handle_t t)
{
    BaseType_t w = pdFALSE;
    vTaskNotifyGiveFromISR(s_task, &w);
    portYIELD_FROM_ISR(w);
}

/* Liefert die Zahl der Finger, oder -1 wenn es nichts Neues gibt */
static int lesen(uint8_t *punkte)
{
    uint8_t stand;
    const uint8_t null = 0;
    if (esp_lcd_panel_io_rx_param(s_io, STATUS, &stand, 1) != ESP_OK || !(stand & 0x80)) return -1;
    int n = stand & 0x0F;
    if (n > PUNKTE) n = -1;
    if (n > 0 && esp_lcd_panel_io_rx_param(s_io, STATUS + 1, punkte, n * 8) != ESP_OK) n = -1;
    esp_lcd_panel_io_tx_param(s_io, STATUS, &null, 1); /* erst danach legt der Baustein die nächste Messung ab */
    return n;
}

static void abfragen(void *arg)
{
    bool liegt = false;
    int id = 0, x = 0, y = 0;
    uint32_t letzte = 0, weg = 0; /* letzte Meldung, Beginn des Abhebens */
    uint8_t p[PUNKTE * 8];
    lesen(p); /* eine alte Messung aus der Zeit vor dem Start wegräumen */
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(!liegt ? LEERLAUF_MS : weg ? 5 : 30));
        const int n = lesen(p);
        const uint32_t t = jetzt();
        if (n >= 0) letzte = t;
        /* Dem Finger folgen, der zuerst lag. Ein zweiter oder der Handballen lenkt nicht ab. */
        int i = 0;
        while (liegt && i < n && p[i * 8] != id) i++;
        if (n > 0 && i < n) {
            const int px = p[i * 8 + 1] | p[i * 8 + 2] << 8, py = p[i * 8 + 3] | p[i * 8 + 4] << 8;
            /* Im Leerlauf meldet der GT911 selten eine einzelne Berührung genau auf der äußersten Pixelreihe (gemessen: y = 0
             * und x = 1023). Was dort beginnt, zählt erst, wenn es sich von der Kante löst. */
            if (!liegt && (px == 0 || py == 0 || px >= BOARD_LCD_WIDTH - 1 || py >= BOARD_LCD_HEIGHT - 1)) continue;
            id = p[i * 8];
            x = px;
            y = py;
            weg = 0;
            liegt = true;
            melden(x, y, true);
        } else if (liegt) {
            if (n >= 0 && !weg) weg = t | 1;
            if ((weg && t - weg >= ABHEBEN_MS) || t - letzte >= STILL_MS) {
                liegt = false;
                weg = 0;
                melden(x, y, false);
            }
        }
    }
}

esp_err_t board_touch_start(esp_lcd_panel_io_handle_t io, esp_lcd_touch_handle_t touch)
{
    s_io = io;
    /* Kern 0 und über der Oberfläche, die auf Kern 1 zeichnet. Ohne Finger sieht der Task nur fünfmal je Sekunde nach. */
    if (xTaskCreatePinnedToCore(abfragen, "touch", 3072, NULL, 10, &s_task, 0) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "Abfrage läuft");
    return esp_lcd_touch_register_interrupt_callback(touch, gemeldet);
}
