// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Not textscreen: Heretic's text-mode start-up screen asks TXT_Init() first;
// here it says no, so the start-up stays on the console and the SD log.
#pragma once

enum {
    TXT_COLOR_BLACK, TXT_COLOR_BLUE, TXT_COLOR_GREEN, TXT_COLOR_CYAN, TXT_COLOR_RED, TXT_COLOR_MAGENTA,
    TXT_COLOR_BROWN, TXT_COLOR_GREY, TXT_COLOR_DARK_GREY, TXT_COLOR_BRIGHT_BLUE, TXT_COLOR_BRIGHT_GREEN,
    TXT_COLOR_BRIGHT_CYAN, TXT_COLOR_BRIGHT_RED, TXT_COLOR_BRIGHT_MAGENTA, TXT_COLOR_YELLOW,
    TXT_COLOR_BRIGHT_WHITE,
};

static inline int TXT_Init(void) {
    return 0;
}
static inline void TXT_Shutdown(void) {}
static inline unsigned char* TXT_GetScreenData(void) {
    return 0;
}
static inline void TXT_UpdateScreen(void) {}
static inline void TXT_GetXY(int* x, int* y) {
    *x = *y = 0;
}
static inline int TXT_GetChar(void) {
    return -1;
}
