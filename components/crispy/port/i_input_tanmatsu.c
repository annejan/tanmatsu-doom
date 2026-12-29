// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's i_input.c and i_joystick.c for the Tanmatsu: the badge's
// keyboard (PC set-1 scancodes from the BSP queue), a USB keyboard (the same
// queue, through tpk_badge_hid), a USB mouse (ev_mouse) and a USB gamepad
// (ev_joystick, so that crispy's joyb_* and joystick_* settings work).
//
// Keyboard, as Doom wants it:
//   arrows move and turn, Ctrl fires, Shift runs, Alt strafes, Esc is the
//   menu, Enter, Tab the map, 1 to 7 the weapons, - and = the screen size.
//   The three space keys: left fires, middle is Space (use), right strafes.
//   While crispy asks for text (a savegame name) all three type a space.
//   The badge lacks some PC keys; Fn gives them, as in Duke Nukem 3D and
//   Shadow Warrior on the badge:
//     Fn+F1..F6 = F7..F12 (end game, messages, quick load, quit, gamma, spy)
//     Fn+Up/Down = Page Up/Down, Fn+Left/Right = Home/End,
//     Fn+Backspace = Delete, Fn+Tab = Insert, Fn+P = Pause,
//     Fn+C = Caps Lock (crispy: autorun).
//   The power button leaves: the first press quits through I_Quit (so the
//   configuration is saved), a second press leaves at once.
//
// A task moves the BSP's events into a larger queue at once: the BSP queue
// has 32 places and drops what does not fit, and a lost release is a key
// that stays down (port-game skill, references/input.md).

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "d_event.h"
#include "doomkeys.h"
#include "doomtype.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "i_input.h"
#include "i_joystick.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_config.h"
#include "m_controls.h"
#include "m_fixed.h"
#include "m_misc.h"
#include "pad_buttons.h"
#include "tpk_crashlog.h"

void crispy_tanmatsu_leave_now(void);  // main/main.c: from a task that is not the game's

static char const TAG[] = "crispy-input";

#ifdef CRISPY_GAME_STRIFE
#include "strife/strife_port.h"
#endif

#if defined(CRISPY_GAME_DOOM) || defined(CRISPY_GAME_STRIFE)
extern boolean menuactive;
#define MENU_ACTIVE menuactive
#else
extern boolean MenuActive;
#define MENU_ACTIVE MenuActive
#endif

int   novert                   = 1;
int   vanilla_keyboard_mapping = true;
float mouse_acceleration       = 2.0;
int   mouse_threshold          = 10;
float mouse_acceleration_y     = 1.0;
int   mouse_threshold_y        = 0;
int   mouse_y_invert           = 0;
int   runcentering             = 1;

// The volume keys. The sound code can define this; without it they do nothing.
__attribute__((weak)) void I_TanmatsuVolumeKey(int step) {
    (void)step;
}

// ---------------------------------------------------------------------------
// Event plumbing

static QueueHandle_t bsp_queue, game_queue;
static TaskHandle_t  drain_handle;
static volatile int  power_presses;
static volatile bool quit_requested;  // -quitafter: as one power press

void I_TanmatsuRequestQuit(void) {
    quit_requested = true;
}
static volatile bool queue_overflow;

static bool power_button(const bsp_input_event_t* ev) {
    return ev->type == INPUT_EVENT_TYPE_ACTION && ev->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
           ev->args_action.state;
}

static void drain_task(void* arg) {
    (void)arg;
    bsp_input_event_t ev;
    for (;;) {
        if (xQueueReceive(bsp_queue, &ev, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        bool wanted = false;
        switch (ev.type) {
            case INPUT_EVENT_TYPE_SCANCODE:
                wanted = true;
                break;
            case INPUT_EVENT_TYPE_ACTION:
                // Counted here, not in the game task: the second press must
                // also work for a game that no longer reads input.
                if (power_button(&ev) && ++power_presses >= 2) {
                    ESP_LOGW(TAG, "Power button pressed again: leaving now");
                    crispy_tanmatsu_leave_now();
                }
                break;
            case INPUT_EVENT_TYPE_NAVIGATION:
                switch (ev.args_navigation.key) {
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
                        wanted = true;
                        break;
                    default:
                        break;  // everything else also comes as a scancode
                }
                break;
            default:
                break;  // text: made from the scancodes
        }
        if (wanted && xQueueSend(game_queue, &ev, 0) != pdTRUE) {
            queue_overflow = true;
        }
    }
}

// ---------------------------------------------------------------------------
// USB: tpk_badge_hid, started 3 s after the game, as the sibling ports do.

static volatile bool usb_started;

static void usb_task(void* arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB host power failed: %s", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }
    err = badge_hid_init(bsp_queue);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB HID host failed: %s", esp_err_to_name(err));
        bsp_power_set_usb_host_boost_enabled(false);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "USB HID host started");
    usb_started = true;
    vTaskDelete(NULL);
}

// From the leave path in main.c. Cutting the port's power under a running
// host with a device plugged in crashes the host: badge_hid_deinit() refuses
// then, and the power stays on until the restart resets it.
void I_TanmatsuStopInput(void) {
    if (!usb_started) {
        return;
    }
    usb_started = false;
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
}

void I_TanmatsuInitInput(void) {
    if (game_queue != NULL) {
        return;
    }
    if (bsp_input_get_queue(&bsp_queue) != ESP_OK || bsp_queue == NULL) {
        ESP_LOGE(TAG, "No BSP input queue");
        return;
    }
    // What was pressed before the game looked for input is not for the game.
    xQueueReset(bsp_queue);
    game_queue = xQueueCreate(256, sizeof(bsp_input_event_t));
    if (game_queue == NULL ||
        xTaskCreatePinnedToCore(drain_task, "doom-input", 4096, NULL, 6, &drain_handle, 1) != pdPASS) {
        ESP_LOGE(TAG, "No input task");
        return;
    }
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);  // it logs every report
    esp_log_level_set("BADGE_HID_DRIVER", ESP_LOG_ERROR);
    xTaskCreatePinnedToCore(usb_task, "usb-hid", 4096, NULL, 4, NULL, 1);
}

// ---------------------------------------------------------------------------
// Keyboard

static bool text_input_enabled;
static bool fn_held;
static bool shift_l, shift_r;

static const char shiftxform[] = {
    0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,
    20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  ' ', '!', '"', '#', '$', '%', '&', '"',
    '(', ')', '*', '+', '<', '_', '>', '?', ')', '!', '@', '#', '$', '%', '^', '&', '*', '(', ':', ':',
    '<', '+', '>', '?', '@', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
    'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '[', '!', ']', '"', '_', '\'', 'A', 'B', 'C',
    'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W',
    'X', 'Y', 'Z', '{', '|', '}', '~', 127};

// PC set-1 scancode (BSP, release bit cleared) to a Doom key.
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
            case 0x1C: return KEYP_ENTER;
            case 0x35: return KEYP_DIVIDE;
            default: return 0;  // meta, media keys, fake shifts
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
        // The keypad of a USB keyboard (the badge has none)
        case 0x37: return KEYP_MULTIPLY;
        case 0x47: return KEYP_7;
        case 0x48: return KEYP_8;
        case 0x49: return KEYP_9;
        case 0x4A: return KEYP_MINUS;
        case 0x4B: return KEYP_4;
        case 0x4C: return KEYP_5;
        case 0x4D: return KEYP_6;
        case 0x4E: return KEYP_PLUS;
        case 0x4F: return KEYP_1;
        case 0x50: return KEYP_2;
        case 0x51: return KEYP_3;
        case 0x52: return KEYP_0;
        default: return key < sizeof(row) ? row[key] : 0;
    }
}

// The second layer: the PC keys the badge lacks, on Fn + a key it has.
static int fn_layer(uint32_t code) {
    switch (code) {
        case BSP_INPUT_SCANCODE_F1: return KEY_F7;
        case BSP_INPUT_SCANCODE_F1 + 1: return KEY_F8;
        case BSP_INPUT_SCANCODE_F1 + 2: return KEY_F9;
        case BSP_INPUT_SCANCODE_F1 + 3: return KEY_F10;
        case BSP_INPUT_SCANCODE_F1 + 4: return KEY_F11;
        case BSP_INPUT_SCANCODE_F6: return KEY_F12;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP: return KEY_PGUP;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN: return KEY_PGDN;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT: return KEY_HOME;
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT: return KEY_END;
        case BSP_INPUT_SCANCODE_BACKSPACE: return KEY_DEL;
        case BSP_INPUT_SCANCODE_TAB: return KEY_INS;
        case BSP_INPUT_SCANCODE_P: return KEY_PAUSE;
        case BSP_INPUT_SCANCODE_C: return KEY_CAPSLOCK;
        default: return 0;
    }
}

// What each key sent when it went down, so that its release lets go of the
// same Doom key whatever Fn or the text mode did in between. Scancodes
// 0x00-0x7F at 0-127, 0xE0xx at 128-255, the three space keys at 256-258.
#define SLOT_SPACE 256
static int sent[259];

static int slot_of(uint32_t code) {
    return code >= 0xE000 ? 128 + (int)(code & 0x7F) : (int)(code & 0x7F);
}

static void post_key(int key, bool pressed) {
    event_t event = {0};
    event.type    = pressed ? ev_keydown : ev_keyup;
    event.data1   = key;
    if (pressed && key > 0 && key < 128) {
        event.data2 = key;
        event.data3 = (shift_l || shift_r) ? shiftxform[key] : key;
    }
    D_PostEvent(&event);
}

static void press_slot(int slot, int key, bool pressed) {
    if (pressed) {
        if (sent[slot] != 0 && sent[slot] != key) {
            post_key(sent[slot], false);
        }
        sent[slot] = key;
        if (key != 0) {
            post_key(key, true);
        }
    } else {
        if (sent[slot] != 0) {
            post_key(sent[slot], false);
        }
        sent[slot] = 0;
    }
}

static void release_all_keys(void) {
    for (size_t i = 0; i < sizeof(sent) / sizeof(sent[0]); i++) {
        if (sent[i] != 0) {
            post_key(sent[i], false);
            sent[i] = 0;
        }
    }
    shift_l = shift_r = fn_held = false;
}

static void handle_scancode(uint32_t sc) {
    const bool     pressed = (sc & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
    const uint32_t code    = sc & ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
    switch (code) {
        case BSP_INPUT_SCANCODE_SPACE:
            // The badge's three space keys and a USB space bar also come as
            // navigation events (SPACE_L/M/R): those count.
            return;
        case BSP_INPUT_SCANCODE_FN:
            fn_held = pressed;  // the layer key, never sent to the game
            return;
        case 0x2A:
            shift_l = pressed;
            break;
        case 0x36:
            shift_r = pressed;
            break;
        default:
            break;
    }
    int key = 0;
    if (pressed) {
        key = fn_held ? fn_layer(code) : 0;
        if (key == 0) {
            key = set1_to_doom(code);
        }
    }
    press_slot(slot_of(code), key, pressed);
}

static void handle_navigation(const bsp_input_event_args_navigation_t* nav) {
    int slot, key;
    switch (nav->key) {
        case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            slot = SLOT_SPACE;
            key  = text_input_enabled ? ' ' : KEY_RCTRL;  // fire
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            slot = SLOT_SPACE + 1;
            key  = ' ';  // use
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
            slot = SLOT_SPACE + 2;
            key  = text_input_enabled ? ' ' : KEY_RALT;  // strafe
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
            if (nav->state) {
                I_TanmatsuVolumeKey(nav->key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 1 : -1);
            }
            return;
        default:
            return;
    }
    press_slot(slot, key, nav->state);
}

void I_StartTextInput(int x1, int y1, int x2, int y2) {
    text_input_enabled = true;
}

void I_StopTextInput(void) {
    text_input_enabled = false;
}

// ---------------------------------------------------------------------------
// Mouse: crispy's ev_mouse. Bit 0 left, 1 right, 2 middle (as badge_hid's
// button1..3); the wheel is buttons 3 (up) and 4 (down), pressed and released
// at once, as crispy's SDL code does (mouseb_nextweapon 3, prevweapon 4).

static int mouse_buttons;       // as the game last saw them
static int mouse_held_release;  // taps whose release waits one tic

static void post_mouse(int buttons, int dx, int dy) {
    event_t ev = {0};
    ev.type    = ev_mouse;
    ev.data1   = buttons;
    ev.data2   = dx;
    ev.data3   = dy;
    D_PostEvent(&ev);
}

static void poll_mouse(const badge_hid_state_t* st) {
    static bool    seen;
    static int     last_x, last_y, last_scroll;
    static int64_t last_us;

    if (mouse_held_release != 0) {
        // The release of last tic's tap: G_BuildTiccmd has seen the press.
        mouse_buttons &= ~mouse_held_release;
        mouse_held_release = 0;
        post_mouse(mouse_buttons, 0, 0);
    }
    if (!st->mouse_seen) {
        return;
    }
    const int64_t now   = esp_timer_get_time();
    const bool    stale = !seen || now - last_us > 250000;  // after a level load: drop it
    last_us             = now;
    if (!seen) {
        ESP_LOGI(TAG, "Mouse: %s %s", st->manufacturer, st->product);
        seen = true;
    }
    int dx = st->mouse_x - last_x, dy = st->mouse_y - last_y, wheel = st->mouse_scroll - last_scroll;
    last_x      = st->mouse_x;
    last_y      = st->mouse_y;
    last_scroll = st->mouse_scroll;
    if (stale) {
        dx = dy = wheel = 0;
    }

    const int level    = st->mouse.buttons.val & 0x07;
    const int pressed  = st->mouse_pressed & 0x07;
    const int released = st->mouse_released & 0x07;
    // Release, then press, then the level as it is now (a tap, or a release
    // and a new press, between two tics).
    if (released & mouse_buttons) {
        mouse_buttons &= ~released;
        post_mouse(mouse_buttons, 0, 0);
    }
    if (pressed & ~mouse_buttons) {
        mouse_buttons |= pressed;
        post_mouse(mouse_buttons, 0, 0);
    }
    // A press already released again stays down for one tic, or the game
    // never sees it in a ticcmd.
    mouse_held_release = mouse_buttons & ~level;
    const int buttons  = level | mouse_held_release;
    const bool changed = buttons != mouse_buttons;
    mouse_buttons      = buttons;

    if (wheel != 0) {
        const int bit = 1 << (wheel > 0 ? 3 : 4);
        post_mouse(mouse_buttons | bit, 0, 0);
        post_mouse(mouse_buttons, 0, 0);
    }
    // Only on a change, as SDL does: a held button in a menu is one click.
    // Crispy: data3 is "up is positive"; HID y grows downwards.
    if (changed || dx != 0 || dy != 0) {
        post_mouse(mouse_buttons, dx, -dy);
    }
}

static double accelerate(int val, float accel, int threshold) {
    if (val < 0) {
        return -accelerate(-val, accel, threshold);
    }
    if (val > threshold) {
        return (double)(val - threshold) * accel + threshold;
    }
    return val;
}

double I_AccelerateMouse(int val) {
    return accelerate(val, mouse_acceleration, mouse_threshold);
}

double I_AccelerateMouseY(int val) {
    return accelerate(val, mouse_acceleration_y, mouse_threshold_y);
}

// The mouse is read in I_TanmatsuPollInput, with the pad, from one snapshot.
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

// ---------------------------------------------------------------------------
// Gamepad: crispy's ev_joystick, built the way its SDL game controller code
// builds it. The physical buttons are numbered in pad_buttons.h (the names are the
// ones tpk_badge_hid gives by the pad's numbering: a is the bottom face
// button, as on an Xbox pad). joystick_physical_button<n> in the config maps
// virtual button n (the number joyb_* use) to one of these.
//
// Default layout (for a new config):
//   left stick: move and strafe; right stick: turn (and look, if crispy's
//   freelook is on); right trigger (R2): fire; left trigger (L2): run;
//   A: use; B: strafe while held; Y: jump (when crispy allows jumping);
//   L1/R1: previous/next weapon; Start: menu; Select/Back: automap;
//   d-pad: moves when the sticks are centred (Doom), or inventory and flight
//   (Heretic, Hexen). In a menu: d-pad or a stick to choose, A or R2 to
//   accept, B to go back. X: use artifact (Heretic, Hexen).
//   Strife has more: strife/strife_input.c.

enum { AXIS_LX, AXIS_LY, AXIS_RX, AXIS_RY, AXIS_LT, AXIS_RT, AXIS_COUNT };

int use_analog                = 1;
int joystick_turn_sensitivity = 10;
int joystick_move_sensitivity = 10;
int joystick_look_sensitivity = 10;

static int   usejoystick                  = 1;
static int   use_gamepad                  = 1;
static int   gamepad_type                 = 0;
static char* joystick_guid                = "";
static int   joystick_index               = -1;
static int   joystick_x_axis              = AXIS_RX;  // turn
static int   joystick_x_invert            = 0;
static int   joystick_y_axis              = AXIS_LY;  // forward and back
static int   joystick_y_invert            = 0;
static int   joystick_strafe_axis         = AXIS_LX;
static int   joystick_strafe_invert       = 0;
static int   joystick_look_axis           = AXIS_RY;
static int   joystick_look_invert         = 0;
static int   joystick_x_dead_zone         = 20;
static int   joystick_y_dead_zone         = 20;
static int   joystick_strafe_dead_zone    = 20;
static int   joystick_look_dead_zone      = 20;
static int   joystick_physical_buttons[NUM_VIRTUAL_BUTTONS] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

#define TRIGGER_PRESSED 64  // of 255

static bool pad_present;

static int axis_raw(const gamepad_report_t* g, int axis) {
    switch (axis) {
        case AXIS_LX: return ((int)g->lx - 128) * 256;
        case AXIS_LY: return ((int)g->ly - 128) * 256;
        case AXIS_RX: return ((int)g->rx - 128) * 256;
        case AXIS_RY: return ((int)g->ry - 128) * 256;
        case AXIS_LT: return (int)g->lt * 128;
        case AXIS_RT: return (int)g->rt * 128;
        default: return 0;
    }
}

// As crispy's GetAxisStateGamepad: a fixed-point value from -1 to 1.
static int axis_state(const gamepad_report_t* g, int axis, int invert, int dead_zone) {
    if (axis < 0 || axis >= AXIS_COUNT) {
        return 0;
    }
    int v  = axis_raw(g, axis);
    int dz = 32768 * dead_zone / 100;
    if (v < dz && v > -dz) {
        v = 0;
    }
    if (invert) {
        v = -v;
    }
    return v * (FRACUNIT / 32768);
}

static uint32_t physical_buttons(const gamepad_report_t* g) {
    uint32_t b = 0;
#define PAD_BIT(cond, n) \
    if (cond) b |= 1u << (n)
    PAD_BIT(g->buttons.a, PAD_A);
    PAD_BIT(g->buttons.b, PAD_B);
    PAD_BIT(g->buttons.x, PAD_X);
    PAD_BIT(g->buttons.y, PAD_Y);
    PAD_BIT(g->buttons.select, PAD_BACK);
    PAD_BIT(g->buttons.home, PAD_GUIDE);
    PAD_BIT(g->buttons.start, PAD_START);
    PAD_BIT(g->buttons.l3, PAD_L3);
    PAD_BIT(g->buttons.r3, PAD_R3);
    PAD_BIT(g->buttons.l1, PAD_L1);
    PAD_BIT(g->buttons.r1, PAD_R1);
    PAD_BIT(g->dpad_up, PAD_DPAD_UP);
    PAD_BIT(g->dpad_down, PAD_DPAD_DOWN);
    PAD_BIT(g->dpad_left, PAD_DPAD_LEFT);
    PAD_BIT(g->dpad_right, PAD_DPAD_RIGHT);
    PAD_BIT(g->buttons.l2 || g->lt >= TRIGGER_PRESSED, PAD_L2);
    PAD_BIT(g->buttons.r2 || g->rt >= TRIGGER_PRESSED, PAD_R2);
#undef PAD_BIT
    return b;
}

// The physical buttons as crispy's virtual buttons (the bits joyb_* name).
static int virtual_buttons(uint32_t phys) {
    int result = 0;
    for (int i = 0; i < NUM_VIRTUAL_BUTTONS; i++) {
        const int p = joystick_physical_buttons[i];
        if (p >= 0 && p < PAD_BUTTONS && (phys & (1u << p)) != 0) {
            result |= 1 << i;
        }
    }
    return result;
}

static int virtual_of(int physical) {
    for (int i = 0; i < NUM_VIRTUAL_BUTTONS; i++) {
        if (joystick_physical_buttons[i] == physical) {
            return i;
        }
    }
    return -1;
}

#define DIRECTION_DEADZONE 10922  // a third of the travel

static int stick_dir(int x, int y) {
    int d = 0;
    if (x > DIRECTION_DEADZONE) d |= JOY_DIR_RIGHT;
    if (x < -DIRECTION_DEADZONE) d |= JOY_DIR_LEFT;
    if (y > DIRECTION_DEADZONE) d |= JOY_DIR_DOWN;
    if (y < -DIRECTION_DEADZONE) d |= JOY_DIR_UP;
    return d;
}

static void post_pad_neutral(void) {
    event_t ev = {0};
    ev.type    = ev_joystick;
    D_PostEvent(&ev);
}

static void poll_pad(const badge_hid_state_t* st) {
    const gamepad_report_t* g = &st->gamepad;
    if (!usejoystick || !st->gamepad_seen || !g->valid) {
        if (pad_present) {
            // Unplugged: let go of everything, or the player keeps running.
            pad_present = false;
#ifdef CRISPY_GAME_STRIFE
            StrifeInput_PadGone();
#endif
            post_pad_neutral();
        }
        return;
    }
    if (!pad_present) {
        pad_present = true;
        ESP_LOGI(TAG, "Gamepad: %s %s (numbering %d)", st->manufacturer, st->product, (int)g->numbering);
    }
#ifdef CRISPY_GAME_STRIFE
    uint32_t phys = physical_buttons(g);
    int      dirs = stick_dir(axis_raw(g, AXIS_LX), axis_raw(g, AXIS_LY)) |
               stick_dir(axis_raw(g, AXIS_RX), axis_raw(g, AXIS_RY));
    if (phys & (1u << PAD_DPAD_UP)) dirs |= JOY_DIR_UP;
    if (phys & (1u << PAD_DPAD_DOWN)) dirs |= JOY_DIR_DOWN;
    if (phys & (1u << PAD_DPAD_LEFT)) dirs |= JOY_DIR_LEFT;
    if (phys & (1u << PAD_DPAD_RIGHT)) dirs |= JOY_DIR_RIGHT;
    if (StrifeInput_Pad(&phys, dirs)) {
        return;
    }
#else
    const uint32_t phys = physical_buttons(g);
#endif

    event_t ev = {0};
    ev.type    = ev_joystick;
    ev.data1   = virtual_buttons(phys);
    ev.data2   = axis_state(g, joystick_x_axis, joystick_x_invert, joystick_x_dead_zone);
    ev.data3   = axis_state(g, joystick_y_axis, joystick_y_invert, joystick_y_dead_zone);
    ev.data4   = axis_state(g, joystick_strafe_axis, joystick_strafe_invert, joystick_strafe_dead_zone);
    ev.data5   = axis_state(g, joystick_look_axis, joystick_look_invert, joystick_look_dead_zone);

    int dpad = 0;
    if (phys & (1u << PAD_DPAD_UP)) dpad |= JOY_DIR_UP;
    if (phys & (1u << PAD_DPAD_DOWN)) dpad |= JOY_DIR_DOWN;
    if (phys & (1u << PAD_DPAD_LEFT)) dpad |= JOY_DIR_LEFT;
    if (phys & (1u << PAD_DPAD_RIGHT)) dpad |= JOY_DIR_RIGHT;
    ev.data6 = (dpad << DPAD_SHIFT) | (stick_dir(axis_raw(g, AXIS_LX), axis_raw(g, AXIS_LY)) << LSTICK_SHIFT) |
               (stick_dir(axis_raw(g, AXIS_RX), axis_raw(g, AXIS_RY)) << RSTICK_SHIFT);

#ifdef CRISPY_GAME_DOOM
    // Doom binds nothing to the d-pad: it moves and turns when the sticks
    // are centred, for pads without sticks.
    if (ev.data3 == 0 && (dpad & (JOY_DIR_UP | JOY_DIR_DOWN))) {
        ev.data3 = (dpad & JOY_DIR_UP) ? -FRACUNIT : FRACUNIT;
    }
    if (ev.data2 == 0 && (dpad & (JOY_DIR_LEFT | JOY_DIR_RIGHT))) {
        ev.data2 = (dpad & JOY_DIR_LEFT) ? -FRACUNIT : FRACUNIT;
    }
#endif

    if (MENU_ACTIVE && joybfire >= 0 && joybuse >= 0 && joybfire < 31 && joybuse < 31) {
        // Crispy's menus accept with joyb_fire and go back with joyb_use.
        // With fire on R2 and use on A, A would go back: make A (and R2)
        // accept and B go back, as on a console.
        const int a = virtual_of(PAD_A), b = virtual_of(PAD_B), r2 = virtual_of(PAD_R2);
        const bool accept = (a >= 0 && (ev.data1 & (1 << a))) || (r2 >= 0 && (ev.data1 & (1 << r2)));
        const bool back   = b >= 0 && (ev.data1 & (1 << b));
        ev.data1 &= ~((1 << joybfire) | (1 << joybuse));
        if (a >= 0) ev.data1 &= ~(1 << a);
        if (b >= 0) ev.data1 &= ~(1 << b);
        if (accept) ev.data1 |= 1 << joybfire;
        if (back) ev.data1 |= 1 << joybuse;
    }
    D_PostEvent(&ev);
}

void I_InitJoystick(void) {}
void I_ShutdownJoystick(void) {}
void I_ShutdownGamepad(void) {}

// Called from I_TanmatsuPollInput (crispy calls it from I_StartTic).
void I_UpdateJoystick(void) {}

void I_BindJoystickVariables(void) {
    // Defaults for a new configuration file, set before it is read: these
    // are the C defaults that M_LoadDefaults() leaves when a name is missing.
    joybfire        = virtual_of(PAD_R2);
    joybuse         = virtual_of(PAD_A);
    joybspeed       = virtual_of(PAD_L2);
    joybstrafe      = virtual_of(PAD_B);
    joybjump        = virtual_of(PAD_Y);
    joybprevweapon  = virtual_of(PAD_L1);
    joybnextweapon  = virtual_of(PAD_R1);
    joybmenu        = virtual_of(PAD_START);
    joybautomap     = virtual_of(PAD_BACK);
#ifndef CRISPY_GAME_DOOM
    joybinvleft     = virtual_of(PAD_DPAD_LEFT);
    joybinvright    = virtual_of(PAD_DPAD_RIGHT);
    joybuseartifact = virtual_of(PAD_X);
#endif
#ifdef CRISPY_GAME_STRIFE
    joybstrafe = -1;  // B is the surgery kit (strife_input.c)
#elif !defined(CRISPY_GAME_DOOM)
    joybflyup       = virtual_of(PAD_DPAD_UP);
    joybflydown     = virtual_of(PAD_DPAD_DOWN);
#endif

    M_BindIntVariable("use_joystick", &usejoystick);
    M_BindIntVariable("use_gamepad", &use_gamepad);
    M_BindIntVariable("gamepad_type", &gamepad_type);
    M_BindStringVariable("joystick_guid", &joystick_guid);
    M_BindIntVariable("joystick_index", &joystick_index);
    M_BindIntVariable("joystick_x_axis", &joystick_x_axis);
    M_BindIntVariable("joystick_y_axis", &joystick_y_axis);
    M_BindIntVariable("joystick_strafe_axis", &joystick_strafe_axis);
    M_BindIntVariable("joystick_x_invert", &joystick_x_invert);
    M_BindIntVariable("joystick_y_invert", &joystick_y_invert);
    M_BindIntVariable("joystick_strafe_invert", &joystick_strafe_invert);
    M_BindIntVariable("joystick_look_axis", &joystick_look_axis);
    M_BindIntVariable("joystick_look_invert", &joystick_look_invert);
    M_BindIntVariable("joystick_x_dead_zone", &joystick_x_dead_zone);
    M_BindIntVariable("joystick_y_dead_zone", &joystick_y_dead_zone);
    M_BindIntVariable("joystick_strafe_dead_zone", &joystick_strafe_dead_zone);
    M_BindIntVariable("joystick_look_dead_zone", &joystick_look_dead_zone);
    for (int i = 0; i < NUM_VIRTUAL_BUTTONS; i++) {
        char name[32];
        M_snprintf(name, sizeof(name), "joystick_physical_button%i", i);
        M_BindIntVariable(name, &joystick_physical_buttons[i]);
    }
    M_BindIntVariable("use_analog", &use_analog);
    M_BindIntVariable("joystick_turn_sensitivity", &joystick_turn_sensitivity);
    M_BindIntVariable("joystick_move_sensitivity", &joystick_move_sensitivity);
    M_BindIntVariable("joystick_look_sensitivity", &joystick_look_sensitivity);
}

// ---------------------------------------------------------------------------
// The pump, from I_StartTic.

void I_TanmatsuPollInput(void) {
    tpk_crashlog_progress();  // the event pump feeds the stall detector

#ifdef CRISPY_GAME_STRIFE
    StrifeSave_Tick();
#endif

    static bool quitting;
    if ((power_presses > 0 || quit_requested) && !quitting) {
        // I_Quit runs crispy's exit functions (the configuration is saved)
        // and calls exit(), which main.c turns into the way back.
        quitting = true;
        ESP_LOGI(TAG, "%s: quitting", quit_requested ? "-quitafter" : "Power button");
        I_Quit();
    }

    if (game_queue == NULL) {
        return;
    }
    if (queue_overflow) {
        queue_overflow = false;
        ESP_LOGW(TAG, "Input queue full: releasing every key");
        release_all_keys();
    }
    bsp_input_event_t ev;
    while (xQueueReceive(game_queue, &ev, 0) == pdTRUE) {
        if (ev.type == INPUT_EVENT_TYPE_SCANCODE) {
            handle_scancode((uint32_t)ev.args_scancode.scancode);
        } else if (ev.type == INPUT_EVENT_TYPE_NAVIGATION) {
            handle_navigation(&ev.args_navigation);
        }
    }

    if (usb_started) {
        badge_hid_state_t st;
        badge_hid_take_state(&st, true, true);
        poll_mouse(&st);
        if (joywait < (unsigned int)I_GetTime()) {
            poll_pad(&st);
        }
    }
}
