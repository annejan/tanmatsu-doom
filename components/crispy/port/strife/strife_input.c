// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Strife's input on the badge, where it differs from the other three games.
//
// Gamepad. Strife talks: "use" starts a conversation, and the conversation is
// a menu. Crispy's menus take a held button as a press every fifth of a
// second. With one button for "use" and for "yes", the press that starts a
// conversation would also pick its first answer, and the press that ends it
// would start it again. So, in Strife:
//   - a button that is down when a menu opens or closes does nothing until it
//     is let go;
//   - in a menu a button counts once per press; only the directions repeat.
// The character's name, which every new game and every save asks for, can be
// made with the d-pad: up and down change the last letter, right adds one,
// left deletes one, A is done. A on an empty name makes one.
//
// During play the d-pad and the buttons that Crispy has no joystick setting
// for press the keys of the configuration: up is the objective, down the
// status page (accuracy, stamina, ammo), B the field surgery kit, left stick
// button the keys, right stick button the name of the chosen item, L2 + X
// drops it.
//
// Keyboard: defaults for a new configuration, on keys that the badge has.

#include "strife/strife_port.h"

#include <string.h>

#include "doomkeys.h"
#include "doomstat.h"
#include "i_joystick.h"
#include "i_timer.h"
#include "m_config.h"
#include "m_controls.h"
#include "m_menu.h"
#include "p_saveg.h"
#include "pad_buttons.h"

// m_menu.c, not in its header
extern char    savegamestrings[10][SAVESTRINGSIZE];
extern int     saveStringEnter;
extern int     joystick_fire_countdown;  // g_game.c
extern int     quickSaveSlot;
extern boolean numeric_enter;

#define BIT(n) (1u << (n))

// ---------------------------------------------------------------------------
// Keyboard defaults. Upstream has Insert, Delete, Page Up and Page Down for
// these, which the badge has only on its Fn layer.

void StrifeInput_LoadDefaults(void) {
    key_invleft    = '[';  // as Heretic and Hexen
    key_invright   = ']';
    key_lookup     = 'r';
    key_lookdown   = 'f';
    key_lookcenter = 'v';
    // The right mouse button uses and talks; the wheel changes weapon only.
    mousebuse    = 1;
    mousebstrafe = -1;
    mousebspeed  = -1;
    M_LoadDefaults();
}

// ---------------------------------------------------------------------------
// Keys that the gamepad presses

static void post_key(int key, boolean down) {
    event_t ev = {0};
    ev.type    = down ? ev_keydown : ev_keyup;
    ev.data1   = key;
    if (down && key > 0 && key < 128) {
        ev.data2 = key;
        ev.data3 = key;
    }
    D_PostEvent(&ev);
}

static void tap_key(int key) {
    post_key(key, true);
    post_key(key, false);
}

// ---------------------------------------------------------------------------
// A new event for the engine's menus: one button or direction

static void post_menu(int button, int dirs) {
    event_t ev = {0};
    ev.type    = ev_joystick;
    ev.data1   = button >= 0 && button < 31 ? 1 << button : 0;
    ev.data6   = dirs << DPAD_SHIFT;
    D_PostEvent(&ev);
}

// ---------------------------------------------------------------------------
// The character's name

static void name_letter(int step) {
    static const char letters[] = "abcdefghijklmnopqrstuvwxyz0123456789-";
    const char*       name      = savegamestrings[quickSaveSlot];
    const size_t      n         = strlen(name);
    if (n == 0) {
        tap_key('a');
        return;
    }
    char last = name[n - 1];
    if (last >= 'A' && last <= 'Z') {
        last = (char)(last - 'A' + 'a');
    }
    const char* at    = strchr(letters, last);
    const int   count = (int)sizeof(letters) - 1;
    const int   i     = at != NULL ? (int)(at - letters) : 0;
    tap_key(KEY_BACKSPACE);
    tap_key(letters[(i + step + count) % count]);
}

static void enter_name(uint32_t pressed, int dirs) {
    if (pressed & BIT(PAD_B)) {
        tap_key(KEY_ESCAPE);
    } else if (pressed & (BIT(PAD_A) | BIT(PAD_R2) | BIT(PAD_START))) {
        if (savegamestrings[quickSaveSlot][0] == '\0') {
            for (const char* c = "player"; *c != '\0'; c++) {
                tap_key(*c);
            }
        }
        tap_key(KEY_ENTER);
    } else if (dirs & JOY_DIR_UP) {
        name_letter(1);
    } else if (dirs & JOY_DIR_DOWN) {
        name_letter(-1);
    } else if (dirs & JOY_DIR_RIGHT) {
        tap_key('a');
    } else if (dirs & JOY_DIR_LEFT) {
        tap_key(KEY_BACKSPACE);
    }
}

// ---------------------------------------------------------------------------
// During play

typedef struct {
    uint32_t button;
    int*     key;
    int      down;  // the key that was sent, 0 for none
} pad_key_t;

static pad_key_t pad_keys[] = {
    {BIT(PAD_DPAD_UP), &key_mission, 0},  {BIT(PAD_DPAD_DOWN), &key_invpop, 0}, {BIT(PAD_B), &key_usehealth, 0},
    {BIT(PAD_L3), &key_invkey, 0},        {BIT(PAD_R3), &key_invquery, 0},
};
static int drop_down;  // L2 + X

static void hold_key(int* sent, int key, boolean down) {
    if (down && *sent == 0) {
        *sent = key;
        post_key(key, true);
    } else if (!down && *sent != 0) {
        post_key(*sent, false);
        *sent = 0;
    }
}

static void play_keys(uint32_t* phys) {
    for (size_t i = 0; i < arrlen(pad_keys); i++) {
        hold_key(&pad_keys[i].down, *pad_keys[i].key, (*phys & pad_keys[i].button) != 0);
        *phys &= ~pad_keys[i].button;
    }
    const uint32_t drop = BIT(PAD_L2) | BIT(PAD_X);
    hold_key(&drop_down, key_invdrop, (*phys & drop) == drop);
    if (*phys & BIT(PAD_L2)) {
        *phys &= ~BIT(PAD_X);
    }
}

// ---------------------------------------------------------------------------

typedef enum { PLAY, MENU, TEXT } pad_mode_t;

static struct {
    pad_mode_t mode;
    uint32_t   last;       // the buttons of the report before
    uint32_t   blocked;    // down since the mode changed
    uint32_t   pending;    // pressed, not yet given to the menu
    int        dirs;       // the directions of the report before
    int        repeat_at;  // when a held direction counts again, in tics
    int        next_at;    // the menu takes no event before this tic
} pad;

#define REPEAT_FIRST 14  // tics
#define REPEAT_NEXT  6
// M_Responder() drops a joystick event that comes within 5 tics of the last.
#define MENU_GAP 6

static void change_mode(pad_mode_t mode, uint32_t phys) {
    pad.mode    = mode;
    pad.blocked = phys;
    pad.pending = 0;
    if (mode != PLAY) {
        // The engine must not keep the buttons and sticks it saw last.
        StrifeInput_PadGone();
        post_menu(-1, 0);
    } else {
        // After a menu, G_BuildTiccmd() ignores the first five tics of the
        // fire button, for a button that is still down from the menu. That is
        // `blocked` here; the countdown would only lose a short press.
        joystick_fire_countdown = 0;
    }
}

boolean StrifeInput_Pad(uint32_t* phys, int dirs) {
    const int        now  = I_GetTime();
    const pad_mode_t mode = saveStringEnter || numeric_enter ? TEXT : menuactive ? MENU : PLAY;
    if (mode != pad.mode) {
        change_mode(mode, *phys);
    }
    pad.blocked &= *phys;
    const uint32_t down    = *phys & ~pad.blocked;
    const uint32_t pressed = down & ~pad.last;
    pad.last               = down;

    if (mode == PLAY) {
        *phys = down;
        play_keys(phys);
        pad.dirs = dirs;
        return false;
    }

    // One direction at a time, at once when it is new, then repeated.
    int dir = 0;
    if (dirs != pad.dirs) {
        dir           = dirs;
        pad.repeat_at = now + REPEAT_FIRST;
    } else if (dirs != 0 && now >= pad.repeat_at) {
        dir           = dirs;
        pad.repeat_at = now + REPEAT_NEXT;
    }
    pad.dirs = dirs;

    if (mode == TEXT) {
        if (numeric_enter && !saveStringEnter) {
            // A number (Crispness): no digits on a gamepad. Any button leaves.
            if (pressed != 0) {
                tap_key(KEY_ESCAPE);
            }
        } else {
            enter_name(pressed, dir);
        }
        return true;
    }

    pad.pending |= pressed;
    if (now < pad.next_at) {
        if (dir != 0) {
            pad.repeat_at = pad.next_at;
        }
        return true;
    }
    int button = -1;
    if (pad.pending & (BIT(PAD_A) | BIT(PAD_R2))) {
        button = joybfire;
    } else if (pad.pending & BIT(PAD_START)) {
        button = joybmenu;
    } else if (pad.pending & BIT(PAD_B)) {
        // A conversation has no menu to go back to: B ends it, as Esc does.
        button = menuindialog ? joybmenu : joybuse;
    }
    pad.pending = 0;
    if (button >= 0 || dir != 0) {
        post_menu(button, button >= 0 ? 0 : dir);
        pad.next_at = now + MENU_GAP;
    }
    return true;
}

void StrifeInput_PadGone(void) {
    for (size_t i = 0; i < arrlen(pad_keys); i++) {
        hold_key(&pad_keys[i].down, 0, false);
    }
    hold_key(&drop_down, 0, false);
}
