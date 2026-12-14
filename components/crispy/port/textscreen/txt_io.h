// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// Not textscreen: see txt_main.h.
#pragma once
#include "txt_main.h"
static inline void TXT_BGColor(int color, int blinking) {}
static inline void TXT_FGColor(int color) {}
static inline void TXT_GotoXY(int x, int y) {}
static inline void TXT_Puts(const char* s) {}
static inline void TXT_PutChar(int c) {}
