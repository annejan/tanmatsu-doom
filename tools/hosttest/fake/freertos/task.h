// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// PC stand-in for the badge header of this name (tools/hosttest/host.c).
#pragma once
#include "freertos/FreeRTOS.h"
void       vTaskDelay(TickType_t ticks);
void       vTaskDelete(TaskHandle_t t);
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char* name, uint32_t stack, void* arg, int prio,
                                   TaskHandle_t* out, int core);
static inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t t) {
    return 0;
}
