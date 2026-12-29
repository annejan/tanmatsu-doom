// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Included before four of Crispy Strife's files (engine.cmake), which stay as
// they are upstream: some of their calls go to the port instead. Each file
// gets only its own calls, by the STRIFE_HOOKS_* name that engine.cmake
// defines for it.
#pragma once

#include "strife/strife_port.h"

#if defined(STRIFE_HOOKS_D_MAIN)
#define M_CreateSaveDirs StrifeSave_CreateSaveDirs  // repairs a save that a power cut stopped
#define M_LoadDefaults   StrifeInput_LoadDefaults   // the badge's keys, before the configuration is read
#elif defined(STRIFE_HOOKS_M_MENU)
#define ClearSlot     StrifeSave_BeginSlot
#define FromCurr      StrifeSave_FillSlot
#define ToCurr        StrifeSave_LoadSlot
#define G_ReadCurrent StrifeSave_ReadCurrent
#elif defined(STRIFE_HOOKS_G_GAME)
#define M_fopen          StrifeSave_Open
#define fclose           StrifeSave_Close
#define M_remove         StrifeSave_Remove
#define M_rename         StrifeSave_Rename
#define M_WriteFile      StrifeSave_WriteFile
#define R_FillBackScreen StrifeSave_FillBackScreen  // the last call of a save and of a load
#elif defined(STRIFE_HOOKS_M_SAVES)
#define M_WriteFile StrifeSave_WriteFile
#endif
