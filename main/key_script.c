// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Key presses from a file, for a test with nobody at the badge. One press a
// line: the wait before it in ms, then the key, then optionally how long it
// is held in ms (80). '#' starts a comment.
//
//     2000 down
//     500 enter
//     500 h
//     30000 power
//
// The names are in keys[] and find_key().
//
// The events go into the BSP's queue as the keyboard's own do: a scancode and
// a navigation event for each edge. So the picker, the engine's input task and
// the power button's way out are all tested. The USB host and the keyboard
// itself are not.

#include "key_script.h"

#include "sdkconfig.h"

#if CONFIG_ESP_CONSOLE_NONE

void key_script_start(const char* path) {
    (void)path;
}

#else

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bsp/input.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static char const TAG[] = "keys";

#define NO_NAV  (-1)
#define NO_SCAN 0
#define DEFAULT_HOLD_MS 80
#define MAX_SCRIPT      4096

typedef struct {
    const char* name;
    int         scancode;
    int         navigation;
} script_key_t;

static const script_key_t keys[] = {
    {"up", BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, BSP_INPUT_NAVIGATION_KEY_UP},
    {"down", BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, BSP_INPUT_NAVIGATION_KEY_DOWN},
    {"left", BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, BSP_INPUT_NAVIGATION_KEY_LEFT},
    {"right", BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, BSP_INPUT_NAVIGATION_KEY_RIGHT},
    {"enter", BSP_INPUT_SCANCODE_ENTER, BSP_INPUT_NAVIGATION_KEY_RETURN},
    {"esc", BSP_INPUT_SCANCODE_ESC, BSP_INPUT_NAVIGATION_KEY_ESC},
    {"minus", 0x0C, NO_NAV},
    {"equals", 0x0D, NO_NAV},
    {"tab", BSP_INPUT_SCANCODE_TAB, NO_NAV},
    {"backspace", BSP_INPUT_SCANCODE_BACKSPACE, NO_NAV},
    {"fn", BSP_INPUT_SCANCODE_FN, NO_NAV},
    {"shift", BSP_INPUT_SCANCODE_LEFTSHIFT, NO_NAV},
    {"ctrl", BSP_INPUT_SCANCODE_LEFTCTRL, NO_NAV},
    {"fire", NO_SCAN, BSP_INPUT_NAVIGATION_KEY_SPACE_L},
    {"use", NO_SCAN, BSP_INPUT_NAVIGATION_KEY_SPACE_M},
    {"volup", BSP_INPUT_SCANCODE_ESCAPED_VOLUME_UP, BSP_INPUT_NAVIGATION_KEY_VOLUME_UP},
    {"voldown", BSP_INPUT_SCANCODE_ESCAPED_VOLUME_DOWN, BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN},
};

// Letters, digits, '[' and ']' go by their own character, F1 to F6 by "f1".
static const char set1_chars[] = "\0\0001234567890\0\0\0\0qwertyuiop[]\0\0asdfghjkl\0\0\0\0\0zxcvbnm";

static bool find_key(const char* name, script_key_t* out) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (strcmp(keys[i].name, name) == 0) {
            *out = keys[i];
            return true;
        }
    }
    *out = (script_key_t){name, NO_SCAN, NO_NAV};
    if (name[0] == 'f' && name[1] >= '1' && name[1] <= '6' && name[2] == '\0') {
        out->scancode = BSP_INPUT_SCANCODE_F1 + name[1] - '1';
    } else if (name[0] != '\0' && name[1] == '\0') {
        const char* at = memchr(set1_chars, name[0], sizeof(set1_chars) - 1);
        out->scancode  = at != NULL ? (int)(at - set1_chars) : NO_SCAN;
    }
    return out->scancode != NO_SCAN;
}

static void send(bsp_input_event_t* ev) {
    if (bsp_input_inject_event(ev) != ESP_OK) {
        ESP_LOGW(TAG, "event not queued");
    }
}

static void edge(const script_key_t* key, bool down) {
    if (key->scancode != NO_SCAN) {
        bsp_input_event_t ev = {.type = INPUT_EVENT_TYPE_SCANCODE};
        ev.args_scancode.scancode =
            (bsp_input_scancode_t)(key->scancode | (down ? 0 : BSP_INPUT_SCANCODE_RELEASE_MODIFIER));
        send(&ev);
    }
    if (key->navigation != NO_NAV) {
        bsp_input_event_t ev     = {.type = INPUT_EVENT_TYPE_NAVIGATION};
        ev.args_navigation.key   = (bsp_input_navigation_key_t)key->navigation;
        ev.args_navigation.state = down;
        send(&ev);
    }
}

static void power_edge(bool down) {
    bsp_input_event_t ev = {.type = INPUT_EVENT_TYPE_ACTION};
    ev.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
    ev.args_action.state = down;
    send(&ev);
}

static void script_task(void* arg) {
    char* script = arg;
    char* save   = NULL;
    for (char* line = strtok_r(script, "\r\n", &save); line != NULL; line = strtok_r(NULL, "\r\n", &save)) {
        int  wait = 0, hold = DEFAULT_HOLD_MS;
        char name[16];
        if (line[0] == '#' || sscanf(line, "%d %15s %d", &wait, name, &hold) < 2) {
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(wait));
        ESP_LOGI(TAG, "press %s", name);
        if (strcmp(name, "power") == 0) {
            power_edge(true);
            vTaskDelay(pdMS_TO_TICKS(hold));
            power_edge(false);
            continue;
        }
        script_key_t key;
        if (!find_key(name, &key)) {
            ESP_LOGW(TAG, "no key \"%s\"", name);
            continue;
        }
        edge(&key, true);
        vTaskDelay(pdMS_TO_TICKS(hold));
        edge(&key, false);
    }
    ESP_LOGI(TAG, "script done");
    free(script);
    vTaskDelete(NULL);
}

void key_script_start(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) {
        return;
    }
    char* script = calloc(1, MAX_SCRIPT);
    FILE* f      = fopen(path, "r");
    if (f == NULL || script == NULL) {
        if (f != NULL) {
            fclose(f);
        }
        free(script);
        return;
    }
    fread(script, 1, MAX_SCRIPT - 1, f);
    fclose(f);
    ESP_LOGW(TAG, "Key script %s", path);
    if (xTaskCreatePinnedToCore(script_task, "keys", 4096, script, 4, NULL, 1) != pdPASS) {
        free(script);
    }
}

#endif
