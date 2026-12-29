// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include <stdbool.h>
#include "esp_err.h"
static inline esp_err_t bsp_power_set_usb_host_boost_enabled(bool on) {
    return ESP_OK;
}
