#pragma once
#include <stdint.h>
#include <stdlib.h>
#include "esp_err.h"
typedef void *jpeg_encoder_handle_t;
typedef struct { int buffer_direction; } jpeg_encode_memory_alloc_cfg_t;
typedef struct { int timeout_ms; } jpeg_encode_engine_cfg_t;
typedef struct { int src_type, sub_sample, image_quality, width, height; } jpeg_encode_cfg_t;
enum { JPEG_ENC_ALLOC_INPUT_BUFFER, JPEG_ENC_ALLOC_OUTPUT_BUFFER, JPEG_ENCODE_IN_FORMAT_RGB565, JPEG_DOWN_SAMPLING_YUV420 };
static inline uint8_t *jpeg_alloc_encoder_mem(size_t n, const jpeg_encode_memory_alloc_cfg_t *c, size_t *e) { *e = n; return malloc(n); }
static inline esp_err_t jpeg_new_encoder_engine(const jpeg_encode_engine_cfg_t *c, jpeg_encoder_handle_t *h) { *h = (void *)1; return 0; }
static inline void jpeg_del_encoder_engine(jpeg_encoder_handle_t h) {}
esp_err_t jpeg_encoder_process(jpeg_encoder_handle_t h, const jpeg_encode_cfg_t *c, const uint8_t *e, size_t en, uint8_t *a, size_t an, uint32_t *n);
