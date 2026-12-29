// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The gamepad's physical buttons, as i_input_tanmatsu.c numbers them (the
// numbers joystick_physical_button<n> in the configuration file uses).
#pragma once

enum {
    PAD_A,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_BACK,
    PAD_GUIDE,
    PAD_START,
    PAD_L3,
    PAD_R3,
    PAD_L1,
    PAD_R1,
    PAD_DPAD_UP,
    PAD_DPAD_DOWN,
    PAD_DPAD_LEFT,
    PAD_DPAD_RIGHT,
    PAD_L2,
    PAD_R2,
    PAD_BUTTONS  // 17 == NUM_VIRTUAL_BUTTONS
};
