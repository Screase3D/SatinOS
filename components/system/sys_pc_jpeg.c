/* Bilder vom PC mit dem JPEG-Decoder des P4 öffnen */
#include "driver/jpeg_decode.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sys_pc_intern.h"

static jpeg_decoder_handle_t s_dec;

bool pc_jpeg_start(void)
{
    const jpeg_decode_engine_cfg_t c = { .intr_priority = 0, .timeout_ms = 100 };
    if (!s_dec && jpeg_new_decoder_engine(&c, &s_dec) != ESP_OK) s_dec = NULL;
    return s_dec;
}

void pc_jpeg_stopp(void)
{
    if (s_dec) jpeg_del_decoder_engine(s_dec);
    s_dec = NULL;
}

void *pc_jpeg_puffer(bool aus, size_t n)
{
    size_t echt;
    const jpeg_decode_memory_alloc_cfg_t c = { .buffer_direction = aus ? JPEG_DEC_ALLOC_OUTPUT_BUFFER : JPEG_DEC_ALLOC_INPUT_BUFFER };
    return jpeg_alloc_decoder_mem(n, &c, &echt);
}

bool pc_jpeg(const uint8_t *d, size_t n, void *ziel, size_t platz)
{
    jpeg_decode_picture_info_t b;
    uint32_t lang;
    /* Genau diese Größe, sonst stimmt die Zeilenlänge des Bildes nicht */
    if (jpeg_decoder_get_info(d, n, &b) != ESP_OK || b.width != PC_BREIT || b.height != PC_HOCH) return false;
    const jpeg_decode_cfg_t c = { .output_format = JPEG_DECODE_OUT_FORMAT_RGB565, .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR, .conv_std = JPEG_YUV_RGB_CONV_STD_BT601 };
    const esp_err_t err = jpeg_decoder_process(s_dec, &c, d, n, ziel, platz, &lang);
    if (err != ESP_OK) ESP_LOGW("pc_jpeg", "%s", esp_err_to_name(err));
    return err == ESP_OK;
}
