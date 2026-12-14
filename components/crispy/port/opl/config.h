// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// config.h for crispy's opl/opl.c only (CMakeLists.txt puts this folder first
// on its quote include path). opl.c lists its one emulated driver,
// opl_sdl_driver, only when SDL_mixer is on; the port's driver
// (port/opl_tanmatsu.c) takes that name. The rest of the engine keeps
// DISABLE_SDL2MIXER.
#pragma once
#include "../config.h"
#undef DISABLE_SDL2MIXER
#include "sdl_opl.h"
