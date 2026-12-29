// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK   0
#define ESP_FAIL -1
static inline const char* esp_err_to_name(esp_err_t e) {
    return e == ESP_OK ? "ESP_OK" : "error";
}
