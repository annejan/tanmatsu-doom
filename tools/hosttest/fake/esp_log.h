// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include <stdio.h>
#define ESP_LOG_WARN  2
#define ESP_LOG_ERROR 1
#define HOST_LOG(l, tag, f, ...) printf(l " %s: " f "\n", tag, ##__VA_ARGS__)
#define ESP_LOGE(tag, f, ...) HOST_LOG("E", tag, f, ##__VA_ARGS__)
#define ESP_LOGW(tag, f, ...) HOST_LOG("W", tag, f, ##__VA_ARGS__)
#define ESP_LOGI(tag, f, ...) HOST_LOG("I", tag, f, ##__VA_ARGS__)
static inline void esp_log_level_set(const char* tag, int level) {}
