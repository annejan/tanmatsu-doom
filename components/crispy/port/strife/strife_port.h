// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What Strife needs on top of the port layer that all four engines share:
// strife_save.c (save slots that survive a full card and a power cut) and
// strife_input.c (the gamepad in conversations and menus, the badge's keys).
#pragma once

#include <stdint.h>
#include <stdio.h>

#include "d_event.h"
#include "doomtype.h"

// strife_save.c. strife_hooks.h puts the first group in the place of the
// engine's own calls.
void    StrifeSave_CreateSaveDirs(const char* savedir);
void    StrifeSave_BeginSlot(void);
void    StrifeSave_FillSlot(void);
void    StrifeSave_LoadSlot(void);
void    StrifeSave_ReadCurrent(const char* path);
FILE*   StrifeSave_Open(const char* name, const char* mode);
int     StrifeSave_Close(FILE* f);
int     StrifeSave_Remove(const char* path);
int     StrifeSave_Rename(const char* from, const char* to);
boolean StrifeSave_WriteFile(const char* name, const void* source, int length);
void    StrifeSave_FillBackScreen(void);
// Once a tic, from the input pump: shows what went wrong.
void StrifeSave_Tick(void);

// strife_input.c.
void StrifeInput_LoadDefaults(void);
// A gamepad report. `phys`: the buttons (pad_buttons.h) that are down; buttons
// that the game must not see are taken out. `dirs`: the d-pad and the sticks
// as JOY_DIR_* bits. True: a menu used the report, the game gets nothing.
boolean StrifeInput_Pad(uint32_t* phys, int dirs);
// The gamepad is gone: let go of the keys it held.
void StrifeInput_PadGone(void);
