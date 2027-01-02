#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
typedef struct ppa_client_t *ppa_client_handle_t;
typedef struct { int oper_type; } ppa_client_config_t;
typedef struct { const void *buffer; uint32_t pic_w, pic_h, block_w, block_h, block_offset_x, block_offset_y; int srm_cm; } ppa_in_t;
typedef struct { void *buffer; uint32_t buffer_size, pic_w, pic_h, block_offset_x, block_offset_y; int srm_cm; } ppa_out_t;
typedef struct { ppa_in_t in; ppa_out_t out; int rotation_angle; float scale_x, scale_y; int mode; } ppa_srm_oper_config_t;
enum { PPA_OPERATION_SRM, PPA_SRM_COLOR_MODE_RGB565, PPA_SRM_ROTATION_ANGLE_0, PPA_SRM_ROTATION_ANGLE_180, PPA_TRANS_MODE_BLOCKING };
static inline esp_err_t ppa_register_client(const ppa_client_config_t *c, ppa_client_handle_t *z) { *z = (void *)1; return 0; }
extern long s_ppa_zeilen;
static inline esp_err_t ppa_do_scale_rotate_mirror(ppa_client_handle_t h, const ppa_srm_oper_config_t *c)
{
    assert(c->in.block_offset_y + c->in.block_h <= c->in.pic_h && c->out.block_offset_y + c->in.block_h <= c->out.pic_h);
    assert(!((uintptr_t)c->out.buffer & 127) && !(c->out.buffer_size & 127));
    const uint16_t *v = (const uint16_t *)c->in.buffer + c->in.block_offset_y * c->in.pic_w;
    uint16_t *n = (uint16_t *)c->out.buffer + c->out.block_offset_y * c->out.pic_w;
    const int anzahl = c->in.block_w * c->in.block_h;
    for (int i = 0; i < anzahl; i++) n[c->rotation_angle == PPA_SRM_ROTATION_ANGLE_180 ? anzahl - 1 - i : i] = v[i];
    s_ppa_zeilen += c->in.block_h;
    return 0;
}
