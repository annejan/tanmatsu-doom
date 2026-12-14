// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's i_timer.c for the Tanmatsu: esp_timer instead of SDL.

#include "doomtype.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i_timer.h"
#include "m_fixed.h"

static int64_t base_us = -1;

static int64_t since_start_us(void) {
    const int64_t now = esp_timer_get_time();
    if (base_us < 0) {
        base_us = now;
    }
    return now - base_us;
}

int I_GetTime(void) {
    return (int)(since_start_us() * TICRATE / 1000000);
}

int I_GetTimeMS(void) {
    return (int)(since_start_us() / 1000);
}

uint64_t I_GetTimeUS(void) {
    return (uint64_t)since_start_us();
}

void I_Sleep(int ms) {
    TickType_t ticks = pdMS_TO_TICKS(ms);
    vTaskDelay(ticks > 0 ? ticks : 1);
}

void I_WaitVBL(int count) {
    I_Sleep((count * 1000) / 70);
}

void I_InitTimer(void) {
    since_start_us();
}

fixed_t I_GetFracRealTime(void) {
    return (int64_t)I_GetTimeMS() * TICRATE % 1000 * FRACUNIT / 1000;
}
