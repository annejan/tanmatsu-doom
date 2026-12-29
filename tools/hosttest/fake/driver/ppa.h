// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
// No PPA here: registering a client fails, so the CPU converts the picture.
#include <stddef.h>
#include "esp_err.h"
typedef void* ppa_client_handle_t;
enum { PPA_OPERATION_BLEND, PPA_BLEND_COLOR_MODE_A8, PPA_BLEND_COLOR_MODE_RGB565, PPA_ALPHA_FIX_VALUE, PPA_TRANS_MODE_BLOCKING };
typedef struct { int oper_type, max_pending_trans_num; } ppa_client_config_t;
typedef struct { void* buffer; uint32_t pic_w, pic_h, block_w, block_h; int blend_cm; } ppa_in_pic_blk_config_t;
typedef struct {
    ppa_in_pic_blk_config_t in_bg, in_fg;
    struct { void* buffer; size_t buffer_size; uint32_t pic_w, pic_h; int blend_cm; } out;
    int bg_alpha_update_mode, bg_alpha_fix_val, fg_alpha_update_mode, fg_alpha_fix_val, mode;
} ppa_blend_oper_config_t;
static inline esp_err_t ppa_register_client(const ppa_client_config_t* c, ppa_client_handle_t* out) { return ESP_FAIL; }
static inline void      ppa_unregister_client(ppa_client_handle_t c) {}
static inline esp_err_t ppa_do_blend(ppa_client_handle_t c, const ppa_blend_oper_config_t* op) { return ESP_FAIL; }
static inline void      ppa_blend_set_l8_clut(const uint32_t* clut) {}
