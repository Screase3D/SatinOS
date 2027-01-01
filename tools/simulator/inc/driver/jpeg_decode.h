#pragma once
#include <stdint.h>
#include <stdlib.h>
#include "esp_err.h"
typedef void *jpeg_decoder_handle_t;
typedef struct { int buffer_direction; } jpeg_decode_memory_alloc_cfg_t;
typedef struct { int timeout_ms; } jpeg_decode_engine_cfg_t;
typedef struct { int output_format, rgb_order, conv_std; } jpeg_decode_cfg_t;
enum { JPEG_DEC_ALLOC_INPUT_BUFFER, JPEG_DEC_ALLOC_OUTPUT_BUFFER, JPEG_DECODE_OUT_FORMAT_RGB888, JPEG_DEC_RGB_ELEMENT_ORDER_RGB, JPEG_YUV_RGB_CONV_STD_BT601 };
static inline uint8_t *jpeg_alloc_decoder_mem(size_t n, const jpeg_decode_memory_alloc_cfg_t *c, size_t *e) { *e = n; return malloc(n); }
static inline esp_err_t jpeg_new_decoder_engine(const jpeg_decode_engine_cfg_t *c, jpeg_decoder_handle_t *d) { *d = NULL; return 0; }
static inline void jpeg_del_decoder_engine(jpeg_decoder_handle_t d) {}
/* Die "JPEGs" sind hier schon entpackt */
static inline esp_err_t jpeg_decoder_process(jpeg_decoder_handle_t d, const jpeg_decode_cfg_t *c, const uint8_t *e, uint32_t n, uint8_t *z, size_t p, uint32_t *g) { memcpy(z, e, n); *g = n; return 0; }
