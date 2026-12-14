// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The SDL functions that port/sdl/SDL.h declares and does not inline.

#include <stdlib.h>
#include <string.h>

#include "SDL.h"

// Configuration and saves go to the game's folder on the card.
char* SDL_GetPrefPath(const char* org, const char* app) {
    return strdup("/sd/doom/");
}
