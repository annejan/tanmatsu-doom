// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's OPL music on the Tanmatsu: an OPL driver for crispy's opl/
// library, in the place of opl/opl_sdl.c. Crispy's src/i_oplmusic.c plays the
// song and writes the registers; the audio task calls opl_tanmatsu_render(),
// which runs the emulated chip and the music's timer queue, as opl_sdl.c does
// inside the SDL audio callback. So the synthesizer and the music's timing run
// on the audio task, not on the game's core.

#pragma once

#include <stdint.h>

// The chip's output rate. Call before I_InitSound(); the driver keeps it.
void opl_tanmatsu_set_rate(unsigned rate);
unsigned opl_tanmatsu_rate(void);

// The audio task is running and calls opl_tanmatsu_render(). Until it is,
// the driver refuses to start: OPL_Detect() waits for the chip's timer, and
// only render() moves the time.
void opl_tanmatsu_set_ready(int ready);

// Render `frames` stereo frames at opl_tanmatsu_rate() into `out`. Runs the
// callbacks (song events) that fall due. Returns 0 and leaves `out` alone if
// the driver is not started.
int opl_tanmatsu_render(int16_t* out, unsigned frames);

// Name of the emulator, for the log.
const char* opl_tanmatsu_emulator(void);
