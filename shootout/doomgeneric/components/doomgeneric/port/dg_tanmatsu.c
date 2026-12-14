// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// doomgeneric's six DG_* functions for the Tanmatsu, on tanmatsu-port-kit.
// Doom draws 320x200 8-bit; this turns it into RGB565 through the palette and
// hands it to tpk_display, whose PPA scales it with 1.2:1 pixels and rotates it
// onto the panel on core 1. Keys come from the BSP queue as PC set-1 scancodes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/input.h"
#include "doomgeneric.h"
#include "doomkeys.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "i_video.h"
#include "tpk_display.h"

extern struct color colors[256];
extern boolean      palette_changed;

void dg_tanmatsu_leave(void);  // main.c

static uint16_t*     pictures[3];
static unsigned      next_picture;
static uint16_t      lut[256];
static QueueHandle_t input;

// Frame statistics for the heartbeat and the shootout.
volatile uint32_t dg_frames;
volatile int64_t  dg_convert_us;

void DG_Init(void) {
    for (int i = 0; i < 3; i++) {
        pictures[i] = tpk_display_alloc_buffer(DOOMGENERIC_RESX, DOOMGENERIC_RESY);
    }
    tpk_display_set_pixel_aspect(1.2f);
    tpk_display_init(DOOMGENERIC_RESX, DOOMGENERIC_RESY);
    bsp_input_get_queue(&input);
}

void DG_DrawFrame(void) {
    const int64_t t0 = esp_timer_get_time();
    if (palette_changed) {
        for (int i = 0; i < 256; i++) {
            lut[i] = (uint16_t)(((colors[i].r >> 3) << 11) | ((colors[i].g >> 2) << 5) | (colors[i].b >> 3));
        }
        palette_changed = false;
    }
    uint16_t* pic = NULL;
    while (pic == NULL) {
        for (int i = 0; i < 3 && pic == NULL; i++) {
            uint16_t* c = pictures[(next_picture + i) % 3];
            if (!tpk_display_picture_busy(c)) {
                pic = c;
            }
        }
        if (pic == NULL) {
            vTaskDelay(1);
        }
    }
    next_picture++;
    const uint8_t* src = (const uint8_t*)DG_ScreenBuffer;
    for (int i = 0; i < DOOMGENERIC_RESX * DOOMGENERIC_RESY; i += 4) {
        pic[i]     = lut[src[i]];
        pic[i + 1] = lut[src[i + 1]];
        pic[i + 2] = lut[src[i + 2]];
        pic[i + 3] = lut[src[i + 3]];
    }
    tpk_display_present_async(pic);
    dg_convert_us += esp_timer_get_time() - t0;
    dg_frames++;
}

void DG_SleepMs(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms) ? pdMS_TO_TICKS(ms) : 1);
}

uint32_t DG_GetTicksMs(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// PC set-1 scancode (BSP) to a Doom key.
static int set1_to_doom(uint32_t key) {
    if (key >= 0xE000) {
        switch (key & 0xFF) {
            case 0x48: return KEY_UPARROW;
            case 0x50: return KEY_DOWNARROW;
            case 0x4B: return KEY_LEFTARROW;
            case 0x4D: return KEY_RIGHTARROW;
            case 0x47: return KEY_HOME;
            case 0x4F: return KEY_END;
            case 0x49: return KEY_PGUP;
            case 0x51: return KEY_PGDN;
            case 0x52: return KEY_INS;
            case 0x53: return KEY_DEL;
            case 0x1D: return KEY_RCTRL;
            case 0x38: return KEY_RALT;
            case 0x1C: return KEY_ENTER;
            default: return 0;
        }
    }
    static const char row[] = {
        [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4', [0x06] = '5', [0x07] = '6', [0x08] = '7',
        [0x09] = '8', [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=', [0x10] = 'q', [0x11] = 'w',
        [0x12] = 'e', [0x13] = 'r', [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i', [0x18] = 'o',
        [0x19] = 'p', [0x1A] = '[', [0x1B] = ']', [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f',
        [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k', [0x26] = 'l', [0x27] = ';', [0x28] = '\'',
        [0x29] = '`', [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c', [0x2F] = 'v', [0x30] = 'b',
        [0x31] = 'n', [0x32] = 'm', [0x33] = ',', [0x34] = '.', [0x35] = '/',
    };
    switch (key) {
        case 0x01: return KEY_ESCAPE;
        case 0x1C: return KEY_ENTER;
        case 0x0F: return KEY_TAB;
        case 0x0E: return KEY_BACKSPACE;
        case 0x39: return ' ';
        case 0x2A:
        case 0x36: return KEY_RSHIFT;
        case 0x1D: return KEY_FIRE;  // left Ctrl
        case 0x38: return KEY_RALT;
        case 0x3B: return KEY_F1;
        case 0x3C: return KEY_F2;
        case 0x3D: return KEY_F3;
        case 0x3E: return KEY_F4;
        case 0x3F: return KEY_F5;
        case 0x40: return KEY_F6;
        case 0x41: return KEY_F7;
        case 0x42: return KEY_F8;
        case 0x43: return KEY_F9;
        case 0x44: return KEY_F10;
        case 0x57: return KEY_F11;
        case 0x58: return KEY_F12;
        default: return key < sizeof(row) ? row[key] : 0;
    }
}

int DG_GetKey(int* pressed, unsigned char* doomKey) {
    bsp_input_event_t ev;
    while (input != NULL && xQueueReceive(input, &ev, 0) == pdTRUE) {
        if (ev.type == INPUT_EVENT_TYPE_ACTION && ev.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
            ev.args_action.state) {
            dg_tanmatsu_leave();
        }
        if (ev.type != INPUT_EVENT_TYPE_SCANCODE) {
            continue;
        }
        const uint32_t sc = (uint32_t)ev.args_scancode.scancode;
        const int      k  = set1_to_doom(sc & ~0x80u);
        if (k != 0) {
            *pressed = (sc & 0x80) == 0;
            *doomKey = (unsigned char)k;
            return 1;
        }
    }
    return 0;
}

void DG_SetWindowTitle(const char* title) {
    ESP_LOGI("doom", "%s", title);
}
