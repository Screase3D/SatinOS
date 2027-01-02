/* Der Weg über das Kabel: eine herstellereigene USB-Schnittstelle mit je einem Bulk-Endpunkt pro Richtung an der Buchse J16.
 * Über die "Microsoft OS 2.0"-Angaben lädt Windows von selbst seinen eigenen Treiber WinUSB, es ist nichts zu installieren.
 * Eine Kopplung wie über WLAN gibt es hier nicht: Wer das Kabel steckt, hat das Display in der Hand. */
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sys_pc_intern.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tusb.h"

#define BITTE_MS 0x20   /* Windows fragt damit die Angaben unten ab */
#define BITTE_NEU 0x21  /* das Programm fängt von vorn an, angefangene Blöcke verfallen */
#define EP_RAUS 0x01
#define EP_REIN 0x81
#define MS_LANG 162

static const char *TAG = "pc_usb";
static SemaphoreHandle_t s_m;
static bool s_laeuft;
static _Atomic bool s_da;

static const tusb_desc_device_t GERAET = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0210, /* ab hier fragt Windows nach den Zusatzangaben */
    .bDeviceClass = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = TINYUSB_ESPRESSIF_VID,
    .idProduct = 0x4010,
    .bcdDevice = 0x0100, /* erhöhen, wenn sich an den Schnittstellen etwas ändert, Windows merkt sich die Angaben je Stand */
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};
static const tusb_desc_device_qualifier_t GERAET_ANDERS = {
    .bLength = sizeof(tusb_desc_device_qualifier_t),
    .bDescriptorType = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB = 0x0210,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1,
};
#define LANG (TUD_CONFIG_DESC_LEN + TUD_VENDOR_DESC_LEN)
static const uint8_t SCHNELL[] = { TUD_CONFIG_DESCRIPTOR(1, 1, 0, LANG, 0, 500), TUD_VENDOR_DESCRIPTOR(0, 0, EP_RAUS, EP_REIN, 512) };
static const uint8_t LANGSAM[] = { TUD_CONFIG_DESCRIPTOR(1, 1, 0, LANG, 0, 500), TUD_VENDOR_DESCRIPTOR(0, 0, EP_RAUS, EP_REIN, 64) };
static char s_nummer[13];
static const char *TEXTE[] = { (const char[]){ 0x09, 0x04 }, "SatinOS", "SatinOS Display", s_nummer };

static const uint8_t BOS[] = { TUD_BOS_DESCRIPTOR(TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN, 1), TUD_BOS_MS_OS_20_DESCRIPTOR(MS_LANG, BITTE_MS) };

#define W(c) (c), 0
static const uint8_t MS[] = {
    U16_TO_U8S_LE(10), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR), U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_LANG),
    U16_TO_U8S_LE(20), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID), 'W', 'I', 'N', 'U', 'S', 'B', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* DeviceInterfaceGUIDs, daran findet das Windows-Programm das Display */
    U16_TO_U8S_LE(132), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY), U16_TO_U8S_LE(7), U16_TO_U8S_LE(42),
    W('D'), W('e'), W('v'), W('i'), W('c'), W('e'), W('I'), W('n'), W('t'), W('e'), W('r'), W('f'), W('a'), W('c'), W('e'), W('G'), W('U'), W('I'), W('D'), W('s'), W(0),
    U16_TO_U8S_LE(80),
    W('{'), W('5'), W('6'), W('D'), W('F'), W('3'), W('1'), W('9'), W('C'), W('-'), W('8'), W('E'), W('4'), W('3'), W('-'), W('4'), W('A'), W('7'), W('B'), W('-'),
    W('9'), W('1'), W('D'), W('0'), W('-'), W('2'), W('B'), W('6'), W('C'), W('7'), W('E'), W('0'), W('A'), W('5'), W('F'), W('4'), W('1'), W('}'), W(0), W(0),
};
#undef W
_Static_assert(sizeof MS == MS_LANG, "Länge der Microsoft-Angaben");

uint8_t const *tud_descriptor_bos_cb(void) { return BOS; }

/* ---- Senden: kurze Blöcke sammeln sich hier, bis der Endpunkt frei ist. Der USB-Task darf selbst nicht warten. ---- */

static uint8_t s_stau[1024];
static size_t s_stau_n;

static void anstossen(void)
{
    if (!s_stau_n || !tud_vendor_mounted() || !tud_vendor_write_available()) return;
    size_t n = s_stau_n < 500 ? s_stau_n : 500; /* unter 512, damit der PC das Ende jeder Übertragung erkennt */
    n = tud_vendor_write(s_stau, n);
    memmove(s_stau, s_stau + n, s_stau_n -= n);
}

static bool senden(const uint8_t *d, size_t n)
{
    xSemaphoreTake(s_m, portMAX_DELAY);
    const bool passt = s_stau_n + n <= sizeof s_stau;
    if (passt) {
        memcpy(s_stau + s_stau_n, d, n);
        s_stau_n += n;
    }
    anstossen();
    xSemaphoreGive(s_m);
    return passt;
}

void tud_vendor_tx_cb(uint8_t nr, uint32_t n)
{
    xSemaphoreTake(s_m, portMAX_DELAY);
    anstossen();
    xSemaphoreGive(s_m);
}

/* ---- Empfangen ---- */

#if !CFG_TUD_VENDOR_RX_NEED_ZLP || CFG_TUD_VENDOR_RX_EPSIZE < 4096
#error "TinyUSB nimmt nur 512 Byte je Übertragung an, das kostet Bilder. Siehe CMakeLists.txt und sdkconfig.defaults"
#endif

void tud_vendor_rx_cb(uint8_t nr, const uint8_t *d, uint16_t n) { pc_daten(PC_USB, d, n); }

bool tud_vendor_control_xfer_cb(uint8_t port, uint8_t stufe, tusb_control_request_t const *r)
{
    if (stufe != CONTROL_STAGE_SETUP) return true;
    if (r->bmRequestType_bit.type != TUSB_REQ_TYPE_VENDOR) return false;
    if (r->bRequest == BITTE_MS && r->wIndex == 7) return tud_control_xfer(port, r, (void *)(uintptr_t)MS, sizeof MS);
    if (r->bRequest != BITTE_NEU) return false;
    xSemaphoreTake(s_m, portMAX_DELAY);
    s_stau_n = 0;
    xSemaphoreGive(s_m);
    pc_beginnt(PC_USB, senden);
    return tud_control_status(port, r);
}

static void ereignis(tinyusb_event_t *e, void *arg)
{
    if (e->id == TINYUSB_EVENT_ATTACHED || e->id == TINYUSB_EVENT_RESUMED) {
        s_da = true;
    } else {
        s_da = false;
        pc_endet(PC_USB);
    }
    ESP_LOGI(TAG, "%s", s_da ? "PC erkannt" : "kein PC");
}

void pc_usb_schalten(bool an)
{
    if (an == s_laeuft) return;
    if (!an) {
        const esp_err_t err = tinyusb_driver_uninstall();
        if (err != ESP_OK) ESP_LOGE(TAG, "Ausschalten: %s", esp_err_to_name(err));
        s_laeuft = s_da = false;
        pc_endet(PC_USB);
        return;
    }
    if (!s_m) s_m = xSemaphoreCreateMutex();
    uint8_t m[6] = { 0 };
    esp_read_mac(m, ESP_MAC_BASE);
    snprintf(s_nummer, sizeof s_nummer, "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    tinyusb_config_t c = TINYUSB_DEFAULT_CONFIG(ereignis, NULL);
    c.task.size = 5120;
    c.task.priority = 5;
    c.task.xCoreID = 0; /* Kern 1 gehört der Oberfläche */
    c.descriptor.device = &GERAET;
    c.descriptor.qualifier = &GERAET_ANDERS;
    c.descriptor.string = TEXTE;
    c.descriptor.string_count = sizeof TEXTE / sizeof *TEXTE;
    c.descriptor.full_speed_config = LANGSAM;
    c.descriptor.high_speed_config = SCHNELL;
    const esp_err_t err = tinyusb_driver_install(&c);
    s_laeuft = err == ESP_OK;
    if (!s_laeuft) ESP_LOGE(TAG, "%s", esp_err_to_name(err));
}

bool pc_usb_da(void) { return s_da; }
