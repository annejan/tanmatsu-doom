// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's i_input.c and i_joystick.c for the Tanmatsu: the badge's
// keyboard, as PC set-1 scancodes from the BSP queue. No mouse, no gamepad yet
// (the shootout measures the renderer). The configuration variables stay
// bound, so that a configuration file keeps its values.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "bsp/input.h"
#include "d_event.h"
#include "doomkeys.h"
#include "doomtype.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "i_input.h"
#include "i_joystick.h"
#include "m_config.h"
#include "tpk_crashlog.h"

void crispy_tanmatsu_leave(void);  // i_main_tanmatsu.c

int   novert                   = 1;
int   vanilla_keyboard_mapping = true;
float mouse_acceleration       = 2.0;
int   mouse_threshold          = 10;
float mouse_acceleration_y     = 1.0;
int   mouse_threshold_y        = 0;
int   mouse_y_invert           = 0;
int   runcentering             = 1;

int use_analog                = 1;
int joystick_turn_sensitivity = 10;
int joystick_move_sensitivity = 10;
int joystick_look_sensitivity = 10;

static QueueHandle_t input;
static bool          shift_down;
static bool          text_input_enabled = true;

static const char shiftxform[] = {
    0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,
    20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  ' ', '!', '"', '#', '$', '%', '&', '"',
    '(', ')', '*', '+', '<', '_', '>', '?', ')', '!', '@', '#', '$', '%', '^', '&', '*', '(', ':', ':',
    '<', '+', '>', '?', '@', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
    'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '[', '!', ']', '"', '_', '\'', 'A', 'B', 'C',
    'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W',
    'X', 'Y', 'Z', '{', '|', '}', '~', 127};

// PC set-1 scancode (BSP) to a Doom key; the same table as the doomgeneric
// candidate, with Doom's own names for Ctrl and Alt.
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
        case 0x1D: return KEY_RCTRL;
        case 0x38: return KEY_RALT;
        case 0x3A: return KEY_CAPSLOCK;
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

void I_TanmatsuInitInput(void) {
    bsp_input_get_queue(&input);
}

// Called from I_StartTic: every key event of the badge becomes a Doom event.
void I_TanmatsuPollInput(void) {
    tpk_crashlog_progress();  // the event pump feeds the stall detector
    bsp_input_event_t ev;
    while (input != NULL && xQueueReceive(input, &ev, 0) == pdTRUE) {
        if (ev.type == INPUT_EVENT_TYPE_ACTION && ev.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
            ev.args_action.state) {
            crispy_tanmatsu_leave();
        }
        if (ev.type != INPUT_EVENT_TYPE_SCANCODE) {
            continue;
        }
        const uint32_t sc      = (uint32_t)ev.args_scancode.scancode;
        const bool     pressed = (sc & 0x80) == 0;
        const int      key     = set1_to_doom(sc & ~0x80u);
        if (key == 0) {
            continue;
        }
        if (key == KEY_RSHIFT) {
            shift_down = pressed;
        }
        event_t event = {0};
        event.type    = pressed ? ev_keydown : ev_keyup;
        event.data1   = key;
        if (pressed) {
            event.data2 = key < 128 ? key : 0;
            if (text_input_enabled && key < 128) {
                event.data3 = shift_down ? shiftxform[key] : key;
            }
        }
        D_PostEvent(&event);
    }
}

void I_StartTextInput(int x1, int y1, int x2, int y2) {
    text_input_enabled = true;
}

void I_StopTextInput(void) {
    text_input_enabled = false;
}

double I_AccelerateMouse(int val) {
    return val;
}

double I_AccelerateMouseY(int val) {
    return val;
}

void I_ReadMouse(void) {}
void I_ReadMouseUncapped(void) {}

void I_BindStrifeInputVariables(void) {
    M_BindIntVariable("runcentering", &runcentering);
}

void I_BindInputVariables(void) {
    M_BindFloatVariable("mouse_acceleration", &mouse_acceleration);
    M_BindIntVariable("mouse_threshold", &mouse_threshold);
    M_BindIntVariable("vanilla_keyboard_mapping", &vanilla_keyboard_mapping);
    M_BindIntVariable("novert", &novert);
    M_BindFloatVariable("mouse_acceleration_y", &mouse_acceleration_y);
    M_BindIntVariable("mouse_threshold_y", &mouse_threshold_y);
    M_BindIntVariable("mouse_y_invert", &mouse_y_invert);
}

// Joystick: none yet.
void I_InitJoystick(void) {}
void I_ShutdownJoystick(void) {}
void I_ShutdownGamepad(void) {}
void I_UpdateJoystick(void) {}

void I_BindJoystickVariables(void) {
    M_BindIntVariable("use_analog", &use_analog);
    M_BindIntVariable("joystick_turn_sensitivity", &joystick_turn_sensitivity);
    M_BindIntVariable("joystick_move_sensitivity", &joystick_move_sensitivity);
    M_BindIntVariable("joystick_look_sensitivity", &joystick_look_sensitivity);
}
